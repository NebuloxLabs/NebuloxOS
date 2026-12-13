#include "sd_paths.hpp"
#include "support_install_files.hpp"
#include "home_session.hpp"
#include "home_recovery_horizon.hpp"
#include "home_update_format.hpp"
#include "pyro_release_manifest.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string_view>
#include <switch.h>
#include <utility>

namespace support_install {
namespace {

constexpr std::string_view BackupRoot = nebulox::sd::InstallBackupsSuffix;
constexpr std::string_view DisplayRoot = "sdmc:";
constexpr std::uint64_t MaxFileSize = 16ull * 1024 * 1024;
constexpr std::uint64_t MaxTotalSize = 32ull * 1024 * 1024;
constexpr std::size_t IoBlockSize = 16 * 1024;
constexpr Result PathNotFound = MAKERESULT(2, 1);
constexpr Result InvalidIpcMemory = KERNELRESULT(InvalidMemoryState);
constexpr Result InvalidPathBuffer = MAKERESULT(Module_Libnx, LibnxError_BadInput);

// libnx describes every FS path as an input IPC buffer of FS_MAX_PATH bytes.
// A std::string's data is guaranteed readable only through its terminating NUL.
using IpcPath = std::array<char, FS_MAX_PATH>;

bool copyIpcPath(std::string_view path, IpcPath& out) {
    if (path.empty() || path.size() >= out.size() || path.find('\0') != path.npos) return false;
    std::memcpy(out.data(), path.data(), path.size());
    return true;
}

template<auto Function, typename... Args>
Result fsPathCall(FsFileSystem& fs, std::string_view path, Args... args) {
    IpcPath buffer{};
    if (!copyIpcPath(path, buffer)) return InvalidPathBuffer;
    return Function(&fs, buffer.data(), args...);
}

Result renameFile(FsFileSystem& fs, std::string_view oldPath, std::string_view newPath) {
    IpcPath oldBuffer{}, newBuffer{};
    if (!copyIpcPath(oldPath, oldBuffer) || !copyIpcPath(newPath, newBuffer)) return InvalidPathBuffer;
    return fsFsRenameFile(&fs, oldBuffer.data(), newBuffer.data());
}

struct Diagnostics {
    InstallFailure* output;
    const char* phase = "preflight";

    bool fail(const char* operation, const std::string& path, const char* code, Result rc = 0) {
        if (!output->operation) *output = {phase, operation, rc, path, code};
        native_home::logLifecycle("module-install-fs", "phase=%s op=%s rc=0x%08X code=%s path=%s",
                                  phase, operation, rc, code ? code : "-", path.c_str());
        return false;
    }

    bool check(Result rc, const char* operation, const std::string& path) {
        return R_SUCCEEDED(rc) ||
               fail(operation, path, rc == InvalidIpcMemory ? "KERNEL_INVALID_MEMORY_STATE" : nullptr, rc);
    }
};

enum class Kind { Missing, File, Error };

struct Fingerprint {
    Kind kind = Kind::Error;
    std::uint64_t size = 0;
    std::array<u8, 32> digest{};
    bool operator==(const Fingerprint&) const = default;
};

struct File {
    FsFile handle{};
    bool open = false;
    ~File() { if (open) fsFileClose(&handle); }
    bool attach(Diagnostics& diag, FsFileSystem& fs, const std::string& path, u32 mode) {
        open = diag.check(fsPathCall<fsFsOpenFile>(fs, path, mode, &handle), "open", path);
        return open;
    }
};

struct Step {
    const Entry* entry = nullptr;
    Fingerprint original;
    Fingerprint installed;
    bool oldMoved = false;
    bool newPlaced = false;
};

bool validPath(std::string_view path) {
    if (path.empty() || path.size() > 240 || path.back() == '/' ||
        !(path.starts_with("atmosphere/") || path.starts_with("config/") || path.starts_with("switch/"))) return false;
    while (!path.empty()) {
        const auto end = path.find('/');
        const auto name = path.substr(0, end);
        if (name.empty() || name == "." || name == ".." || name.back() == '.' ||
            !std::ranges::all_of(name, [](char ch) {
                return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                       (ch >= '0' && ch <= '9') || ch == '.' || ch == '-' || ch == '_';
            })) return false;
        if (end == path.npos) break;
        path.remove_prefix(end + 1);
    }
    return true;
}

std::string lowerAscii(std::string text) {
    for (char& ch : text) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + 'a' - 'A');
    return text;
}


Kind pathKind(Diagnostics& diag, FsFileSystem& fs, const std::string& path) {
    FsDirEntryType type{};
    const Result rc = fsPathCall<fsFsGetEntryType>(fs, path, &type);
    if (R_SUCCEEDED(rc)) {
        if (type == FsDirEntryType_File) return Kind::File;
        diag.fail("entry-type", path, "NBX_PATH_TYPE");
    } else {
        if (R_VALUE(rc) == PathNotFound) return Kind::Missing;
        diag.check(rc, "entry-type", path);
    }
    return Kind::Error;
}

bool makeParents(Diagnostics& diag, FsFileSystem& fs, const std::string& path, bool create = true,
                 std::vector<std::string>* created = nullptr) {
    for (auto end = path.find('/', 1); end != path.npos; end = path.find('/', end + 1)) {
        const auto parent = path.substr(0, end);
        FsDirEntryType type{};
        const Result rc = fsPathCall<fsFsGetEntryType>(fs, parent, &type);
        if (R_SUCCEEDED(rc)) {
            if (type != FsDirEntryType_Dir) return diag.fail("directory-type", parent, "NBX_PATH_TYPE");
            continue;
        }
        if (R_VALUE(rc) != PathNotFound) return diag.check(rc, "directory-type", parent);
        if (!create) return true;
        const Result made = fsPathCall<fsFsCreateDirectory>(fs, parent);
        if (R_SUCCEEDED(made)) {
            if (created) created->push_back(parent);
        } else if (R_FAILED(fsPathCall<fsFsGetEntryType>(fs, parent, &type)) || type != FsDirEntryType_Dir) {
            return diag.check(made, "mkdir", parent);
        }
    }
    return true;
}

Fingerprint fingerprint(Diagnostics& diag, FsFileSystem& fs, const std::string& path) {
    const Kind kind = pathKind(diag, fs, path);
    if (kind != Kind::File) return {kind};
    File file;
    s64 bytes = 0;
    if (!file.attach(diag, fs, path, FsOpenMode_Read) ||
        !diag.check(fsFileGetSize(&file.handle, &bytes), "size", path)) return {};
    if (bytes < 0 || static_cast<u64>(bytes) > MaxFileSize) {
        diag.fail("size", path, "NBX_FILE_SIZE");
        return {};
    }
    std::array<u8, IoBlockSize> buffer;
    Sha256Context ctx{};
    sha256ContextCreate(&ctx);
    for (s64 at = 0; at < bytes;) {
        const auto amount = static_cast<u64>(std::min<s64>(bytes - at, buffer.size()));
        u64 read = 0;
        if (!diag.check(fsFileRead(&file.handle, at, buffer.data(), amount, FsReadOption_None, &read), "read", path))
            return {};
        if (read != amount) {
            diag.fail("read", path, "NBX_SHORT_READ");
            return {};
        }
        sha256ContextUpdate(&ctx, buffer.data(), read);
        at += static_cast<s64>(read);
    }
    Fingerprint result{Kind::File, static_cast<u64>(bytes)};
    sha256ContextGetHash(&ctx, result.digest.data());
    return result;
}

bool verify(Diagnostics& diag, FsFileSystem& fs, const std::string& path, const Fingerprint& expected) {
    const auto actual = fingerprint(diag, fs, path);
    if (actual.kind == Kind::Error) return false;
    return actual == expected || diag.fail("verify", path, "NBX_FILE_CHANGED");
}

Fingerprint fingerprint(const std::vector<std::uint8_t>& bytes) {
    Fingerprint result{Kind::File, bytes.size()};
    Sha256Context ctx{};
    sha256ContextCreate(&ctx);
    if (!bytes.empty()) sha256ContextUpdate(&ctx, bytes.data(), bytes.size());
    sha256ContextGetHash(&ctx, result.digest.data());
    return result;
}

bool createBytes(Diagnostics& diag, FsFileSystem& fs, const std::string& path, const void* data, std::size_t bytes) {
    if (!makeParents(diag, fs, path) ||
        !diag.check(fsPathCall<fsFsCreateFile>(fs, path, bytes, 0), "create-file", path)) return false;
    File file;
    const bool ok = file.attach(diag, fs, path, FsOpenMode_Write) &&
        (!bytes || diag.check(fsFileWrite(&file.handle, 0, data, bytes, FsWriteOption_None), "write", path)) &&
        diag.check(fsFileFlush(&file.handle), "flush", path);
    if (!ok) {
        if (file.open) { fsFileClose(&file.handle); file.open = false; }
        diag.check(fsPathCall<fsFsDeleteFile>(fs, path), "cleanup-file", path);
    }
    return ok;
}

bool createText(Diagnostics& diag, FsFileSystem& fs, const std::string& path, std::string_view message) {
    return createBytes(diag, fs, path, message.data(), message.size());
}

bool backupFile(Diagnostics& diag, FsFileSystem& fs, const std::string& original, const std::string& backup,
                const Fingerprint& expected) {
    if (!makeParents(diag, fs, backup)) return false;
    {
        File source, dest;
        if (!source.attach(diag, fs, original, FsOpenMode_Read) ||
            !diag.check(fsPathCall<fsFsCreateFile>(fs, backup, expected.size, 0), "create-backup", backup) ||
            !dest.attach(diag, fs, backup, FsOpenMode_Write)) return false;
        std::array<u8, IoBlockSize> buffer;
        for (u64 at = 0; at < expected.size;) {
            const auto amount = std::min<u64>(expected.size - at, buffer.size());
            u64 read = 0;
            if (!diag.check(fsFileRead(&source.handle, at, buffer.data(), amount, FsReadOption_None, &read), "read-backup", original))
                return false;
            if (read != amount) return diag.fail("read-backup", original, "NBX_SHORT_READ");
            if (!diag.check(fsFileWrite(&dest.handle, at, buffer.data(), read, FsWriteOption_None), "write-backup", backup))
                return false;
            at += read;
        }
        if (!diag.check(fsFileFlush(&dest.handle), "flush-backup", backup)) return false;
    }
    return verify(diag, fs, backup, expected) && verify(diag, fs, original, expected);
}

std::string hex(const Fingerprint& value) {
    constexpr char Digits[] = "0123456789abcdef";
    std::string text;
    text.reserve(64);
    for (const auto byte : value.digest) {
        text.push_back(Digits[byte >> 4]);
        text.push_back(Digits[byte & 15]);
    }
    return text;
}

std::string recoveryText(const std::vector<Step>& steps, const std::vector<std::string>& directories) {
    std::string text =
        "NEBULOX installation recovery\n\n"
        "COMPLETE.txt confirms the write completed. Treat an incomplete transaction as a failure.\n"
        "Power off the console and use a PC to inspect the SD card first.\n"
        "The target paths below are relative to the SD root. Do not change unrelated files.\n"
        "For BACKUP entries, verify and copy the corresponding file from previous/ back to its SD path.\n"
        "For ADDED entries, remove the installed file only if its SHA-256 matches the NEW hash below.\n"
        "For DIRECTORY entries, remove the directory only if it is empty.\n"
        "If a .pending record remains, remove it only after checking/recovering the listed files.\n"
        "ROLLED-BACK.txt confirms the old files were verified after restoration.\n\n";
    if (steps.back().entry->relative != home_update::Target &&
        steps.back().entry->relative != pyro_assets::PreviewTarget)
        text += "If the module cannot start, move its boot2.flag out of the active title directory first.\n"
                "Restore the prior boot2.flag last after the matching module and patch files.\n\n";
    for (const auto& step : steps) {
        if (step.original.kind == Kind::File)
            text += "BACKUP " + step.entry->relative + " OLD " + hex(step.original);
        else
            text += "ADDED  " + step.entry->relative;
        text += " NEW " + hex(step.installed) + '\n';
    }
    for (const auto& directory : directories) text += "DIRECTORY " + directory.substr(1) + '\n';
    return text;
}

std::string displayPath(std::string_view file) { return std::string(DisplayRoot) + std::string(file); }

struct Transaction {
    Diagnostics& diag;
    FsFileSystem& fs;
    std::string path;
    std::string pending;
    std::vector<Step>& steps;
    const std::vector<Step>& alreadyMatched;
    const std::vector<std::string>& declaredDirectories;
    std::vector<std::string> targetDirs;

    std::string staged(const Step& step) const { return path + "/staged/" + step.entry->relative; }
    std::string previous(const Step& step) const { return path + "/previous/" + step.entry->relative; }
    std::string displaced(const Step& step) const { return path + "/displaced/" + step.entry->relative; }
    static std::string target(const Step& step) { return "/" + step.entry->relative; }


    bool stage() {
        for (const auto& step : steps) {
            diag.phase = "staging";
            const auto stagedPath = staged(step);
            if (!createBytes(diag, fs, stagedPath, step.entry->data.data(), step.entry->data.size()) ||
                !verify(diag, fs, stagedPath, step.installed)) return false;
            diag.phase = "backup";
            if (step.original.kind == Kind::File &&
                (!backupFile(diag, fs, target(step), previous(step), step.original) ||
                 !makeParents(diag, fs, displaced(step)))) return false;
        }
        diag.phase = "backup";
        const auto manifest = path + "/RECOVERY.txt";
        const auto recovery = recoveryText(steps, declaredDirectories);
        return createText(diag, fs, manifest, recovery) &&
               verify(diag, fs, manifest, fingerprint({recovery.begin(), recovery.end()})) &&
               diag.check(fsFsCommit(&fs), "commit-stage", path);
    }

    bool moveOld(Step& step) const {
        const auto name = target(step);
        if (!verify(diag, fs, name, step.original)) return false;
        if (step.original.kind == Kind::Missing) return true;
        const auto saved = displaced(step);
        if (!diag.check(renameFile(fs, name, saved), "move-old", name)) return false;
        step.oldMoved = true;
        return verify(diag, fs, saved, step.original);
    }

    bool publish(Step& step) {
        const auto name = target(step);
        if (!verify(diag, fs, name, Fingerprint{Kind::Missing}) ||
            !verify(diag, fs, staged(step), step.installed) ||
            !makeParents(diag, fs, name, true, &targetDirs) ||
            !diag.check(renameFile(fs, staged(step), name), "publish", name)) return false;
        step.newPlaced = true;
        return verify(diag, fs, name, step.installed);
    }

    bool removeNew(const Step& step) const {
        if (!step.newPlaced) return true;
        const auto name = target(step);
        return verify(diag, fs, name, step.installed) &&
               diag.check(fsPathCall<fsFsDeleteFile>(fs, name), "rollback-delete", name);
    }

    bool restoreOld(const Step& step) const {
        if (!step.oldMoved) return true;
        const auto name = target(step);
        const auto saved = displaced(step);
        if (!verify(diag, fs, saved, step.original) || !verify(diag, fs, name, Fingerprint{Kind::Missing}))
            return false;
        return diag.check(renameFile(fs, saved, name), "restore", name) &&
               verify(diag, fs, name, step.original);
    }

    bool apply(bool homeUpdate) {
        Step& activation = steps.back();
        diag.phase = "deactivate";
        if (!homeUpdate && (!moveOld(activation) || !diag.check(fsFsCommit(&fs), "commit-deactivate", path))) return false;
        diag.phase = "publish";
        for (auto it = steps.begin(); it != steps.end() - 1; ++it) {
            if (!moveOld(*it) || !publish(*it)) return false;
        }
        for (const auto& directory : declaredDirectories)
            if (!makeParents(diag, fs, directory + '/', true, &targetDirs)) return false;
        if (!std::ranges::all_of(alreadyMatched, [&](const Step& step) {
                return verify(diag, fs, target(step), step.installed);
            }) || !diag.check(fsFsCommit(&fs), "commit-files", path)) return false;
        diag.phase = "activate";
        // For HOME, keep the old executable live until the resources are durable.
        // Horizon rename rejects an existing destination, so rollback is journaled before this swap.
        if ((homeUpdate && !moveOld(activation)) || !publish(activation)) return false;
        return std::ranges::all_of(steps, [&](const Step& step) {
            return verify(diag, fs, target(step), step.installed);
        }) && diag.check(fsFsCommit(&fs), "commit-activation", path);
    }

    bool rollback(bool homeUpdate) const {
        const Step& activation = steps.back();
        bool ok = removeNew(activation);
        if (homeUpdate && ok) ok = restoreOld(activation);
        for (auto it = steps.rbegin() + 1; it != steps.rend(); ++it) {
            const bool cleared = removeNew(*it);
            ok = (cleared && restoreOld(*it)) && ok;
        }
        for (auto it = targetDirs.rbegin(); it != targetDirs.rend(); ++it) {
            const Result rc = fsPathCall<fsFsDeleteDirectory>(fs, *it);
            if (R_VALUE(rc) != PathNotFound) ok = diag.check(rc, "rollback-rmdir", *it) && ok;
        }
        if (!homeUpdate && ok) ok = restoreOld(activation);
        for (const auto& step : steps) ok = verify(diag, fs, target(step), step.original) && ok;
        return diag.check(fsFsCommit(&fs), "commit-rollback", path) && ok;
    }

    bool releasePending() const {
        return diag.check(fsPathCall<fsFsDeleteFile>(fs, pending), "remove-lock", pending) &&
               diag.check(fsFsCommit(&fs), "commit-unlock", path);
    }
};

std::mutex homeRecoveryMutex;

template<class Operation>
home_recovery::Report homeStorage(Operation run) {
    std::lock_guard lock(homeRecoveryMutex);
    auto* sd = fsdevGetDeviceFileSystem("sdmc");
    if (!sd) return {home_recovery::Status::Manual, "sd-not-mounted"};
    home_recovery::HorizonStorage storage(*sd);
    auto result = run(storage);
    native_home::logLifecycle("home-recovery", "state=%u reason=%s transaction=%s",
                              static_cast<unsigned>(result.status), result.reason, result.transaction.c_str());
    return result;
}

} // namespace

home_recovery::Report installHome(std::span<const std::uint8_t> home, std::span<const std::uint8_t> signedHeader,
                                  std::string_view basis, std::string_view target,
                                  const home_recovery::Digest& npdm, const home_recovery::Digest& romfs) {
    return homeStorage([&](auto& storage) { return home_recovery::install(storage, home, signedHeader, basis, target, npdm, romfs); });
}
home_recovery::Report inspectHomeRecovery() { return homeStorage(home_recovery::inspect); }
home_recovery::Report startHomeRecovery() { return homeStorage(home_recovery::startup); }
home_recovery::Report confirmHomeRecovery(std::string_view trial) {
    return homeStorage([&](auto& storage) { return home_recovery::confirm(storage, trial); });
}

CommitResult installFiles(Module module, const std::vector<Entry>& entries, std::atomic_uint* progress) {
    const char* slug = nullptr;
    std::string expectedActivation;
    const bool resources = module == Module::PyroResources;
    const bool homeUpdate = resources;
    const auto advance = [&](unsigned percent) {
        if (progress) progress->store(percent, std::memory_order_relaxed);
    };
    switch (module) {
        case Module::Clock:
            slug = "sys-clk";
            expectedActivation = "atmosphere/contents/00ff0000636c6bff/flags/boot2.flag";
            break;
        case Module::Mission:
            slug = "missioncontrol";
            expectedActivation = "atmosphere/contents/010000000000bd00/flags/boot2.flag";
            break;
        case Module::PyroResources:
            slug = "pyro-assets";
            expectedActivation = pyro_assets::PreviewTarget;
            break;
        case Module::HomeUpdate:
            return {}; // Native HOME must use installHome and its persistent journal.
    }

    CommitResult result;
    Diagnostics diag{&result.failure};
    if (!slug || entries.empty() || entries.size() > 128) {
        diag.fail("validate-plan", {}, "NBX_INVALID_PLAN");
        return result;
    }
    if (resources) {
        const auto isAsset = [](const Entry& entry, const char* path, bool activate) {
            return entry.relative == path && !entry.directory && entry.activation == activate && !entry.preserveExisting &&
                   entry.data.size() <= pyro_assets::MaxImage && home_update::jpeg(entry.data);
        };
        if (entries.size() != 3 ||
            !isAsset(entries[0], pyro_assets::WallpaperTarget, false) ||
            !isAsset(entries[1], pyro_assets::PreviewTarget, resources)) {
            diag.fail("validate-home-update-resources", {}, "NBX_INVALID_PLAN");
            return result;
        }
    }
    if (resources) {
        const auto& receipt = entries[2];
        if (receipt.relative != pyro_assets::ReceiptTarget || receipt.directory || receipt.activation ||
            receipt.preserveExisting || !std::ranges::equal(receipt.data, home_update::PyroReleaseManifest)) {
            diag.fail("validate-resource-receipt", receipt.relative, "NBX_INVALID_PLAN");
            return result;
        }
    }
    auto* sd = fsdevGetDeviceFileSystem("sdmc");
    if (!sd) {
        diag.fail("sdmc", {}, "NBX_SD_NOT_MOUNTED");
        return result;
    }
    const std::string pending = std::string(BackupRoot) + "/" + slug + ".pending";
    const auto lock = pathKind(diag, *sd, pending);
    if (lock == Kind::File) {
        result.status = CommitStatus::RecoveryRequired;
        diag.fail("pending", pending, "NBX_PENDING");
        return result;
    }
    if (lock != Kind::Missing) return result;

    std::vector<std::string> seen;
    std::vector<Step> steps;
    std::vector<Step> alreadyMatched;
    std::vector<std::string> declaredDirectories;
    Step activation;
    bool changed = false;
    u64 total = 0;
    std::size_t directories = 0;
    u64 requiredBytes = 1024 * 1024; // Recovery records and FAT allocation/metadata margin.
    for (const auto& entry : entries) {
        if ((!homeUpdate && !validPath(entry.relative)) || entry.data.size() > MaxFileSize ||
            entry.data.size() > MaxTotalSize - total) {
            diag.fail("validate-plan", entry.relative, "NBX_INVALID_PLAN");
            return result;
        }
        total += entry.data.size();
        const auto key = lowerAscii(entry.relative);

        if (std::ranges::find(seen, key) != seen.end()) {
            diag.fail("validate-plan", entry.relative, "NBX_DUPLICATE_TARGET");
            return result;
        }
        seen.push_back(key);

        const auto target = "/" + entry.relative;
        if (entry.directory) {
            if (module != Module::Mission || entry.relative != MissionControllerProfilesDirectory ||
                !entry.data.empty() || entry.preserveExisting || entry.activation) {
                diag.fail("validate-plan", entry.relative, "NBX_INVALID_PLAN");
                return result;
            }
            ++directories;
            if (!makeParents(diag, *sd, target, false)) return result;
            FsDirEntryType type{};
            const auto rc = fsPathCall<fsFsGetEntryType>(*sd, target, &type);
            if (R_SUCCEEDED(rc)) {
                if (type != FsDirEntryType_Dir) {
                    diag.fail("directory-type", target, "NBX_PATH_TYPE");
                    return result;
                }
            } else if (R_VALUE(rc) == PathNotFound) {
                declaredDirectories.push_back(target);
                changed = true;
            } else {
                diag.check(rc, "directory-type", target);
                return result;
            }
            continue;
        }
        const bool isActivation = homeUpdate ? entry.relative == expectedActivation : key == expectedActivation;
        if (entry.activation != isActivation ||
            (isActivation && ((!homeUpdate && !entry.data.empty()) || entry.preserveExisting))) {
            diag.fail(homeUpdate ? "validate-home-activation" : "validate-plan", entry.relative, "NBX_INVALID_PLAN");
            return result;
        }
        if (!makeParents(diag, *sd, target, false)) return result;
        const auto original = fingerprint(diag, *sd, target);
        if (original.kind == Kind::Error) return result;
        const auto installed = fingerprint(entry.data);
        Step step{&entry, original, installed};
        const bool same = original == installed;
        if (isActivation) {
            activation = step;
            changed = !same || changed;
        } else if (same) {
            alreadyMatched.push_back(step);
        } else if (!(entry.preserveExisting && original.kind == Kind::File)) {
            steps.push_back(step);
            changed = true;
        }
    }

    if (!activation.entry) {
        diag.fail("validate-plan", expectedActivation, "NBX_INVALID_PLAN");
        return result;
    }
    native_home::logLifecycle("module-install-preflight", "files=%zu dirs=%zu payload=%llu changes=%zu new-dirs=%zu",
                              entries.size() - directories, directories,
                              static_cast<unsigned long long>(total), steps.size() + (changed ? 1 : 0),
                              declaredDirectories.size());
    if (!changed) {
        advance(100);
        result.status = CommitStatus::AlreadyPresent;
        return result;
    }
    steps.push_back(activation);
    // FAT uses one allocation unit per nonempty file at minimum. Round
    // conservatively for the staged copies and durable original snapshots.
    const auto allocated = [](u64 bytes) { return (bytes + 65535) & ~u64{65535}; };
    for (const auto& step : steps)
        requiredBytes += allocated(step.installed.size) + allocated(step.original.size);
    s64 freeBytes = 0;
    if (!diag.check(fsPathCall<fsFsGetFreeSpace>(*sd, "/", &freeBytes), "free-space", "/")) return result;
    native_home::logLifecycle("module-install-space", "free=%lld required=%llu entries=%zu",
                              static_cast<long long>(freeBytes), static_cast<unsigned long long>(requiredBytes), steps.size());
    if (freeBytes < 0 || static_cast<u64>(freeBytes) < requiredBytes) {
        diag.fail("free-space", "/", "NBX_NO_SPACE");
        return result;
    }

    advance(20);
    diag.phase = "backup";
    const std::string path = std::string(BackupRoot) + "/" + slug + '-' + std::to_string(armGetSystemTick());
    if (!makeParents(diag, *sd, path) ||
        !diag.check(fsPathCall<fsFsCreateDirectory>(*sd, path), "create-transaction", path)) return result;
    result.backupDir = displayPath(path);
    Transaction tx{diag, *sd, path, pending, steps, alreadyMatched, declaredDirectories, {}};
    if (!tx.stage()) return result;
    result.backupVerified = true;
    advance(60);

    diag.phase = "journal";
    if (!createText(diag, *sd, pending, result.backupDir + '\n')) {
        diag.output = &result.recoveryFailure;
        if (pathKind(diag, *sd, pending) != Kind::Missing) result.status = CommitStatus::RecoveryRequired;
        return result;
    }
    if (!diag.check(fsFsCommit(sd), "commit-lock", pending)) {
        diag.output = &result.recoveryFailure;
        if (!tx.releasePending()) result.status = CommitStatus::RecoveryRequired;
        return result;
    }

    if (tx.apply(homeUpdate)) {
        advance(90);
        diag.phase = "finalize";
        const bool finished = createText(diag, *sd, path + "/COMPLETE.txt", "All selected files verified.\n") &&
                              diag.check(fsFsCommit(sd), "commit-complete", path);
        if (finished || !homeUpdate) {
            result.status = finished && tx.releasePending() ? CommitStatus::Installed : CommitStatus::RecoveryRequired;
            if (result.status == CommitStatus::Installed) advance(100);
            return result;
        }
    }

    diag.phase = "rollback";
    diag.output = &result.recoveryFailure;
    if (tx.rollback(homeUpdate) && createText(diag, *sd, path + "/ROLLED-BACK.txt", "The previous files were restored.\n") &&
        diag.check(fsFsCommit(sd), "commit-rollback-report", path) && tx.releasePending())
        result.status = CommitStatus::RolledBack;
    else
        result.status = CommitStatus::RecoveryRequired;
    return result;
}

} // namespace support_install
