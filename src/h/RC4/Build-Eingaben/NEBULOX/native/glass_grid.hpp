#pragma once

#include <algorithm>
#include <string_view>

namespace glass_grid {

struct Options {
    bool enabled = false;
    int columns = 5;
    bool operator==(const Options&) const = default;
};

constexpr Options decode(std::string_view line) {
    if (line.size() != 9 || !line.starts_with("VIEW1 ") || line[7] != ' ' ||
        (line[6] != '0' && line[6] != '1') || line[8] < '4' || line[8] > '6') return {};
    return {line[6] == '1', line[8] - '0'};
}

inline constexpr int Rows = 2;
inline constexpr int Left = 52, Top = 144, Width = 1176, Height = 355;
inline constexpr int Gap = 14, Pitch = Height / Rows;

struct Box { int x, y, w, h; };

constexpr float coverTilt(float motion) {
    return 16.0f * motion * (1.0f - motion);
}

constexpr Box tile(int index, int columns, int offset) {
    const int stride = Width / columns;
    const int height = Pitch - Gap - (columns - 4) * 13;
    const int width = std::min(stride - Gap, height + 58);
    return {Left + index % columns * stride + (stride - width) / 2,
            Top + index / columns * Pitch - offset + (Pitch - height) / 2, width, height};
}

constexpr int lastRow(int count, int columns) { return count > 0 ? (count - 1) / columns : 0; }

constexpr int follow(int row, int selected, int count, int columns) {
    const int wanted = selected / columns;
    const int maxRow = std::max(0, lastRow(count, columns) - Rows + 1);
    return std::clamp(row, std::max(0, wanted - Rows + 1), std::min(wanted, maxRow));
}

constexpr int move(int selected, int count, int columns, int dx, int dy) {
    if (count < 1) return -1;
    if (dy) {
        const int row = selected / columns + dy;
        return row < 0 || row > lastRow(count, columns)
             ? -1 : std::min(count - 1, row * columns + selected % columns);
    }
    return std::clamp(selected + dx, 0, count - 1);
}
} // namespace glass_grid
