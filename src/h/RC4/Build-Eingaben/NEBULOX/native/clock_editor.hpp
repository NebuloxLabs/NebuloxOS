#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace clock_editor {

enum class Field { Year, Month, Day, Hour, Minute };
inline constexpr std::array DisplayFields{Field::Day, Field::Month, Field::Year, Field::Hour, Field::Minute};
inline constexpr int FieldsRow = 2, ConfirmRow = 3;

struct Cell {
    int row, column;
};

constexpr Cell fieldCell(int field) { return {FieldsRow, field + 1}; }
constexpr Cell confirmCell() { return {ConfirmRow, 1}; }

constexpr Cell actionBelow(int field) { return {ConfirmRow, field < 3 ? 1 : 2}; }

constexpr bool timeReadbackMatches(std::uint64_t requested, std::uint64_t observed) {
    return observed >= requested && observed - requested <= 5;
}

struct FieldInput {
    int field;
    int valueDelta;
};

constexpr FieldInput fieldInput(int field, int horizontal, int vertical) {
    return {std::clamp(field + horizontal, 0, static_cast<int>(DisplayFields.size()) - 1),
            horizontal ? 0 : -vertical};
}

struct Date { int year, month, day, hour, minute; };

constexpr int daysInMonth(int year, int month) {
    constexpr int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return days[month - 1] + (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

constexpr Date bounded(Date date) {
    date.year = std::clamp(date.year, 2000, 2099);
    date.month = std::clamp(date.month, 1, 12);
    date.day = std::clamp(date.day, 1, daysInMonth(date.year, date.month));
    date.hour = std::clamp(date.hour, 0, 23);
    date.minute = std::clamp(date.minute, 0, 59);
    return date;
}

constexpr int wrap(int value, int first, int last, int direction) {
    if (direction > 0) return value == last ? first : value + 1;
    return value == first ? last : value - 1;
}

constexpr Date step(Date date, Field field, int direction) {
    switch (field) {
        case Field::Year: date.year = wrap(date.year, 2000, 2099, direction); break;
        case Field::Month: date.month = wrap(date.month, 1, 12, direction); break;
        case Field::Day: date.day = wrap(date.day, 1, daysInMonth(date.year, date.month), direction); break;
        case Field::Hour: date.hour = wrap(date.hour, 0, 23, direction); break;
        case Field::Minute: date.minute = wrap(date.minute, 0, 59, direction); break;
    }
    return bounded(date);
}

class Repeat {
public:
    bool poll(std::uint64_t now, int action, bool pressed, bool held) {
        if (!held || action < 0) {
            active_ = -1;
            return false;
        }
        if (pressed) {
            active_ = action;
            next_ = now + 325;
            return true;
        }
        if (action != active_ || now < next_) return false;
        next_ = now + 80;
        return true;
    }

private:
    int active_ = -1;
    std::uint64_t next_ = 0;
};

} // namespace clock_editor
