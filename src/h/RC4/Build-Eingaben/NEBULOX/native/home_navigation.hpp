#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>

namespace home_nav {

enum class Direction { None, Up, Down, Left, Right };

constexpr unsigned bit(Direction d) {
    return d == Direction::None ? 0u : (1u << (static_cast<unsigned>(d) - 1));
}

struct Stick { int x = 0, y = 0; };

class Input {
public:
    static constexpr std::uint32_t FirstRepeat = 360;
    static constexpr std::uint32_t Repeat = 105;

    void requireNeutral() { neutral_ = true; }
    void blockHeld() { if (held_ != Direction::None) requireNeutral(); }

    Direction update(unsigned pad, unsigned edges, Stick left, Stick right, std::uint32_t now, bool blocked = false) {
        left_ = direction(left, left_);
        right_ = direction(right, right_);
        const auto digital = fromPad(pad, edges);
        const auto current = digital != Direction::None || pad ? digital :
            right_ != Direction::None && right_ == held_ ? right_ : left_ != Direction::None ? left_ : right_;
        if (blocked) requireNeutral();
        if (neutral_ || current == Direction::None) {
            held_ = Direction::None;
            if (!blocked && !pad && left_ == Direction::None && right_ == Direction::None) neutral_ = false;
            return Direction::None;
        }
        if (held_ != current || (edges & pad & bit(current))) {
            held_ = current;
            last_ = now;
            delay_ = FirstRepeat;
            return current;
        }
        if (now - last_ < delay_) return Direction::None;
        last_ = now;
        delay_ = Repeat;
        return current;
    }

private:
    static Direction direction(Stick stick, Direction previous) {
        constexpr int Engage = 18000, Release = 12000, AxisSwitch = 3500;
        const int ax = std::max(stick.x, -stick.x), ay = std::max(stick.y, -stick.y);
        const auto horizontal = stick.x < 0 ? Direction::Left : Direction::Right;
        const auto vertical = stick.y > 0 ? Direction::Up : Direction::Down;
        if (ax >= Release && horizontal == previous && ay <= ax + AxisSwitch) return horizontal;
        if (ay >= Release && vertical == previous && ax <= ay + AxisSwitch) return vertical;
        if (std::max(ax, ay) < Engage) return Direction::None;
        return ax > ay ? horizontal : vertical;
    }

    Direction fromPad(unsigned held, unsigned edges) const {
        constexpr unsigned vertical = bit(Direction::Up) | bit(Direction::Down);
        constexpr unsigned horizontal = bit(Direction::Left) | bit(Direction::Right);
        if ((held & vertical) == vertical) held &= ~vertical;
        if ((held & horizontal) == horizontal) held &= ~horizontal;
        if (held & edges) held &= edges;
        if (held & bit(held_)) return held_;
        for (const auto d : {Direction::Up, Direction::Down, Direction::Left, Direction::Right})
            if (held & bit(d)) return d;
        return Direction::None;
    }

    Direction held_ = Direction::None, left_ = Direction::None, right_ = Direction::None;
    std::uint32_t last_ = 0, delay_ = FirstRepeat;
    bool neutral_ = false;
};

// Keep the action selected by movement or touch if two controls share a focus cell.
template<class Control>
const Control* focused(std::span<const Control> controls, int row, int column, const Control* preferred = nullptr) {
    const Control* fallback = nullptr;
    for (const auto& item : controls) {
        if (item.row != row || item.column != column) continue;
        if (!fallback) fallback = &item;
        if (preferred && item.action == preferred->action && item.parameter == preferred->parameter)
            return &item;
    }
    return fallback;
}

struct Rank {
    int lane, forward, sideways;
    constexpr bool operator<(const Rank& other) const {
        const int score = forward + (lane ? sideways : 0);
        const int otherScore = other.forward + (other.lane ? other.sideways : 0);
        if (score != otherScore) return score < otherScore;
        if (lane != other.lane) return lane < other.lane;
        if (forward != other.forward) return forward < other.forward;
        return sideways < other.sideways;
    }
};

template<class Rect>
int distance(Rect from, Rect to) {
    const int dx = (to.x + to.w / 2) - (from.x + from.w / 2);
    const int dy = (to.y + to.h / 2) - (from.y + from.h / 2);
    return std::max(dx, -dx) + std::max(dy, -dy);
}

template<class Rect>
std::optional<Rank> rank(Rect from, Rect to, int dx, int dy) {
    const auto cx = [](Rect r) { return r.x + r.w / 2; };
    const auto cy = [](Rect r) { return r.y + r.h / 2; };
    const int forward = dy ? (cy(to) - cy(from)) * dy : (cx(to) - cx(from)) * dx;
    if (forward <= 5) return {};
    const int overlap = dy ? std::min(from.x + from.w, to.x + to.w) - std::max(from.x, to.x)
                           : std::min(from.y + from.h, to.y + to.h) - std::max(from.y, to.y);
    const int shortest = dy ? std::min(from.w, to.w) : std::min(from.h, to.h);
    const bool aligned = overlap >= std::max(1, shortest / 2);
    const int offset = dy ? cx(to) - cx(from) : cy(to) - cy(from);
    return Rank{aligned ? 0 : 1, forward, std::max(offset, -offset)};
}

} // namespace home_nav
