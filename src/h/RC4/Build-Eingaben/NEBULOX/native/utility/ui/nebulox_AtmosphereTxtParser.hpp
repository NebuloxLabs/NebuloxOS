#pragma once

// NEBULØX FUNCTION-14G.20L
// Read-only Atmosphere TXT cheat parser.

#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <vector>

namespace nebulox {
namespace cheatscan {

struct ParsedCheat {
    std::string name;
    std::string code;
};

struct TxtParseResult {
    std::vector<ParsedCheat> cheats;
    unsigned invalid_lines = 0;
    unsigned duplicate_cheats = 0;
    bool truncated = false;
};

inline std::string TrimCheatText(const std::string &s) {
    const auto first = s.find_first_not_of(" \t\r\n");

    if(first == std::string::npos)
        return "";

    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

inline bool ValidCheatCodeLine(const std::string &line) {
    if(line.empty() || line.size() > 256)
        return false;

    std::istringstream stream(line);
    std::string token;
    unsigned count = 0;

    while(stream >> token) {
        if(token.size() != 8)
            return false;

        for(char c : token) {
            if(!std::isxdigit(static_cast<unsigned char>(c)))
                return false;
        }

        if(++count > 16)
            return false;
    }

    return count > 0;
}

inline TxtParseResult ParseAtmosphereTxt(
    const std::string &data
) {
    TxtParseResult result;

    // Applet-mode memory protection.
    if(data.size() > 1024 * 1024) {
        result.truncated = true;
        return result;
    }

    std::istringstream stream(data);
    std::string line;
    std::string current_name;
    std::string current_code;

    bool invalid_section = false;
    unsigned line_count = 0;

    auto flush = [&]() {
        if(current_name.empty() || current_code.empty())
            return;

        if(invalid_section) {
            current_code.clear();
            return;
        }

        for(const auto &existing : result.cheats) {
            if(existing.name == current_name &&
               existing.code == current_code) {
                ++result.duplicate_cheats;
                current_code.clear();
                return;
            }
        }

        if(result.cheats.size() >= 512) {
            result.truncated = true;
            current_code.clear();
            return;
        }

        result.cheats.push_back({
            current_name,
            current_code
        });

        current_code.clear();
    };

    while(std::getline(stream, line)) {
        if(++line_count > 20000) {
            result.truncated = true;
            break;
        }

        line = TrimCheatText(line);

        if(line.empty())
            continue;

        // Atmosphere cheat headers: [Name] or {Name}.
        const bool square_header =
            line.size() >= 3 &&
            line.front() == '[' &&
            line.back() == ']';

        const bool master_header =
            line.size() >= 3 &&
            line.front() == '{' &&
            line.back() == '}';

        if(square_header || master_header) {
            flush();

            current_name =
                TrimCheatText(line.substr(1, line.size() - 2));

            current_code.clear();
            invalid_section = false;

            if(current_name.empty() ||
               current_name.size() > 160) {
                current_name.clear();
                ++result.invalid_lines;
            }

            continue;
        }

        if(current_name.empty()) {
            ++result.invalid_lines;
            continue;
        }

        if(!ValidCheatCodeLine(line)) {
            ++result.invalid_lines;
            invalid_section = true;
            continue;
        }

        if(!invalid_section) {
            if(current_code.size() + line.size() + 1 > 65536) {
                invalid_section = true;
                result.truncated = true;
                continue;
            }

            if(!current_code.empty())
                current_code += "\n";

            current_code += line;
        }
    }

    flush();
    return result;
}

} // namespace cheatscan
} // namespace nebulox
