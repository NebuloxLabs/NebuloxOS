#include "sd_paths.hpp"
#include "game_data.hpp"
#include "save_transfer_storage.hpp"

#include <switch.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

namespace management {
namespace {
constexpr auto Invalid = MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr auto IoFailure = MAKERESULT(Module_Libnx, LibnxError_IoError);
constexpr auto NoApplicationProcess = MAKERESULT(15, 1);
constexpr std::uint64_t ArchiveMagic = 0x013156415358424E;
constexpr std::uint64_t MaxArchiveSize = 0xFFFFFFFF;
constexpr std::uint8_t End = 0, Folder = 1, File = 2;
constexpr unsigned MaxDepth = 24;
constexpr std::string_view SdDevice = "sdmc:";
constexpr std::string_view BackupRoot = nebulox::sd::SaveBackups;
constexpr std::string_view DisabledSuffix = ".nebulox-disabled";

std::string hex(std::uint64_t value) {
    char buffer[17]{};
    std::snprintf(buffer, sizeof(buffer), "%016llX", static_cast<unsigned long long>(value));
    return buffer;
}

std::string saveFolder(std::uint64_t application, const SaveKey& key) {
    return std::string(BackupRoot) + "/" + hex(application) + "/" +
           hex(key.userHigh) + hex(key.userLow) + "/" + hex(key.id);
}

std::string failure(const char* operation, Result rc) {
    char code[16]{};
    std::snprintf(code, sizeof(code), "0x%08X", rc);
    return std::string(operation) + " (" + code + ").";
}

struct SaveFileSystem {
    FsFileSystem handle{};
    ~SaveFileSystem() { if (serviceIsActive(&handle.s)) fsFsClose(&handle); }
};

struct Directory {
    FsDir handle{};
    ~Directory() { if (serviceIsActive(&handle.s)) fsDirClose(&handle); }
};

struct SaveFile {
    FsFile handle{};
    ~SaveFile() { if (serviceIsActive(&handle.s)) fsFileClose(&handle); }
};

using Stream = std::unique_ptr<std::FILE, decltype(&std::fclose)>;
using Buffer = std::array<char, 0x8000>;
using Digest = std::array<std::uint8_t, 32>;

class Archive {
public:
    Archive(std::FILE* stream, bool writing, const std::atomic_bool* cancelled = nullptr)
        : stream_(stream), writing_(writing), cancelled_(cancelled) {
        sha256ContextCreate(&sha_);
    }

    bool transfer(void* data, std::size_t size) {
        if ((cancelled_ && cancelled_->load()) || size > MaxArchiveSize - Digest{}.size() - processed_) return false;
        const auto count = writing_ ? std::fwrite(data, 1, size, stream_)
                                    : std::fread(data, 1, size, stream_);
        if (count != size) return false;
        sha256ContextUpdate(&sha_, data, size);
        processed_ += size;
        return true;
    }

    template<class Value> bool value(Value& number) { return transfer(&number, sizeof(number)); }

    bool finish() {
        Digest digest{};
        sha256ContextGetHash(&sha_, digest.data());
        if (writing_) return std::fwrite(digest.data(), 1, digest.size(), stream_) == digest.size();
        Digest saved{};
        return std::fread(saved.data(), 1, saved.size(), stream_) == saved.size() &&
            digest == saved && std::fgetc(stream_) == EOF && !std::ferror(stream_);
    }

private:
    std::FILE* stream_;
    bool writing_;
    const std::atomic_bool* cancelled_;
    Sha256Context sha_{};
    std::uint64_t processed_ = 0;
};

auto archiveHeader(std::uint64_t application, const SaveKey& key) {
    return std::array<std::uint64_t, 5>{ArchiveMagic, application, key.id, key.userLow, key.userHigh};
}

bool validPath(std::string_view path) {
    if (path.size() < 2 || path.size() >= FS_MAX_PATH || path.front() != '/') return false;
    unsigned depth = 0;
    for (std::size_t i = 1; i <= path.size();) {
        const auto slash = path.find('/', i);
        const auto component = path.substr(i, slash == path.npos ? path.npos : slash - i);
        if (++depth > MaxDepth || component.empty() || component == "." || component == ".." ||
            std::any_of(component.begin(), component.end(), [](unsigned char ch) {
                return ch < 0x20 || ch == ':' || ch == '\\';
            })) return false;
        if (slash == path.npos) return true;
        i = slash + 1;
    }
    return false;
}


using SavePath = std::array<char, FS_MAX_PATH>;

SavePath ipcSavePath(std::string_view path) {
    SavePath buffer{};
    if (path.size() < buffer.size()) std::copy(path.begin(), path.end(), buffer.begin());
    return buffer;
}

Result copyToArchive(FsFileSystem& fs, const std::string& path, Archive& archive, Buffer& buffer) {
    Directory directory;
    Result rc = fsFsOpenDirectory(&fs, ipcSavePath(path).data(), FsDirOpenMode_ReadDirs | FsDirOpenMode_ReadFiles,
                                  &directory.handle);
    if (R_FAILED(rc)) return rc;
    for (;;) {
        FsDirectoryEntry entry{};
        s64 count = 0;
        rc = fsDirRead(&directory.handle, &count, 1, &entry);
        if (R_FAILED(rc) || !count) return rc;
        const auto nameLength = strnlen(entry.name, sizeof(entry.name));
        if (count != 1 || nameLength == sizeof(entry.name) || std::memchr(entry.name, '/', nameLength))
            return Invalid;
        auto child = (path == "/" ? path : path + "/") + std::string(entry.name, nameLength);
        if (!validPath(child)) return Invalid;
        const bool isFolder = entry.type == FsDirEntryType_Dir;
        if (!isFolder && (entry.type != FsDirEntryType_File || entry.file_size < 0)) return Invalid;
        std::uint8_t tag = isFolder ? Folder : File;
        auto length = static_cast<std::uint16_t>(child.size());
        if (!archive.value(tag) || !archive.value(length) || !archive.transfer(child.data(), child.size()))
            return IoFailure;
        if (isFolder) {
            rc = copyToArchive(fs, child, archive, buffer);
            if (R_FAILED(rc)) return rc;
            continue;
        }
        SaveFile source;
        rc = fsFsOpenFile(&fs, ipcSavePath(child).data(), FsOpenMode_Read, &source.handle);
        if (R_FAILED(rc)) return rc;
        s64 size = 0;
        rc = fsFileGetSize(&source.handle, &size);
        if (R_FAILED(rc)) return rc;
        if (size != entry.file_size || !archive.value(size)) return IoFailure;
        for (s64 offset = 0; offset < size;) {
            const auto chunk = static_cast<std::size_t>(std::min<s64>(buffer.size(), size - offset));
            u64 countRead = 0;
            rc = fsFileRead(&source.handle, offset, buffer.data(), chunk, FsReadOption_None, &countRead);
            if (R_FAILED(rc)) return rc;
            if (countRead != chunk || !archive.transfer(buffer.data(), chunk)) return IoFailure;
            offset += chunk;
        }
    }
}

Result readArchive(std::FILE* stream, std::uint64_t application, const SaveKey& key, Buffer& buffer,
                   FsFileSystem* target = nullptr, const std::atomic_bool* cancelled = nullptr) {
    Archive archive(stream, false, cancelled);
    auto header = archiveHeader(application, key);
    if (!archive.value(header) || header != archiveHeader(application, key)) return Invalid;
    for (;;) {
        std::uint8_t tag = End;
        if (!archive.value(tag)) return IoFailure;
        if (tag == End) return archive.finish() ? 0 : Invalid;
        std::uint16_t length = 0;
        if ((tag != Folder && tag != File) || !archive.value(length) || length >= FS_MAX_PATH) return Invalid;
        std::string path(length, '\0');
        if (!archive.transfer(path.data(), length) || !validPath(path)) return Invalid;
        if (tag == Folder) {
            if (target) {
                const auto rc = fsFsCreateDirectory(target, ipcSavePath(path).data());
                if (R_FAILED(rc)) return rc;
            }
            continue;
        }
        s64 size = 0;
        if (!archive.value(size) || size < 0 || static_cast<std::uint64_t>(size) > MaxArchiveSize) return Invalid;
        SaveFile file;
        if (target) {
            auto rc = fsFsCreateFile(target, ipcSavePath(path).data(), size, 0);
            if (R_SUCCEEDED(rc)) rc = fsFsOpenFile(target, ipcSavePath(path).data(), FsOpenMode_Write, &file.handle);
            if (R_FAILED(rc)) return rc;
        }
        for (s64 offset = 0; offset < size;) {
            const auto chunk = static_cast<std::size_t>(std::min<s64>(buffer.size(), size - offset));
            if (!archive.transfer(buffer.data(), chunk)) return IoFailure;
            if (target) {
                const auto rc = fsFileWrite(&file.handle, offset, buffer.data(), chunk, FsWriteOption_None);
                if (R_FAILED(rc)) return rc;
            }
            offset += chunk;
        }
        if (target) {
            const auto rc = fsFileFlush(&file.handle);
            if (R_FAILED(rc)) return rc;
        }
    }
}

bool makeDirectories(const std::string& directory) {
    for (auto end = directory.find('/', 6);; end = directory.find('/', end + 1)) {
        const auto parent = directory.substr(0, end);
        if (::mkdir(parent.c_str(), 0777) && errno != EEXIST) return false;
        struct stat info{};
        if (::stat(parent.c_str(), &info) || !S_ISDIR(info.st_mode)) return false;
        if (end == std::string::npos) return true;
    }
}

Result writeArchiveFile(FsFileSystem& fs, std::uint64_t application, const SaveKey& key, Buffer& buffer,
                        const std::string& path, const std::atomic_bool* cancelled = nullptr) {
    if (!path.starts_with("sdmc:/") || path.size() > FS_MAX_PATH - 8) return Invalid;
    const auto pending = path + ".tmp";
    const int fd = ::open(pending.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0666);
    if (fd < 0) return IoFailure;
    Stream output(::fdopen(fd, "wb"), std::fclose);
    Result rc = IoFailure;
    if (output) {
        Archive archive(output.get(), true, cancelled);
        auto header = archiveHeader(application, key);
        std::uint8_t end = End;
        if (archive.value(header)) {
            rc = copyToArchive(fs, "/", archive, buffer);
            if (R_SUCCEEDED(rc) && (!archive.value(end) || !archive.finish() ||
                                    std::fflush(output.get()) || ::fsync(fd))) rc = IoFailure;
        }
        if (std::fclose(output.release()) && R_SUCCEEDED(rc)) rc = IoFailure;
    } else {
        ::close(fd);
    }
    if (R_SUCCEEDED(rc)) {
        Stream verify(std::fopen(pending.c_str(), "rb"), std::fclose);
        rc = verify ? readArchive(verify.get(), application, key, buffer, nullptr, cancelled) : IoFailure;
    }
    if (R_SUCCEEDED(rc)) {
        auto* sd = fsdevGetDeviceFileSystem("sdmc");
        rc = sd ? fsFsRenameFile(sd, ipcSavePath(std::string_view(pending).substr(SdDevice.size())).data(),
                                 ipcSavePath(std::string_view(path).substr(SdDevice.size())).data()) : IoFailure;
    }
    if (R_FAILED(rc)) std::remove(pending.c_str());
    return rc;
}


Result writeBackup(FsFileSystem& fs, std::uint64_t application, const SaveKey& key, Buffer& buffer, bool safety) {
    const auto folder = saveFolder(application, key);
    if (!makeDirectories(folder)) return IoFailure;
    const auto path = folder + "/" + (safety ? "before-" : "save-") +
                      hex(static_cast<std::uint64_t>(std::time(nullptr))) + "-" + hex(armGetSystemTick()) + ".nbxsav";
    return writeArchiveFile(fs, application, key, buffer, path);
}

Result validateSelectedSave(std::uint64_t application, const SaveKey& key, FsSaveDataAttribute& attribute) {
    FsSaveDataFilter filter{};
    filter.filter_by_application_id = true;
    filter.filter_by_user_id = true;
    filter.filter_by_save_data_type = true;
    filter.attr.application_id = application;
    filter.attr.uid = {{key.userLow, key.userHigh}};
    filter.attr.save_data_type = FsSaveDataType_Account;
    FsSaveDataInfoReader reader{};
    auto rc = fsOpenSaveDataInfoReaderWithFilter(&reader, FsSaveDataSpaceId_User, &filter);
    if (R_FAILED(rc)) return rc;
    FsSaveDataInfo entry{};
    s64 count = 0;
    rc = fsSaveDataInfoReaderRead(&reader, &entry, 1, &count);
    fsSaveDataInfoReaderClose(&reader);
    if (R_FAILED(rc)) return rc;
    if (count != 1 || entry.save_data_id != key.id || entry.application_id != application ||
        entry.uid.uid[0] != key.userLow || entry.uid.uid[1] != key.userHigh ||
        entry.save_data_type != FsSaveDataType_Account || entry.save_data_space_id != FsSaveDataSpaceId_User ||
        entry.save_data_rank != FsSaveDataRank_Primary || entry.save_data_index != 0) return Invalid;
    attribute = filter.attr;
    return 0;
}

Result openSelectedSave(SaveFileSystem& fs, std::uint64_t application, const SaveKey& key, bool writable) {
    FsSaveDataAttribute attribute{};
    const auto rc = validateSelectedSave(application, key, attribute);
    if (R_FAILED(rc)) return rc;
    return writable ? fsOpenSaveDataFileSystem(&fs.handle, FsSaveDataSpaceId_User, &attribute)
                    : fsOpenReadOnlySaveDataFileSystem(&fs.handle, FsSaveDataSpaceId_User, &attribute);
}

bool validBackupName(std::string_view name, std::string_view prefix) {
    if (!name.starts_with(prefix) || !name.ends_with(".nbxsav")) return false;
    const auto stamp = name.substr(prefix.size(), name.size() - prefix.size() - 7);
    return stamp.size() == 33 && stamp[16] == '-' &&
           std::all_of(stamp.begin(), stamp.end(), [](char ch) {
               return (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F') || ch == '-';
           });
}

std::string changeSave(const DataRequest& request) {
    if (!request.save) return "Spielstand fehlt.";
    const auto& key = *request.save;
    const bool restore = request.operation != DataOperation::Backup;
    SaveFileSystem fs;
    auto rc = openSelectedSave(fs, request.application, key, restore);
    if (R_FAILED(rc)) return failure("Spielstand öffnen fehlgeschlagen", rc);
    auto buffer = std::make_unique<Buffer>();
    if (!restore) {
        rc = writeBackup(fs.handle, request.application, key, *buffer, false);
        return R_SUCCEEDED(rc) ? "Spielstand-Backup erstellt." : failure("Backup fehlgeschlagen", rc);
    }

    const auto prefix = request.operation == DataOperation::Restore ? "save-" : "before-";
    if (!validBackupName(request.archive, prefix)) return "Für diesen Spielstand ist kein passendes Backup vorhanden.";
    const auto path = saveFolder(request.application, key) + "/" + request.archive;
    Stream input(std::fopen(path.c_str(), "rb"), std::fclose);
    rc = input ? readArchive(input.get(), request.application, key, *buffer) : IoFailure;
    if (R_FAILED(rc) || std::fseek(input.get(), 0, SEEK_SET))
        return failure("Backup beschädigt oder nicht lesbar", R_FAILED(rc) ? rc : IoFailure);

    rc = writeBackup(fs.handle, request.application, key, *buffer, true);
    if (R_FAILED(rc)) return failure("Wiederherstellung abgebrochen. Sicherheitskopie fehlgeschlagen", rc);
    // SaveData is journaled. Only commit after the complete replacement and the second archive check.
    rc = fsFsCleanDirectoryRecursively(&fs.handle, ipcSavePath("/").data());
    if (R_SUCCEEDED(rc)) rc = readArchive(input.get(), request.application, key, *buffer, &fs.handle);
    if (R_SUCCEEDED(rc)) rc = fsFsCommit(&fs.handle);
    return R_SUCCEEDED(rc) ? "Spielstand wiederhergestellt. Sicherheitskopie vorhanden."
                          : failure("Wiederherstellung fehlgeschlagen. Sicherheitskopie vorhanden", rc);
}

std::string modPath(std::uint64_t application, ModKind kind, std::string_view root) {
    return std::string(root) + "/atmosphere/contents/" + hex(application) + "/" + modName(kind);
}

bool modIsFile(ModKind kind) { return kind == ModKind::RomFsImage || kind == ModKind::ExeFsPackage; }

enum class Node { Missing, Expected, Other };
Node modNode(const std::string& path, ModKind kind) {
    struct stat info{};
    if (::stat(path.c_str(), &info)) return errno == ENOENT ? Node::Missing : Node::Other;
    const bool expected = modIsFile(kind) ? S_ISREG(info.st_mode) : S_ISDIR(info.st_mode);
    return expected ? Node::Expected : Node::Other;
}

std::string changeMod(const DataRequest& request) {
    if (!request.mod) return "Mod fehlt.";
    const auto [kind, expected] = *request.mod;
    const auto state = modState(request.application, kind);
    if (state != expected || (state != ModState::Enabled && state != ModState::Disabled))
        return "Mod-Dateien haben sich geändert. Prüfe die Liste erneut.";
    const auto active = modPath(request.application, kind, "sdmc:");
    const std::string inactive = active + std::string(DisabledSuffix);
    const bool disable = state == ModState::Enabled;
    const auto& from = disable ? active : inactive;
    const auto& to = disable ? inactive : active;
    // Horizon's rename command refuses an existing destination, even if it appeared after the state check.
    auto* sd = fsdevGetDeviceFileSystem("sdmc");
    if (!sd) return "microSD nicht verfügbar.";
    const auto rc = modIsFile(kind) ? fsFsRenameFile(sd, from.c_str() + SdDevice.size(), to.c_str() + SdDevice.size())
                                    : fsFsRenameDirectory(sd, from.c_str() + SdDevice.size(), to.c_str() + SdDevice.size());
    if (R_FAILED(rc)) return failure("Mod konnte nicht umgeschaltet werden", rc);
    return disable ? "Mod deaktiviert. Gilt ab dem nächsten Spielstart."
                   : "Mod aktiviert. Gilt ab dem nächsten Spielstart.";
}
} // namespace

std::uint32_t deleteSelectedSave(std::uint64_t application, const SaveKey& key) {
    if (!application || !key.id || (!key.userLow && !key.userHigh)) return Invalid;
    FsSaveDataAttribute attribute{};
    auto rc = validateSelectedSave(application, key, attribute);
    if (R_FAILED(rc)) return rc;
    rc = pmdmntInitialize();
    if (R_FAILED(rc)) return rc;
    u64 pid{};
    rc = pmdmntGetApplicationProcessId(&pid);
    pmdmntExit();
    if (rc != MAKERESULT(15, 1) && (R_FAILED(rc) || pid)) return R_FAILED(rc) ? rc : Invalid;
    return fsDeleteSaveDataFileSystemBySaveDataSpaceId(FsSaveDataSpaceId_User, key.id);
}

SaveBackups findSaveBackups(std::uint64_t application, const SaveKey& save) {
    SaveBackups backups;
    const auto folder = saveFolder(application, save);
    DIR* directory = ::opendir(folder.c_str());
    if (!directory) return backups;
    while (const auto* entry = ::readdir(directory)) {
        const std::string_view name = entry->d_name;
        std::string* latest = nullptr;
        if (validBackupName(name, "save-")) latest = &backups.manual;
        else if (validBackupName(name, "before-")) latest = &backups.safety;
        if (latest && name > *latest) {
            struct stat info{};
            if (!::stat((folder + "/" + entry->d_name).c_str(), &info) && S_ISREG(info.st_mode))
                latest->assign(name);
        }
    }
    ::closedir(directory);
    return backups;
}

const char* modName(ModKind kind) {
    switch (kind) {
        case ModKind::RomFs: return "romfs";
        case ModKind::RomFsImage: return "romfs.bin";
        case ModKind::ExeFs: return "exefs";
        case ModKind::ExeFsPackage: return "exefs.nsp";
    }
    return "";
}

ModState modState(std::uint64_t application, ModKind kind, std::string_view sdRoot) {
    const auto active = modPath(application, kind, sdRoot);
    const auto on = modNode(active, kind);
    const auto off = modNode(active + std::string(DisabledSuffix), kind);
    if (on == Node::Other || off == Node::Other) return ModState::Unavailable;
    if (on == Node::Expected && off == Node::Expected) return ModState::Conflict;
    if (on == Node::Expected) return ModState::Enabled;
    return off == Node::Expected ? ModState::Disabled : ModState::Missing;
}

std::string changeGameData(const DataRequest& request) {
    if (request.application < 0x0100000000010000ULL || request.application >= 0x0200000000000000ULL)
        return "Dieser Titel unterstützt die gewählte Aktion nicht.";
    u64 pid = 0;
    auto rc = pmdmntInitialize();
    if (R_FAILED(rc)) return failure("Spielprozess konnte nicht geprüft werden", rc);
    rc = pmdmntGetApplicationProcessId(&pid);
    pmdmntExit();
    if (R_SUCCEEDED(rc) && pid) return "Beende zuerst das laufende Spiel.";
    if (R_FAILED(rc) && rc != NoApplicationProcess) return failure("Spielprozess konnte nicht geprüft werden", rc);
    return request.operation == DataOperation::ToggleMod ? changeMod(request) : changeSave(request);
}

namespace transfer_access {

constexpr SaveKey NeutralHeader{};

Result idle() {
    u64 pid = 0;
    auto rc = pmdmntInitialize();
    if (R_FAILED(rc)) return rc;
    rc = pmdmntGetApplicationProcessId(&pid);
    pmdmntExit();
    return rc == NoApplicationProcess || (R_SUCCEEDED(rc) && !pid) ? 0 : R_FAILED(rc) ? rc : Invalid;
}

Result profile(const SaveKey& key) {
    const auto rc = accountInitialize(AccountServiceType_System);
    if (R_FAILED(rc)) return rc;
    AccountProfile account{};
    const auto checked = accountGetProfile(&account, {{key.userLow, key.userHigh}});
    if (R_SUCCEEDED(checked)) accountProfileClose(&account);
    accountExit();
    return checked;
}

Result exportSave(std::uint64_t application, const SaveKey& key, const std::string& path,
                  const std::atomic_bool& cancelled) {
    if (!save_transfer::applicationTitle(application)) return Invalid;
    auto rc = idle();
    if (R_SUCCEEDED(rc)) rc = profile(key);
    SaveFileSystem fs;
    if (R_SUCCEEDED(rc)) rc = openSelectedSave(fs, application, key, false);
    if (R_FAILED(rc)) return rc;
    auto buffer = std::make_unique<Buffer>();
    return writeArchiveFile(fs.handle, application, NeutralHeader, *buffer, path, &cancelled);
}

Result verifySave(std::uint64_t application, const std::string& path) {
    if (!save_transfer::applicationTitle(application)) return Invalid;
    Stream input(std::fopen(path.c_str(), "rb"), std::fclose);
    if (!input) return IoFailure;
    auto buffer = std::make_unique<Buffer>();
    return readArchive(input.get(), application, NeutralHeader, *buffer);
}

Result importSave(const save_transfer::Item& incoming, std::uint64_t application, const SaveKey& key,
                  const std::string& path, const std::string& safetyPath,
                  const std::function<bool(const save_transfer::Item&)>& publishSafety) {
    struct stat info{};
    if (::stat(path.c_str(), &info) || !S_ISREG(info.st_mode) || info.st_size < 0 ||
        static_cast<std::uint64_t>(info.st_size) != incoming.bytes) return Invalid;
    Stream input(std::fopen(path.c_str(), "rb"), std::fclose);
    if (!input) return IoFailure;
    auto buffer = std::make_unique<Buffer>();
    auto rc = readArchive(input.get(), application, NeutralHeader, *buffer);
    if (R_FAILED(rc) || std::fseek(input.get(), 0, SEEK_SET)) return R_FAILED(rc) ? rc : IoFailure;
    rc = idle();
    if (R_SUCCEEDED(rc)) rc = profile(key);
    if (R_FAILED(rc)) return rc;

    SaveFileSystem fs;
    rc = openSelectedSave(fs, application, key, true);
    if (R_FAILED(rc)) return rc;
    FsSaveDataExtraData extra{};
    rc = fsReadSaveDataFileSystemExtraDataBySaveDataSpaceId(&extra, sizeof(extra), FsSaveDataSpaceId_User, key.id);
    if (R_FAILED(rc)) return rc;
    if (extra.data_size <= 0 || static_cast<std::uint64_t>(extra.data_size) < incoming.bytes) return Invalid;

    return save_transfer::restoreChecked([&]() -> Result {
        const auto written = writeArchiveFile(fs.handle, application, NeutralHeader, *buffer, safetyPath);
        if (R_FAILED(written)) return written;
        struct stat saved{};
        if (::stat(safetyPath.c_str(), &saved) || saved.st_size < 0) return IoFailure;
        const save_transfer::Item recovery{application, incoming.version, static_cast<std::uint64_t>(saved.st_size)};
        return save_transfer::valid(recovery) && publishSafety(recovery) ? idle() : IoFailure;
    }, [&] {
        const auto cleared = fsFsCleanDirectoryRecursively(&fs.handle, ipcSavePath("/").data());
        if (R_FAILED(cleared)) return cleared;
        return readArchive(input.get(), application, NeutralHeader, *buffer, &fs.handle);
    }, [&] { return fsFsCommit(&fs.handle); });
}

} // namespace transfer_access

} // namespace management

namespace save_transfer {

Result inspectSoftware(std::uint64_t application, std::uint32_t& version) {
    constexpr auto Invalid = MAKERESULT(Module_Libnx, LibnxError_BadInput);
    if (!applicationTitle(application)) return Invalid;
    const auto opened = nsInitialize();
    if (R_FAILED(opened)) return opened;
    struct Close { ~Close() { nsExit(); } } close;
    bool base = false;
    version = 0;
    std::array<NsApplicationContentMetaStatus, 32> entries{};
    for (int offset = 0; offset < 2048; offset += entries.size()) {
        s32 count = 0;
        const auto rc = nsListApplicationContentMetaStatus(application, offset, entries.data(), entries.size(), &count);
        if (R_FAILED(rc)) return rc;
        if (count < 0 || count > static_cast<s32>(entries.size())) return Invalid;
        for (int i = 0; i < count; ++i) {
            const auto& entry = entries[i];
            if (entry.storageID != NcmStorageId_GameCard && entry.storageID != NcmStorageId_SdCard &&
                entry.storageID != NcmStorageId_BuiltInUser) continue;
            if (entry.meta_type == NcmContentMetaType_Application && entry.application_id == application) {
                base = true;
                version = std::max(version, entry.version);
            } else if (entry.meta_type == NcmContentMetaType_Patch &&
                       (entry.application_id == application || entry.application_id == (application | 0x800))) {
                version = std::max(version, entry.version);
            }
        }
        if (count < static_cast<s32>(entries.size())) return base ? 0 : Invalid;
    }
    return Invalid;
}

Result snapshot(std::uint64_t application, const management::SaveKey& key, const std::string& path,
                const std::atomic_bool& cancelled) {
    return management::transfer_access::exportSave(application, key, path, cancelled);
}

Result validateSnapshot(std::uint64_t application, const std::string& path) {
    return management::transfer_access::verifySave(application, path);
}

Result importSnapshot(const Item& incoming, Mmc source, Mmc target, std::uint64_t application,
                      const management::SaveKey& key, const std::string& path, const std::string& safetyPath,
                      const std::function<bool(const Item&)>& publishSafety) {
    std::uint32_t version = 0;
    const auto rc = inspectSoftware(application, version);
    if (R_FAILED(rc)) return rc;
    if (!compatible(incoming, source, target, application, version))
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    return management::transfer_access::importSave(incoming, application, key, path, safetyPath, publishSafety);
}

} // namespace save_transfer
