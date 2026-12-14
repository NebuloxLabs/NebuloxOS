#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace network_settings {

using ScanRecord = std::array<std::uint8_t, 0x34>;
enum class ScanRecordKind { Named, Hidden, Empty, BadLength, BadSignal };

struct ScanRecordInfo {
    ScanRecordKind kind;
    std::uint8_t length;
    std::uint8_t strength;
    std::optional<bool> secured;
    bool flagEncodingUnknown = false;
    bool securityEncodingUnknown = false;
};

constexpr ScanRecordInfo readScanRecord(const ScanRecord& record) {
    const auto length = record[0];
    const auto signal = record[0x2c];
    const auto visible = record[0x30];
    const auto security = record[0x31];
    const auto available = record[0x33];
    if (length > 32) return {ScanRecordKind::BadLength, length, signal, {}};
    if (signal > 3) return {ScanRecordKind::BadSignal, length, signal, {}};
    const bool flagsUnknown = visible > 1 || available > 1;
    const auto secured = security == 1 || security == 2 ? std::optional(security == 2) : std::nullopt;
    // The second tail byte is not a reliable boolean on Horizon 23.
    // Named results are backed by the length-delimited SSID, not these flags.
    if (length) return {ScanRecordKind::Named, length, signal, secured, flagsUnknown, security > 2};
    const bool knownHidden = !flagsUnknown && visible == 0 && available == 1;
    return {knownHidden ? ScanRecordKind::Hidden : ScanRecordKind::Empty,
            length, signal, secured, flagsUnknown, security > 2};
}

} // namespace network_settings
