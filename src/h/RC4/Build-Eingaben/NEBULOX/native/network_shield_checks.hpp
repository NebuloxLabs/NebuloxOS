#pragma once
#include <algorithm>
#include <array>
#include <cstring>
#include <cstdint>
#include <string>
#include <string_view>
#include <span>

namespace network_shield {
inline constexpr std::array PolicySamples{"receive-lp1.dg.srv.nintendo.net", "receive-lp1.er.srv.nintendo.net",
                                          "sun.hac.lp1.d4c.nintendo.net", "nintendo.com"};
inline constexpr std::array Domains{"control.nebulox-shield.test", "exact.nebulox-shield.test",
                                    "sample.wild.nebulox-shield.test"};
inline constexpr std::array ControlAddress{std::uint8_t{192}, std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{34}};
inline constexpr unsigned BlockProbeCount = static_cast<unsigned>(Domains.size() - 1);
inline constexpr std::string_view SettingsPath = "atmosphere/config/system_settings.ini";
inline constexpr std::string_view HostsPath = "atmosphere/hosts/";

enum class Answer { Blocked, Resolved, Unknown, Control };

enum class Setting { Default, Off, On, Invalid };
enum class Status { Verified, Configured, RestartRequired, Offline, Unverified, Partial, Failed, Disabled };
enum class Link { Unknown, Offline, Connecting, Wifi, Lan, Local };

inline constexpr const char* statusName(Status value) {
    switch (value) {
        case Status::Verified: return "VERIFIED";
        case Status::Configured: return "CONFIGURED";
        case Status::RestartRequired: return "RESTART REQUIRED";
        case Status::Offline: return "OFFLINE";
        case Status::Partial: return "PARTIAL";
        case Status::Failed: return "FAILED";
        case Status::Disabled: return "DISABLED";
        default: return "UNVERIFIED";
    }
}

struct Resolver {
    unsigned blocked = 0, resolved = 0, unknown = 0;
    Answer control = Answer::Unknown;
    bool passed() const { return control == Answer::Control && blocked == BlockProbeCount && !resolved && !unknown; }
};

inline Status evaluate(Status config, Link link, bool fresh, const Resolver& legacy, const Resolver& cares) {
    if (link == Link::Offline) return Status::Offline;
    if (config == Status::Disabled || config == Status::RestartRequired) return config;
    if (link == Link::Unknown || link == Link::Connecting) return Status::Unverified;
    if (!fresh) return config;
    if (legacy.resolved || cares.resolved || legacy.control == Answer::Blocked || cares.control == Answer::Blocked)
        return Status::Failed;
    if (legacy.passed() && cares.passed() && config == Status::Configured) return Status::Verified;
    if (legacy.blocked || cares.blocked) return Status::Partial;
    return Status::Unverified;
}

inline std::string_view strip(std::string_view s) {
    const auto a = s.find_first_not_of(" \t\r");
    if (a == s.npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}

template<class F> void lines(std::string_view text, F consume) {
    while (!text.empty()) {
        const auto split = text.find('\n');
        consume(text.substr(0, split));
        if (split == text.npos) break;
        text.remove_prefix(split + 1);
    }
}

inline std::string_view iniValue(std::string_view text, std::string_view section, std::string_view key, bool& duplicated) {
    std::string_view current, found;
    bool sawKey = false;
    duplicated = false;
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    lines(text, [&](std::string_view line) {
        line = strip(line.substr(0, line.find_first_of(";#")));
        if (line.starts_with('[') && line.ends_with(']')) current = strip(line.substr(1, line.size() - 2));
        const auto eq = line.find('=');
        if (current == section && eq != line.npos && strip(line.substr(0, eq)) == key) {
            duplicated |= sawKey;
            sawKey = true;
            found = strip(line.substr(eq + 1));
            if (found.empty()) found = "?";
        }
    });
    return found;
}

inline Setting setting(std::string_view text, std::string_view key) {
    bool duplicate = false;
    const auto value = iniValue(text, "atmosphere", key, duplicate);
    if (duplicate) return Setting::Invalid;
    if (value.empty()) return Setting::Default;
    if (value == "u8!0x0" || value == "u8!0x00") return Setting::Off;
    if (value == "u8!0x1" || value == "u8!0x01") return Setting::On;
    return Setting::Invalid;
}

inline bool validHostFile(std::string_view file) {
    if (file == "default.txt" || file == "sysmmc.txt" || file == "emummc.txt") return true;
    if (!file.starts_with("emummc_") || !file.ends_with(".txt")) return false;
    const auto id = file.substr(7, file.size() - 11);
    return id.size() >= 4 && id.size() <= 8 && id.find_first_not_of("0123456789abcdefABCDEF") == id.npos;
}

inline std::string loggedHost(std::string_view log, std::string_view prefix) {
    std::string result;
    lines(log, [&](std::string_view line) {
        if (!line.starts_with(prefix)) return;
        line = strip(line.substr(prefix.size()));
        if (const auto end = line.find(' '); end != line.npos) line = line.substr(0, end);
        if (validHostFile(line)) result.assign(line);
    });
    return result;
}

inline bool hostMatch(std::string_view pattern, std::string_view name) {
    // Use the production environment identifier for this static estimate.
    std::string expanded;
    if (pattern.find('%') != pattern.npos) {
        for (char ch : pattern) {
            if (ch == '%') expanded += "lp1";
            else expanded += ch;
        }
        pattern = expanded;
    }
    size_t p = 0, n = 0, star = pattern.npos, restart = 0;
    while (n < name.size()) {
        if (p < pattern.size() && pattern[p] == '*') { star = p++; restart = n; }
        else if (p < pattern.size() && pattern[p] == name[n]) { ++p; ++n; }
        else if (star != pattern.npos) { p = star + 1; n = ++restart; }
        else return false;
    }
    while (p < pattern.size() && pattern[p] == '*') ++p;
    return p == pattern.size();
}

inline Answer hostAddress(std::string_view ip) {
    unsigned parts[4]{};
    for (size_t i = 0; i < 4; ++i) {
        const auto end = ip.find('.');
        const auto part = ip.substr(0, end);
        if ((end == ip.npos) != (i == 3) || part.empty() || part.size() > 3) return Answer::Unknown;
        for (const char ch : part) {
            if (ch < '0' || ch > '9') return Answer::Unknown;
            parts[i] = parts[i] * 10 + (ch - '0');
        }
        if (parts[i] > 255) return Answer::Unknown;
        if (end != ip.npos) ip.remove_prefix(end + 1);
    }
    return parts[0] == 127 || !(parts[0] | parts[1] | parts[2] | parts[3]) ? Answer::Blocked : Answer::Resolved;
}

inline Answer hostsAnswer(std::string_view text, std::string_view name, Answer initial = Answer::Unknown) {
    auto answer = initial;
    lines(text, [&](std::string_view line) {
        line = strip(line.substr(0, line.find('#')));
        const auto split = line.find_first_of(" \t");
        if (split == line.npos) return;
        const auto address = hostAddress(line.substr(0, split));
        if (address == Answer::Unknown) return;
        line = strip(line.substr(split));
        while (!line.empty()) {
            const auto end = line.find_first_of(" \t");
            if (hostMatch(line.substr(0, end), name)) answer = address;
            if (end == line.npos) break;
            line = strip(line.substr(end));
        }
    });
    return answer;
}

inline Answer loggedAnswer(std::string_view text, std::string_view name) {
    auto answer = Answer::Unknown;
    lines(text, [&](std::string_view line) {
        if (answer != Answer::Unknown) return;
        line = strip(line);
        if (!line.starts_with('`')) return;
        const auto split = line.find("` -> ", 1);
        if (split == line.npos || !hostMatch(line.substr(1, split - 1), name)) return;
        answer = hostAddress(line.substr(split + 5));
    });
    return answer;
}
inline bool blockedV4(const std::uint8_t* address) { return address[0] == 127 || !(address[0] | address[1] | address[2] | address[3]); }

inline bool blockedV6(const std::uint8_t* address) {
    return std::all_of(address, address + 15, [](std::uint8_t octet) { return octet == 0; }) && address[15] <= 1;
}

inline Answer decodeAddresses(std::span<const std::uint8_t> result, std::uint32_t ipv4, std::uint32_t ipv6) {
    const auto be32 = [](const std::uint8_t* at) {
        return (static_cast<std::uint32_t>(at[0]) << 24) | (static_cast<std::uint32_t>(at[1]) << 16) |
               (static_cast<std::uint32_t>(at[2]) << 8) | at[3];
    };
    bool seen = false, external = false, controlOnly = true;
    size_t offset = 0;
    while (result.size() - offset >= 4) {
        const auto* item = result.data() + offset;
        const auto magic = be32(item);
        if (magic == 0) return !seen || result.size() - offset != 4 ? Answer::Unknown : controlOnly ? Answer::Control :
            external ? Answer::Resolved : Answer::Blocked;
        if (magic != 0xBEEFCAFE || result.size() - offset < 24) return Answer::Unknown;
        const auto family = be32(item + 8);
        const auto size = be32(item + 20);
        offset += 24;
        if (size > result.size() - offset) return Answer::Unknown;
        const auto* address = result.data() + offset;
        if (family == ipv4 && size == 16) {
            // IPv4 s_addr in the wire format uses the console's integer byte order.
            const std::uint8_t networkAddress[]{address[7], address[6], address[5], address[4]};
            external |= !blockedV4(networkAddress);
            controlOnly &= std::equal(ControlAddress.begin(), ControlAddress.end(), networkAddress);
        } else if (family == ipv6 && size == 28) {
            external |= !blockedV6(address + 8);
            controlOnly = false;
        } else return Answer::Unknown;
        seen = true;
        offset += size;
        const auto* end = static_cast<const std::uint8_t*>(std::memchr(result.data() + offset, 0, result.size() - offset));
        if (!end) return Answer::Unknown;
        offset = static_cast<size_t>(end - result.data()) + 1;
    }
    return Answer::Unknown;
}
} // namespace network_shield
