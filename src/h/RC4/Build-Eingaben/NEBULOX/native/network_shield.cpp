#include "sd_paths.hpp"
#include "network_shield.hpp"
#include "network_shield_checks.hpp"
#include "network_shield_policy.hpp"
#include "network_settings.hpp"
#include "expansion_health.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cerrno>
#include <utility>
#include <dirent.h>
#include <fcntl.h>
#include <netdb.h>
#include <memory>
#include <mutex>
#include <netinet/in.h>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>
extern "C" {
#include <switch/services/bsd.h>
}

namespace network_shield {
namespace {
constexpr const char* Root = nebulox::sd::Shield;
constexpr size_t Limit = 0x7fff;
constexpr auto MaxAgeNs = 600'000'000'000ULL;
constexpr char LogPath[] = "atmosphere/logs/dns_mitm_startup.log";

using policy::File;
using policy::FileState;

std::string sdPath(std::string_view name) { return "sdmc:/" + std::string(name); }

File read(std::string_view path, size_t limit = Limit) {
    const std::string name(path);
    struct stat st{};
    if (lstat(name.c_str(), &st) != 0)
        return {errno == ENOENT ? FileState::Missing : FileState::Error, {}};
    if (!S_ISREG(st.st_mode) || st.st_size < 0 || static_cast<u64>(st.st_size) > limit)
        return {FileState::Error, {}};
    auto* file = std::fopen(name.c_str(), "rb");
    if (!file) return {FileState::Error, {}};
    std::string data(static_cast<size_t>(st.st_size), '\0');
    const bool ok = std::fread(data.data(), 1, data.size(), file) == data.size() &&
                    std::fgetc(file) == EOF && std::feof(file);
    std::fclose(file);
    return ok ? File{FileState::Read, std::move(data), st.st_mtime} : File{FileState::Error, {}};
}

bool save(const std::string& name, std::string_view bytes) {
    const int fd = open(name.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return false;
    const bool ok = write(fd, bytes.data(), bytes.size()) == static_cast<ssize_t>(bytes.size()) && fsync(fd) == 0;
    const bool closed = close(fd) == 0;
    if (!ok || !closed) unlink(name.c_str());
    return ok && closed;
}

bool folder(const std::string& path) {
    if (mkdir(path.c_str(), 0700) == 0) return true;
    struct stat st{};
    return errno == EEXIST && lstat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool workspace() { return folder(nebulox::sd::Root) && folder(Root); }

std::string hex(const void* data, size_t length) {
    constexpr char digits[] = "0123456789abcdef";
    std::string output;
    output.reserve(length * 2);
    const auto* bytes = static_cast<const u8*>(data);
    for (size_t i = 0; i < length; ++i) {
        output += digits[bytes[i] >> 4];
        output += digits[bytes[i] & 15];
    }
    return output;
}

std::string hash(std::string_view bytes) {
    std::array<u8, 32> digest{};
    sha256CalculateHash(digest.data(), bytes.data(), bytes.size());
    return hex(digest.data(), digest.size());
}

bool registered(const char* name) {
    const auto id = smEncodeName(name);
    u8 present = 0;
    return R_SUCCEEDED(tipcDispatchInOut(smGetServiceSessionTipc(), 65100, id, present)) && (present & 1);
}

void runtimeEnvironment(Config& config) {
    const auto hos = hosversionGet();
    if (hos) config.firmware = std::to_string(HOSVER_MAJOR(hos)) + "." +
        std::to_string(HOSVER_MINOR(hos)) + "." + std::to_string(HOSVER_MICRO(hos));
    if (!registered("spl:") || R_FAILED(splInitialize())) return;
    u64 mmc = 0;
    const auto rc = splGetConfig(static_cast<SplConfigItem>(65007), &mmc);
    u64 ams = 0;
    if (R_SUCCEEDED(splGetConfig(static_cast<SplConfigItem>(65000), &ams)) && ams)
        config.atmosphere = expansion::health::atmosphereVersion(ams);
    splExit();
    if (R_SUCCEEDED(rc)) config.mmc = mmc == 0 ? Mmc::Sys : mmc == 1 ? Mmc::Emu : Mmc::Unknown;
}

std::string emuCandidate(const File& ini) {
    if (ini.state != FileState::Read) return {};
    bool duplicate = false;
    const auto enabled = iniValue(ini.bytes, "emummc", "enabled", duplicate);
    if (duplicate || (enabled != "1" && enabled != "0x1" && enabled != "0x01")) return {};
    auto id = iniValue(ini.bytes, "emummc", "id", duplicate);
    if (duplicate) return {};
    if (id.starts_with("0x") || id.starts_with("0X")) id.remove_prefix(2);
    u32 value = 0;
    const auto parsed = std::from_chars(id.data(), id.data() + id.size(), value, 16);
    if (id.empty() || parsed.ec != std::errc{} || parsed.ptr != id.data() + id.size()) return {};
    char name[24]{};
    std::snprintf(name, sizeof(name), "emummc_%04x.txt", value);
    return name;
}

struct Snapshot {
    Config info;
    File settings, hosts, target, log;
    std::string emuHost;
};

std::string transactionPath(std::string_view target) {
    return std::string(Root) + "/active-" + std::string(target);
}

struct Transaction {
    std::string root, token;
    File original, installed;
    bool found = false, valid = false;
    bool outdated = false;
};

Transaction transaction(const std::string& target, const std::string& archived = {}) {
    Transaction result;
    if (!policy::specificEmu(target)) return result;
    result.root = archived.empty() ? transactionPath(target) : archived;
    struct stat st{};
    if (lstat(result.root.c_str(), &st) != 0) {
        result.found = errno != ENOENT;
        return result;
    }
    result.found = true;
    if (!S_ISDIR(st.st_mode)) return result;
    const auto manifest = read(result.root + "/manifest.txt", 512);
    if (manifest.state != FileState::Read) return result;
    std::array<std::string, 7> fields;
    size_t count = 0;
    lines(manifest.bytes, [&](std::string_view line) {
        if (count < fields.size()) fields[count].assign(line);
        ++count;
    });
    if (count != fields.size() || fields[0] != "NBX-SHIELD-1" || fields[1] != target ||
        !policy::digest(fields[2]) || !policy::digest(fields[4])) return result;
    result.token = fields[2];
    result.original = read(result.root + "/original.txt");
    result.installed = read(result.root + "/installed.txt");
    const auto matches = [](const File& file, std::string_view expected) {
        return expected == "-" ? file.state == FileState::Missing :
            policy::digest(expected) && file.state == FileState::Read && hash(file.bytes) == expected;
    };
    result.outdated = policy::legacyPrefix(result.installed.bytes, result.token).has_value();
    result.valid = matches(result.original, fields[3]) && matches(result.installed, fields[4]) &&
        policy::digest(fields[5]) && matches(read(result.root + "/selected-before.txt"), fields[5]) &&
        matches(read(result.root + "/system_settings-before.ini"), fields[6]) &&
        (result.outdated || hostsAnswer(result.installed.bytes, policy::marker(result.token)) == Answer::Blocked);
    return result;
}

Snapshot inspect() {
    Snapshot data;
    auto& out = data.info;
    runtimeEnvironment(out);
    data.settings = read(sdPath(SettingsPath));
    data.log = read(sdPath(LogPath), 0x20000);
    const auto& log = data.log;
    out.selected = loggedHost(log.bytes, "Selected /hosts/");
    auto idFromLog = out.selected.starts_with("emummc_") ? out.selected : loggedHost(log.bytes, "Skipping /hosts/");
    if (!idFromLog.starts_with("emummc_")) {
        idFromLog.clear();
        lines(log.bytes, [&](std::string_view line) {
            if (!line.starts_with("Skipping /hosts/emummc_")) return;
            const auto name = loggedHost(line, "Skipping /hosts/");
            if (name.starts_with("emummc_")) idFromLog = name;
        });
    }

    const auto configuredId = out.mmc == Mmc::Emu ? emuCandidate(read(sdPath("emuMMC/emummc.ini"))) : std::string{};
    if (!configuredId.empty() && (configuredId == idFromLog ||
        (data.log.state == FileState::Missing && out.selected.empty() && idFromLog.empty()))) data.emuHost = configuredId;
    if (policy::specificEmu(data.emuHost)) {
        out.policyTarget = data.emuHost;
        data.target = read(sdPath(std::string(HostsPath) + data.emuHost));
    }
    const bool contextAgrees = out.mmc == Mmc::Emu ? !idFromLog.empty() :
        out.selected == "sysmmc.txt" ||
        log.bytes.find("\nSkipping /hosts/sysmmc.txt ") != std::string::npos;
    const auto enable = setting(data.settings.bytes, "enable_dns_mitm");
    const auto defaults = setting(data.settings.bytes, "add_defaults_to_dns_hosts");
    const auto specific = !idFromLog.empty() ? idFromLog : configuredId;
    if (out.mmc == Mmc::Emu) {
        if (!specific.empty() && read(sdPath(std::string(HostsPath) + specific)).state != FileState::Missing)
            out.expected = specific;
        else if (read(sdPath("atmosphere/hosts/emummc.txt")).state != FileState::Missing)
            out.expected = "emummc.txt";
    } else if (out.mmc == Mmc::Sys && read(sdPath("atmosphere/hosts/sysmmc.txt")).state != FileState::Missing) {
        out.expected = "sysmmc.txt";
    }
    if (out.mmc != Mmc::Unknown && out.expected.empty()) out.expected = "default.txt";
    if (!out.expected.empty()) data.hosts = read(sdPath(std::string(HostsPath) + out.expected));
    else data.hosts = {FileState::Missing, {}};

    out.fingerprint = hash(std::to_string(static_cast<int>(out.mmc)) + "\n" + specific + "\n" + configuredId +
        "\n" + out.selected + "\n" + out.expected + "\n" +
        std::to_string(static_cast<int>(data.settings.state)) + hash(data.settings.bytes) +
        std::to_string(static_cast<int>(data.hosts.state)) + hash(data.hosts.bytes) + hash(log.bytes));

    constexpr std::string_view telemetry = "127.0.0.1 receive-%.dg.srv.nintendo.net receive-%.er.srv.nintendo.net";
    bool samplesAgree = true;
    for (const auto* name : PolicySamples) {
        const auto fallback = defaults == Setting::Off ? Answer::Unknown : hostsAnswer(telemetry, name);
        const auto sd = hostsAnswer(data.hosts.bytes, name, fallback);
        const auto loaded = loggedAnswer(log.bytes, name);
        out.sdSamples += sd == Answer::Blocked;
        out.loggedSamples += loaded == Answer::Blocked;
        samplesAgree &= sd == loaded;
    }
    out.matchingCanaries = log.state == FileState::Read &&
        hostsAnswer(data.hosts.bytes, Domains[0]) == Answer::Unknown &&
        loggedAnswer(log.bytes, Domains[0]) == Answer::Unknown;
    for (unsigned i = 1; i < Domains.size(); ++i)
        out.matchingCanaries &= hostsAnswer(data.hosts.bytes, Domains[i]) == Answer::Blocked &&
            loggedAnswer(log.bytes, Domains[i]) == Answer::Blocked;

    if (out.mmc == Mmc::Unknown) out.notice = "Aktiver MMC-Typ nicht bestätigt.";
    else if (enable == Setting::Off) {
        out.status = Status::Disabled;
        out.notice = "DNS.mitm auf SD deaktiviert. Laufzeitstatus nur nach Neustart neu beurteilen.";
    }
    else if (data.settings.state == FileState::Error || enable == Setting::Invalid || defaults == Setting::Invalid)
        out.notice = "DNS-Einstellungen sind unlesbar oder uneindeutig.";
    else if (data.hosts.state != FileState::Read)
        out.notice = "Erwartete Hosts-Datei fehlt oder ist unlesbar. Standardregeln separat prüfen.";
    else if (!contextAgrees || out.expected != out.selected || data.settings.modified > log.modified ||
             data.hosts.modified > log.modified || !samplesAgree ||
             (!configuredId.empty() && !idFromLog.empty() && configuredId != idFromLog)) {
        out.status = log.state == FileState::Read ? Status::RestartRequired : Status::Unverified;
        out.notice = "SD-Auswahl, Regeln oder Datum weichen vom Startlog ab oder das Log fehlt.";
    }
    else {
        out.status = out.matchingCanaries || out.sdSamples == PolicySamples.size() ? Status::Configured :
            out.sdSamples ? Status::Partial : Status::Unverified;
        out.notice = std::string(enable == Setting::Default ? "DNS.mitm Standard-Einstellung" : "DNS.mitm laut SD EIN") +
                     (defaults == Setting::Off ? " · Standardregeln AUS" : " · Atmosphère-Standardregeln vorgesehen");
    }
    const bool bootPolicy = out.mmc == Mmc::Emu && out.expected == "emummc.txt" &&
        data.hosts.state == FileState::Read && data.hosts.bytes == policy::candidate({}, policy::BootstrapToken);
    if (bootPolicy) {
        out.policyInstalled = true;
        out.policyLoaded = out.status == Status::Configured &&
            policy::loaded(log.bytes, out.expected, policy::BootstrapToken);
    }
    if (out.mmc == Mmc::Emu && out.expected == "emummc.txt" &&
        policy::legacyPrefix(data.hosts.bytes, policy::PreviousBootstrap) == std::string_view{})
        out.policyOutdated = true;
    if (!out.policyTarget.empty()) {
        const auto tx = transaction(out.policyTarget);
        const bool managed = tx.valid && policy::same(data.target, tx.installed);
        out.policyInstalled |= managed;
        out.policyOutdated |= managed && tx.outdated;
        out.policyRecovery = tx.found && !managed;
        out.policyLoaded |= managed && out.status == Status::Configured &&
            policy::loaded(log.bytes, out.policyTarget, tx.token);
        if (out.policyRecovery) {
            out.status = Status::Unverified;
            out.notice = "Schutzdatei und Sicherung weichen ab. Wiederherstellung prüfen.";
        }
        if (!tx.found && !bootPolicy && out.status != Status::Disabled && policy::managedInLog(log.bytes)) {
            out.status = Status::RestartRequired;
            out.notice = "Startlog enthält noch eine frühere Shield-Regelgeneration. Vollständig neu starten.";
        }
    }
    if (out.policyInstalled && !out.policyLoaded && !out.policyRecovery && out.status != Status::Disabled) {
        out.status = Status::RestartRequired;
        out.notice = "Schutzdatei vorhanden. Vollständig neu starten und Atmosphère-Startlog prüfen.";
    }
    if (out.policyOutdated && out.status != Status::Disabled) {
        out.status = Status::Unverified;
        out.notice = "Ältere Shield-Regeln erkannt. Aktualisierung über DNS-Schutz reparieren.";
    }
    return data;
}

std::string ip(u32 address) {
    return std::to_string(address & 255) + "." + std::to_string((address >> 8) & 255) + "." +
           std::to_string((address >> 16) & 255) + "." + std::to_string(address >> 24);
}

Answer legacy(const char* domain, FILE* trace, DnsFinding* finding = nullptr) {
    addrinfo hints{};
    hints.ai_family = finding ? AF_INET : AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* result = nullptr;
    const auto rc = getaddrinfo(domain, nullptr, &hints, &result);
    if (rc != 0) {
        if (finding) *finding = rc == EAI_NONAME ? DnsFinding::Unresolved :
            rc == EAI_SYSTEM && errno == ETIMEDOUT ? DnsFinding::Timeout :
            rc == EAI_AGAIN ? DnsFinding::Unverified : DnsFinding::Error;
        if (trace) std::fprintf(trace, "  getaddrinfo=%d resolver=0x%08X\n", rc, resolverGetLastResult());
        return Answer::Unknown;
    }
    bool seen = false, external = false, controlOnly = true;
    for (auto* entry = result; entry; entry = entry->ai_next) {
        if (entry->ai_addr && entry->ai_family == AF_INET && entry->ai_addrlen >= sizeof(sockaddr_in)) {
            seen = true;
            const auto* address = reinterpret_cast<const u8*>(&reinterpret_cast<const sockaddr_in*>(entry->ai_addr)->sin_addr);
            external |= !blockedV4(address);
            controlOnly &= std::equal(ControlAddress.begin(), ControlAddress.end(), address);
        } else if (entry->ai_addr && entry->ai_family == AF_INET6 && entry->ai_addrlen >= sizeof(sockaddr_in6)) {
            seen = true;
            external |= !blockedV6(reinterpret_cast<const sockaddr_in6*>(entry->ai_addr)->sin6_addr.s6_addr);
            controlOnly = false;
        } else { freeaddrinfo(result); return Answer::Unknown; }
    }
    freeaddrinfo(result);
    return !seen ? Answer::Unknown : controlOnly ? Answer::Control : external ? Answer::Resolved : Answer::Blocked;
}

Answer cares(Service& resolver, const char* domain, FILE* trace, DnsFinding* finding = nullptr) {
    // Horizon 23.0.0 sfdnsres async ABI. The event descriptor belongs to bsd.
    const struct { u64 initial; u32 flags; u32 reserved; } eventIn{};
    struct { s32 fd; s32 error; } eventOut{-1, 0};
    const auto eventRc = serviceDispatchInOut(bsdGetServiceSession(), 31, eventIn, eventOut);
    if (R_FAILED(eventRc) || eventOut.fd < 0) {
        if (trace) std::fprintf(trace, "  eventfd=0x%08X errno=%d\n", eventRc, eventOut.error);
        return Answer::Unknown;
    }
    struct EventHandle { int fd; ~EventHandle() { bsdClose(fd); } } event{eventOut.fd};
    const struct { u32 fd, version, count, reserved; u64 pid; } input{static_cast<u32>(event.fd), 0, 0, 0, 0};
    struct { u32 id; s32 status; s32 error; } reply{};
    const auto queryRc = serviceDispatchInOut(&resolver, 100, input, reply,
        .buffer_attrs = {SfBufferAttr_HipcAutoSelect | SfBufferAttr_In, SfBufferAttr_HipcAutoSelect | SfBufferAttr_In,
                         SfBufferAttr_HipcAutoSelect | SfBufferAttr_In, SfBufferAttr_HipcAutoSelect | SfBufferAttr_In},
        .buffers = {{domain, std::strlen(domain) + 1}, {nullptr,0}, {nullptr,0}, {nullptr,0}}, .in_send_pid = true);
    if (R_FAILED(queryRc) || reply.status != 0 || reply.error != 0 || reply.id == UINT32_MAX) {
        if (trace) std::fprintf(trace, "  query=0x%08X status=%d errno=%d\n", queryRc, reply.status, reply.error);
        return Answer::Unknown;
    }
    struct Query {
        Service& service;
        u32 id;
        ~Query() {
            const struct { u32 id, reserved; u64 pid; } cancel{id, 0, 0};
            serviceDispatchIn(&service, 104, cancel, .in_send_pid = true);
        }
    } query{resolver, reply.id};
    pollfd ready{event.fd, POLLIN, 0};
    u64 signal = 0;
    const auto wait = bsdPoll(&ready, 1, 2000);
    if (wait <= 0 || !(ready.revents & POLLIN) || bsdRead(event.fd, &signal, sizeof(signal)) != sizeof(signal)) {
        if (finding && wait == 0) *finding = DnsFinding::Timeout;
        if (trace) std::fprintf(trace, "  event-wait=%d events=0x%X\n", wait, static_cast<unsigned>(ready.revents));
        return Answer::Unknown;
    }
    const struct { u32 id, version; u64 pid; } fetch{query.id, 0, 0};
    struct { u32 size; s32 status; s32 error; } received{};
    std::array<u8, 4096> result{};
    const auto fetchRc = serviceDispatchInOut(&resolver, 102, fetch, received,
        .buffer_attrs = {SfBufferAttr_HipcAutoSelect | SfBufferAttr_Out},
        .buffers = {{result.data(), result.size()}}, .in_send_pid = true);
    if (R_FAILED(fetchRc) || received.status || received.error || received.size > result.size()) {
        if (finding && R_SUCCEEDED(fetchRc)) {
            if (received.error == ETIMEDOUT) *finding = DnsFinding::Timeout;
            else if (received.status == EAI_NONAME) *finding = DnsFinding::Unresolved;
        }
        if (trace) std::fprintf(trace, "  fetch=0x%08X status=%d errno=%d bytes=%u\n",
                                fetchRc, received.status, received.error, received.size);
        return Answer::Unknown;
    }

    return decodeAddresses(std::span(result).first(received.size), AF_INET, AF_INET6);
}

struct AsyncDns {
    bool supported = hosversionAtLeast(23, 0, 0) && registered("sfdnsres") && registered("bsd:u");
    Result bsd = MAKERESULT(Module_Libnx, LibnxError_NotFound), resolver = bsd;
    Service service{};
    explicit AsyncDns(bool enabled) {
        if (!enabled || !supported) return;
        auto config = *socketGetDefaultInitConfig();
        config.num_bsd_sessions = 1;
        config.tcp_tx_buf_max_size = config.tcp_tx_buf_size;
        config.tcp_rx_buf_max_size = config.tcp_rx_buf_size;
        bsd = socketInitialize(&config);
        if (R_SUCCEEDED(bsd)) resolver = smGetService(&service, "sfdnsres");
    }
    ~AsyncDns() {
        if (R_SUCCEEDED(resolver)) serviceClose(&service);
        if (R_SUCCEEDED(bsd)) socketExit();
    }
};

void count(Resolver& report, Answer answer) {
    switch (answer) {
        case Answer::Blocked: ++report.blocked; break;
        case Answer::Control:
        case Answer::Resolved: ++report.resolved; break;
        case Answer::Unknown: ++report.unknown; break;
    }
}

void test(Report& report, const std::atomic_bool& cancel, std::atomic_uint& completed) {
    const auto path = std::string(Root) + "/dns-probes-v2-last.log";
    std::unique_ptr<FILE, decltype(&std::fclose)> trace(
        workspace() ? std::fopen(path.c_str(), "w") : nullptr, std::fclose);
    if (report.profile.key.empty() || !report.config.matchingCanaries ||
        report.config.status != Status::Configured || report.profile.hasGateway || !report.profile.localDns) {
        if (trace) std::fputs("isolated IPv4 lab or matching canaries unavailable\n", trace.get());
        report.notice = "Test braucht DNS im lokalen IPv4-Subnetz, kein gemeldetes Gateway und passende Testregeln laut Startlog.";
        return;
    }

    const auto run = [&](const char* resolver, Resolver& totals, auto query) {
        for (size_t i = 0; i < Domains.size(); ++i) {
            const auto* domain = Domains[i];
            if (cancel.load()) break;
            if (trace) {
                std::fprintf(trace.get(), "%s query %s\n", resolver, domain);
                if (std::fflush(trace.get()) == 0) fsync(fileno(trace.get()));
            }
            const auto answer = query(domain);
            if (trace) std::fprintf(trace.get(), "  result=%u\n", static_cast<unsigned>(answer));
            if (i == 0) totals.control = answer;
            else count(totals, answer);
            completed.fetch_add(1);
        }
    };

    // libnx's legacy resolver runs directly on sfdnsres. BSD event descriptors
    // and transfer memory are only needed for the c-ares stage.
    run("legacy", report.legacy, [&](const char* domain) { return legacy(domain, trace.get()); });
    AsyncDns async(!cancel.load());
    const auto bsdRc = async.bsd, resolverRc = async.resolver;
    if (trace) {
        std::fprintf(trace.get(), "c-ares setup bsd=0x%08X resolver=0x%08X\n", bsdRc, resolverRc);
        if (std::fflush(trace.get()) == 0) fsync(fileno(trace.get()));
    }

    if (R_SUCCEEDED(resolverRc)) {
        run("c-ares", report.cares, [&](const char* domain) { return cares(async.service, domain, trace.get()); });
    } else {
        report.cares.unknown = BlockProbeCount;
    }
    const bool cancelled = cancel.load();
    const auto after = activeProfile();
    if (cancelled || after.key != report.profile.key || inspect().info.fingerprint != report.config.fingerprint) {
        report.legacy = {};
        report.cares = {};
        report.notice = cancelled ? "DNS-Test abgebrochen." :
            "Netzwerk oder Konfiguration geändert. Bitte erneut prüfen.";
        if (trace) std::fputs(cancelled ? "cancelled\n" : "network or SD configuration changed\n", trace.get());
        return;
    }
    report.checked = armGetSystemTick();
    report.asyncBsd = bsdRc;
    report.asyncResolver = resolverRc;
    if (R_FAILED(resolverRc)) {
        char details[96]{};
        std::snprintf(details, sizeof(details), "c-ares nicht verfügbar · BSD 0x%08X · Resolver 0x%08X",
                      bsdRc, resolverRc);
        report.notice = details;
    } else report.notice = "DNS-Stichprobe abgeschlossen.";
    if (trace) std::fputs("complete\n", trace.get());
}

template<class Publish>
bool nativeTest(Report& report, const std::atomic_bool& cancel, Publish publish) {
    DnsScan scan;
    if (report.profile.key.empty()) {
        const bool offline = report.profile.link == Link::Offline;
        for (auto& row : scan.answers) row.fill(offline ? DnsFinding::Offline : DnsFinding::Unverified);
        report.notice = offline ? "Keine aktive Verbindung." : "Netzwerkpfad konnte nicht bestätigt werden.";
        if (!report.dns.epoch) report.dns = scan;
        return false;
    }
    const auto run = [&](size_t lane, auto query) {
        for (size_t i = 0; i < DnsNames.size() && !cancel.load(); ++i) {
            auto verdict = DnsFinding::Error;
            const auto answer = query(DnsNames[i], verdict);
            if (answer == Answer::Blocked) verdict = DnsFinding::Blocked;
            else if (answer == Answer::Resolved || answer == Answer::Control) verdict = DnsFinding::Unblocked;
            scan.answers[lane][i] = verdict;
            publish(lane, i, verdict);
        }
    };
    const bool haveLegacy = registered("sfdnsres");
    run(0, [&](const char* name, DnsFinding& finding) {
        if (haveLegacy) return legacy(name, nullptr, &finding);
        finding = DnsFinding::Unsupported;
        return Answer::Unknown;
    });
    AsyncDns async(!cancel.load());
    run(1, [&](const char* name, DnsFinding& finding) {
        if (R_SUCCEEDED(async.resolver)) return cares(async.service, name, nullptr, &finding);
        finding = async.supported ? DnsFinding::Error : DnsFinding::Unsupported;
        return Answer::Unknown;
    });
    if (cancel.load() || activeProfile().key != report.profile.key ||
        inspect().info.fingerprint != report.config.fingerprint) {
        report.notice = "Prüfung abgebrochen oder Netzwerk geändert. Bitte erneut prüfen.";
        return false;
    }
    scan.epoch = std::time(nullptr);
    report.dns = scan;
    report.dnsTick = armGetSystemTick();
    report.notice = "DNS-Prüfung abgeschlossen.";
    return true;
}

std::string latestBackup(Mmc mmc) {
    if (mmc == Mmc::Unknown) return {};
    auto* directory = opendir(Root);
    if (!directory) return {};
    std::string latest;
    while (const auto* entry = readdir(directory)) {
        const std::string_view name(entry->d_name);
        if (name.size() != 34 || !name.starts_with("backup-") ||
            name.substr(7).find_first_not_of("0123456789-") != name.npos) continue;
        if (name <= latest) continue;
        const auto meta = read(std::string(Root) + "/" + std::string(name) + "/manifest.txt", 512);
        if (meta.bytes.ends_with(mmc == Mmc::Emu ? "\nemu\n" : "\nsys\n")) latest.assign(name);
    }
    closedir(directory);
    return latest.empty() ? latest : std::string(Root) + "/" + latest;
}

std::string newDirectory(const char* prefix) {
    char stamp[64]{};
    std::snprintf(stamp, sizeof(stamp), "%s-%010llu-%016llu", prefix,
        static_cast<unsigned long long>(std::time(nullptr)), static_cast<unsigned long long>(armGetSystemTick()));
    return std::string(Root) + "/" + stamp;
}

constexpr size_t JournalLimit = 32768;
std::mutex journalMutex;

std::string journalPath() { return std::string(Root) + "/events-v2.log"; }

bool rotate(const std::string& path) {
    const auto previous = path + ".previous";
    struct stat st{};
    if (lstat(previous.c_str(), &st) == 0) {
        if (!S_ISREG(st.st_mode) || unlink(previous.c_str()) != 0) return false;
    } else if (errno != ENOENT) return false;
    return rename(path.c_str(), previous.c_str()) == 0;
}

void event(std::string_view message) {
    const std::lock_guard lock(journalMutex);
    if (!workspace() || message.size() > 512) return;
    const auto path = journalPath();
    struct stat st{};
    if (lstat(path.c_str(), &st) == 0) {
        if (!S_ISREG(st.st_mode) || st.st_size < 0) return;
        if (static_cast<u64>(st.st_size) + message.size() + 32 > JournalLimit && !rotate(path)) return;
    } else if (errno != ENOENT) return;
    if (auto* out = std::fopen(path.c_str(), "ab")) {
        std::fprintf(out, "%lld %.*s\n", static_cast<long long>(std::time(nullptr)),
            static_cast<int>(message.size()), message.data());
        std::fclose(out);
    }
}

std::string summary(const Report& report) {
    const auto counts = [](const Resolver& r) {
        return std::to_string(r.blocked) + "/" + std::to_string(r.resolved) + "/" +
            std::to_string(r.unknown) + " control=" + std::to_string(static_cast<int>(r.control));
    };
    char codes[80]{};
    std::snprintf(codes, sizeof(codes), "nifm=0x%08X bsd=0x%08X resolver=0x%08X",
        report.profile.result, report.asyncBsd, report.asyncResolver);
    return std::string("status=") + statusName(status(report)) + " config=" + statusName(report.config.status) +
        " link=" + linkName(report.profile.link) + " HOS=" + report.config.firmware + " AMS=" + report.config.atmosphere +
        " mmc=" + (report.config.mmc == Mmc::Emu ? "emu" : report.config.mmc == Mmc::Sys ? "sys" : "unknown") +
        " SD=" + std::to_string(report.config.sdSamples) + " log=" + std::to_string(report.config.loggedSamples) +
        " installed=" + std::to_string(report.config.policyInstalled) +
        " loaded=" + std::to_string(report.config.policyLoaded) +
        " recovery=" + std::to_string(report.config.policyRecovery) +
        " canaries=" + std::to_string(report.config.matchingCanaries) + " legacy=" + counts(report.legacy) +
        " cares=" + counts(report.cares) + " " + codes;
}

std::string prepare(const Snapshot& current, bool policy) {
    if (current.emuHost.empty() || current.hosts.state != FileState::Read ||
        current.info.status == Status::Disabled || current.settings.state == FileState::Error || !workspace()) return {};
    if (!policy && hostsAnswer(current.hosts.bytes, Domains[0]) != Answer::Unknown) return {};
    const auto path = newDirectory(policy ? "emu-policy" : "lab-hosts") + ".txt";
    auto bytes = current.hosts.bytes;
    bytes += "\n# NEBULOX review copy. Apply manually after backup.\n";
    bytes += "# Suggested filename: " + current.emuHost + "\n";
    if (policy) {
        bytes += "# Limited namespace policy. This is not a network firewall.\n";
        bytes += "127.0.0.1 nintendo.com *.nintendo.com nintendo.net *.nintendo.net\n";
    } else {
        bytes += "# Isolated lab only. Serve all three canaries as 192.0.2.34 locally.\n";
        bytes += "127.0.0.1 exact.nebulox-shield.test *.wild.nebulox-shield.test\n";
    }
    return bytes.size() <= Limit && save(path, bytes) ? path : std::string{};
}

bool offlineForPolicy(const Profile& net) {
    return net.wifiKnown && !net.wifiEnabled && net.link == Link::Offline && net.ipv4.empty();
}

const char* swapName(policy::Swap result) {
    using policy::Swap;
    switch (result) {
        case Swap::Done: return "done";
        case Swap::Conflict: return "conflict";
        case Swap::Stage: return "stage-write";
        case Swap::Move: return "hold-original";
        case Swap::Publish: return "publish";
        case Swap::Verify: return "read-back";
    }
    return "unknown";
}

std::string changePolicy(const Snapshot& snap, const Report& before, const Profile& net, bool restore) {
    const auto& id = snap.emuHost;
    if (snap.info.mmc != Mmc::Emu || !policy::specificEmu(id) || snap.info.atmosphere.empty())
        return "Aktivierung erfordert eine bestätigte Atmosphère-emuMMC und eine eindeutige konfigurierte emuMMC-ID.";
    if (before.config.fingerprint != snap.info.fingerprint || before.config.policyTarget != id)
        return "Konfiguration seit der Vorschau geändert. Bitte erneut prüfen und bestätigen.";
    if (!offlineForPolicy(net))
        return "Für die Änderung zuerst WLAN ausschalten und LAN trennen. Danach OFFLINE erneut prüfen.";
    const auto target = sdPath(std::string(HostsPath) + id);
    const auto loadFile = [](const std::string& path) { return read(path); };
    const auto moveFile = [](const std::string& from, const std::string& to) {
        struct stat st{};
        if (lstat(to.c_str(), &st) == 0 || errno != ENOENT) return false;
        return rename(from.c_str(), to.c_str()) == 0;
    };
    const auto tx = transaction(id);
    if (restore) {
        if (!tx.valid) return "Passende automatische Sicherung fehlt oder ist beschädigt.";
        std::string previous;
        const auto pointer = read(tx.root + "/previous-journal.txt", 128);
        if (pointer.state != FileState::Missing) {
            const auto prefix = "previous-" + id + "-";
            const auto& name = pointer.bytes;
            if (pointer.state != FileState::Read || !name.starts_with(prefix) ||
                name.size() != prefix.size() + 32 ||
                name.find_first_not_of("0123456789abcdef", prefix.size()) != name.npos)
                return "Vorherige Shield-Sicherung ist nicht eindeutig.";
            previous = std::string(Root) + "/" + name;
            const auto prior = transaction(id, previous);
            if (!prior.valid || !policy::same(prior.installed, tx.original)) return "Vorherige Shield-Sicherung ist beschädigt.";
        }
        const auto actual = read(target);
        const bool interrupted = actual.state == FileState::Missing && tx.original.state == FileState::Read &&
            policy::same(tx.original, read(tx.root + "/apply-old.txt"));
        if (!policy::same(actual, tx.installed) && !policy::same(actual, tx.original) && !interrupted)
            return "Datei extern geändert. Aktuelle Regeln und Sicherung bleiben zur manuellen Prüfung erhalten.";
        if (!offlineForPolicy(activeProfile()))
            return "Netzstatus hat sich geändert. Rückfall erneut offline bestätigen.";
        const auto suffix = std::to_string(armGetSystemTick());
        const auto result = policy::replace(target, actual, tx.original,
            tx.root + "/restore-stage-" + suffix, tx.root + "/restore-held-" + suffix, loadFile, save, moveFile);
        event(std::string("active policy restore ") + swapName(result));
        if (result != policy::Swap::Done)
            return std::string("Rückfall gestoppt · ") + swapName(result) + " · Sicherung bleibt erhalten.";
        const auto archived = newDirectory("policy-restored");
        if (!moveFile(tx.root, archived))
            return "Alte Datei zurückgespielt. Abschluss konnte nicht archiviert werden. Rückfall erneut bestätigen.";
        if (!previous.empty() && !moveFile(previous, tx.root)) {
            moveFile(archived, tx.root);
            return "Datei zurückgespielt. Vorheriges Sicherungsverzeichnis konnte nicht aktiviert werden.";
        }
        return "Vorheriger Hosts-Zustand wiederhergestellt. Vollständig neu starten.";
    }

    const auto enable = setting(snap.settings.bytes, "enable_dns_mitm");
    const auto defaults = setting(snap.settings.bytes, "add_defaults_to_dns_hosts");
    if (enable == Setting::Off)
        return "DNS.mitm ist in der gemeinsamen Atmosphère-INI deaktiviert. Änderung dort betrifft auch sysMMC.";
    if (snap.settings.state == FileState::Error || enable == Setting::Invalid || defaults == Setting::Invalid ||
        snap.hosts.state == FileState::Error || snap.target.state == FileState::Error)
        return "Aktive Konfiguration ist unlesbar, fehlt oder enthält uneindeutige Einstellungen.";
    const bool migrate = tx.valid && tx.outdated && policy::same(snap.target, tx.installed);
    if (tx.found && !migrate) {
        if (tx.valid && !tx.outdated && snap.target.state == FileState::Missing) {
            const auto suffix = std::to_string(armGetSystemTick());
            const auto result = policy::replace(target, snap.target, tx.installed,
                tx.root + "/repair-stage-" + suffix, tx.root + "/repair-held-" + suffix, loadFile, save, moveFile);
            event(std::string("active policy repair ") + swapName(result));
            return result == policy::Swap::Done ? "Fehlende Hosts-Datei wiederhergestellt. Vollständig neu starten." :
                std::string("Reparatur gestoppt · ") + swapName(result);
        }
        return snap.info.policyInstalled ? "Aktuelle Regeln vorhanden. Bei Abweichung vollständig neu starten." :
            "Vorhandene Sicherung oder Hosts-Datei widerspricht dem erwarteten Stand.";
    }
    if (snap.info.policyInstalled && !snap.info.policyOutdated) return "Boot-Schutzregeln sind bereits vorhanden.";
    if (!workspace() || !folder(sdPath("atmosphere/hosts")))
        return "Sicherungsordner oder Hosts-Ordner nicht schreibbar.";

    const auto staging = newDirectory("active-backup") + ".partial";
    const auto token = hash(staging + hash(snap.hosts.bytes));
    const auto prefix = migrate ? policy::legacyPrefix(snap.hosts.bytes, tx.token) :
        snap.info.policyOutdated ? policy::legacyPrefix(snap.hosts.bytes, policy::PreviousBootstrap) :
        std::optional<std::string_view>(snap.hosts.bytes);
    const File installed{FileState::Read, prefix ? policy::candidate(*prefix, token) : std::string{}};
    if (installed.bytes.empty() || installed.bytes.size() > Limit)
        return "Hosts-Regeln enthalten einen Konflikt, fremden Shield-Block oder überschreiten die Größenbegrenzung.";
    if (mkdir(staging.c_str(), 0700) != 0) return "Sicherung konnte nicht angelegt werden.";
    const auto persist = [&](const char* name, const File& file) {
        const auto path = staging + "/" + name;
        return file.state == FileState::Missing ||
            (file.state == FileState::Read && save(path, file.bytes) && policy::same(read(path), file));
    };
    const auto manifest = "NBX-SHIELD-1\n" + id + "\n" + token + "\n" +
        (snap.target.state == FileState::Missing ? "-" : hash(snap.target.bytes)) + "\n" + hash(installed.bytes) + "\n" +
        hash(snap.hosts.bytes) + "\n" +
        (snap.settings.state == FileState::Missing ? "-" : hash(snap.settings.bytes)) + "\n";
    const auto active = transactionPath(id);
    const File selected{FileState::Read, snap.hosts.bytes};
    if (!persist("original.txt", snap.target) || !persist("selected-before.txt", selected) ||
        !persist("system_settings-before.ini", snap.settings) || !persist("installed.txt", installed) ||
        !persist("manifest.txt", {FileState::Read, manifest})) {
        event("active policy backup failed");
        return "Sicherung nicht vollständig verifiziert. Hosts-Datei wurde nicht geändert.";
    }
    if (inspect().info.fingerprint != snap.info.fingerprint || !offlineForPolicy(activeProfile()))
        return "Konfiguration oder Netz hat sich geändert. Hosts-Datei unverändert.";
    std::string previous;
    if (migrate) {
        const auto name = "previous-" + id + "-" + token.substr(0, 32);
        previous = std::string(Root) + "/" + name;
        if (!persist("previous-journal.txt", {FileState::Read, name}) || !moveFile(active, previous))
            return "Vorherige Sicherung konnte nicht archiviert werden.";
    }
    if (!moveFile(staging, active)) {
        if (!previous.empty()) moveFile(previous, active);
        return "Sicherung konnte nicht veröffentlicht werden.";
    }
    if (!transaction(id).valid) return "Sicherung konnte nicht zurückgelesen werden.";
    const auto result = policy::replace(target, snap.target, installed,
        active + "/apply-stage.txt", active + "/apply-old.txt", loadFile, save, moveFile);
    event(std::string("active policy apply ") + swapName(result));
    if (result != policy::Swap::Done)
        return std::string("Aktivierung gestoppt · ") + swapName(result) + " · Sicherung für Rückfall vorhanden.";
    return "Schutzregeln geschrieben und zurückgelesen. Jetzt vollständig neu starten.";
}

std::string bundle(const Snapshot& source, bool restoring) {
    if (!workspace() || !validHostFile(source.info.expected) || source.hosts.state != FileState::Read ||
        source.settings.state == FileState::Error) return {};
    const auto path = newDirectory(restoring ? "restore" : "backup");
    const auto stage = path + ".partial";
    if (mkdir(stage.c_str(), 0700) != 0) return {};
    const auto hosts = stage + "/" + source.info.expected;
    const auto ini = stage + "/system_settings.ini";
    const auto config = stage + "/manifest.txt";
    const auto manifest = source.info.expected + "\n" + hash(source.hosts.bytes) + "\n" +
        (source.settings.state == FileState::Read ? hash(source.settings.bytes) : "-") + "\n" +
        source.info.fingerprint + "\n" + (source.info.mmc == Mmc::Emu ? "emu" : "sys") + "\n";
    const bool verified = save(hosts, source.hosts.bytes) && read(hosts).bytes == source.hosts.bytes &&
        (source.settings.state != FileState::Read || (save(ini, source.settings.bytes) && read(ini).bytes == source.settings.bytes)) &&
        save(config, manifest) && read(config, 512).bytes == manifest;
    if (verified && rename(stage.c_str(), path.c_str()) == 0) return path;
    unlink(hosts.c_str());
    unlink(ini.c_str());
    unlink(config.c_str());
    rmdir(stage.c_str());
    return {};
}

Snapshot backupSnapshot(const std::string& path) {
    Snapshot snapshot;
    const auto manifest = read(path + "/manifest.txt", 512);
    const auto fields = [&] {
        std::array<std::string,5> output;
        size_t index = 0;
        lines(manifest.bytes, [&](std::string_view item) { if (index < output.size()) output[index++].assign(item); });
        return output;
    }();
    if (!validHostFile(fields[0]) || (fields[4] != "emu" && fields[4] != "sys")) return snapshot;
    snapshot.hosts = read(path + "/" + fields[0]);
    snapshot.settings = read(path + "/system_settings.ini");
    if (snapshot.hosts.state != FileState::Read || hash(snapshot.hosts.bytes) != fields[1] ||
        (fields[2] == "-" ? snapshot.settings.state != FileState::Missing :
         snapshot.settings.state != FileState::Read || hash(snapshot.settings.bytes) != fields[2])) return {};
    snapshot.info.expected = fields[0];
    snapshot.info.fingerprint = fields[3];
    snapshot.info.mmc = fields[4] == "emu" ? Mmc::Emu : Mmc::Sys;
    return snapshot;
}
} // namespace

Status status(const Report& report) {
    const bool fresh = report.checked &&
        armTicksToNs(armGetSystemTick() - report.checked) < MaxAgeNs;
    return evaluate(report.config.status, report.profile.link, fresh, report.legacy, report.cares);
}

bool currentDns(const Report& report) {
    return report.dnsTick && armTicksToNs(armGetSystemTick() - report.dnsTick) < MaxAgeNs;
}

const char* linkName(Link link) {
    switch (link) {
        case Link::Offline: return "offline";
        case Link::Connecting: return "connecting";
        case Link::Wifi: return "wifi";
        case Link::Lan: return "lan";
        case Link::Local: return "local-ipv4";
        default: return "unknown";
    }
}

std::string verifiedTime(std::int64_t epoch) {
    if (epoch <= 0) return {};
    const auto seconds = static_cast<std::time_t>(epoch);
    std::tm date{};
    char text[32]{};
    if (!localtime_r(&seconds, &date) || !std::strftime(text, sizeof(text), "%d.%m.%Y %H:%M", &date)) return {};
    return text;
}

void noteTransfer(bool sending, bool cancelled) {
    event(sending ? (cancelled ? "transfer send cancellation requested" : "transfer send ended") :
                    (cancelled ? "transfer receive cancellation requested" : "transfer receive ended"));
}

Profile activeProfile() {
    Profile result;
    auto rc = registered("nifm:s") ? nifmInitialize(NifmServiceType_System) : MAKERESULT(Module_Libnx, LibnxError_NotFound);
    if (R_FAILED(rc) && registered("nifm:u")) rc = nifmInitialize(NifmServiceType_User);
    result.result = rc;
    if (R_FAILED(rc)) return result;
    result.wifiKnown = R_SUCCEEDED(nifmIsWirelessCommunicationEnabled(&result.wifiEnabled));
    NifmInternetConnectionType type{};
    NifmInternetConnectionStatus phase{};
    result.result = nifmGetInternetConnectionStatus(&type, nullptr, &phase);
    if (R_SUCCEEDED(result.result)) {
        if (phase == NifmInternetConnectionStatus_Connected) {
            if (type == NifmInternetConnectionType_WiFi) result.link = Link::Wifi;
            else if (type == NifmInternetConnectionType_Ethernet) result.link = Link::Lan;
        } else result.link = Link::Connecting;
    } else if (R_VALUE(result.result) == 0xD46ED) result.link = Link::Offline;
    NifmNetworkProfileData profile{};
    u32 address = 0, mask = 0, gateway = 0, primary = 0, secondary = 0;
    const bool haveProfile = R_SUCCEEDED(nifmGetCurrentNetworkProfile(&profile));
    const auto ipResult = nifmGetCurrentIpConfigInfo(&address, &mask, &gateway, &primary, &secondary);
    if (R_FAILED(ipResult) && R_SUCCEEDED(result.result)) result.result = ipResult;
    nifmExit();
    if (R_FAILED(ipResult) || !address) return result;
    if (result.link != Link::Wifi && result.link != Link::Lan) result.link = Link::Local;
    if (haveProfile && result.link != Link::Lan) {
        result.profileId = profile.uuid;
        const auto& wifi = profile.wireless_setting_data;
        const auto ssid = std::min<size_t>(wifi.ssid_len, sizeof(wifi.ssid));
        result.name.assign(wifi.ssid, ssid);
    }
    for (auto& ch : result.name) if (static_cast<unsigned char>(ch) < 32 || ch == 127) ch = ' ';
    result.hasGateway = gateway != 0;
    const auto sameSubnet = [=](u32 dns) { return dns && mask && (dns & mask) == (address & mask); };
    result.localDns = sameSubnet(primary) && (!secondary || sameSubnet(secondary));
    result.ipv4 = ip(address);
    result.dns = ip(primary) + " / " + ip(secondary) +
                 (!haveProfile ? "" : profile.ip_setting_data.dns_setting.is_automatic ? " · automatisch" : " · manuell");
    result.key = hash(std::string(linkName(result.link)) + "|" + (haveProfile ? hex(&profile.uuid, sizeof(profile.uuid)) : "") +
                      "|" + result.name + "|" + result.ipv4 + "|" +
                      ip(mask) + "|" + ip(gateway) + "|" + result.dns + "|" +
                      std::to_string(profile.ip_setting_data.proxy_setting.enabled));
    return result;
}

ResumeContext resumeContext(const Report& report) {
    const auto& config = report.config;
    const bool connected = !report.profile.key.empty() &&
        (report.profile.link == Link::Wifi || report.profile.link == Link::Lan);
    const bool eligible = connected && config.mmc == Mmc::Emu &&
        !config.policyRecovery && !config.policyOutdated &&
        !config.selected.empty() && config.selected == config.expected &&
        (config.status == Status::Configured || config.status == Status::Partial);
    const bool comparable = config.mmc != Mmc::Unknown && config.status != Status::Unverified &&
        !config.policyRecovery && !config.policyOutdated;
    return {report.profile.key, comparable ? config.fingerprint : std::string{}, connected, eligible,
            eligible && config.status == Status::Configured && config.policyLoaded};
}

Worker::~Worker() {
    cancel();
    if (running_) { threadWaitForExit(&thread_); threadClose(&thread_); }
}

bool Worker::start(Action action, const Report& previous, bool sameContextOnly) {
    if (running_) return false;
    action_ = action;
    previous_ = previous;
    sameContextOnly_ = sameContextOnly;
    done_.store(false);
    cancelled_.store(false);
    completed_.store(0);
    if (action == Action::NativeTest)
        for (auto& lane : dnsProgress_) for (auto& item : lane) item.store(DnsFinding::Unverified);
    if (R_FAILED(threadCreate(&thread_, run, this, nullptr, 0x18000, 0x2C, -2))) return false;
    if (R_FAILED(threadStart(&thread_))) { threadClose(&thread_); return false; }
    running_ = true;
    return true;
}

DnsScan Worker::progress() const {
    DnsScan scan;
    for (size_t lane = 0; lane < 2; ++lane)
        for (size_t i = 0; i < DnsNames.size(); ++i) scan.answers[lane][i] = dnsProgress_[lane][i].load();
    return scan;
}

bool Worker::take(Report& output) {
    if (!running_ || !done_.load(std::memory_order_acquire)) return false;
    threadWaitForExit(&thread_);
    threadClose(&thread_);
    running_ = false;
    output = std::move(result_);
    return true;
}

static bool saveDnsScan(const std::string& path, const DnsScan& scan) {
    const auto stage = newDirectory("dns-native") + ".partial";
    const auto old = read(path, 256);
    const auto bytes = encodeScan(scan);
    if (old.state == FileState::Read && old.bytes == bytes) return true;
    if (!save(stage, bytes)) return false;
    const bool ready = old.state == FileState::Missing || (old.state == FileState::Read && rotate(path));
    if (ready && rename(stage.c_str(), path.c_str()) == 0) return true;
    unlink(stage.c_str());
    return false;
}

void Worker::run(void* argument) {
    auto& worker = *static_cast<Worker*>(argument);
    const auto action = worker.action_;
    const auto& before = worker.previous_;
    const auto current = inspect();
    Result disconnect = 0;
    if (action == Action::Disconnect && current.info.mmc == Mmc::Emu)
        disconnect = network_settings::setWifiEnabled(false);
    Report report;
    report.config = current.info;
    report.profile = activeProfile();
    report.changed = !before.config.fingerprint.empty() && before.config.fingerprint != report.config.fingerprint;
    const bool linkChanged = before.profile.link != report.profile.link || before.profile.key != report.profile.key;
    const auto dnsPath = std::string(Root) + "/dns-native-last.txt";
    report.dns = before.dns;
    if (!report.dns.epoch && !before.dnsTick) {
        auto stored = read(dnsPath, 256);
        if (stored.state == FileState::Missing) stored = read(dnsPath + ".previous", 256);
        if (stored.state == FileState::Read) report.dns = decodeScan(stored.bytes);
    }
    const auto passPath = std::string(Root) + "/dns-native-last-pass.txt";
    report.lastPassedDns = before.lastPassedDns;
    if (!report.lastPassedDns.epoch) {
        auto stored = read(passPath, 256);
        if (stored.state == FileState::Missing) stored = read(passPath + ".previous", 256);
        if (stored.state == FileState::Read) {
            const auto candidate = decodeScan(stored.bytes);
            if (fullDnsPass(candidate)) report.lastPassedDns = candidate;
        }
        if (!report.lastPassedDns.epoch && fullDnsPass(report.dns)) report.lastPassedDns = report.dns;
    }
    if (!report.changed && !linkChanged && action != Action::NativeTest && action != Action::Disconnect &&
        action != Action::ApplyPolicy && action != Action::RevertPolicy)
        report.dnsTick = before.dnsTick;
    if (action == Action::NativeTest && worker.sameContextOnly_ &&
        (worker.cancelled_.load() || !mayRetest(resumeContext(before), resumeContext(report)))) {
        report.notice = "Automatischer DNS-Test ausgelassen. Netz oder Schutzkonfiguration hat sich geändert.";
    } else if (action == Action::NativeTest) {
        const bool finished = nativeTest(report, worker.cancelled_, [&](size_t lane, size_t index, DnsFinding reply) {
            worker.dnsProgress_[lane][index].store(reply);
            worker.completed_.fetch_add(1);
        });
        if (finished) {
            const bool passed = fullDnsPass(report.dns);
            if (passed) report.lastPassedDns = report.dns;
            if (report.dns.epoch > 0) {
                const bool ready = workspace();
                // Preserve a successful legacy result before replacing the last-attempt file.
                const bool savedPass = !report.lastPassedDns.epoch ||
                    (ready && saveDnsScan(passPath, report.lastPassedDns));
                if (!ready || !savedPass || !saveDnsScan(dnsPath, report.dns))
                    report.notice = "DNS-Prüfung abgeschlossen. Ergebnis konnte nicht gespeichert werden.";
            }
        }
    }
    const auto historyPath = std::string(Root) + "/last-verified-v2.log";
    if (!before.lastVerified) {
        auto history = read(historyPath, 32);
        if (history.state == FileState::Missing) history = read(historyPath + ".previous", 32);
        std::from_chars(history.bytes.data(), history.bytes.data() + history.bytes.size(), report.lastVerified);
    } else report.lastVerified = before.lastVerified;
    if (!report.changed && !linkChanged && action != Action::Test && action != Action::Disconnect) {
        report.checked = before.checked;
        report.legacy = before.legacy;
        report.cares = before.cares;
        report.asyncBsd = before.asyncBsd;
        report.asyncResolver = before.asyncResolver;
    }
    if (action == Action::Test) {
        test(report, worker.cancelled_, worker.completed_);
        if (status(report) == Status::Verified && !worker.cancelled_.load()) {
            report.lastVerified = std::time(nullptr);
            const auto stage = newDirectory("last-verified") + ".partial";
            if (save(stage, std::to_string(report.lastVerified))) {
                const auto old = read(historyPath, 32);
                const bool room = old.state == FileState::Missing ||
                    (old.state == FileState::Read && rotate(historyPath));
                if (!room || rename(stage.c_str(), historyPath.c_str()) != 0) unlink(stage.c_str());
            }
        }
        event(std::string(worker.cancelled_.load() ? "test cancelled " : "test ") + summary(report));
    }
    if (action == Action::Backup || action == Action::Restore) {
        const bool restore = action == Action::Restore;
        const auto latest = restore ? latestBackup(report.config.mmc) : std::string{};
        const auto source = !restore ? current : latest.empty() ? Snapshot{} : backupSnapshot(latest);
        const auto path = source.info.mmc == Mmc::Unknown || source.info.mmc != current.info.mmc ?
            std::string{} : bundle(source, restore);
        report.notice = path.empty() ? "Keine passende, lesbare Konfiguration für diesen Vorgang." :
                        (restore ? "Wiederherstellung vorbereitet · " : "Backup erstellt · ") + path.substr(6);
    } else if (action == Action::Prepare || action == Action::PreparePolicy) {
        const auto path = prepare(current, action == Action::PreparePolicy);
        report.notice = path.empty() ? "Vorbereitung abgelehnt: bestätigte emuMMC-Auswahl und lesbare Hosts-Regeln erforderlich." :
            "Hosts-Prüfkopie erstellt · " + path.substr(6);
    } else if (action == Action::Disconnect) {
        char code[16]{};
        std::snprintf(code, sizeof(code), "0x%08X", disconnect);
        report.notice = current.info.mmc != Mmc::Emu ? "WLAN-Trennung durch Shield erfordert eine bestätigte emuMMC." :
            R_FAILED(disconnect) ? std::string("WLAN konnte nicht getrennt werden · ") + code :
            "WLAN deaktiviert. Für Offline-Betrieb ein vorhandenes LAN-Kabel abziehen.";
        event(current.info.mmc != Mmc::Emu ? "wifi disconnect skipped outside emuMMC" :
            std::string("wifi disconnect result=") + code);
    } else if (action == Action::ApplyPolicy || action == Action::RevertPolicy) {
        report.notice = changePolicy(current, before, report.profile, action == Action::RevertPolicy);
        report.config = inspect().info;
        report.checked = 0;
        report.legacy = {};
        report.cares = {};
        event(std::string("active policy operation ") + summary(report));
    }
    if (before.config.fingerprint.empty() || report.changed || linkChanged)
        event(std::string(before.config.fingerprint.empty() ? "diagnostics initialized " : "context changed ") + summary(report));
    const auto journal = read(journalPath(), JournalLimit);
    if (action == Action::Export) {
        const auto path = newDirectory("diagnose") + ".txt";
        const auto probes = read(std::string(Root) + "/dns-probes-v2-last.log", 8192);
        const auto previousJournal = read(journalPath() + ".previous", JournalLimit);
        auto document = "NEBULOX Network Shield 2.0\nScope: configured samples and DNS responses; no system-wide proof.\n" +
            summary(report) + "\nlast_verified_epoch=" + std::to_string(report.lastVerified) + "\n\n" +
            previousJournal.bytes + journal.bytes + "\nLast query trace:\n" + probes.bytes;
        if (report.dns.epoch || currentDns(report)) {
            document += "\nNative DNS · epoch=" + std::to_string(report.dns.epoch) +
                (currentDns(report) ? " · current\n" : " · historical\n");
            for (size_t i = 0; i < DnsNames.size(); ++i)
                document += std::string(DnsNames[i]) + " | " + findingName(report.dns.answers[0][i]) +
                    " | " + findingName(report.dns.answers[1][i]) + "\n";
        }
        report.notice = workspace() && save(path, document) ? "Bericht erstellt · " + path.substr(6) : "Bericht konnte nicht gespeichert werden.";
    }
    lines(journal.bytes, [&](std::string_view line) { if (!line.empty()) report.events.assign(line); });
    worker.result_ = std::move(report);
    worker.done_.store(true, std::memory_order_release);
}
} // namespace network_shield
