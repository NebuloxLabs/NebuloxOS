#pragma once
#include "network_shield_checks.hpp"
#include <ctime>
#include <optional>

namespace network_shield::policy {
inline constexpr std::array Namespaces{
    "nintendo.com", "nintendo.net", "nintendowifi.net", "nintendo-europe.com", "nintendoswitch.com",
    "nintendo.jp", "nintendo.co.jp", "nintendo.co.uk", "nintendo.de", "nintendo.fr", "nintendo.es", "nintendo.it",
    "nintendo.nl", "nintendo.be", "nintendo.at", "nintendo.ch", "nintendo.pt", "nintendo.pl", "nintendo.dk",
    "nintendo.fi", "nintendo.no", "nintendo.se", "nintendo.gr", "nintendo.hu", "nintendo.ru", "nintendo.co.za", "nintendo.co.kr",
    "nintendo.com.au", "nintendo.co.nz", "nintendo.tw", "nintendo.com.hk", "nintendods.cz", "nintendoswitch.com.cn",
    "nintendoswitch.cn"
};
inline constexpr std::string_view Begin = "# BEGIN NEBULOX NETWORK SHIELD";
inline constexpr std::string_view End = "# END NEBULOX NETWORK SHIELD";
inline constexpr std::string_view BootstrapToken = "aabc67ceacf5b1af4599e05e874c2e3d3efda48201b1cadb7b05105631651ec5";
inline constexpr std::string_view PreviousBootstrap = "3c0a3b5cabd2833df5042d5e9fc2a2d2623ac2930d9617cba44b9b4258d53dcf";

inline bool specificEmu(std::string_view file) {
    return validHostFile(file) && file.starts_with("emummc_") && file.size() >= 15;
}

inline bool digest(std::string_view value) {
    return value.size() == 64 && value.find_first_not_of("0123456789abcdef") == value.npos;
}

inline std::string marker(std::string_view token) {
    return "nbx-" + std::string(token.substr(0, 32)) + ".shield.test";
}

inline bool managedInLog(std::string_view log) {
    bool found = false;
    lines(log, [&](std::string_view line) {
        line = strip(line);
        if (!line.starts_with("`nbx-") || !line.ends_with(".shield.test` -> 127.0.0.1")) return;
        const auto id = line.substr(5, 32);
        found |= line == "`nbx-" + std::string(id) + ".shield.test` -> 127.0.0.1" &&
            id.size() == 32 && id.find_first_not_of("0123456789abcdef") == id.npos;
    });
    return found;
}

inline bool usable(std::string_view text) {
    return text.find_first_of(std::string_view("\0\x1a", 2)) == text.npos &&
        text.find(Begin) == text.npos && text.find(End) == text.npos &&
        hostsAnswer(text, Domains[0]) == Answer::Unknown;
}

inline std::string candidate(std::string_view original, std::string_view token) {
    if (!usable(original) || !digest(token)) return {};
    std::string out(original);
    out += "\n";
    out += Begin;
    out += "\n";
    for (const auto* domain : Namespaces) {
        const std::string name(domain);
        out += "127.0.0.1 " + name + " *." + name + " " + name + ". *." + name + ".\n";
    }
    out += "127.0.0.1 exact.nebulox-shield.test *.wild.nebulox-shield.test\n";
    out += "127.0.0.1 " + marker(token) + "\n";
    out += End;
    out += "\n";
    return out;
}

inline std::optional<std::string_view> legacyPrefix(std::string_view hosts, std::string_view token) {
    auto block = candidate({}, token);
    constexpr std::string_view added = "127.0.0.1 nintendo.hu *.nintendo.hu nintendo.hu. *.nintendo.hu.\n";
    const auto row = block.find(added);
    if (row == block.npos) return {};
    block.erase(row, added.size());
    if (!hosts.ends_with(block)) {
        const auto rule = "127.0.0.1 " + marker(token);
        const auto pos = block.find(rule);
        if (pos == block.npos) return {};
        block.replace(pos, rule.size(), "1" + std::string(token.substr(0, 32)) + "2");
    }
    return hosts.ends_with(block) ? std::optional(hosts.substr(0, hosts.size() - block.size())) : std::nullopt;
}

inline bool loaded(std::string_view log, std::string_view file, std::string_view token) {
    if (!digest(token) || loggedHost(log, "Selected /hosts/") != file) return false;
    const auto exact = "`" + marker(token) + "` -> 127.0.0.1";
    bool generation = false;
    lines(log, [&](std::string_view line) { generation |= strip(line) == exact; });
    if (!generation) return false;
    for (const auto* domain : Namespaces) {
        const std::string name(domain), subdomain = "nbx-check." + name;
        if (loggedAnswer(log, name) != Answer::Blocked || loggedAnswer(log, name + ".") != Answer::Blocked ||
            loggedAnswer(log, subdomain) != Answer::Blocked || loggedAnswer(log, subdomain + ".") != Answer::Blocked)
            return false;
    }
    return true;
}

enum class FileState { Missing, Read, Error };
struct File { FileState state = FileState::Error; std::string bytes; std::time_t modified = 0; };
enum class Swap { Done, Conflict, Stage, Move, Publish, Verify };

inline bool same(const File& a, const File& b) {
    return a.state == b.state && a.state != FileState::Error &&
        (a.state == FileState::Missing || a.bytes == b.bytes);
}

template<class Read, class Save, class Move>
Swap replace(const std::string& target, const File& expected, const File& desired,
             const std::string& stage, const std::string& held, Read read, Save save, Move move) {
    if (!same(expected, read(target)) || desired.state == FileState::Error) return Swap::Conflict;
    if (same(expected, desired)) return Swap::Done;
    if (read(stage).state != FileState::Missing || read(held).state != FileState::Missing) return Swap::Conflict;
    if (desired.state == FileState::Read &&
        (!save(stage, desired.bytes) || !same(desired, read(stage)))) return Swap::Stage;
    if (!same(expected, read(target))) return Swap::Conflict;
    if (expected.state == FileState::Read && !move(target, held)) return Swap::Move;
    if (desired.state == FileState::Read && !move(stage, target)) {
        if (expected.state == FileState::Read && read(target).state == FileState::Missing) move(held, target);
        return Swap::Publish;
    }
    return same(desired, read(target)) ? Swap::Done : Swap::Verify;
}
} // namespace network_shield::policy
