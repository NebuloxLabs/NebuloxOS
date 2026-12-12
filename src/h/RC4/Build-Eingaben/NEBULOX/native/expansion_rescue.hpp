#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace expansion::rescue {
enum class FileState { Missing, Invalid, Recognized, Structured };
struct RestorePoint {
    bool validSettings{};
    std::optional<int> theme;
};
struct Report {
    std::array<FileState, 4> files{};
    RestorePoint checkpoint;
    unsigned interrupted{};
};
Report inspect();
void recordCheckpoint(int theme, bool settings);
} // namespace expansion::rescue
