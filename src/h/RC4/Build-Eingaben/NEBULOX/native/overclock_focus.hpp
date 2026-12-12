#pragma once

#include <optional>

namespace overclock_focus {
struct Point {
    int row;
    int column;
    constexpr bool operator==(const Point&) const = default;
};

inline constexpr Point Pane{2, 0};
inline constexpr Point Cpu{9, 1};
inline constexpr Point Ram{11, 1};
inline constexpr Point Help{12, 1};
inline constexpr Point Reset{12, 2};
inline constexpr Point Pin{13, 1};

constexpr std::optional<Point> shortcut(Point current, int dx, int dy) {
    if (dy < 0 && current == Pin) return Ram;
    if (dy < 0 && (current == Help || current == Reset)) return Pin;
    if (dy > 0 && current == Ram) return Pin;
    if (dy > 0 && current == Pin) return Help;
    if (dy || !dx) return {};
    if (dx > 0 && current == Pane) return Pin;
    if (dx > 0 && current == Pin) return Reset;
    if (dx < 0 && current.column > 0 && current != Reset) return Pane;
    return {};
}
} // namespace overclock_focus
