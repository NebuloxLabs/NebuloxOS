#include "home_recovery_horizon.hpp"

#include <algorithm>
#include <cstring>

namespace home_recovery {
namespace {
constexpr auto NotFound = MAKERESULT(2, 1);
constexpr auto BadPath = MAKERESULT(Module_Libnx, LibnxError_BadInput);
using Path = std::array<char, FS_MAX_PATH>;

bool pathBuffer(std::string_view path, Path& out) {
    if (!path.starts_with('/') || path.size() >= out.size() || path.find('\0') != path.npos) return false;
    std::memcpy(out.data(), path.data(), path.size());
    return true;
}
template<auto Function, class... Args>
Result call(FsFileSystem& fs, std::string_view path, Args... args) {
    Path buffer{};
    if (!pathBuffer(path, buffer)) return BadPath;
    return Function(&fs, buffer.data(), args...);
}
bool parents(FsFileSystem& fs, std::string_view path) {
    for (auto end = path.find('/', 1); end != path.npos; end = path.find('/', end + 1)) {
        const auto parent = path.substr(0, end);
        FsDirEntryType type{};
        const auto rc = call<fsFsGetEntryType>(fs, parent, &type);
        if (R_SUCCEEDED(rc)) {
            if (type != FsDirEntryType_Dir) return false;
        } else if (R_VALUE(rc) != NotFound || R_FAILED(call<fsFsCreateDirectory>(fs, parent))) return false;
    }
    return true;
}
struct File {
    FsFile handle{};
    bool opened = false;
    ~File() { if (opened) fsFileClose(&handle); }
    bool open(FsFileSystem& fs, std::string_view path, u32 mode) {
        opened = R_SUCCEEDED(call<fsFsOpenFile>(fs, path, mode, &handle));
        return opened;
    }
};
Kind input(FsFileSystem& fs, std::string_view path, std::size_t limit, File& file, std::size_t& size) {
    FsDirEntryType type{};
    const auto rc = call<fsFsGetEntryType>(fs, path, &type);
    if (R_FAILED(rc)) return R_VALUE(rc) == NotFound ? Kind::Missing : Kind::Error;
    s64 length{};
    if (type != FsDirEntryType_File || !file.open(fs, path, FsOpenMode_Read) ||
        R_FAILED(fsFileGetSize(&file.handle, &length)) || length < 0 || static_cast<u64>(length) > limit)
        return Kind::Error;
    size = static_cast<std::size_t>(length);
    return Kind::File;
}
bool readExact(File& file, std::size_t offset, std::span<std::uint8_t> buffer) {
    u64 done{};
    return R_SUCCEEDED(fsFileRead(&file.handle, offset, buffer.data(), buffer.size(), FsReadOption_None, &done)) &&
           done == buffer.size();
}
bool writeExact(File& file, std::size_t offset, std::span<const std::uint8_t> data) {
    return R_SUCCEEDED(fsFileWrite(&file.handle, offset, data.data(), data.size(), FsWriteOption_None));
}
bool output(FsFileSystem& fs, std::string_view path, std::size_t size, File& file) {
    return parents(fs, path) && R_SUCCEEDED(call<fsFsCreateFile>(fs, path, size, 0)) &&
           file.open(fs, path, FsOpenMode_Write);
}
template<class Chunk>
bool stream(File& file, std::size_t size, Chunk chunk) {
    std::array<std::uint8_t, StreamBlock> buffer;
    for (std::size_t at = 0; at < size;) {
        const auto block = std::span(buffer).first(std::min(buffer.size(), size - at));
        if (!readExact(file, at, block) || !chunk(at, block)) return false;
        at += block.size();
    }
    return true;
}
} // namespace

Read HorizonStorage::read(std::string_view path, std::size_t limit) {
    // Only bounded journal records use this interface in the common core.
    File file;
    std::size_t size{};
    const auto state = input(fs_, path, std::min<std::size_t>(limit, 512), file, size);
    if (state != Kind::File) return {state};
    Bytes bytes(size);
    if (size && !readExact(file, 0, bytes)) return {Kind::Error};
    return {Kind::File, std::move(bytes)};
}
bool HorizonStorage::create(std::string_view path, std::span<const std::uint8_t> bytes) {
    File file;
    if (!output(fs_, path, bytes.size(), file)) return false;
    for (std::size_t offset = 0; offset < bytes.size();) {
        const auto block = bytes.subspan(offset, std::min(StreamBlock, bytes.size() - offset));
        if (!writeExact(file, offset, block)) return false;
        offset += block.size();
    }
    return R_SUCCEEDED(fsFileFlush(&file.handle));
}
FileHash HorizonStorage::hashFile(std::string_view path, std::size_t limit) {
    File file;
    FileHash out{Kind::Error};
    out.kind = input(fs_, path, limit, file, out.size);
    if (out.kind != Kind::File) return out;
    Sha256Context sha{};
    sha256ContextCreate(&sha);
    if (!stream(file, out.size, [&](std::size_t offset, std::span<const std::uint8_t> data) {
        if (!offset) out.nso = data.size() >= 4 && std::memcmp(data.data(), "NSO0", 4) == 0;
        sha256ContextUpdate(&sha, data.data(), data.size());
        return true;
    })) return {Kind::Error};
    sha256ContextGetHash(&sha, out.digest.data());
    return out;
}
bool HorizonStorage::copyFile(std::string_view from, std::string_view to, std::size_t limit) {
    File source, dest;
    std::size_t size{};
    return input(fs_, from, limit, source, size) == Kind::File && output(fs_, to, size, dest) &&
           stream(source, size, [&](std::size_t offset, std::span<const std::uint8_t> data) {
               return writeExact(dest, offset, data);
           }) && R_SUCCEEDED(fsFileFlush(&dest.handle));
}
bool HorizonStorage::remove(std::string_view path) { return R_SUCCEEDED(call<fsFsDeleteFile>(fs_, path)); }
bool HorizonStorage::move(std::string_view from, std::string_view to) {
    Path oldName{}, newName{};
    return pathBuffer(from, oldName) && pathBuffer(to, newName) && parents(fs_, to) &&
           R_SUCCEEDED(fsFsRenameFile(&fs_, oldName.data(), newName.data()));
}
bool HorizonStorage::commit() { return R_SUCCEEDED(fsFsCommit(&fs_)); }
Digest HorizonStorage::digest(std::span<const std::uint8_t> bytes) {
    Digest out{};
    sha256CalculateHash(out.data(), bytes.data(), bytes.size());
    return out;
}
} // namespace home_recovery
