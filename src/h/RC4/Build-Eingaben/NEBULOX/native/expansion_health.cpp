#include "expansion_health.hpp"
#include "expansion_files.hpp"
#include "performance_clock.hpp"
#include "performance_fan.hpp"
#include "sd_paths.hpp"
#include <cmath>
#include <cstdio>
#include <switch.h>

namespace expansion::health {
namespace {
std::string tail(const char* path) {
    auto* file = std::fopen(path, "rb");
    if (!file) return {};
    std::string output;
    if (std::fseek(file, 0, SEEK_END) == 0) {
        const long bytes = std::ftell(file);
        const long length = std::min(bytes, 65536L);
        if (length > 0 && std::fseek(file, bytes - length, SEEK_SET) == 0) {
            output.resize(length);
            if (std::fread(output.data(), 1, output.size(), file) != output.size()) output.clear();
            if (bytes > length) {
                const auto first = output.find('\n');
                if (first != output.npos) output.erase(0, first + 1);
            }
        }
    }
    std::fclose(file);
    return output;
}
std::string formatResult(std::uint32_t result) {
    char text[16]{};
    std::snprintf(text, sizeof(text), "0x%08X", result);
    return text;
}
}

Report collect(unsigned controllers, bool docked, unsigned cardState, std::uint32_t cardResult) {
    Report report;
    report.docked = docked;
    report.cardState = cardState;
    report.cardResult = cardResult;
    report.controllers = controllers;
    if (const auto version = hosversionGet()) {
        report.firmware = std::to_string(HOSVER_MAJOR(version)) + '.' +
            std::to_string(HOSVER_MINOR(version)) + '.' + std::to_string(HOSVER_MICRO(version));
    }

    report.atmosphereResult = splInitialize();
    if (R_SUCCEEDED(report.atmosphereResult)) {
        u64 value = 0;
        // Atmosphère Daybreak uses this read-only Exosphère version item.
        report.atmosphereResult = splGetConfig(static_cast<SplConfigItem>(65000), &value);
        if (R_SUCCEEDED(report.atmosphereResult) && value) report.atmosphere = atmosphereVersion(value);
        splExit();
    }

    FsFileSystem sd{};
    report.sdResult = fsOpenSdCardFileSystem(&sd);
    if (R_SUCCEEDED(report.sdResult)) {
        s64 capacity = 0, available = 0;
        report.sdResult = fsFsGetTotalSpace(&sd, "/", &capacity);
        if (R_SUCCEEDED(report.sdResult)) report.sdResult = fsFsGetFreeSpace(&sd, "/", &available);
        if (R_SUCCEEDED(report.sdResult) && capacity > 0 && available >= 0 && available <= capacity)
            report.sd = std::array<std::uint64_t, 2>{static_cast<std::uint64_t>(capacity), static_cast<std::uint64_t>(available)};
        fsFsClose(&sd);
    }

    const auto temperature = performance::readFanTemperatures();
    report.temperatures = {temperature.socC, temperature.boardC, temperature.skinC};
    for (auto& value : report.temperatures)
        if (value && !std::isfinite(*value)) value.reset();
    const auto clock = performance::readClockState();
    if (clock.status == performance::ClockStatus::Ready) report.rates = clock.currentHz;

    if (R_SUCCEEDED(nifmInitialize(NifmServiceType_User))) {
        NifmInternetConnectionType type{};
        u32 strength = 0;
        NifmInternetConnectionStatus status{};
        if (R_SUCCEEDED(nifmGetInternetConnectionStatus(&type, &strength, &status)))
            report.network = status == NifmInternetConnectionStatus_Connected ?
                (type == NifmInternetConnectionType_WiFi ? 2 : 3) : 1;
        nifmExit();
    }
    const auto log = tail(nebulox::sd::layout().lifecycleLog);
    report.logAvailable = !log.empty();
    report.errors = errorsFromLog(log);
    return report;
}

std::optional<std::string> saveReport(const Report& report, std::uint64_t now) {
    constexpr char Directory[] = "sdmc:/NEBULOX/logs/diagnostics";
    if (!nebulox::sd::ensureDirectory(Directory)) return {};
    auto number = [](std::optional<unsigned> value) { return value ? std::to_string(*value) : "unavailable"; };
    auto field = [](const std::string& value) { return value.empty() ? "unavailable" : value; };
    std::string data = "NEBULOX-HEALTH/1\ncreated=" + std::to_string(now) +
        "\nfirmware=" + field(report.firmware) + "\natmosphere=" + field(report.atmosphere) +
        "\natmosphere_result=" + formatResult(report.atmosphereResult) +
        "\nsd_result=" + formatResult(report.sdResult) +
        "\nsd_total=" + (report.sd ? std::to_string((*report.sd)[0]) : "unavailable") +
        "\nsd_free=" + (report.sd ? std::to_string((*report.sd)[1]) : "unavailable") +
        "\ndocked=" + number(report.docked ? std::optional<unsigned>(*report.docked) : std::nullopt) +
        "\ncontrollers=" + number(report.controllers) + "\nnetwork_status=" + std::to_string(report.network) +
        "\ncard_status=" + std::to_string(report.cardState) + "\ncard_result=" + formatResult(report.cardResult) + '\n';
    constexpr const char* sensors[]{"soc_c", "board_c", "skin_c"};
    constexpr const char* clocks[]{"cpu_hz", "gpu_hz", "ram_hz"};
    for (size_t i = 0; i < 3; ++i) {
        data += std::string(sensors[i]) + '=' +
            (report.temperatures[i] ? std::to_string(*report.temperatures[i]) : "unavailable") + '\n';
        data += std::string(clocks[i]) + '=' + (report.rates[i] ? std::to_string(report.rates[i]) : "unavailable") + '\n';
    }
    for (const auto& error : report.errors) data += "event=" + error.phase + " rc=" + formatResult(error.result) + '\n';
    for (int i = 0; i < 100; ++i) {
        const auto path = std::string(Directory) + "/health-" + std::to_string(now) + '-' + std::to_string(i) + ".txt";
        std::string existing;
        if (readFile(path, existing, 0) != ReadFile::Missing) continue;
        if (publishFile(path, data)) return path;
        return {};
    }
    return {};
}
} // namespace expansion::health
