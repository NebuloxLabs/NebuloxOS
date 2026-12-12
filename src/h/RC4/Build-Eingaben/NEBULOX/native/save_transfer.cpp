#include "save_transfer.hpp"
#include "save_transfer_storage.hpp"
#include "save_transfer_transport.hpp"
#include "sd_paths.hpp"
#include "network_shield.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <mbedtls/platform_util.h>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

namespace save_transfer {
namespace {

constexpr char Root[] = "sdmc:/NEBULOX/save-transfer";
constexpr std::size_t MaxSlots = 2048;
constexpr std::size_t MaxInbox = 512;

Mmc currentMmc() {
    if (R_FAILED(splInitialize())) return Mmc::Unknown;
    u64 value = 0;
    const auto rc = splGetConfig(static_cast<SplConfigItem>(65007), &value);
    splExit();
    if (R_FAILED(rc)) return Mmc::Unknown;
    return value == 0 ? Mmc::Sys : value == 1 ? Mmc::Emu : Mmc::Unknown;
}

std::string modeRoot(Mmc mode) {
    return std::string(Root) + (mode == Mmc::Emu ? "/emummc" : "/sysmmc");
}

std::string resultText(const char* message, Result rc) {
    char code[16]{};
    std::snprintf(code, sizeof(code), "0x%08X", rc);
    return std::string(message) + " (" + code + ")";
}

Result listSaves(std::vector<Slot>& slots) {
    auto rc = accountInitialize(AccountServiceType_System);
    if (R_FAILED(rc)) return rc;
    std::array<AccountUid, ACC_USER_LIST_SIZE> users{};
    std::array<std::string, ACC_USER_LIST_SIZE> names;
    s32 usersRead = 0;
    rc = accountListAllUsers(users.data(), users.size(), &usersRead);
    constexpr auto Invalid = MAKERESULT(Module_Libnx, LibnxError_BadInput);
    if (R_SUCCEEDED(rc) && (usersRead < 0 || usersRead > static_cast<s32>(users.size()))) rc = Invalid;
    for (int i = 0; R_SUCCEEDED(rc) && i < usersRead; ++i) {
        AccountProfile profile{};
        if (R_FAILED(accountGetProfile(&profile, users[i]))) continue;
        AccountProfileBase base{};
        if (R_SUCCEEDED(accountProfileGet(&profile, nullptr, &base)))
            names[i].assign(base.nickname, strnlen(base.nickname, sizeof(base.nickname)));
        accountProfileClose(&profile);
    }
    accountExit();
    if (R_FAILED(rc)) return rc;
    FsSaveDataInfoReader reader{};
    rc = fsOpenSaveDataInfoReader(&reader, FsSaveDataSpaceId_User);
    if (R_FAILED(rc)) return rc;
    std::array<FsSaveDataInfo, 16> batch{};
    while (slots.size() < MaxSlots) {
        s64 count = 0;
        rc = fsSaveDataInfoReaderRead(&reader, batch.data(), batch.size(), &count);
        if (R_FAILED(rc) || count <= 0 || count > static_cast<s64>(batch.size())) {
            if (R_SUCCEEDED(rc) && count != 0) rc = Invalid;
            break;
        }
        for (s64 i = 0; i < count; ++i) {
            const auto& entry = batch[i];
            if (!applicationTitle(entry.application_id) || entry.save_data_type != FsSaveDataType_Account ||
                entry.save_data_space_id != FsSaveDataSpaceId_User || entry.save_data_index != 0 ||
                entry.save_data_rank != FsSaveDataRank_Primary || !accountUidIsValid(&entry.uid)) continue;
            for (int user = 0; user < usersRead; ++user) {
                if (names[user].empty() || std::memcmp(&users[user], &entry.uid, sizeof(AccountUid))) continue;
                slots.push_back({entry.application_id, {entry.save_data_id, entry.uid.uid[0], entry.uid.uid[1]},
                                 "#" + std::to_string(user + 1) + " · " + names[user], entry.size});
                break;
            }
            if (slots.size() == MaxSlots) break;
        }
    }
    fsSaveDataInfoReaderClose(&reader);
    if (slots.size() == MaxSlots) return Invalid;
    std::ranges::sort(slots, {}, &Slot::profile);
    return rc;
}

bool hexadecimal(std::string_view name) {
    return name.size() == 32 &&
        std::ranges::all_of(name, [](char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'); });
}

std::optional<Inbox> inspectInbox(const std::string& directory, unsigned index, bool localBackup) {
    const auto base = directory + "/" + std::to_string(index);
    auto* file = std::fopen((base + ".meta").c_str(), "rb");
    if (!file) return {};
    unsigned long long id = 0, bytes = 0, save = 0, low = 0, high = 0;
    unsigned version = 0;
    char line[160]{};
    const bool read = std::fgets(line, sizeof(line), file) != nullptr;
    const std::string_view record(line);
    const bool stamped = read && !localBackup && record.ends_with(" SHA256\n");
    Digest digest{};
    const bool complete = read && (!stamped || std::fread(digest.data(), 1, digest.size(), file) == digest.size()) &&
        std::fgetc(file) == EOF && !std::ferror(file);
    std::fclose(file);
    if (!complete) return {};
    int end = 0;
    const int matches = localBackup
        ? std::sscanf(line, "%16llx %u %llu %16llx %16llx %16llx%n", &id, &version, &bytes, &save, &low, &high, &end)
        : std::sscanf(line, "%16llx %u %llu%n", &id, &version, &bytes, &end);
    if (matches != (localBackup ? 6 : 3) || end <= 0 ||
        record.substr(static_cast<std::size_t>(end)) != (stamped ? " SHA256\n" : "\n") ||
        (localBackup && (!save || !(low | high)))) return {};
    Item item{id, version, bytes};
    if (!valid(item)) return {};
    const auto path = base + ".nbxsav";
    struct stat info{};
    if (stat(path.c_str(), &info) || !S_ISREG(info.st_mode) || info.st_size <= 0 ||
        static_cast<std::uint64_t>(info.st_size) != bytes) return {};
    Inbox row{item, path, {}, {}};
    if (stamped) row.transferDigest = digest;
    if (localBackup) row.bound = management::SaveKey{save, low, high};
    return row;
}

bool verifyTransferDigest(const Inbox& incoming) {
    if (!incoming.transferDigest) return true; // Legacy archives still pass the existing archive verifier.
    auto* file = std::fopen(incoming.path.c_str(), "rb");
    if (!file) return false;
    auto buffer = std::make_unique<std::array<std::uint8_t, BlockBytes>>();
    Sha256Context sha{};
    sha256ContextCreate(&sha);
    auto remaining = incoming.item.bytes;
    while (remaining) {
        const auto block = static_cast<std::size_t>(std::min<std::uint64_t>(remaining, buffer->size()));
        if (std::fread(buffer->data(), 1, block, file) != block) break;
        sha256ContextUpdate(&sha, buffer->data(), block);
        remaining -= block;
    }
    const bool exact = remaining == 0 && std::fgetc(file) == EOF && !std::ferror(file);
    std::fclose(file);
    Digest actual{};
    sha256ContextGetHash(&sha, actual.data());
    return exact && actual == *incoming.transferDigest;
}

void listInbox(const std::string& root, bool localBackup, std::vector<Inbox>& rows) {
    auto* directory = opendir(root.c_str());
    if (!directory) return;
    while (rows.size() < MaxInbox) {
        const auto* entry = readdir(directory);
        if (!entry) break;
        const std::string_view name(entry->d_name);
        if (!hexadecimal(name)) continue;
        const auto folder = root + "/" + std::string(name);
        for (unsigned i = 0; i < MaxBatchFiles && rows.size() < MaxInbox; ++i) {
            auto row = inspectInbox(folder, i, localBackup);
            if (row) rows.push_back(std::move(*row));
        }
    }
    closedir(directory);
}

void listArchives(const std::string& root, std::vector<Inbox>& rows) {
    listInbox(root + "/inbox", false, rows);
    listInbox(root + "/backups", true, rows);
    std::ranges::reverse(rows);
}

void readHistory(const std::string& path, std::vector<std::string>& history) {
    auto* file = std::fopen(path.c_str(), "rb");
    if (!file) return;
    if (std::fseek(file, 0, SEEK_END) == 0) {
        const auto bytes = std::ftell(file);
        if (bytes >= 0 && std::fseek(file, std::max(0L, bytes - 4096), SEEK_SET) == 0) {
            if (bytes > 4096) while (const int ch = std::fgetc(file)) if (ch == '\n' || ch == EOF) break;
            char line[256]{};
            while (std::fgets(line, sizeof(line), file)) {
                std::string value(line);
                if (value.empty() || value.back() != '\n') continue;
                value.pop_back();
                if (history.size() == 12) history.erase(history.begin());
                history.push_back(std::move(value));
            }
        }
    }
    std::fclose(file);
    std::ranges::reverse(history);
}

void addHistory(const std::string& path, Action action, const std::string& message) {
    const char* name = action == Action::Receive ? "RX" : action == Action::Send ? "TX" :
                       action == Action::Backup ? "BACKUP" : "RESTORE";
    auto* file = std::fopen(path.c_str(), "ab");
    if (!file) return;
    if (std::fseek(file, 0, SEEK_END) == 0) {
        const auto bytes = std::ftell(file);
        if (bytes >= 0 && bytes < 128 * 1024) {
            const auto now = std::time(nullptr);
            std::tm stamp{};
            char date[32]{};
            if (localtime_r(&now, &stamp))
                std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M", &stamp);
            std::fprintf(file, "%s · %s · %s\n", date, name, message.c_str());
        }
    }
    std::fclose(file);
}

std::string newId() {
    std::array<u64, 2> seed{};
    if (R_FAILED(splInitialize())) return {};
    const auto rc = splGetRandomBytes(seed.data(), sizeof(seed));
    splExit();
    if (R_FAILED(rc)) return {};
    char id[33]{};
    std::snprintf(id, sizeof(id), "%016llX%016llX", static_cast<unsigned long long>(seed[0]),
                  static_cast<unsigned long long>(seed[1]));
    return id;
}

class Outbox {
public:
    explicit Outbox(const std::string& root) {
        const auto id = newId();
        if (id.empty()) return;
        directory = root + "/" + id + ".tmp";
        active = mkdir(directory.c_str(), 0777) == 0;
    }
    ~Outbox() {
        if (!active) return;
        for (const auto& file : paths) std::remove(file.c_str());
        rmdir(directory.c_str());
    }
    bool active = false;
    std::string directory;
    std::vector<std::string> paths;
    std::string at(unsigned index, const char* ext) {
        paths.push_back(directory + "/" + std::to_string(index) + ext);
        return paths.back();
    }
    bool publish() {
        if (directory.size() >= FS_MAX_PATH || !directory.ends_with(".tmp")) return false;
        char from[FS_MAX_PATH]{}, to[FS_MAX_PATH]{};
        std::memcpy(from, directory.data() + 5, directory.size() - 5);
        std::memcpy(to, directory.data() + 5, directory.size() - 9);
        auto* sd = fsdevGetDeviceFileSystem("sdmc");
        if (!sd || R_FAILED(fsFsRenameDirectory(sd, from, to))) return false;
        active = false;
        return R_SUCCEEDED(fsFsCommit(sd));
    }
};

bool writeBackupMeta(const std::string& path, const Item& item, const management::SaveKey& key) {
    auto* file = std::fopen(path.c_str(), "wb");
    if (!file) return false;
    const bool ok = std::fprintf(file, "%016llX %u %llu %016llX %016llX %016llX\n",
                      static_cast<unsigned long long>(item.application), item.version,
                      static_cast<unsigned long long>(item.bytes), static_cast<unsigned long long>(key.id),
                      static_cast<unsigned long long>(key.userLow), static_cast<unsigned long long>(key.userHigh)) > 0 &&
                    std::fflush(file) == 0 && fsync(fileno(file)) == 0;
    return std::fclose(file) == 0 && ok;
}

std::string copySelected(const Request& request, Mmc mmc, const std::string& root, Transport& transport,
                         const std::atomic_bool& cancelled) {
    if (request.slots.empty() || request.slots.size() > MaxBatchFiles) return "Keine Spielstände ausgewählt.";
    const bool backup = request.action == Action::Backup;
    const auto path = root + (backup ? "/backups" : "/outbox");
    if (!nebulox::sd::ensureDirectory(path)) return "Transferordner konnte nicht erstellt werden.";
    Outbox staging(path);
    if (!staging.active) return "Transferordner konnte nicht erstellt werden.";
    std::vector<Outgoing> files;
    for (const auto& slot : request.slots) {
        if (cancelled.load()) return "Transfer abgebrochen.";
        Item item{slot.application};
        auto rc = inspectSoftware(slot.application, item.version);
        if (R_FAILED(rc)) return resultText("Installierte Spielversion konnte nicht geprüft werden", rc);
        const auto archive = staging.at(files.size(), ".nbxsav");
        rc = snapshot(slot.application, slot.key, archive, cancelled);
        if (cancelled.load()) return "Transfer abgebrochen.";
        if (R_FAILED(rc)) return resultText("Spielstand konnte nicht kopiert werden", rc);
        struct stat info{};
        if (stat(archive.c_str(), &info) || !S_ISREG(info.st_mode) || info.st_size < 0)
            return "Transferdatei konnte nicht gelesen werden.";
        item.bytes = static_cast<std::uint64_t>(info.st_size);
        if (!valid(item)) return "Ungültiger Spielstand im Transfer.";
        if (backup && !writeBackupMeta(staging.at(files.size(), ".meta"), item, slot.key))
            return "Transferdatei konnte nicht geschrieben werden.";
        files.push_back({item, archive});
    }
    if (cancelled.load()) return "Transfer abgebrochen.";
    if (!backup) return transport.send(mmc, request.address, request.code, files);
    return staging.publish() ? "Spielstand-Backup erstellt." : "Backup konnte nicht abgeschlossen werden.";
}

} // namespace

void Worker::clearSecrets() {
    ticketReady_.store(false, std::memory_order_release);
    mbedtls_platform_zeroize(ticket_.code.data(), ticket_.code.size());
    if (!request_.code.empty()) mbedtls_platform_zeroize(request_.code.data(), request_.code.size());
    request_.code.clear();
}

Worker::~Worker() {
    if (running_) {
        cancel();
        threadWaitForExit(&thread_);
        threadClose(&thread_);
    }
    clearSecrets();
}

bool Worker::start(Request request) {
    if (running_) return false;
    clearSecrets();
    request_ = std::move(request);
    reply_ = {};
    done_ = false;
    cancelled_ = false;
    bytes_ = total_ = 0;
    approval_.peer = 0;
    approval_.confirmed = false;
    approval_.approved = false;
    const auto created = threadCreate(&thread_, run, this, nullptr, 0x28000, 0x2c, -2);
    if (R_FAILED(created)) { clearSecrets(); return false; }
    if (R_FAILED(threadStart(&thread_))) { threadClose(&thread_); clearSecrets(); return false; }
    running_ = true;
    return true;
}

std::optional<Reply> Worker::take() {
    if (!running_ || !done_.load(std::memory_order_acquire)) return {};
    threadWaitForExit(&thread_);
    threadClose(&thread_);
    running_ = false;
    clearSecrets();
    return std::move(reply_);
}

void Worker::run(void* context) {
    auto& self = *static_cast<Worker*>(context);
    auto& report = self.reply_;
    const auto& request = self.request_;
    const auto mmc = currentMmc();
    report.mmc = mmc;
    struct Ready {
        std::atomic_bool& done;
        ~Ready() { done.store(true, std::memory_order_release); }
    } ready{self.done_};
    if (mmc == Mmc::Unknown) {
        report.message = "sysMMC oder emuMMC konnte nicht bestätigt werden.";
        return;
    }
    const auto root = modeRoot(mmc);
    const auto inbox = root + "/inbox";
    const auto history = root + "/history.log";
    Transport transport(self.cancelled_, self.bytes_, self.total_, self.approval_, self.attempts_);
    if (request.action == Action::Discover) {
        report.peers = transport.discover();
        if (report.peers.empty()) report.message = "Keine wartende Empfangskonsole gefunden.";
        return;
    }
    if (request.action == Action::Scan) {
        const auto rc = listSaves(report.slots);
        if (R_FAILED(rc)) {
            report.slots.clear();
            report.message = resultText("Spielstände konnten nicht gelesen werden", rc);
        }
        listArchives(root, report.inbox);
        readHistory(history, report.history);
        return;
    }
    if (!nebulox::sd::ensureDirectory(inbox)) {
        report.message = "Transferordner konnte nicht erstellt werden.";
        return;
    }
    if (request.action == Action::Receive) {
        report.message = transport.receive(mmc, inbox, self.ticket_, self.ticketReady_);
    } else if (request.action == Action::Send || request.action == Action::Backup) {
        report.message = copySelected(request, mmc, root, transport, self.cancelled_);
    } else if (request.action == Action::Import || request.action == Action::Restore) {
        std::vector<Inbox> validRows;
        listArchives(root, validRows);
        const auto match = std::ranges::find(validRows, request.incoming.path, &Inbox::path);
        if (request.slots.size() != 1 || match == validRows.end() ||
            !permittedSlot(match->bound ? &*match->bound : nullptr, request.slots.front().key)) {
            report.message = "Zielprofil oder Spielstand stimmt nicht überein.";
        } else if (!verifyTransferDigest(*match)) {
            report.message = "Empfangenes Archiv hat die erneute SHA-256-Prüfung nicht bestanden.";
        } else {
            const auto& slot = request.slots.front();
            const auto backups = root + "/backups";
            if (!nebulox::sd::ensureDirectory(backups)) {
                report.message = "Sicherheitskopie konnte nicht vorbereitet werden.";
                return;
            }
            Outbox safety(backups);
            if (!safety.active) {
                report.message = "Sicherheitskopie konnte nicht vorbereitet werden.";
            } else {
                bool saved = false;
                const auto safetyPath = safety.at(0, ".nbxsav");
                const auto publish = [&](const Item& item) {
                    saved = writeBackupMeta(safety.at(0, ".meta"), item, slot.key) && safety.publish();
                    return saved;
                };
                const auto rc = importSnapshot(match->item, mmc, currentMmc(), slot.application, slot.key,
                                               match->path, safetyPath, publish);
                report.message = R_SUCCEEDED(rc) ? "Spielstand wiederhergestellt. Sicherheitskopie vorhanden."
                    : resultText(saved ? "Import fehlgeschlagen. Sicherheitskopie vorhanden"
                                       : "Import vor dem Schreiben gestoppt", rc);
            }
        }
    }
    report.completion = transport.completion();
    addHistory(history, request.action, report.message);
    if (request.action == Action::Send || request.action == Action::Receive)
        network_shield::noteTransfer(request.action == Action::Send, self.cancelled_.load());
    listArchives(root, report.inbox);
    readHistory(history, report.history);
}

} // namespace save_transfer
