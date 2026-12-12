#include "sd_paths.hpp"
#include "shared_cheats.hpp"
#include "home_session.hpp"

#include <ui/nebulox_AtmosphereTxtParser.hpp>
#include <ui/nebulox_AtmosphereToggleWriter.hpp>
#include <ui/nebulox_CheatDatabase.hpp>
#include <ui/nebulox_LiveCheatControl.hpp>
#include <ui/nebulox_8E4I_OfflinePersistence.hpp>
#include <ui/nebulox_BreezeArchiveImporter.hpp>
#include <ui/nebulox_CheatInstall.hpp>
#include <ui/nebulox_SourceFiles56O.hpp>
#include <ui/ui_CheatExport.hpp>

#include <map>
#include <set>
#include <tuple>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <memory>
#include <utility>

namespace shared_cheats {
namespace {

constexpr const char* SettingsPath = nebulox::sd::CheatToggles;
constexpr const char* PendingPath = nebulox::sd::CheatTogglesPending;
constexpr const char* RecoveryPath = nebulox::sd::CheatTogglesRecovery;
constexpr unsigned MaxEntries = 512;
constexpr off_t MaxHomeDatabaseBytes = 2 * 1024 * 1024;
constexpr unsigned MaxFiles = 20;
constexpr std::size_t MaxCodeBytes = 1024 * 1024;
using Json = std::unique_ptr<json_object, decltype(&json_object_put)>;
struct Code { std::string name, code; };
struct Build { std::string build_id; std::vector<std::string> names; std::vector<Code> codes; };

struct LocalProfiles {
    bool candidateFound = false;
    bool otherBuildFound = false;
    bool readProblem = false;
    bool matchingTxt = false;
};

std::string titleHex(std::uint64_t title) {
    char hex[17]{};
    std::snprintf(hex, sizeof(hex), "%016llX", static_cast<unsigned long long>(title));
    return hex;
}

std::string groupKey(std::uint64_t title, const std::string& build) {
    return titleHex(title) + "/" + build;
}

// This is the FIX7.56V name-and-code identity stored in toggles_v2.json.
std::string identity(const Entry& entry) {
    return std::to_string(entry.name.size()) + ":" + entry.name + ":" +
           std::to_string(entry.code.size()) + ":" + entry.code;
}

struct Settings {
    Json document{nullptr, json_object_put};
    json_object* groups = nullptr;
    bool exists = false;
    std::string original;
};

bool putMember(json_object* object, const char* key, Json value) {
    if (!value || json_object_object_add(object, key, value.get()) != 0) return false;
    value.release();
    return true;
}

Settings readSettings() {
    using nebulox::togglewriter::ExistsOrError;
    using nebulox::togglewriter::ReadText;
    Settings settings;
    if (!ExistsOrError(SettingsPath, settings.exists)) return settings;
    if (!settings.exists) {
        settings.document.reset(json_object_new_object());
        Json groups(json_object_new_object(), json_object_put);
        auto* titles = groups.get();
        if (settings.document &&
            putMember(settings.document.get(), "version", Json(json_object_new_int(2), json_object_put)) &&
            putMember(settings.document.get(), "titles", std::move(groups))) settings.groups = titles;
        return settings;
    }
    if (!ReadText(SettingsPath, settings.original)) return settings;
    auto* parser = json_tokener_new();
    if (!parser) return settings;
    json_tokener_set_flags(parser, JSON_TOKENER_STRICT | JSON_TOKENER_VALIDATE_UTF8);
    settings.document.reset(json_tokener_parse_ex(parser, settings.original.c_str(),
                                                  static_cast<int>(settings.original.size() + 1)));
    const auto error = json_tokener_get_error(parser);
    json_tokener_free(parser);
    json_object* schema = nullptr;
    if (error != json_tokener_success || !settings.document ||
        !json_object_is_type(settings.document.get(), json_type_object) ||
        !json_object_object_get_ex(settings.document.get(), "version", &schema) ||
        !json_object_is_type(schema, json_type_int) || json_object_get_int(schema) != 2)
        return settings;
    json_object* groups = nullptr;
    if (json_object_object_get_ex(settings.document.get(), "titles", &groups) &&
        json_object_is_type(groups, json_type_object))
        settings.groups = groups;
    return settings;
}

bool canSaveState(const Settings& settings, const std::string& key) {
    using nebulox::togglewriter::ExistsOrError;
    if (!settings.groups) return false;
    json_object* entries = nullptr;
    if (json_object_object_get_ex(settings.groups, key.c_str(), &entries) &&
        !json_object_is_type(entries, json_type_object)) return false;
    bool pending = false;
    bool recovery = false;
    return ExistsOrError(PendingPath, pending) && !pending &&
           ExistsOrError(RecoveryPath, recovery) && !recovery;
}

std::optional<bool> savedState(const Settings& settings, const std::string& group, const Entry& item) {
    if (!settings.groups) return {};
    json_object* entries = nullptr;
    json_object* enabled = nullptr;
    if (!json_object_object_get_ex(settings.groups, group.c_str(), &entries) ||
        !json_object_is_type(entries, json_type_object) ||
        !json_object_object_get_ex(entries, identity(item).c_str(), &enabled) ||
        !json_object_is_type(enabled, json_type_boolean)) return {};
    return json_object_get_boolean(enabled) != 0;
}

bool recordState(Settings& settings, const Change& change) {
    const auto key = groupKey(change.title, change.entry.build);
    json_object* entries = nullptr;
    if (!json_object_object_get_ex(settings.groups, key.c_str(), &entries)) {
        Json group(json_object_new_object(), json_object_put);
        entries = group.get();
        if (!putMember(settings.groups, key.c_str(), std::move(group))) return false;
    }
    return json_object_is_type(entries, json_type_object) &&
           putMember(entries, identity(change.entry).c_str(), Json(json_object_new_boolean(change.enabled), json_object_put));
}

bool saveSettings(const Settings& settings) {
    using nebulox::togglewriter::ExistsOrError;
    using nebulox::togglewriter::ReadText;
    using nebulox::togglewriter::WriteExclusive;
    const char* serialized = json_object_to_json_string_ext(settings.document.get(), JSON_C_TO_STRING_PRETTY);
    if (!serialized) return false;
    const std::string bytes = serialized;
    if (bytes.size() > 512 * 1024) return false;
    for (const char* dir : {nebulox::sd::Root, nebulox::sd::Cheats, nebulox::sd::CheatSettings}) {
        if (::mkdir(dir, 0777) != 0) {
            struct stat info{};
            if (errno != EEXIST || ::lstat(dir, &info) != 0 || !S_ISDIR(info.st_mode)) return false;
        }
    }

    bool exists = false;
    if (!ExistsOrError(RecoveryPath, exists) || exists || !WriteExclusive(PendingPath, bytes)) return false;
    std::string current;
    if (!ReadText(PendingPath, current) || current != bytes ||
        !ExistsOrError(SettingsPath, exists) || exists != settings.exists ||
        (exists && (!ReadText(SettingsPath, current) || current != settings.original))) {
        ::unlink(PendingPath);
        return false;
    }
    // FAT does not reliably replace an existing target using rename.
    if (exists && ::rename(SettingsPath, RecoveryPath) != 0) {
        ::unlink(PendingPath);
        return false;
    }
    if (::rename(PendingPath, SettingsPath) != 0) {
        if (exists && ::rename(RecoveryPath, SettingsPath) != 0) return false;
        ::unlink(PendingPath);
        return false;
    }
    if (!ReadText(SettingsPath, current) || current != bytes) return false;
    if (exists && ::unlink(RecoveryPath) != 0) return false;
    return true;
}

Result queryServiceRegistration(const char* service, bool& present) {
    // Atmosphère exposes a non-waiting service-presence query. Avoid fetching
    // an unregistered service from a native HOME worker.
    u8 reply = 0;
    const auto name = smEncodeName(service);
    const Result rc = tipcDispatchInOut(smGetServiceSessionTipc(), 65100, name, reply);
    present = R_SUCCEEDED(rc) && (reply & 1) != 0;
    return rc;
}

std::string withResult(std::string message, Result result) {
    if (R_FAILED(result)) {
        char code[16]{};
        std::snprintf(code, sizeof(code), " (0x%08X)", static_cast<unsigned>(result));
        message += code;
    }
    return message;
}

using nebulox::buildid::DmntProbeResult;
using nebulox::buildid::DmntProbeStatus;

DmntProbeResult probeCheats(std::uint64_t title) {
    DmntProbeResult probe;
    bool present = false;
    probe.service_result = queryServiceRegistration("dmnt:cht", present);
    if (!present) return probe;
    return nebulox::buildid::ProbeAtmosphereCheatBuildId(title);
}

struct RunningBuild {
    std::string id;
    std::string diagnosis;
    u64 process = 0;
    std::string fullId{};
};

template<class Query>
Result readMetadata(Result (*initialize)(), void (*exit)(), Query query) {
    const Result initialized = initialize();
    if (R_FAILED(initialized)) return initialized;
    const Result result = query();
    exit();
    return result;
}

RunningBuild readRunningBuild(u64 expectedTitle) {
    // These queries read the active application's identity and loader metadata.
    // Keep this separate from a dmnt cheat process, including when the IDs match.
    for (const char* name : {"pm:dmnt", "pm:info", "ldr:dmnt"}) {
        bool present = false;
        const Result rc = queryServiceRegistration(name, present);
        if (!present) return {{}, withResult(std::string("Build-ID-Dienst fehlt oder ist nicht erreichbar: ") + name, rc)};
    }
    const auto activeProcess = [](u64& pid) {
        return readMetadata(pmdmntInitialize, pmdmntExit, [&] { return pmdmntGetApplicationProcessId(&pid); });
    };
    const auto processTitle = [](u64 pid, u64& title) {
        return readMetadata(pminfoInitialize, pminfoExit, [&] { return pminfoGetProgramId(&title, pid); });
    };

    u64 firstPid = 0;
    Result rc = activeProcess(firstPid);
    if (R_FAILED(rc) || !firstPid) return {{}, withResult("Kein Spielprozess ermittelbar", rc)};
    u64 actualTitle = 0;
    rc = processTitle(firstPid, actualTitle);
    if (R_FAILED(rc)) return {{}, withResult("Title-ID des Spielprozesses nicht lesbar", rc)};
    if (actualTitle != expectedTitle) return {{}, "Das laufende Spiel weicht von der Auswahl ab."};

    std::array<LoaderModuleInfo, 2> modules{};
    s32 count = 0;
    rc = readMetadata(ldrDmntInitialize, ldrDmntExit, [&] {
        return ldrDmntGetProcessModuleInfo(firstPid, modules.data(), modules.size(), &count);
    });
    if (R_FAILED(rc)) return {{}, withResult("Build-ID aus Loader nicht lesbar", rc)};
    // Match Atmosphère's normal application path: rtld followed by main.
    // The single-module HBL path is intentionally not treated as a game build.
    if (count != 2) return {{}, "Hauptmodul im Loader nicht eindeutig erkannt."};

    u64 lastPid = 0;
    rc = activeProcess(lastPid);
    if (R_FAILED(rc) || lastPid != firstPid) return {{}, withResult("Spielprozess hat sich geändert", rc)};
    u64 lastTitle = 0;
    rc = processTitle(lastPid, lastTitle);
    if (R_FAILED(rc) || lastTitle != actualTitle) return {{}, withResult("Spielprozess hat sich geändert", rc)};

    const auto& main = modules[1];
    nebulox::buildid::DmntCheatProcessMetadata identity{};
    identity.process_id = firstPid;
    identity.title_id = actualTitle;
    identity.main_nso_extents = {main.base_address, main.size};
    std::ranges::copy(main.build_id, identity.main_nso_build_id);
    if (!nebulox::buildid::IsValidDmntMetadata(identity, expectedTitle))
        return {{}, "Build-ID des Hauptmoduls ist ungültig."};
    constexpr char digits[] = "0123456789abcdef";
    std::string full;
    for (u8 byte : main.build_id) {
        full += digits[byte >> 4];
        full += digits[byte & 15];
    }
    return {nebulox::buildid::FormatDmntBuildId(identity), {}, firstPid, std::move(full)};
}

std::string probeFailure(const DmntProbeResult& probe) {
    switch (probe.status) {
        case DmntProbeStatus::ServiceUnavailable:
            return R_FAILED(probe.service_result)
                ? withResult("Atmosphère-Cheatdienst nicht erreichbar", probe.service_result)
                : "Atmosphère-Cheatdienst nicht registriert.";
        case DmntProbeStatus::NoCheatProcess:
            return "Atmosphère meldet keinen aktiven Cheat-Prozess.";
        case DmntProbeStatus::TitleMismatch:
            return "Atmosphère meldet ein anderes Spiel.";
        case DmntProbeStatus::InvalidMetadata:
            return "Build-ID des Spielprozesses ungültig.";
        case DmntProbeStatus::QueryFailed:
            return withResult("Cheat-Prozess konnte nicht geprüft werden", probe.service_result);
        case DmntProbeStatus::Verified:
            return {};
    }
    return {};
}

const char* noLocalEntries(const View& view, const LocalProfiles& profiles) {
    if (profiles.readProblem) return "Lokale Cheat-Profile konnten nicht vollständig gelesen werden.";
    if (profiles.candidateFound) return "Lokale Cheat-Profile enthalten keine lesbaren Einträge.";
    if (view.limited) return "Kein lokales Cheat-Profil im geprüften Bereich gefunden.";
    if (profiles.otherBuildFound) return "Lokale Cheat-Profile liegen nur für andere Build-IDs vor.";
    return view.build.empty() ? "Keine lokalen Cheat-Profile gefunden."
                              : "Kein lokales Cheat-Profil für die bestätigte Build-ID gefunden.";
}

void addEntry(View& view, std::size_t& codeBytes, const std::string& build,
              const std::string& name, const std::string& code, const char* source) {
    if (!view.build.empty() && view.build != build) return;
    for (auto& existing : view.entries) {
        if (existing.build != build || existing.name != name || existing.code != code) continue;
        if (existing.source != source) existing.source = "Datenbank und Atmosphère";
        return;
    }
    if (view.entries.size() >= MaxEntries || code.size() > MaxCodeBytes - codeBytes) {
        view.limited = true;
        return;
    }
    view.entries.push_back({name, code, build, 0, {}, {}, source, {}, false});
    codeBytes += code.size();
}

void loadFiles(View& view, std::size_t& codeBytes, const std::string& directory, LocalProfiles& profiles) {
    auto* dir = opendir(directory.c_str());
    if (!dir) {
        profiles.readProblem |= errno != ENOENT;
        return;
    }
    std::vector<std::string> candidates;
    unsigned scanned = 0;
    while (true) {
        errno = 0;
        const auto* item = readdir(dir);
        if (!item) {
            profiles.readProblem |= errno != 0;
            break;
        }
        if (++scanned > 256) { view.limited = true; break; }
        const std::string name = item->d_name;
        if (name.size() != 20 || name[16] != '.' ||
            nebulox::cheatscan::NormalizeBuildId(name.substr(17)) != "TXT") continue;
        const auto build = nebulox::cheatscan::NormalizeBuildId(name.substr(0, 16));
        if (!nebulox::cheatscan::ValidBuildId(build)) continue;
        if (!view.build.empty() && view.build != build) {
            profiles.otherBuildFound = true;
            continue;
        }
        struct stat txt{};
        if (::lstat((directory + "/" + name).c_str(), &txt) != 0 || !S_ISREG(txt.st_mode)) {
            profiles.readProblem = true;
            continue;
        }
        profiles.candidateFound = true;
        profiles.matchingTxt = true;
        candidates.push_back(name);
    }
    closedir(dir);
    std::ranges::sort(candidates);
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        if (i == MaxFiles || view.entries.size() >= MaxEntries) { view.limited = true; break; }
        const auto& name = candidates[i];
        std::string data;
        if (!nebulox::togglewriter::ReadText(directory + "/" + name, data)) {
            profiles.readProblem = true;
            continue;
        }
        const auto parsed = nebulox::cheatscan::ParseAtmosphereTxt(data);
        view.limited |= parsed.truncated;
        const auto build = nebulox::cheatscan::NormalizeBuildId(name.substr(0, 16));
        for (const auto& entry : parsed.cheats) addEntry(view, codeBytes, build, entry.name, entry.code, "Atmosphère-TXT");
    }
}

void populateLiveStates(View& view, const nebulox::livecheats::Snapshot& snapshot) {
    for (auto& entry : view.entries) {
        std::vector<u32> words;
        if (!nebulox::opcodecheck::Parse(entry.code, words)) continue;
        const nebulox::livecheats::LiveCheat* match = nullptr;
        for (const auto& live : snapshot.cheats) {
            if (!live.id || live.name != entry.name || live.opcodes != words) continue;
            if (match) { match = nullptr; break; }
            match = &live;
        }
        if (match) {
            entry.liveId = match->id;
            entry.liveEnabled = match->enabled;
        }
    }
}

using InstalledProgram = std::tuple<u8, u8, u32, std::array<u8, 16>>;
struct VerifiedBuild {
    u64 title = 0;
    std::string build;
    std::vector<InstalledProgram> content;
    u64 process = 0;
};
// Only the existing serial management worker accesses this evidence.
VerifiedBuild lastVerified;

RunningBuild verifiedRunningBuild(u64 title) {
    const auto dmnt = probeCheats(title);
    if (dmnt.status == DmntProbeStatus::Verified) return {dmnt.build_id, {}, dmnt.process_id};
    return readRunningBuild(title);
}

std::vector<InstalledProgram> installedProgram(u64 title) {
    const std::string root = "sdmc:/atmosphere/contents/" + titleHex(title);
    for (const char* path : {"/exefs", "/exefs.nsp"}) {
        bool exists = false;
        if (!nebulox::togglewriter::ExistsOrError(root + path, exists) || exists) return {};
    }
    if (R_FAILED(ncmInitialize())) return {};
    struct NcmSession { ~NcmSession() { ncmExit(); } } ncm;
    std::vector<InstalledProgram> result;
    bool baseFound = false;
    std::array<NsApplicationContentMetaStatus, 16> batch{};
    for (int offset = 0; offset < 256; offset += batch.size()) {
        s32 count = 0;
        if (R_FAILED(nsListApplicationContentMetaStatus(title, offset, batch.data(), batch.size(), &count)) ||
            count < 0 || count > static_cast<s32>(batch.size())) return {};
        for (int i = 0; i < count; ++i) {
            const auto& entry = batch[i];
            const bool base = entry.meta_type == NcmContentMetaType_Application;
            if (!base && entry.meta_type != NcmContentMetaType_Patch) continue;
            if (entry.storageID != NcmStorageId_SdCard && entry.storageID != NcmStorageId_BuiltInUser) return {};
            NcmContentMetaDatabase db{};
            if (R_FAILED(ncmOpenContentMetaDatabase(&db, static_cast<NcmStorageId>(entry.storageID)))) return {};
            NcmContentMetaKey key{};
            key.id = base ? title : title + 0x800;
            key.version = entry.version;
            key.type = entry.meta_type;
            NcmContentId id{};
            const Result rc = ncmContentMetaDatabaseGetContentIdByTypeAndIdOffset(&db, &id, &key, NcmContentType_Program, 0);
            ncmContentMetaDatabaseClose(&db);
            if (R_FAILED(rc)) return {};
            std::array<u8, 16> bytes{};
            static_assert(sizeof(id) == bytes.size());
            std::memcpy(bytes.data(), &id, bytes.size());
            result.emplace_back(entry.meta_type, entry.storageID, entry.version, bytes);
            baseFound |= base;
        }
        if (count < static_cast<s32>(batch.size())) {
            if (!baseFound) return {};
            std::ranges::sort(result);
            return result;
        }
    }
    return {};
}

std::string cheatDir(u64 title) { return "sdmc:/atmosphere/contents/" + titleHex(title) + "/cheats/"; }

bool confirmedClosedBuild(u64 title, const std::string& bid) {
    return lastVerified.title == title && lastVerified.build == bid && !lastVerified.content.empty() &&
           nebulox::offlinepersist::NoApplicationRunning() &&
           probeCheats(title).status == DmntProbeStatus::NoCheatProcess &&
           installedProgram(title) == lastVerified.content;
}

RunningBuild buildForOnline(u64 title) {
    const auto running = verifiedRunningBuild(title);
    if (running.process || !confirmedClosedBuild(title, lastVerified.build)) return running;
    return {lastVerified.build, {}, 0};
}

bool safeToggleDirectory(u64 title, const std::string& bid, bool requireTxt) {

    // toggles.txt is shared by all builds of a title. Only edit it when the
    // directory contains exactly one valid build filename and it is ours.
    std::unique_ptr<DIR, decltype(&closedir)> dir(opendir(cheatDir(title).c_str()), closedir);
    if (!dir) return !requireTxt && errno == ENOENT;
    unsigned scanned = 0;
    unsigned matches = 0;
    while (true) {
        errno = 0;
        const auto* item = readdir(dir.get());
        if (!item) return errno == 0 && matches <= 1 && (!requireTxt || matches == 1);
        if (++scanned > 256) return false;
        const auto filename = nebulox::cheatscan::NormalizeBuildId(item->d_name);
        if (filename.size() != 20 || !filename.ends_with(".TXT") ||
            !nebulox::cheatscan::ValidBuildId(filename.substr(0, 16))) continue;
        if (filename.substr(0, 16) != bid) return false;
        ++matches;
    }
}

bool freeForStartup(u64 title, const std::string& bid) {
    return confirmedClosedBuild(title, bid) && safeToggleDirectory(title, bid, true);
}

void populateStartupStates(View& view) {
    const auto& bid = lastVerified.build;
    if (!freeForStartup(view.title, bid)) return;
    const auto path = cheatDir(view.title);
    bool exists = false;
    std::string toggles;
    if (!nebulox::togglewriter::ExistsOrError(path + "toggles.txt", exists) ||
        (exists && !nebulox::togglewriter::ReadText(path + "toggles.txt", toggles))) return;
    std::string payload;
    if (!nebulox::togglewriter::ReadText(path + bid + ".txt", payload)) return;
    std::vector<nebulox::atmospheremerge::Section> sections;
    if (!nebulox::atmospheremerge::Parse(payload, sections)) return;

    for (auto& entry : view.entries) {
        if (entry.build != bid || !nebulox::togglewriter::ValidName(entry.name)) continue;
        std::vector<u32> words;
        if (!nebulox::opcodecheck::Parse(entry.code, words)) continue;
        unsigned count = 0;
        for (const auto& section : sections) {
            if (section.name != nebulox::atmospheremerge::Trim(entry.name)) continue;
            std::vector<u32> installed;
            for (const auto& word : section.opcodes)
                installed.push_back(static_cast<u32>(std::strtoul(word.c_str(), nullptr, 16)));
            if (installed != words) { count = 0; break; }
            ++count;
        }
        if (count != 1) continue;
        const auto on = nebulox::togglewriter::UpdateExisting(toggles, {entry.name, true});
        const auto off = nebulox::togglewriter::UpdateExisting(toggles, {entry.name, false});
        if (!on.valid || !off.valid) continue;
        if (on.content == toggles) entry.startupEnabled = true;
        if (off.content == toggles) entry.startupEnabled = false;
        entry.startupWritable = true;
    }
}

std::string codeKey(const Entry& entry) {
    std::string code;
    return nebulox::cheatdb::smartidentity738::Code(entry.code, entry.name, code)
        ? entry.build + '\n' + code : std::string{};
}

bool validCandidate(const Entry& entry) {
    std::string normalized;
    if (!nebulox::cheatdb::smartidentity738::Code(entry.code, entry.name, normalized)) return false;
    std::vector<u32> words;
    return nebulox::cheatscan::ValidBuildId(entry.build) &&
           nebulox::togglewriter::ValidName(entry.name) &&
           nebulox::opcodecheck::Parse(normalized, words);
}

struct PreviewBuilder {
    Workflow& preview;
    std::set<std::string> keys;
    std::set<std::string> saved;
    std::map<std::string, std::string> names;
    std::size_t bytes = 0;
    bool limited = false;

    explicit PreviewBuilder(Workflow& preview) : preview(preview) {
        std::vector<Build> database;
        const auto tid = titleHex(preview.title);
        const auto path = nebulox::cheatdb::DatabasePath(tid);
        struct stat metadata{};
        if (::lstat(path.c_str(), &metadata) == 0 && S_ISREG(metadata.st_mode) &&
            metadata.st_size <= MaxHomeDatabaseBytes && nebulox::cheatdb::Load(tid, database)) {
            for (const auto& build : database) {
                for (const auto& code : build.codes) {
                    const Entry entry{code.name, code.code, build.build_id, 0, {}, {}, {}, {}, false};
                    const auto key = codeKey(entry);
                    saved.insert(key);
                    const auto name = build.build_id + '\n' + nebulox::cheatdb::smartidentity738::Name(code.name);
                    auto [it, inserted] = names.emplace(name, key);
                    if (!inserted && it->second != key) it->second.clear();
                }
            }
        }
    }

    void add(const std::string& bid, const std::string& name, const std::string& code, const std::string& source) {
        Entry entry{name, code, bid, 0, {}, {}, source, {}, false};
        if ((!preview.build.empty() && preview.build != bid) || !validCandidate(entry)) return;
        if (preview.candidates.size() >= 256 || bytes + code.size() > 384 * 1024) {
            limited = true;
            return;
        }
        const auto key = codeKey(entry);
        if (key.empty()) return;
        const auto canonicalName = bid + '\n' + nebulox::cheatdb::smartidentity738::Name(name);
        const auto [known, inserted] = names.emplace(canonicalName, key);
        const bool conflict = !inserted && known->second != key;
        const bool duplicate = saved.contains(key) || !keys.insert(key).second;
        bytes += code.size();
        preview.candidates.push_back({std::move(entry), duplicate, conflict});
    }
};

WorkflowResult online(const Workflow& request, const std::atomic_bool& cancelled) {
    const auto identity = buildForOnline(request.title);
    if (identity.id.empty())
        return {{}, "Starte dieses Spiel und kehre mit HOME zurück. Die Onlinesuche braucht eine bestätigte Build-ID."};
    if (R_FAILED(socketInitializeDefault())) return {{}, "Netzwerk ist nicht verfügbar."};
    struct Network {
        bool curl = false;
        ~Network() { if (curl) curl_global_cleanup(); socketExit(); }
    } network;
    network.curl = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    if (!network.curl) return {{}, "HTTPS konnte nicht initialisiert werden."};
    const auto tid = titleHex(request.title);
    const auto batch = nebulox::sourcefiles56o::FetchBothExact(
        tid, identity.id, &cancelled, nebulox::fetch51::FilterPolicy::ValidEntriesOnly);
    if (cancelled.load()) return {{}, "Suche abgebrochen."};
    const auto current = buildForOnline(request.title);
    if (current.process != identity.process || current.id != identity.id)
        return {{}, "Spielprozess oder Build hat sich geändert. Bitte erneut suchen."};
    using Status = nebulox::fetch51::Status;
    switch (nebulox::sourcefiles56o::SummaryStatus(batch)) {
        case Status::Ready: break;
        case Status::NoExactBid: return {{}, "Keine passenden Online-Cheats für Build " + identity.id + "."};
        case Status::InvalidCheats: return {{}, "Die Quellen lieferten keine gültigen Cheat-Dateien."};
        default: return {{}, "Cheat-Quellen nicht erreichbar. Lokale Cheats bleiben verfügbar."};
    }
    WorkflowResult result;
    result.preview = request;
    result.preview.build = identity.id;
    result.preview.process = identity.process;
    result.preview.requiresVerifiedBuild = true;
    PreviewBuilder list(result.preview);
    unsigned rejected = 0;
    for (const auto& file : batch.files) {
        rejected += file.response.rejected_entries;
        if (!file.valid) continue;
        for (const auto& item : file.response.entries) {
            const auto parsed = nebulox::cheatscan::ParseAtmosphereTxt(item.code);
            if (parsed.invalid_lines || parsed.truncated || parsed.cheats.size() != 1) { ++rejected; continue; }
            const auto& cheat = parsed.cheats.front();
            list.add(identity.id, cheat.name, cheat.code, nebulox::sourcefiles56o::Label(file.provider));
        }
    }
    result.success = !result.preview.candidates.empty();
    result.message = result.success
        ? (list.limited ? "Vorschau begrenzt. Wähle die zu speichernden Codes." : "Wähle die zu speichernden Online-Codes.")
        : "Für diesen Build wurde kein importierbarer Eintrag gefunden.";
    if (rejected)
        result.message += " " + std::to_string(rejected) + " ungültige Codeblöcke ausgelassen.";
    return result;
}

void collectTxt(PreviewBuilder& list, const std::string& bid, const std::string& path, const char* source) {
    struct stat info{};
    if (::lstat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) return;
    std::string data;
    if (!nebulox::togglewriter::ReadText(path, data)) return;
    const auto parsed = nebulox::cheatscan::ParseAtmosphereTxt(data);
    if (parsed.invalid_lines || parsed.truncated) return;
    for (const auto& cheat : parsed.cheats) list.add(bid, cheat.name, cheat.code, source);
}

WorkflowResult inspectSd(const Workflow& request, const std::atomic_bool& cancelled) {
    WorkflowResult result;
    result.preview = request;
    const auto identity = verifiedRunningBuild(request.title);
    result.preview.build = identity.id;
    PreviewBuilder list(result.preview);
    const auto tid = titleHex(request.title);
    const auto directory = cheatDir(request.title);
    if (std::unique_ptr<DIR, decltype(&closedir)> dir(opendir(directory.c_str()), closedir); dir) {
        for (unsigned scanned = 0; scanned < 256 && !cancelled.load(); ++scanned) {
            const auto* item = readdir(dir.get());
            if (!item) break;
            const std::string name = item->d_name;
            const auto upper = nebulox::cheatscan::NormalizeBuildId(name);
            if (upper.size() != 20 || !upper.ends_with(".TXT")) continue;
            if (!nebulox::cheatscan::ValidBuildId(upper.substr(0, 16))) continue;
            collectTxt(list, upper.substr(0, 16), directory + name, "Atmosphère-TXT");
        }
    }
    const auto scanned = nebulox::cheatscan::Scan(nebulox::sd::CheatInbox, tid, &cancelled);
    std::set<std::string> archives;
    unsigned files = 0;
    for (const auto& item : scanned.entries) {
        if (cancelled.load() || list.limited) break;
        if (!item.archive.empty()) {
            if (!archives.insert(item.archive).second) continue;
            if (archives.size() > 8) { list.limited = true; break; }
            std::vector<Build> profiles;
            const auto stats = nebulox::cheatscan::ImportBreezeArchive(item.archive, tid, profiles, &cancelled, 2 * 1024 * 1024);
            if (stats.limit_reached || stats.files_rejected) continue;
            for (const auto& build : profiles)
                for (const auto& cheat : build.codes) list.add(build.build_id, cheat.name, cheat.code, "Breeze-Archiv");
        } else if (!item.json) {
            if (++files > 24) { list.limited = true; break; }
            collectTxt(list, item.build_id, item.path, "SD-Import · TXT");
        }
    }
    if (cancelled.load()) return {{}, "SD-Suche abgebrochen."};
    result.success = !result.preview.candidates.empty();
    result.message = result.success
        ? (identity.id.empty() ? "Quell-Build aus Datei. Speichern allein aktiviert keinen Code." :
           list.limited || scanned.limit_reached ? "SD-Vorschau begrenzt." : "Wähle die zu importierenden SD-Codes.")
        : "Keine gültigen TXT- oder Breeze-Einträge für diesen Titel im SD-Eingang gefunden.";
    return result;
}

std::string savePreview(const Workflow& request, bool& succeeded) {
    if (request.process || request.requiresVerifiedBuild) {
        const auto identity = buildForOnline(request.title);
        if (identity.process != request.process || identity.id != request.build)
            return "Spielprozess oder Build hat sich geändert. Online-Suche wiederholen.";
    }
    std::vector<Build> builds;
    std::size_t bytes = 0;
    for (const auto& candidate : request.candidates) {
        const auto& entry = candidate.entry;
        bytes += entry.code.size();
        if (candidate.duplicate || candidate.conflict || !validCandidate(entry) || bytes > 384 * 1024 ||
            (!request.build.empty() && entry.build != request.build)) return "Importauswahl ist ungültig.";
        auto build = std::ranges::find(builds, entry.build, &Build::build_id);
        if (build == builds.end()) {
            builds.push_back({entry.build, {}, {}});
            build = std::prev(builds.end());
        }
        build->codes.push_back({entry.name, entry.code});
    }
    const auto tid = titleHex(request.title);
    const auto path = nebulox::cheatdb::DatabasePath(tid);
    struct stat metadata{};
    std::vector<Build> projected;
    if (::lstat(path.c_str(), &metadata) == 0) {
        if (!S_ISREG(metadata.st_mode) || metadata.st_size > MaxHomeDatabaseBytes ||
            !nebulox::cheatdb::Load(tid, projected))
            return "Vorhandene Cheat-Datenbank ist zu groß oder nicht lesbar.";
    } else if (errno != ENOENT) return "Vorhandene Cheat-Datenbank konnte nicht geprüft werden.";

    unsigned projectedNew = 0;
    std::string encoded;
    if (!nebulox::cheatdb::MergeBuilds(projected, builds, projectedNew) ||
        !nebulox::cheatdb::Encode(tid, projected, encoded))
        return "Die Auswahl kollidiert mit vorhandenen Cheat-Einträgen.";
    if (encoded.size() > static_cast<std::size_t>(MaxHomeDatabaseBytes))
        return "Diese Auswahl würde die Cheat-Datenbank für HOME zu groß machen.";
    encoded.clear();
    projected.clear();
    if (::mkdir(nebulox::sd::Root, 0777) != 0 && errno != EEXIST)
        return "Der NEBULOX-Ordner konnte nicht erstellt werden.";
    unsigned added = 0;
    using Save = nebulox::cheatdb::SaveResult;
    switch (nebulox::cheatdb::SaveMerged(tid, builds, added)) {
        case Save::Saved: case Save::Unchanged: break;
        case Save::RecoveryRequired: return "Eine offene Sicherungsdatei muss vor dem Import geprüft werden.";
        case Save::CorruptDatabase: return "Vorhandene Cheat-Datenbank ist nicht lesbar.";
        default: return "Die Cheat-Datenbank konnte nicht gespeichert werden.";
    }
    std::vector<Build> verified;
    unsigned missing = 0;
    if (!nebulox::cheatdb::Load(tid, verified) ||
        !nebulox::cheatdb::MergeBuilds(verified, builds, missing) || missing != 0)
        return "Datenbank gespeichert, Einträge konnten beim erneuten Einlesen nicht bestätigt werden.";
    succeeded = true;
    return added ? std::to_string(added) + " Codes in der Datenbank gespeichert. Für Live-Cheats das Spiel vollständig schließen und im Cheat Manager die Atmosphère-TXT installieren."
                 : "Codes sind bereits in der Datenbank. Für Live-Cheats die passende Atmosphère-TXT installieren.";
}

std::string installProfile(const Workflow& request, bool& succeeded) {
    if (!nebulox::offlinepersist::NoApplicationRunning())
        return "Spiel beenden und die Installation erneut öffnen. Neue Cheats starten dann ausgeschaltet.";
    if ((request.process && request.process != lastVerified.process) || !confirmedClosedBuild(request.title, request.build))
        return "Bestätigte Build-ID fehlt. Spiel starten, mit HOME zurückkehren, dann das Spiel beenden.";
    if (!safeToggleDirectory(request.title, request.build, false))
        return "Die Schalterdatei wird von mehreren Build-TXTs geteilt. Installation nicht möglich.";
    std::vector<ui::cheatexport::Entry> selected;
    std::set<std::string> keys;
    if (request.candidates.size() > 127) return "Pro Build-TXT sind bis zu 127 Cheats möglich.";
    for (const auto& candidate : request.candidates) {
        const auto& entry = candidate.entry;
        if (entry.build != request.build || !validCandidate(entry) ||
            !keys.insert(codeKey(entry)).second)
            return "TXT-Installation verweigert: ungültiger oder doppelter Code.";
        selected.push_back({entry.name, entry.code});
    }
    std::string payload;
    std::string error;
    if (!ui::cheatexport::GeneratePreview(request.build, selected, payload, error))
        return "TXT-Inhalt konnte nicht geprüft werden. " + error;
    std::vector<nebulox::atmospheremerge::Section> parsed;
    if (!nebulox::atmospheremerge::Parse(payload, parsed) || parsed.size() != selected.size())
        return "TXT-Inhalt enthält nicht alle ausgewählten Codes.";
    const auto validated = nebulox::cheatinstall::ValidateRequest({titleHex(request.title),
        request.build, payload, request.confirmed, true});
    if (validated.status != nebulox::cheatinstall::Status::Ready) return "TXT-Installation nicht bestätigt.";
    const auto& path = validated.target_path;
    const auto directory = cheatDir(request.title);
    for (const std::string& folder : {
            std::string("sdmc:/atmosphere/contents"), "sdmc:/atmosphere/contents/" + titleHex(request.title),
            directory.substr(0, directory.size() - 1)}) {
        if (::mkdir(folder.c_str(), 0777) == 0) continue;
        const int mkdirError = errno;
        struct stat st{};
        if (mkdirError != EEXIST || ::lstat(folder.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
            native_home::logLifecycle("cheat-install", "stage=mkdir path=%s errno=%d", folder.c_str(), mkdirError);
            return "Atmosphère-Zielordner ist nicht verfügbar.";
        }
    }
    bool exists = false;
    if (!nebulox::togglewriter::ExistsOrError(path, exists) || exists != request.mergeExisting)
        return "Zielzustand hat sich geändert. Bitte den Dialog erneut öffnen.";
    std::vector<nebulox::togglewriter::Entry> newToggles;
    std::string original;
    if (exists) {
        struct stat info{};
        if (::lstat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_size <= 0 ||
            info.st_size > static_cast<off_t>(nebulox::offlinepersist::MaxDmntTextBytes) ||
            !nebulox::togglewriter::ReadText(path, original) || original.empty())
            return "Vorhandene TXT ist nicht sicher lesbar.";
        payload = original;
        for (const auto& entry : selected) {
            std::string block;
            if (!ui::cheatexport::GeneratePreview(request.build, {entry}, block, error))
                return "Ausgewählter Cheat konnte nicht geprüft werden.";
            const auto merged = nebulox::atmospheremerge::Merge(payload, block);
            if (merged.status == nebulox::atmospheremerge::Status::AlreadyPresent) continue;
            if (merged.status != nebulox::atmospheremerge::Status::Ready)
                return "Keine Änderung: Konflikt mit der vorhandenen TXT oder nicht unterstütztes Format.";
            payload = merged.content;
            newToggles.push_back({entry.name, false});
        }
        if (payload == original) {
            succeeded = true;
            return "Alle ausgewählten Codes sind bereits in der TXT.";
        }
        if (!nebulox::atmospheremerge::Parse(payload, parsed) || parsed.size() > 127)
            return "Zusammengeführte TXT überschreitet das zulässige Format.";
    } else {
        for (const auto& section : parsed) newToggles.push_back({section.raw_name, false});
    }
    if (payload.size() > nebulox::offlinepersist::MaxDmntTextBytes)
        return "Die Build-TXT ist für Atmosphère zu groß. Auswahl verkleinern.";
    for (const auto& toggle : newToggles) {
        if (!std::ranges::any_of(parsed, [&](const auto& section) { return section.raw_name == toggle.name; }))
            return "Der Name im TXT-Profil stimmt nicht mit dem Cheat überein.";
    }
    for (const char* suffix : {".8e2u.bak", ".8e2u.tmp", ".8e2u.rollback", ".8e2u.failed"}) {
        bool pending = false;
        if (!nebulox::togglewriter::ExistsOrError(path + suffix, pending) || pending)
            return "Offene Wiederherstellungsdatei. Die TXT wurde beibehalten.";
    }
    auto* sd = fsdevGetDeviceFileSystem("sdmc");
    if (!sd) return "microSD-Dateisystem nicht verfügbar.";
    const auto staged = path + ".nebulox.install.tmp";
    const auto recovery = path + ".nebulox.install.old";
    bool pending = false;
    if (!nebulox::togglewriter::ExistsOrError(recovery, pending) || pending)
        return "Offene Wiederherstellungsdatei. Die TXT wurde beibehalten.";
    if (!nebulox::togglewriter::WriteExclusive(staged, payload)) {
        native_home::logLifecycle("cheat-install", "stage=stage-write path=%s errno=%d", staged.c_str(), errno);
        return "Temporäre TXT konnte nicht erstellt werden. Bitte die SD-Dateien prüfen.";
    }
    const auto abort = [&staged](std::string message) {
        if (::unlink(staged.c_str()) != 0) message += " Temporäre Datei prüfen.";
        return message;
    };
    std::string verify;
    if (!nebulox::togglewriter::ReadText(staged, verify) || verify != payload)
        return abort("Verifikation der temporären TXT fehlgeschlagen.");

    constexpr std::size_t devicePrefix = sizeof("sdmc:") - 1;
    const auto moveFile = [&](const std::string& from, const std::string& to) {
        const auto rc = fsFsRenameFile(sd, from.c_str() + devicePrefix, to.c_str() + devicePrefix);
        if (R_FAILED(rc)) native_home::logLifecycle("cheat-install", "stage=rename path=%s rc=0x%08X", to.c_str(), rc);
        return R_SUCCEEDED(rc);
    };
    if (exists) {
        std::string backup;
        for (unsigned i = 1; i <= 9999; ++i) {
            const auto name = path + ".nebulox.backup." + std::to_string(i);
            if (!nebulox::togglewriter::ExistsOrError(name, pending)) break;
            if (!pending) { backup = name; break; }
        }
        if (backup.empty() || !nebulox::togglewriter::WriteExclusive(backup, original) ||
            !nebulox::togglewriter::ReadText(backup, verify) || verify != original)
            return abort("TXT-Sicherung konnte nicht verifiziert werden.");
    }
    const auto mayWrite = [&] {
        return confirmedClosedBuild(request.title, request.build) &&
               safeToggleDirectory(request.title, request.build, exists);
    };
    bool currentExists = false;
    if (!nebulox::togglewriter::ExistsOrError(path, currentExists) || currentExists != exists ||
        (exists && (!nebulox::togglewriter::ReadText(path, verify) || verify != original)))
        return abort("Ziel wurde geändert oder konnte nicht gesichert werden.");

    // Publish OFF states before the TXT can become visible to dmnt.
    const auto toggles = nebulox::offlinepersist::SaveToggleStates(directory + "toggles.txt", newToggles, mayWrite);
    if (!toggles.ok) return abort("Startzustände konnten nicht gespeichert werden. " + toggles.reason);
    if (!mayWrite()) return abort("Spielzustand hat sich vor dem Schreiben geändert.");
    if (exists && (!nebulox::togglewriter::ReadText(path, verify) || verify != original ||
                   !moveFile(path, recovery)))
        return abort("Ziel wurde geändert oder konnte nicht gesichert werden.");
    if (!moveFile(staged, path)) {
        if (exists && !moveFile(recovery, path))
            return "Commit fehlgeschlagen. Original und temporäre Datei sind als Wiederherstellungsdateien vorhanden.";
        return abort("TXT konnte nicht übernommen werden.");
    }
    struct stat published{};
    if (::lstat(path.c_str(), &published) != 0 || !S_ISREG(published.st_mode) ||
        published.st_size != static_cast<off_t>(payload.size()) ||
        !nebulox::togglewriter::ReadText(path, verify) || verify != payload) {
        native_home::logLifecycle("cheat-install", "stage=verify-failed path=%s", path.c_str());
        return "TXT konnte nach dem Schreiben nicht bestätigt werden. Wiederherstellungsdateien prüfen.";
    }
    native_home::logLifecycle("cheat-install", "stage=verified path=%s bytes=%zu", path.c_str(), verify.size());
    succeeded = true;
    if (exists && ::unlink(recovery.c_str()) != 0)
        return "TXT geprüft. Eine zusätzliche Wiederherstellungsdatei ist noch vorhanden.";
    return "Atmosphère-TXT installiert und geprüft. Starte das Spiel neu und kehre mit HOME zurück, um die Cheats einzuschalten.";
}

std::string setStartup(const Workflow& request, bool& succeeded) {
    const auto& entry = request.candidates.front().entry;
    std::vector<u32> words;
    if (request.candidates.size() != 1 || !freeForStartup(request.title, entry.build) ||
        !validCandidate(entry) || !nebulox::opcodecheck::Parse(entry.code, words))
        return "Startzustand gesperrt. Spiel oder installierter Build lässt sich nicht sicher zuordnen.";
    const auto result = nebulox::offlinepersist::TrySave(request.title, entry.build, entry.name, words, request.enabled);
    succeeded = result.ok;
    return result.ok ? (request.enabled ? "Startzustand EIN gespeichert." : "Startzustand AUS gespeichert.")
                     : "Startzustand konnte nicht gespeichert werden. " + result.reason;
}

std::string disableAll(const Workflow& request, bool& succeeded) {
    if (!request.process) {
        const auto mayWrite = [&] { return freeForStartup(request.title, request.build); };
        const auto directory = cheatDir(request.title);
        std::string profile;
        std::vector<nebulox::atmospheremerge::Section> sections;
        if (!mayWrite() || !nebulox::togglewriter::ReadText(directory + request.build + ".txt", profile) ||
            !nebulox::atmospheremerge::Parse(profile, sections) || sections.size() > 127)
            return "Startzustände konnten nicht sicher zugeordnet werden.";
        std::vector<nebulox::togglewriter::Entry> toggles;
        for (const auto& section : sections) toggles.push_back({section.raw_name, false});
        const auto unchanged = [&] {
            std::string current;
            return mayWrite() && nebulox::togglewriter::ReadText(directory + request.build + ".txt", current) &&
                   current == profile;
        };
        const auto saved = nebulox::offlinepersist::SaveToggleStates(directory + "toggles.txt", toggles, unchanged);
        succeeded = saved.ok;
        return saved.ok ? "Alle Cheats starten ausgeschaltet."
                        : "Startzustände konnten nicht gespeichert werden. " + saved.reason;
    }

    const auto matches = [&] {
        const auto probe = probeCheats(request.title);
        return probe.status == DmntProbeStatus::Verified && probe.process_id == request.process &&
               probe.build_id == request.build;
    };
    if (!matches()) return "Der bestätigte Spielprozess hat sich geändert.";
    const auto before = nebulox::livecheats::Read(request.title);
    if (!before.success || before.process_id != request.process || !matches())
        return "Geladene Cheats konnten nicht geprüft werden.";
    auto settings = readSettings();
    bool settingsReady = canSaveState(settings, groupKey(request.title, request.build));
    using nebulox::livecheats::ToggleStatus;
    for (const auto& cheat : before.cheats) {
        if (cheat.id == 0 || !cheat.enabled) continue;
        const auto result = nebulox::livecheats::SetEnabled(request.title, request.build, cheat.id, cheat.name,
                                                          false, &cheat.opcodes, request.process);
        if (result.status == ToggleStatus::IdentityMismatch || result.status == ToggleStatus::ReadFailed) break;
    }
    const auto after = nebulox::livecheats::Read(request.title);
    if (!after.success || after.process_id != request.process || !matches())
        return "Spielprozess geändert. Prüfe den Cheat-Status erneut.";
    // Save verified OFF states by the same name-and-code keys as the individual toggle.
    if (settingsReady) {
        const auto view = load(request.title);
        settingsReady = view.process == request.process && view.build == request.build;
        bool changed = false;
        for (const auto& entry : view.entries) {
            if (!settingsReady) break;
            if (entry.liveEnabled != false) continue;
            if (entry.savedEnabled == false) continue;
            settingsReady = recordState(settings, {request.title, request.process, entry, false});
            changed = true;
        }
        if (settingsReady && changed) settingsReady = saveSettings(settings);
    }
    succeeded = std::ranges::none_of(after.cheats, [](const auto& cheat) { return cheat.id != 0 && cheat.enabled; });
    if (!succeeded) return "Einige Cheats sind noch aktiv. Bitte erneut prüfen.";
    return settingsReady ? "Alle geladenen Cheats sind ausgeschaltet."
                         : "Alle geladenen Cheats sind aus. Die gemeinsame Einstellung konnte nicht gespeichert werden.";
}

} // namespace

std::string runningModuleId(std::uint64_t title) { return readRunningBuild(title).fullId; }

std::string programContentIdentity(std::uint64_t title) {
    const auto programs = installedProgram(title);
    constexpr char digits[] = "0123456789abcdef";
    std::string identity;
    for (const auto& [type, storage, version, id] : programs) {
        identity += std::to_string(type) + "/" + std::to_string(storage) + "/" + std::to_string(version) + "/";
        for (u8 byte : id) {
            identity += digits[byte >> 4];
            identity += digits[byte & 15];
        }
        identity += '/';
    }
    return identity;
}

View load(std::uint64_t title) {
    View view;
    view.title = title;
    if (!title) return view;

    const auto probe = probeCheats(title);
    RunningBuild loader;
    if (probe.status == DmntProbeStatus::Verified) {
        view.build = probe.build_id;
        view.process = probe.process_id;
    } else {
        loader = readRunningBuild(title);
        view.build = loader.id;
        view.buildFromLoader = !loader.id.empty();
        view.loaderProcess = loader.process;
    }
    if (view.build.empty() && confirmedClosedBuild(title, lastVerified.build)) {
        view.build = lastVerified.build;
        view.installReady = safeToggleDirectory(title, view.build, false);
    }
    const auto tid = titleHex(title);
    const auto dbPath = nebulox::cheatdb::DatabasePath(tid);
    std::size_t codeBytes = 0;
    LocalProfiles profiles;
    struct stat metadata{};
    if (::lstat(dbPath.c_str(), &metadata) != 0) {
        profiles.readProblem = errno != ENOENT;
    } else if (S_ISREG(metadata.st_mode) && metadata.st_size >= 0 && metadata.st_size <= MaxHomeDatabaseBytes) {
        std::vector<Build> builds;
        if (nebulox::cheatdb::Load(tid, builds)) {
            for (const auto& build : builds) {
                if (!build.codes.empty()) {
                    if (view.build.empty() || view.build == build.build_id) profiles.candidateFound = true;
                    else profiles.otherBuildFound = true;
                }
                for (const auto& code : build.codes) addEntry(view, codeBytes, build.build_id, code.name, code.code, "Datenbank");
            }
        } else profiles.readProblem = true;
    } else {
        profiles.readProblem = true;
    }
    loadFiles(view, codeBytes, "sdmc:/atmosphere/contents/" + tid + "/cheats", profiles);

    view.emptyMessage = noLocalEntries(view, profiles);
    view.installedTxt = profiles.matchingTxt && !view.build.empty();
    if (view.process || view.loaderProcess) {
        const auto signature = installedProgram(title);
        const auto identity = verifiedRunningBuild(title);
        const auto observed = view.process ? view.process : view.loaderProcess;
        if (!signature.empty() && identity.process == observed && identity.id == view.build) {
            lastVerified = {title, view.build, signature, observed};
            if (safeToggleDirectory(title, view.build, view.installedTxt))
                view.installCloseProcess = observed;
        }
        native_home::logLifecycle("cheat-install-identity", "title=%016llX build=%s pid=%llu ncm=%zu allowed=%u",
            static_cast<unsigned long long>(title), view.build.c_str(), static_cast<unsigned long long>(observed),
            signature.size(), static_cast<unsigned>(view.installCloseProcess != 0));
    } else if (!view.buildFromLoader) {
        populateStartupStates(view);
    }
    const auto settings = readSettings();
    view.settingsWritable = view.process && canSaveState(settings, groupKey(title, view.build));
    for (auto& entry : view.entries)
        entry.savedEnabled = savedState(settings, groupKey(title, entry.build), entry);

    if (!view.process) {
        view.message = probeFailure(probe) + " ";
        if (loader.id.empty()) view.message += loader.diagnosis + " ";
        if (view.entries.empty()) view.message += view.emptyMessage;
        else if (!profiles.matchingTxt && !profiles.readProblem && !view.build.empty()) {
            if (view.installCloseProcess || view.installReady)
                view.message = "Passende Atmosphère-TXT fehlt. Wähle einen Code und erstelle die TXT.";
            else if (view.loaderProcess && lastVerified.process != view.loaderProcess)
                view.message = "Passende Atmosphère-TXT fehlt. Installierte Spieldaten konnten für diesen Build nicht bestätigt werden.";
            else
                view.message = "Passende Atmosphère-TXT fehlt. Der Zielordner oder die Startschalter konnten nicht sicher zugeordnet werden.";
        }
        else if (view.installedTxt && probe.status == DmntProbeStatus::NoCheatProcess && view.loaderProcess)
            view.message += "Passende TXT vorhanden. Atmosphère hat sie für dieses Spiel nicht geladen. Cheat-Override beim Start prüfen.";
        else view.message += "Lokale Profile sind im Lesemodus.";
        return view;
    }
    const auto snapshot = nebulox::livecheats::Read(title);
    const auto check = probeCheats(title);
    if (check.status == DmntProbeStatus::Verified && check.process_id == view.process && check.build_id == view.build &&
        (!snapshot.success || snapshot.process_id == view.process)) {
        if (!snapshot.success) {
            view.process = 0;
            view.settingsWritable = false;
            view.message = withResult("Geladene Cheats konnten nicht geprüft werden", snapshot.result);
            return view;
        }
        view.liveEnabledCount = static_cast<unsigned>(std::ranges::count_if(snapshot.cheats, [](const auto& cheat) {
            return cheat.id != 0 && cheat.opcode_count != 0 && cheat.enabled;
        }));
        populateLiveStates(view, snapshot);
        if (view.entries.empty()) {
            view.message = noLocalEntries(view, profiles);
        } else if (!std::ranges::any_of(view.entries, [](const Entry& entry) { return entry.liveId != 0; })) {
            const bool hasLiveCodes = std::ranges::any_of(snapshot.cheats, [](const auto& cheat) {
                return cheat.id != 0 && cheat.opcode_count != 0;
            });
            view.message = hasLiveCodes ? "Geladene Codes stimmen mit keinem lokalen Eintrag überein."
                                        : "Keine umschaltbaren Codes in Atmosphère geladen.";
        } else {
            view.message = view.settingsWritable ? "Geladene Codes sind umschaltbar."
                                                 : "Geladene Codes erkannt. Einstellungsdatei gesperrt.";
        }
        return view;
    }
    view.process = 0;
    view.build.clear();
    view.settingsWritable = false;
    view.message = check.status == DmntProbeStatus::Verified ? "Cheat-Prozess hat sich geändert. Bitte erneut öffnen."
                                                             : probeFailure(check);
    return view;
}

std::string apply(const Change& change) {
    if (!change.title || !change.process || !change.entry.liveId ||
        !nebulox::cheatscan::ValidBuildId(change.entry.build))
        return "Kein bestätigter Spielprozess für diese Auswahl.";
    bool present = false;
    const auto rc = queryServiceRegistration("dmnt:cht", present);
    if (!present) return withResult("Atmosphère-Cheatdienst nicht erreichbar", rc);

    auto settings = readSettings();
    if (!canSaveState(settings, groupKey(change.title, change.entry.build)))
        return "Die gemeinsame Einstellungsdatei ist zurzeit schreibgeschützt.";
    std::vector<u32> words;
    if (!nebulox::opcodecheck::Parse(change.entry.code, words)) return "Cheat-Code konnte nicht geprüft werden.";
    const auto changed = nebulox::livecheats::SetEnabled(
        change.title, change.entry.build, change.entry.liveId, change.entry.name,
        change.enabled, &words, change.process);
    using nebulox::livecheats::ToggleStatus;
    if (changed.status != ToggleStatus::Success && changed.status != ToggleStatus::AlreadyDesired)
        return "Cheat-Zustand nicht bestätigt. Prüfe den aktiven Spielstand.";
    if (!recordState(settings, change) || !saveSettings(settings))
        return "Live-Zustand bestätigt · gemeinsame Einstellung konnte nicht geschrieben werden.";
    return change.enabled ? "Cheat EIN · Zustand gespeichert." : "Cheat AUS · Zustand gespeichert.";
}

WorkflowResult runWorkflow(const Workflow& request, const std::atomic_bool& cancelled) {
    if (!request.title) return {{}, "Kein Spiel ausgewählt."};
    if (request.operation == Operation::Online) return online(request, cancelled);
    if (request.operation == Operation::InspectSd) return inspectSd(request, cancelled);
    if (request.confirmed && request.operation == Operation::DisableAll) {
        WorkflowResult result;
        result.message = disableAll(request, result.success);
        return result;
    }
    if (!request.confirmed || request.candidates.empty() || request.candidates.size() > 256)
        return {{}, "Keine bestätigte Auswahl."};
    WorkflowResult result;
    switch (request.operation) {
        case Operation::Save: result.message = savePreview(request, result.success); break;
        case Operation::Install: result.message = installProfile(request, result.success); break;
        case Operation::Startup: result.message = setStartup(request, result.success); break;
        default: break;
    }
    return result;
}

} // namespace shared_cheats
