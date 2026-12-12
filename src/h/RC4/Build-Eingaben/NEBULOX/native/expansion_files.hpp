#pragma once

#include <cerrno>
#include <cstdio>
#include <string>
#include <string_view>

namespace expansion {
enum class ReadFile { Missing, Valid, Invalid };
inline ReadFile readFile(const std::string& path, std::string& result, size_t limit) {
    auto* file = std::fopen(path.c_str(), "rb");
    if (!file) return errno == ENOENT ? ReadFile::Missing : ReadFile::Invalid;
    std::string bytes;
    char buffer[4096];
    bool ok = true;
    size_t count = 0;
    while ((count = std::fread(buffer, 1, sizeof(buffer), file))) {
        if (count > limit - bytes.size()) { ok = false; break; }
        bytes.append(buffer, count);
    }
    ok = !std::ferror(file) && ok;
    const bool closed = std::fclose(file) == 0;
    if (!ok || !closed) return ReadFile::Invalid;
    result = std::move(bytes);
    return ReadFile::Valid;
}
inline bool writeFile(const std::string& path, std::string_view data) {
    auto* file = std::fopen(path.c_str(), "wb");
    if (!file) return false;
    const bool complete = std::fwrite(data.data(), 1, data.size(), file) == data.size();
    return std::fclose(file) == 0 && complete;
}
inline bool publishFile(const std::string& path, std::string_view bytes, bool preservePrevious = false) {
    const auto pending = path + ".next";
    const auto previous = path + (preservePrevious ? ".rejected" : ".previous");
    if (!writeFile(pending, bytes)) return false;
    std::string verify;
    if (readFile(pending, verify, bytes.size()) != ReadFile::Valid || verify != bytes) return false;
    // Move the current snapshot first. A failed publication leaves it readable at .previous.
    if (std::rename(path.c_str(), previous.c_str()) != 0) {
        if (errno == EEXIST) {
            if (std::remove(previous.c_str()) != 0 || std::rename(path.c_str(), previous.c_str()) != 0)
                return false;
        } else if (errno != ENOENT) return false;
    }
    if (std::rename(pending.c_str(), path.c_str()) == 0) return true;
    std::rename(previous.c_str(), path.c_str());
    return false;
}
} // namespace expansion
