#include "support_install_plan.hpp"
#include "support_install_files.hpp"
#include "home_session.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <minizip/unzip.h>
#include <string_view>
#include <switch.h>

namespace support_install {
namespace {

constexpr std::size_t MaxZipBytes = 8 * 1024 * 1024;
constexpr std::size_t MaxInflatedBytes = 16 * 1024 * 1024;
constexpr std::size_t MaxEntries = 160;

constexpr std::array<std::string_view, 5> ClockFiles{
    "atmosphere/contents/00FF0000636C6BFF/exefs.nsp",
    "atmosphere/contents/00FF0000636C6BFF/flags/boot2.flag",
    "switch/sys-clk-manager.nro",
    "switch/.overlays/sys-clk-overlay.ovl",
    "config/sys-clk/config.ini.template",
};
constexpr std::array<std::string_view, 5> MissionFiles{
    "atmosphere/contents/010000000000bd00/exefs.nsp",
    "atmosphere/contents/010000000000bd00/flags/boot2.flag",
    "atmosphere/contents/010000000000bd00/mitm.lst",
    "atmosphere/contents/010000000000bd00/toolbox.json",
    "config/MissionControl/missioncontrol.ini.template",
};
constexpr std::array<std::string_view, 3> MissionPatchFolders{
    "atmosphere/exefs_patches/bluetooth_patches/",
    "atmosphere/exefs_patches/btm_patches/",
    "atmosphere/exefs_patches/hid_patches/",
};
constexpr std::array<std::size_t, MissionPatchFolders.size()> MissionPatchCounts{33, 31, 27};

constexpr std::string_view archiveName(Module module) {
    return module == Module::Clock
        ? "sys-clk-2.0.1-21fix.zip" : "MissionControl-0.16.1-master-47e5d82e.zip";
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool matchesDigest(const std::vector<std::uint8_t>& zip, std::string_view expected) {
    std::array<std::uint8_t, 32> digest{};
    if (expected.size() != digest.size() * 2) return false;
    sha256CalculateHash(digest.data(), zip.data(), zip.size());
    for (std::size_t i = 0; i < digest.size(); ++i) {
        const int high = hexDigit(expected[i * 2]);
        const int low = hexDigit(expected[i * 2 + 1]);
        if (high < 0 || low < 0 || high * 16 + low != digest[i]) return false;
    }
    return true;
}

constexpr char MissionSourceZip[] = "MissionControl-0.16.1.zip";

std::string archivePath(const char* name) {
    return std::string(support_download::Directory) + "/" + name;
}

PlanStatus readArchive(Module module, const support_download::Asset& asset, std::vector<std::uint8_t>& bytes,
                       InstallFailure* failure) {
    if (!asset.fileName || !asset.sha256 || archiveName(module) != asset.fileName) return PlanStatus::VerificationFailed;
    auto path = archivePath(asset.fileName);
    std::unique_ptr<std::FILE, decltype(&std::fclose)> archive(std::fopen(path.c_str(), "rb"), std::fclose);
    if (!archive && errno == ENOENT && module == Module::Mission) {
        path = archivePath(MissionSourceZip);
        archive.reset(std::fopen(path.c_str(), "rb"));
    }
    const auto ioError = [&](const char* operation) {
        const int error = errno;
        if (failure) *failure = {"archive-read", operation, static_cast<std::uint32_t>(error), path,
                                 error ? "errno" : "NBX_SHORT_READ"};
        native_home::logLifecycle("module-archive-io", "operation=%s errno=%d path=%s", operation, error, path.c_str());
        return error;
    };
    if (!archive) return ioError("open") == ENOENT ? PlanStatus::ArchiveMissing : PlanStatus::StorageError;
    if (std::fseek(archive.get(), 0, SEEK_END) != 0) {
        ioError("seek-end");
        return PlanStatus::StorageError;
    }
    const long size = std::ftell(archive.get());
    if (size < 0) {
        ioError("size");
        return PlanStatus::StorageError;
    }
    if (!size || static_cast<std::size_t>(size) > MaxZipBytes) return PlanStatus::VerificationFailed;
    if (std::fseek(archive.get(), 0, SEEK_SET) != 0) {
        ioError("rewind");
        return PlanStatus::StorageError;
    }
    bytes.resize(static_cast<std::size_t>(size));
    errno = 0;
    if (std::fread(bytes.data(), 1, bytes.size(), archive.get()) != bytes.size()) {
        ioError("read");
        return PlanStatus::StorageError;
    }
    if (std::fgetc(archive.get()) != EOF) return PlanStatus::VerificationFailed;
    if (std::ferror(archive.get())) {
        ioError("read-end");
        return PlanStatus::StorageError;
    }
    return PlanStatus::Ready;
}

// minizip opens the exact bytes authenticated above, not a second SD file handle.
struct ZipInput {
    const std::vector<std::uint8_t>& bytes;
    std::size_t offset = 0;
};

voidpf ZCALLBACK openMemory(voidpf opaque, const void*, int mode) {
    if ((mode & ZLIB_FILEFUNC_MODE_READWRITEFILTER) != ZLIB_FILEFUNC_MODE_READ) return nullptr;
    static_cast<ZipInput*>(opaque)->offset = 0;
    return opaque;
}
uLong ZCALLBACK readMemory(voidpf, voidpf stream, void* out, uLong size) {
    auto& input = *static_cast<ZipInput*>(stream);
    const auto count = std::min<std::size_t>(size, input.bytes.size() - input.offset);
    if (count) std::memcpy(out, input.bytes.data() + input.offset, count);
    input.offset += count;
    return static_cast<uLong>(count);
}
uLong ZCALLBACK writeMemory(voidpf, voidpf, const void*, uLong) { return 0; }
ZPOS64_T ZCALLBACK tellMemory(voidpf, voidpf stream) { return static_cast<ZipInput*>(stream)->offset; }
long ZCALLBACK seekMemory(voidpf, voidpf stream, ZPOS64_T offset, int origin) {
    auto& input = *static_cast<ZipInput*>(stream);
    std::size_t base = 0;
    switch (origin) {
        case ZLIB_FILEFUNC_SEEK_CUR: base = input.offset; break;
        case ZLIB_FILEFUNC_SEEK_END: base = input.bytes.size(); break;
        case ZLIB_FILEFUNC_SEEK_SET: break;
        default: return -1;
    }
    if (offset <= input.bytes.size() - base) {
        input.offset = base + static_cast<std::size_t>(offset);
        return 0;
    }
    // A negative relative offset is encoded as the unsigned zlib callback argument.
    if (origin != ZLIB_FILEFUNC_SEEK_SET) {
        const ZPOS64_T distance = ZPOS64_T{0} - offset;
        if (distance && distance <= base) {
            input.offset = base - static_cast<std::size_t>(distance);
            return 0;
        }
    }
    return -1;
}
int ZCALLBACK closeMemory(voidpf, voidpf) { return 0; }
int ZCALLBACK errorMemory(voidpf, voidpf) { return 0; }

struct Zip {
    unzFile handle;
    ~Zip() { if (handle) unzClose(handle); }
};

// Read directory metadata only; unauthenticated entries are never inflated.
bool isMissionSource(unzFile archive) {
    unz_global_info64 global{};
    if (unzGetGlobalInfo64(archive, &global) != UNZ_OK || !global.number_entry ||
        global.number_entry > 2048 || unzGoToFirstFile(archive) != UNZ_OK) return false;
    bool build = false, source = false;
    for (ZPOS64_T index = 0; index < global.number_entry; ++index) {
        std::array<char, 256> name{};
        unz_file_info64 info{};
        if (unzGetCurrentFileInfo64(archive, &info, name.data(), static_cast<uLong>(name.size()),
                                   nullptr, 0, nullptr, 0) != UNZ_OK || info.size_filename >= name.size()) return false;
        std::string_view path(name.data(), info.size_filename);
        if (path == MissionFiles.front()) return false;
        const auto slash = path.find('/');
        if (slash != path.npos && path.starts_with("MissionControl-")) {
            path.remove_prefix(slash + 1);
            build |= path == "Makefile";
            source |= path.starts_with("mc_mitm/source/") && path.ends_with(".cpp");
        }
        if (index + 1 < global.number_entry && unzGoToNextFile(archive) != UNZ_OK) return false;
    }
    return build && source;
}

bool knownDirectory(Module module, std::string_view path) {
    if (module == Module::Mission &&
        (path.substr(0, path.size() - 1) == MissionControllerProfilesDirectory ||
         std::ranges::any_of(MissionPatchFolders, [&](std::string_view folder) { return folder.starts_with(path); })))
        return true;
    const auto& files = module == Module::Clock ? ClockFiles : MissionFiles;
    return std::ranges::any_of(files, [&](std::string_view file) { return file.starts_with(path); });
}

std::size_t missionPatchIndex(std::string_view path) {
    for (std::size_t index = 0; index < MissionPatchFolders.size(); ++index) {
        const auto prefix = MissionPatchFolders[index];
        if (!path.starts_with(prefix)) continue;
        const auto name = path.substr(prefix.size());
        if (name.size() != 44 || !name.ends_with(".ips")) break;
        if (std::ranges::all_of(name.substr(0, 40), [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F');
            })) return index;
        break;
    }
    return MissionPatchFolders.size();
}

bool readEntry(unzFile archive, std::vector<std::uint8_t>& bytes) {
    const int opened = unzOpenCurrentFile(archive);
    if (opened != UNZ_OK) {
        native_home::logLifecycle("module-zip-entry", "open=%d", opened);
        return false;
    }
    std::size_t received = 0;
    while (received < bytes.size()) {
        const auto count = std::min<std::size_t>(64 * 1024, bytes.size() - received);
        const int result = unzReadCurrentFile(archive, bytes.data() + received, static_cast<unsigned>(count));
        if (result <= 0) {
            native_home::logLifecycle("module-zip-entry", "read=%d bytes=%zu expected=%zu", result, received, bytes.size());
            break;
        }
        received += static_cast<std::size_t>(result);
    }
    std::uint8_t extra = 0;
    const int end = received == bytes.size() ? unzReadCurrentFile(archive, &extra, 1) : UNZ_BADZIPFILE;
    const int result = unzCloseCurrentFile(archive);
    if (end != 0 || result != UNZ_OK)
        native_home::logLifecycle("module-zip-entry", "end=%d close=%d", end, result);
    return end == 0 && result == UNZ_OK;
}

PlanStatus loadEntries(Module module, unzFile archive, std::vector<Entry>& plan) {
    unz_global_info64 global{};
    if (unzGetGlobalInfo64(archive, &global) != UNZ_OK || !global.number_entry || global.number_entry > MaxEntries ||
        unzGoToFirstFile(archive) != UNZ_OK) return PlanStatus::ContentRejected;

    const auto& required = module == Module::Clock ? ClockFiles : MissionFiles;
    std::array<bool, ClockFiles.size()> seen{};
    std::array<std::size_t, MissionPatchFolders.size()> patchCounts{};
    std::size_t inflated = 0;
    std::vector<Entry> staged;
    staged.reserve(static_cast<std::size_t>(global.number_entry));
    for (ZPOS64_T index = 0; index < global.number_entry; ++index) {
        std::array<char, 256> name{};
        unz_file_info64 info{};
        if (unzGetCurrentFileInfo64(archive, &info, name.data(), static_cast<uLong>(name.size()),
                                  nullptr, 0, nullptr, 0) != UNZ_OK ||
            !info.size_filename || info.size_filename >= name.size() || (info.flag & 1) ||
            (info.compression_method != 0 && info.compression_method != Z_DEFLATED))
            return PlanStatus::ContentRejected;
        const std::string_view path(name.data(), info.size_filename);
        const auto type = (info.external_fa >> 16) & 0170000;
        if (path.find('\0') != std::string_view::npos) return PlanStatus::ContentRejected;
        if (path.ends_with('/')) {
            if (info.uncompressed_size || (type && type != 0040000) || !knownDirectory(module, path))
                return PlanStatus::ContentRejected;
            const auto directory = path.substr(0, path.size() - 1);
            // All other explicit directories are parents of required files.
            if (module == Module::Mission && directory == MissionControllerProfilesDirectory)
                staged.push_back({std::string(directory), {}, false, false, true});
        } else {
            if (type && type != 0100000) return PlanStatus::ContentRejected;
            const auto item = std::ranges::find(required, path);
            const auto patch = module == Module::Mission ? missionPatchIndex(path) : MissionPatchFolders.size();
            const bool documentation = module == Module::Clock &&
                (path == "README.md" || path == "LICENSE" || path == "LICENSE.md");
            if (item == required.end() && patch == MissionPatchFolders.size() && !documentation)
                return PlanStatus::ContentRejected;
            if (!documentation) {
                if (std::ranges::any_of(staged, [&](const Entry& entry) { return entry.relative == path; }))
                    return PlanStatus::ContentRejected;
                if (item != required.end()) seen[static_cast<std::size_t>(item - required.begin())] = true;
                if (patch != MissionPatchFolders.size()) ++patchCounts[patch];
                const bool activation = path.ends_with("/boot2.flag");
                if ((!info.uncompressed_size && !activation) || (info.uncompressed_size && activation) ||
                    info.uncompressed_size > MaxZipBytes || info.uncompressed_size > MaxInflatedBytes - inflated)
                    return PlanStatus::ContentRejected;
                inflated += static_cast<std::size_t>(info.uncompressed_size);
                Entry entry{std::string(path), std::vector<std::uint8_t>(static_cast<std::size_t>(info.uncompressed_size)),
                            path.starts_with("config/"), activation};
                if (!readEntry(archive, entry.data)) return PlanStatus::ContentRejected;
                staged.push_back(std::move(entry));
            }
        }
        if (index + 1 < global.number_entry && unzGoToNextFile(archive) != UNZ_OK)
            return PlanStatus::ContentRejected;
    }

    if (std::ranges::find(seen, false) != seen.end() ||
        (module == Module::Mission && patchCounts != MissionPatchCounts)) return PlanStatus::ContentRejected;
    std::ranges::stable_sort(staged, {}, &Entry::activation);
    plan = std::move(staged);
    return PlanStatus::Ready;
}

} // namespace

bool missionArchivePresent(const support_download::Asset& asset) {
    if (!asset.fileName || archiveName(Module::Mission) != asset.fileName) return false;
    for (const auto* name : {asset.fileName, MissionSourceZip}) {
        std::unique_ptr<std::FILE, decltype(&std::fclose)> file(std::fopen(archivePath(name).c_str(), "rb"), std::fclose);
        if (file) return true;
        if (errno != ENOENT) break;
    }
    return false;
}

PlanStatus buildPlan(Module module, const support_download::Asset& asset, std::vector<Entry>& plan,
                     InstallFailure* failure) {
    plan.clear();
    if (module == Module::HomeUpdate || module == Module::PyroResources) return PlanStatus::ContentRejected;
    std::vector<std::uint8_t> bytes;
    const auto status = readArchive(module, asset, bytes, failure);
    if (status != PlanStatus::Ready) return status;
    const bool verified = (!asset.size || asset.size == bytes.size()) && matchesDigest(bytes, asset.sha256);
    if (!verified && module != Module::Mission) return PlanStatus::VerificationFailed;
    ZipInput input{bytes};
    zlib_filefunc64_def functions{openMemory, readMemory, writeMemory, tellMemory, seekMemory,
                                 closeMemory, errorMemory, &input};
    const Zip archive{unzOpen2_64("", &functions)};
    if (!archive.handle) return PlanStatus::ContentRejected;
    if (!verified)
        return isMissionSource(archive.handle) ? PlanStatus::SourceArchive : PlanStatus::VerificationFailed;
    return loadEntries(module, archive.handle, plan);
}

} // namespace support_install
