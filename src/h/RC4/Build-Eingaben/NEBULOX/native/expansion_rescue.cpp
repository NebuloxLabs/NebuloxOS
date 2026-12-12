#include "expansion_rescue.hpp"
#include "expansion_files.hpp"
#include "sd_paths.hpp"
#include <algorithm>
#include <charconv>
#include <switch.h>

namespace expansion::rescue {
namespace {
constexpr auto Base = "sdmc:/NEBULOX/rescue";
constexpr int MaxFailedRuns = 9;
constexpr std::array FilePaths{
    "sdmc:/ulaunch/bin/uMenu/main", "sdmc:/ulaunch/bin/uMenu/main.npdm",
    "sdmc:/ulaunch/bin/uMenu/romfs.bin", "sdmc:/atmosphere/contents/0100000000001000/exefs.nsp"
};
constexpr std::array Known{
    "ada15c48409bb1b0c0682ecb0be24611eb2bac71f4eed100952af77419fc1f7d",
    "df9a1ea34af08de5e485ea31b3a8c216699c82fc7aff3859fbd998e8c2a42b50",
    "3c8f9d4787a4a3073a5927254fc1fe5439d9e724215e4af0c55dcf1cd16a2943",
    "2cf52ceabc9d867962fa7ffafe08d556a0815296d0c25621c510d9a60c545fb3"
};
constexpr std::array<std::string_view, 4> Magic{"NSO0", "META", std::string_view("\x50\0\0\0",4), "PFS0"};

std::string hex(const std::array<u8, 32>& digest) {
    constexpr char digits[] = "0123456789abcdef";
    std::string out;
    for (const auto byte : digest) {
        out += digits[byte >> 4];
        out += digits[byte & 15];
    }
    return out;
}

FileState state(unsigned i) {
    auto* file = std::fopen(FilePaths[i], "rb");
    if (!file) return errno == ENOENT ? FileState::Missing : FileState::Invalid;
    Sha256Context sha{};
    sha256ContextCreate(&sha);
    std::array<char, 8192> bytes{};
    auto read = std::fread(bytes.data(), 1, bytes.size(), file);
    const bool valid = read >= 4 && std::string_view(bytes.data(), 4) == Magic[i];
    size_t size = 0;
    while (valid && read && size <= 64 * 1024 * 1024) {
        sha256ContextUpdate(&sha, bytes.data(), read);
        size += read;
        read = std::fread(bytes.data(), 1, bytes.size(), file);
    }
    const bool ok = valid && size <= 64 * 1024 * 1024 && !std::ferror(file);
    std::fclose(file);
    if (!ok) return FileState::Invalid;
    std::array<u8, 32> value{};
    sha256ContextGetHash(&sha, value.data());
    if (hex(value) == Known[i]) return FileState::Recognized;
    return i == 0 ? FileState::Structured : FileState::Invalid;
}

bool validSettings(std::string_view text) {
    const auto end = text.find('\n');
    if (end == text.npos || !text.starts_with("NBLX1 ") || end > 80) return false;
    text = text.substr(6, end - 6);
    int fields = 0;
    while (!text.empty()) {
        const auto endToken = text.find(' ');
        const auto token = text.substr(0, endToken);
        int value = 0;
        const auto decoded = std::from_chars(token.data(), token.data() + token.size(), value);
        if (decoded.ec != std::errc{} || decoded.ptr != token.data() + token.size()) return false;
        if (++fields > 10) return false;
        if (endToken == text.npos) break;
        text.remove_prefix(endToken + 1);
    }
    return fields == 10;
}

std::string checkpointPath(const char* name) { return std::string(Base) + '/' + name; }

unsigned failedRuns() {
    auto* file = std::fopen(nebulox::sd::layout().lifecycleLog, "rb");
    if (!file) return 0;
    if (std::fseek(file, 0, SEEK_END) != 0) { std::fclose(file); return 0; }
    const auto length = std::ftell(file);
    if (length <= 0) { std::fclose(file); return 0; }
    const long start = std::max(0L, length - 65536L);
    if (std::fseek(file, start, SEEK_SET) != 0) { std::fclose(file); return 0; }
    char line[1024];
    bool attempted = false;
    unsigned missing = 0;
    while (std::fgets(line, sizeof(line), file)) {
        const std::string_view text(line);
        if (text.find(" phase=splash-begin") != text.npos) {
            if (attempted && missing < MaxFailedRuns) ++missing;
            attempted = true;
        } else if (text.find(" phase=first-home-frame-ready") != text.npos) {
            attempted = false;
            missing = 0;
        }
    }
    if (attempted && missing < MaxFailedRuns) ++missing;
    std::fclose(file);
    return missing;
}
} // namespace

Report inspect() {
    Report report;
    for (unsigned i = 0; i < report.files.size(); ++i) report.files[i] = state(i);
    std::string contents;
    report.checkpoint.validSettings =
        readFile(checkpointPath("settings-good"), contents, 4096) == ReadFile::Valid && validSettings(contents);
    if (readFile(checkpointPath("theme-good"), contents, 32) == ReadFile::Valid &&
        contents.size() == 2 && contents[0] >= '0' && contents[0] <= '4' && contents[1] == '\n')
        report.checkpoint.theme = contents[0] - '0';
    report.interrupted = failedRuns();
    return report;
}

void recordCheckpoint(int theme, bool settings) {
    const bool central = &nebulox::sd::layout() == &nebulox::sd::Central;
    const auto path = checkpointPath("theme-good");
    std::string input;
    if (theme >= 0 && theme < 5) {
        const auto value = std::to_string(theme) + '\n';
        if (!(readFile(path, input, 32) == ReadFile::Valid && input == value) &&
            nebulox::sd::ensureDirectory(Base)) publishFile(path, value);
    }
    if (!settings || !central) return;
    if (readFile(nebulox::sd::Central.settings, input, 4096) != ReadFile::Valid || !validSettings(input)) return;
    const auto target = checkpointPath("settings-good");
    std::string prior;
    if (!(readFile(target, prior, 4096) == ReadFile::Valid && input == prior) &&
        nebulox::sd::ensureDirectory(Base)) publishFile(target, input);
}
} // namespace expansion::rescue
