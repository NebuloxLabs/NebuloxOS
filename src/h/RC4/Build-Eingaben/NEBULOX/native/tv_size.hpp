#pragma once

#include <switch.h>
#include <optional>

namespace tv_size {

inline constexpr int Minimum = 80;
inline constexpr int Default = 100;

enum class Status { Ok, NotDocked, ServiceError, UnsupportedValue, Changed, Unconfirmed };

struct Outcome {
    Status status;
    int percent = Default;
    Result result = 0;
    const char* stage = "gate";
    std::optional<u32> before = {};
    std::optional<u32> readback = {};
};

Outcome read();
Outcome save(int expected, int percent);

constexpr int inset(int length, int percent) {
    return (length * (Default - percent) + 100) / 200;
}

} // namespace tv_size
