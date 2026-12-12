#pragma once
#include <array>
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

namespace network_shield {
// Test entries transcribed from the 1.0.7 hardware comparison, including the duplicate.
inline constexpr std::array DnsNames{
    "nintendo.com", "nintendo.com", "nintendo.net", "nintendo.jp", "nintendo.co.jp", "nintendo.co.uk",
    "nintendo-europe.com", "nintendowifi.net", "nintendo.es", "nintendo.co.kr", "nintendo.tw", "nintendo.com.hk",
    "nintendo.com.au", "nintendo.co.nz", "nintendo.at", "nintendo.be", "nintendods.cz", "nintendo.dk",
    "nintendo.de", "nintendo.fi", "nintendo.fr", "nintendo.gr", "nintendo.hu", "nintendo.it", "nintendo.nl",
    "nintendo.no", "nintendo.pt", "nintendo.ru", "nintendo.co.za", "nintendo.se", "nintendo.ch",
    "nintendoswitch.cn", "nintendoswitch.com.cn", "nintendoswitch.com", "sun.hac.lp1.d4c.nintendo.net"
};

enum class DnsFinding : std::uint8_t {
    Unverified, Blocked, Unblocked, Unresolved, Timeout, Offline, Error, Unsupported
};
using DnsRow = std::array<DnsFinding, DnsNames.size()>;

struct DnsScan {
    std::array<DnsRow, 2> answers{};
    std::int64_t epoch = 0;
};

struct DnsCounts { unsigned blocked = 0, unblocked = 0, unknown = 0; };

inline DnsCounts counts(const DnsRow& row) {
    DnsCounts out;
    for (const auto answer : row) {
        if (answer == DnsFinding::Blocked) ++out.blocked;
        else if (answer == DnsFinding::Unblocked) ++out.unblocked;
        else ++out.unknown;
    }
    return out;
}

inline bool fullDnsPass(const DnsScan& scan) {
    return scan.epoch > 0 && counts(scan.answers[0]).blocked == DnsNames.size() &&
        counts(scan.answers[1]).blocked == DnsNames.size();
}

inline const char* findingName(DnsFinding val) {
    constexpr std::array labels{"UNVERIFIED", "BLOCKED", "UNBLOCKED", "UNRESOLVED", "TIMEOUT", "OFFLINE", "ERROR", "UNSUPPORTED"};
    return labels[static_cast<unsigned>(val)];
}

inline std::string encodeScan(const DnsScan& scan) {
    std::string text = "NBX-DNS-1\n" + std::to_string(scan.epoch) + "\n";
    for (const auto& row : scan.answers)
        for (const auto answer : row) text += static_cast<char>('0' + static_cast<unsigned>(answer));
    return text;
}

inline DnsScan decodeScan(std::string_view text) {
    constexpr std::string_view header = "NBX-DNS-1\n";
    if (!text.starts_with(header)) return {};
    text.remove_prefix(header.size());
    const auto end = text.find('\n');
    if (end == text.npos || text.size() - end - 1 != DnsNames.size() * 2) return {};
    DnsScan scan;
    const auto date = std::from_chars(text.data(), text.data() + end, scan.epoch);
    if (date.ec != std::errc{} || date.ptr != text.data() + end || scan.epoch <= 0) return {};
    text.remove_prefix(end + 1);
    for (auto& row : scan.answers) {
        for (auto& value : row) {
            if (text.front() < '0' || text.front() > '7') return {};
            value = static_cast<DnsFinding>(text.front() - '0');
            text.remove_prefix(1);
        }
    }
    return scan;
}
} // namespace network_shield
