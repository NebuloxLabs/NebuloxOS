#include "save_transfer_transport.hpp"
#include "save_transfer_storage.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/ssl.h>
#include <memory>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

namespace save_transfer {
namespace {

constexpr int Port = 49163;
constexpr auto HandshakeMs = 12000;
constexpr std::string_view Probe = "NBX SAVE DISCOVER 2";
constexpr std::string_view Offer = "NBX SAVE RECEIVER 2";
constexpr std::array<std::uint8_t, 8> Magic{'N','B','X','S','A','V','E',2};
using Secret = std::array<std::uint8_t, 16>;
using Stream = std::unique_ptr<std::FILE, decltype(&std::fclose)>;

std::uint64_t ticksMs() { return armTicksToNs(armGetSystemTick()) / 1'000'000; }

struct Socket {
    int fd;
    explicit Socket(int value) : fd(value) {}
    ~Socket() { if (fd >= 0) close(fd); }
    Socket(const Socket&) = delete;
    bool prepare() const { return fd >= 0 && fcntl(fd, F_SETFL, O_NONBLOCK) == 0; }
};

struct Lan {
    bool sockets = false;
    u32 ip = 0, mask = 0;
    Uuid uuid{};
    bool profileKnown = false;
    Lan() {
        if (R_FAILED(nifmInitialize(NifmServiceType_User))) return;
        u32 gateway = 0, dns1 = 0, dns2 = 0;
        const auto rc = nifmGetCurrentIpConfigInfo(&ip, &mask, &gateway, &dns1, &dns2);
        NifmNetworkProfileData profile{};
        profileKnown = R_SUCCEEDED(nifmGetCurrentNetworkProfile(&profile));
        uuid = profile.uuid;
        nifmExit();
        if (R_SUCCEEDED(rc) && ip && mask && mask != UINT32_MAX) sockets = R_SUCCEEDED(socketInitializeDefault());
    }
    ~Lan() { if (sockets) socketExit(); }
    bool unchanged() const {
        if (R_FAILED(nifmInitialize(NifmServiceType_User))) return false;
        u32 current = 0, currentMask = 0, gateway = 0, dns1 = 0, dns2 = 0;
        const auto rc = nifmGetCurrentIpConfigInfo(&current, &currentMask, &gateway, &dns1, &dns2);
        NifmNetworkProfileData profile{};
        const bool hasProfile = R_SUCCEEDED(nifmGetCurrentNetworkProfile(&profile));
        nifmExit();
        return R_SUCCEEDED(rc) && current == ip && currentMask == mask &&
               hasProfile == profileKnown && (!hasProfile || std::memcmp(&profile.uuid, &uuid, sizeof(uuid)) == 0);
    }
    bool peer(u32 address) const {
        const u32 hostBits = address & ~mask;
        return hostBits && hostBits != ~mask && address != ip &&
               (address & mask) == (ip & mask) && (ntohl(address) >> 28) < 14;
    }
};

sockaddr_in endpoint(u32 address, unsigned port) {
    sockaddr_in result{};
    result.sin_family = AF_INET;
    result.sin_addr.s_addr = address;
    result.sin_port = htons(port);
    return result;
}

std::string addressText(u32 ip) {
    const in_addr address{ip};
    char text[INET_ADDRSTRLEN]{};
    return inet_ntop(AF_INET, &address, text, sizeof(text)) ? text : "";
}

std::string hex(std::span<const std::uint8_t> bytes) {
    constexpr char digits[] = "0123456789ABCDEF";
    std::string result;
    for (const auto byte : bytes) {
        result += digits[byte >> 4];
        result += digits[byte & 15];
    }
    return result;
}

struct Rng {
    const bool ready = R_SUCCEEDED(splInitialize());
    ~Rng() { if (ready) splExit(); }
    static int fill(void*, unsigned char* out, std::size_t size) {
        return R_SUCCEEDED(splGetRandomBytes(out, size)) ? 0 : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
};

bool matches(const char* bytes, ssize_t length, std::string_view expected) {
    return length == static_cast<ssize_t>(expected.size()) &&
           std::memcmp(bytes, expected.data(), expected.size()) == 0;
}

bool waitSocket(int fd, short events, std::uint64_t deadline, const std::atomic_bool& stop) {
    pollfd item{fd, events, 0};
    while (!stop.load() && ticksMs() < deadline) {
        const int state = poll(&item, 1, 50);
        if (state > 0) return (item.revents & events) != 0;
        if (state < 0 && errno != EINTR) break;
    }
    return false;
}

class Channel {
public:
    Channel(int fd, const std::atomic_bool& stop) : stop_(stop), fd_(fd) {
        mbedtls_ssl_init(&ssl_);
        mbedtls_ssl_config_init(&config_);
    }
    ~Channel() {
        mbedtls_ssl_free(&ssl_);
        mbedtls_ssl_config_free(&config_);
    }
    bool open(bool receiving, const PairKey& key, std::uint64_t limit) {
        static constexpr int suites[]{MBEDTLS_TLS_ECDHE_PSK_WITH_CHACHA20_POLY1305_SHA256, 0};
        static constexpr unsigned char identity[] = "NEBULOX-LOCAL-SAVE-2";
        if (mbedtls_ssl_config_defaults(&config_, receiving ? MBEDTLS_SSL_IS_SERVER : MBEDTLS_SSL_IS_CLIENT,
                                        MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)) return false;
        mbedtls_ssl_conf_min_version(&config_, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);
        mbedtls_ssl_conf_max_version(&config_, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);
        mbedtls_ssl_conf_rng(&config_, Rng::fill, nullptr);
        mbedtls_ssl_conf_ciphersuites(&config_, suites);
        mbedtls_ssl_conf_renegotiation(&config_, MBEDTLS_SSL_RENEGOTIATION_DISABLED);
        if (mbedtls_ssl_conf_psk(&config_, key.data(), key.size(), identity, sizeof(identity) - 1) ||
            mbedtls_ssl_setup(&ssl_, &config_)) return false;
        mbedtls_ssl_set_bio(&ssl_, &fd_, sendBio, receiveBio, nullptr);
        const auto deadline = std::min(limit, ticksMs() + HandshakeMs);
        while (!stop_.load() && ticksMs() < deadline) {
            const int rc = mbedtls_ssl_handshake(&ssl_);
            if (!rc) return true;
            if (!wait(rc, deadline)) break;
        }
        return false;
    }
    bool read(std::span<std::uint8_t> data) { return exact(data, mbedtls_ssl_read); }
    bool write(std::span<const std::uint8_t> data) { return exact(data, mbedtls_ssl_write); }
    bool readApproval(std::array<std::uint8_t, 1>& answer, std::uint64_t deadline) {
        return exact(std::span<std::uint8_t>(answer), mbedtls_ssl_read, deadline);
    }

    template<std::size_t N> bool writeNumber(std::uint64_t value) { return write(encode<N>(value)); }
    template<std::size_t N> bool readNumber(std::uint64_t& value) {
        std::array<std::uint8_t, N> raw{};
        if (!read(raw)) return false;
        value = decode(raw);
        return true;
    }
private:
    const std::atomic_bool& stop_;
    int fd_;
    mbedtls_ssl_context ssl_;
    mbedtls_ssl_config config_;
    bool wait(int rc, std::uint64_t deadline) {
        if (rc == MBEDTLS_ERR_SSL_WANT_READ) return waitSocket(fd_, POLLIN, deadline, stop_);
        if (rc == MBEDTLS_ERR_SSL_WANT_WRITE) return waitSocket(fd_, POLLOUT, deadline, stop_);
        return false;
    }
    template<class Data, class Io> bool exact(Data bytes, Io io, std::uint64_t deadline = 0) {
        if (!deadline) deadline = ticksMs() + HandshakeMs;
        while (!bytes.empty() && !stop_.load() && ticksMs() < deadline) {
            const int rc = io(&ssl_, bytes.data(), bytes.size());
            if (rc > 0) bytes = bytes.subspan(static_cast<std::size_t>(rc));
            else if (!wait(rc, deadline)) return false;
        }
        return bytes.empty();
    }
    static int sendBio(void* fd, const unsigned char* data, std::size_t size) {
        const auto rc = ::send(*static_cast<int*>(fd), data, size, 0);
        if (rc >= 0) return static_cast<int>(rc);
        return errno == EAGAIN || errno == EINTR ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
    static int receiveBio(void* fd, unsigned char* data, std::size_t size) {
        const auto rc = ::recv(*static_cast<int*>(fd), data, size, 0);
        if (rc >= 0) return static_cast<int>(rc);
        return errno == EAGAIN || errno == EINTR ? MBEDTLS_ERR_SSL_WANT_READ : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
};

bool approve(Channel& channel, const Lan& lan, PairApproval& approval, u32 peer,
             const std::atomic_bool& stop, std::uint64_t limit) {
    const auto deadline = std::min(limit, ticksMs() + ApprovalWindowMs);
    struct ClearPeer {
        std::atomic<std::uint32_t>& peer;
        ~ClearPeer() { peer.store(0); }
    } clearPeer{approval.peer};
    approval.peer.store(peer);
    while (!approval.confirmed.load() && !stop.load() && ticksMs() < deadline)
        svcSleepThread(50'000'000);
    if (!approval.confirmed.load() || stop.load() || ticksMs() >= deadline || !lan.unchanged()) return false;
    std::array<std::uint8_t, 1> answer{};
    const bool approved = channel.writeNumber<1>(1) && channel.readApproval(answer, deadline) &&
                          answer[0] == 1 && lan.unchanged();
    approval.approved.store(approved);
    return approved;
}

struct Sha {
    Sha256Context context{};
    Sha() { sha256ContextCreate(&context); }
    void update(std::span<const std::uint8_t> chunk) { sha256ContextUpdate(&context, chunk.data(), chunk.size()); }
    Digest finish() {
        Digest result{};
        sha256ContextGetHash(&context, result.data());
        return result;
    }
};

std::uint64_t sdFree() {
    auto* sd = fsdevGetDeviceFileSystem("sdmc");
    const char root[FS_MAX_PATH] = "/";
    s64 freeBytes = 0;
    return sd && R_SUCCEEDED(fsFsGetFreeSpace(sd, root, &freeBytes)) && freeBytes > 0
        ? static_cast<std::uint64_t>(freeBytes) : 0;
}

bool received(const char* path, const Item& item, const Digest& digest) {
    Stream meta(std::fopen(path, "wb"), std::fclose);
    if (!meta) return false;
    const bool ok = std::fprintf(meta.get(), "%016llX %u %llu SHA256\n", static_cast<unsigned long long>(item.application),
                                item.version, static_cast<unsigned long long>(item.bytes)) > 0 &&
           std::fwrite(digest.data(), 1, digest.size(), meta.get()) == digest.size() &&
           std::fflush(meta.get()) == 0 && fsync(fileno(meta.get())) == 0;
    return std::fclose(meta.release()) == 0 && ok;
}

class Staging {
public:
    Staging(const std::string& inbox, std::string id) : final(inbox + "/" + id), pending(final + ".tmp") {
        open = mkdir(pending.c_str(), 0777) == 0;
    }
    ~Staging() {
        if (!open) return;
        for (const auto& path : paths) std::remove(path.c_str());
        rmdir(pending.c_str());
    }
    std::string path(unsigned index, const char* extension) {
        paths.push_back(pending + "/" + std::to_string(index) + extension);
        return paths.back();
    }
    bool publish() {
        auto* sd = fsdevGetDeviceFileSystem("sdmc");
        if (!sd || pending.size() >= FS_MAX_PATH || final.size() >= FS_MAX_PATH) return false;
        char from[FS_MAX_PATH]{}, to[FS_MAX_PATH]{};
        std::memcpy(from, pending.data() + 5, pending.size() - 5);
        std::memcpy(to, final.data() + 5, final.size() - 5);
        if (R_FAILED(fsFsRenameDirectory(sd, from, to))) return false;
        open = false;
        return R_SUCCEEDED(fsFsCommit(sd));
    }
    bool open = false;
private:
    std::string final, pending;
    std::vector<std::string> paths;
};

const char* bodyError(BodyResult result) {
    switch (result) {
        case BodyResult::NoSpace: return "Nicht genug Speicherplatz auf microSD.";
        case BodyResult::Cancelled: return "Transfer abgebrochen.";
        case BodyResult::WriteFailure: return "Transferdatei konnte nicht geschrieben werden.";
        case BodyResult::IntegrityFailure: return "SHA-256-Prüfung beim Empfang fehlgeschlagen. Kein geprüftes Archiv gespeichert.";
        default: return "Empfang unterbrochen.";
    }
}

std::string receiveBatch(Channel& channel, Mmc mmc, const std::string& inbox, std::atomic<std::uint64_t>& count,
                         std::atomic<std::uint64_t>& total, const std::atomic_bool& stop, const Lan& lan,
                         Completion& completion) {
    std::array<std::uint8_t, Magic.size()> magic{};
    std::uint64_t mode = 0, files = 0, size = 0;
    if (!channel.read(magic) || magic != Magic || !channel.readNumber<1>(mode) || !channel.readNumber<1>(files) ||
        !channel.readNumber<8>(size) || !files || files > MaxBatchFiles || !size || size > MaxBatchBytes)
        return "Ungültiges Transferformat.";
    if (mode != static_cast<unsigned>(mmc)) return "Quell- und Ziel-MMC stimmen nicht überein.";
    if (!fits(size, sdFree())) return "Nicht genug Speicherplatz auf microSD.";

    Secret batch{};
    if (Rng::fill(nullptr, batch.data(), batch.size())) return "Zufallsdienst ist nicht verfügbar.";
    Staging staged(inbox, hex(batch));
    if (!staged.open) return "Transferordner konnte nicht erstellt werden.";
    total = size;
    if (!channel.writeNumber<1>(1)) return "Empfang unterbrochen.";
    auto buffer = std::make_unique<std::array<std::uint8_t, BlockBytes>>();
    std::uint64_t remaining = size;
    for (unsigned i = 0; i < files; ++i) {
        Item item;
        std::uint64_t version = 0;
        if (!channel.readNumber<8>(item.application) || !channel.readNumber<4>(version) ||
            !channel.readNumber<8>(item.bytes) || item.bytes > remaining) return "Ungültiges Transferformat.";
        item.version = static_cast<std::uint32_t>(version);
        if (!valid(item)) return "Ungültiger Spielstand im Transfer.";
        remaining -= item.bytes;
        const auto freeBytes = sdFree();
        const auto path = staged.path(i, ".nbxsav");
        Stream file(std::fopen(path.c_str(), "wb"), std::fclose);
        if (!file) return "Transferdatei konnte nicht geschrieben werden.";
        Sha sha;
        Digest digest{};
        const auto outcome = receiveBody(item.bytes, freeBytes, *buffer,
            [&](auto data) { return channel.read(data); },
            [&](auto data) {
                if (std::fwrite(data.data(), 1, data.size(), file.get()) != data.size()) return false;
                count.fetch_add(data.size(), std::memory_order_relaxed);
                return true;
            }, sha, [&] { return stop.load(); }, &digest);
        if (outcome != BodyResult::Ok) return bodyError(outcome);
        if (std::fflush(file.get()) || fsync(fileno(file.get())) || std::fclose(file.release()))
            return "Transferdatei konnte nicht geschrieben werden.";
        if (R_FAILED(validateSnapshot(item.application, path))) return "Ungültiger Spielstand im Transfer.";
        if (!received(staged.path(i, ".meta").c_str(), item, digest)) return "Transferdatei konnte nicht geschrieben werden.";
    }
    if (stop.load()) return "Transfer abgebrochen.";
    if (!lan.unchanged()) return "Lokales Netzwerk hat sich geändert.";
    if (remaining || !staged.publish()) return "Transfer konnte nicht abgeschlossen werden.";
    completion = Completion::Stored;
    channel.writeNumber<1>(1);
    return "Spielstände geprüft und im Posteingang gespeichert.";
}

} // namespace

std::string PairApproval::address() const {
    const auto value = peer.load();
    return value ? addressText(value) : std::string{};
}

std::vector<std::string> Transport::discover() {
    Lan lan;
    std::vector<std::string> peers;
    if (!lan.sockets) return peers;
    Socket socket(::socket(AF_INET, SOCK_DGRAM, 0));
    const auto source = endpoint(lan.ip, 0);
    const auto broadcast = endpoint(lan.ip | ~lan.mask, Port);
    const sockaddr* from = reinterpret_cast<const sockaddr*>(&source);
    const sockaddr* dest = reinterpret_cast<const sockaddr*>(&broadcast);
    const int allow = 1;
    if (!socket.prepare() || bind(socket.fd, from, sizeof(source)) ||
        setsockopt(socket.fd, SOL_SOCKET, SO_BROADCAST, &allow, sizeof(allow))) return peers;
    const auto deadline = ticksMs() + 2500;
    sendto(socket.fd, Probe.data(), Probe.size(), 0, dest, sizeof(broadcast));
    while (peers.size() < 8 && waitSocket(socket.fd, POLLIN, deadline, stop_)) {
        sockaddr_in peer{};
        socklen_t length = sizeof(peer);
        char value[32]{};
        const auto size = recvfrom(socket.fd, value, sizeof(value), 0, reinterpret_cast<sockaddr*>(&peer), &length);
        if (matches(value, size, Offer) && lan.peer(peer.sin_addr.s_addr)) {
            auto address = addressText(peer.sin_addr.s_addr);
            if (std::ranges::find(peers, address) == peers.end()) peers.push_back(std::move(address));
        }
    }
    return peers;
}

std::string Transport::send(Mmc mmc, const std::string& address, const std::string& code,
                            const std::vector<Outgoing>& files) {
    Lan lan;
    in_addr ip{};
    if (!lan.sockets || inet_pton(AF_INET, address.c_str(), &ip) != 1 || !lan.peer(ip.s_addr))
        return "Ziel liegt nicht im verbundenen lokalen Netzwerk.";
    PairKey key{};
    const auto clear = [](PairKey* value) { mbedtls_platform_zeroize(value->data(), value->size()); };
    std::unique_ptr<PairKey, decltype(clear)> keyGuard(&key, clear);
    if (!decodePairCode(code, key)) return "Gib alle 20 Codezeichen ein. Leerzeichen und Bindestriche sind optional.";
    Rng rng;
    if (!rng.ready) return "Zufallsdienst ist nicht verfügbar.";
    Socket socket(::socket(AF_INET, SOCK_STREAM, 0));
    const auto source = endpoint(lan.ip, 0), target = endpoint(ip.s_addr, Port);
    if (!socket.prepare() || bind(socket.fd, reinterpret_cast<const sockaddr*>(&source), sizeof(source)) ||
        (connect(socket.fd, reinterpret_cast<const sockaddr*>(&target), sizeof(target)) && errno != EINPROGRESS))
        return "Empfangskonsole nicht erreichbar.";
    int error = 0;
    socklen_t length = sizeof(error);
    if (!waitSocket(socket.fd, POLLOUT, ticksMs() + HandshakeMs, stop_) ||
        getsockopt(socket.fd, SOL_SOCKET, SO_ERROR, &error, &length) || error)
        return stop_.load() ? "Transfer abgebrochen." : "Empfangskonsole nicht erreichbar.";
    Channel channel(socket.fd, stop_);
    if (!channel.open(false, key, ticksMs() + HandshakeMs))
        return stop_.load() ? "Transfer abgebrochen." : "Kopplung fehlgeschlagen. Prüfe Code und Version beider Konsolen.";
    if (!approve(channel, lan, approval_, ip.s_addr, stop_, ticksMs() + ApprovalWindowMs))
        return stop_.load() ? "Transfer abgebrochen." : "Kopplung nicht beidseitig bestätigt oder Netzwerk gewechselt.";
    std::uint64_t size = 0, confirmed = 0;
    for (const auto& file : files) {
        if (!valid(file.item) || file.item.bytes > MaxBatchBytes - size) return "Transfer ist zu groß.";
        size += file.item.bytes;
    }
    if (!size || files.size() > MaxBatchFiles) return "Keine Spielstände ausgewählt.";
    total_ = size;
    if (!channel.write(Magic) || !channel.writeNumber<1>(static_cast<unsigned>(mmc)) ||
        !channel.writeNumber<1>(files.size()) || !channel.writeNumber<8>(size) ||
        !channel.readNumber<1>(confirmed) || confirmed != 1)
        return "Empfang konnte nicht gestartet werden. Prüfe den Transferverlauf auf der Empfänger-Switch.";
    auto buffer = std::make_unique<std::array<std::uint8_t, BlockBytes>>();
    for (const auto& file : files) {
        Stream input(std::fopen(file.path.c_str(), "rb"), std::fclose);
        if (!input || !channel.writeNumber<8>(file.item.application) ||
            !channel.writeNumber<4>(file.item.version) || !channel.writeNumber<8>(file.item.bytes))
            return "Senden unterbrochen.";
        Sha sha;
        for (auto remaining = file.item.bytes; remaining;) {
            const auto block = static_cast<std::size_t>(std::min<std::uint64_t>(remaining, buffer->size()));
            if (std::fread(buffer->data(), 1, block, input.get()) != block ||
                !channel.write({buffer->data(), block}))
                return stop_.load() ? "Transfer abgebrochen." : "Senden unterbrochen.";
            sha.update({buffer->data(), block});
            count_.fetch_add(block, std::memory_order_relaxed);
            remaining -= block;
        }
        if (!channel.write(sha.finish())) return "Senden unterbrochen.";
    }
    if (channel.readNumber<1>(confirmed) && confirmed == 1) {
        completion_ = Completion::Confirmed;
        return "Empfang und Prüfsummen bestätigt.";
    }
    completion_ = Completion::ReceiptUnknown;
    return "Empfang nicht bestätigt. Prüfe Posteingang und Transferverlauf auf der Empfänger-Switch.";
}

std::string Transport::receive(Mmc mmc, const std::string& inbox, Ticket& ticket, std::atomic_bool& ready) {
    Lan lan;
    if (!attempts_.allowed(ticksMs())) return "Zu viele Kopplungsversuche. Warte 30 Sekunden.";
    Rng rng;
    if (!lan.sockets) return "Lokales Netzwerk nicht verfügbar.";
    PairKey key{};
    const auto clear = [](PairKey* value) { mbedtls_platform_zeroize(value->data(), value->size()); };
    std::unique_ptr<PairKey, decltype(clear)> keyGuard(&key, clear);
    if (!rng.ready || Rng::fill(nullptr, key.data(), key.size())) return "Zufallsdienst ist nicht verfügbar.";
    for (auto& symbol : key) symbol &= 31;
    Socket tcp(::socket(AF_INET, SOCK_STREAM, 0)), udp(::socket(AF_INET, SOCK_DGRAM, 0));
    const auto local = endpoint(lan.ip, Port), discovery = endpoint(INADDR_ANY, Port);
    if (!tcp.prepare() || bind(tcp.fd, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) || listen(tcp.fd, 2))
        return "Lokaler Empfang konnte nicht gestartet werden.";
    const bool canDiscover = udp.prepare() &&
        bind(udp.fd, reinterpret_cast<const sockaddr*>(&discovery), sizeof(discovery)) == 0;
    ticket.address = addressText(lan.ip);
    for (std::size_t i = 0; i < key.size(); ++i) ticket.code[i] = PairAlphabet[key[i]];
    ready.store(true, std::memory_order_release);
    const auto deadline = ticksMs() + PairingWindowMs;
    auto nextNetworkCheck = ticksMs() + 1000;
    while (!stop_.load() && ticksMs() < deadline) {
        pollfd items[]{ {tcp.fd, POLLIN, 0}, {canDiscover ? udp.fd : -1, POLLIN, 0} };
        const int state = poll(items, 2, 50);
        if (state < 0 && errno != EINTR) return "Lokaler Empfang unterbrochen.";
        if (ticksMs() >= nextNetworkCheck) {
            if (!lan.unchanged()) return "Lokales Netzwerk hat sich geändert.";
            nextNetworkCheck = ticksMs() + 1000;
        }
        if (items[1].revents & POLLIN) {
            sockaddr_in peer{};
            socklen_t length = sizeof(peer);
            char value[32]{};
            const auto size = recvfrom(udp.fd, value, sizeof(value), 0, reinterpret_cast<sockaddr*>(&peer), &length);
            if (matches(value, size, Probe) && lan.peer(peer.sin_addr.s_addr))
                sendto(udp.fd, Offer.data(), Offer.size(), 0, reinterpret_cast<const sockaddr*>(&peer), length);
        }
        if (!(items[0].revents & POLLIN)) continue;
        sockaddr_in peer{};
        socklen_t length = sizeof(peer);
        Socket connection(accept(tcp.fd, reinterpret_cast<sockaddr*>(&peer), &length));
        if (!connection.prepare() || !lan.peer(peer.sin_addr.s_addr)) continue;
        Channel channel(connection.fd, stop_);
        if (channel.open(true, key, deadline)) {
            ready.store(false, std::memory_order_release);
            if (!approve(channel, lan, approval_, peer.sin_addr.s_addr, stop_, deadline))
                return stop_.load() ? "Transfer abgebrochen." : "Kopplung nicht beidseitig bestätigt oder Netzwerk gewechselt.";
            attempts_ = {};
            return receiveBatch(channel, mmc, inbox, count_, total_, stop_, lan, completion_);
        }
        if (!stop_.load() && attempts_.failed(ticksMs()))
            return "Zu viele Kopplungsversuche. Warte 30 Sekunden.";
    }
    return stop_.load() ? "Transfer abgebrochen." : "Kopplungscode abgelaufen. Starte den Empfang erneut.";
}

} // namespace save_transfer
