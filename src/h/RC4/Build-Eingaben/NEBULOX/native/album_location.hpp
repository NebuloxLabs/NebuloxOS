#pragma once

#include <string>
#include <string_view>

namespace album_location {

inline std::string emuAlbum(std::string_view config) {
    const auto trim = [](std::string_view line) {
        const auto first = line.find_first_not_of(" \t\r");
        return first == line.npos ? std::string_view{} :
            line.substr(first, line.find_last_not_of(" \t\r") - first + 1);
    };
    bool emummc = false;
    std::string_view path;
    while (!config.empty()) {
        const auto newline = config.find('\n');
        const auto line = trim(config.substr(0, newline));
        config.remove_prefix(newline == config.npos ? config.size() : newline + 1);
        if (line.empty() || line.front() == ';' || line.front() == '#') continue;
        if (line.front() == '[') {
            emummc = line == "[emummc]";
            continue;
        }
        const auto equals = line.find('=');
        if (!emummc || equals == line.npos || trim(line.substr(0, equals)) != "nintendo_path") continue;
        if (!path.empty()) return {};
        path = trim(line.substr(equals + 1));
        if (path.empty()) return {};
    }
    if (path != "Nintendo" && !path.ends_with("/Nintendo")) return {};
    if (path.size() > 240 || path.find_first_of("\\:;#") != path.npos) return {};
    for (auto segment = path; !segment.empty();) {
        const auto slash = segment.find('/');
        const auto name = segment.substr(0, slash);
        if (name.empty() || name == "." || name == "..") return {};
        for (const auto c : name)
            if (static_cast<unsigned char>(c) < 32 || c == 127) return {};
        segment.remove_prefix(slash == segment.npos ? segment.size() : slash + 1);
    }
    return "sdmc:/" + std::string(path) + "/Album";
}

} // namespace album_location
