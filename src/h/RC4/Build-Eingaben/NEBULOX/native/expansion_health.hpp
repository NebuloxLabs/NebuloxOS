#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace expansion::health {
struct Error {
    std::string phase;
    std::uint32_t result{};
};
struct Report {
    std::string firmware, atmosphere;
    std::optional<bool> docked;
    std::optional<std::array<std::uint64_t, 2>> sd;
    std::optional<unsigned> controllers;
    unsigned cardState{}, network{};
    std::uint32_t cardResult{}, sdResult{}, atmosphereResult{};
    std::array<std::optional<float>, 3> temperatures;
    std::array<std::uint32_t, 3> rates{};
    std::vector<Error> errors;
    bool logAvailable{};
};
std::string atmosphereVersion(std::uint64_t bits);
std::vector<Error> errorsFromLog(std::string_view contents);
Report collect(unsigned controllers, bool docked, unsigned cardState, std::uint32_t cardResult);
std::optional<std::string> saveReport(const Report& report, std::uint64_t now);
} // namespace expansion::health
