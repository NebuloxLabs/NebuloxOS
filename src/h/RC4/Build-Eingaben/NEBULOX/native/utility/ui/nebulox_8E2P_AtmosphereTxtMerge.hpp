#pragma once

// NEBULOX_8E2P_ATMOSPHERE_TXT_MERGE
// Pure merge logic. No filesystem operations.

#include <string>
#include <vector>
#include <utility>
#include <cctype>
#include <algorithm>

namespace nebulox::atmospheremerge {

enum class Status {
    Ready,
    AlreadyPresent,
    NameConflict,
    InvalidInput
};

struct Result {
    Status status = Status::InvalidInput;
    std::string content;
    std::string message;
};

struct Section {
    std::string name;
    std::vector<std::string> opcodes;
    std::string raw_name;
};

inline std::string Trim(const std::string &s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if(first == std::string::npos) return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

inline bool HexWord(const std::string &s) {
    if(s.size() != 8) return false;
    for(unsigned char c : s)
        if(!std::isxdigit(c)) return false;
    return true;
}

inline bool Parse(
    const std::string &text,
    std::vector<Section> &out
) {
    out.clear();
    Section current;
    bool active = false;

    size_t start = 0;

    while(start < text.size()) {
        const size_t end = text.find('\n', start);
        const std::string line = Trim(text.substr(
            start,
            end == std::string::npos
                ? std::string::npos
                : end - start
        ));

        if(!line.empty()) {
            if(line.front() == '[') {
                if(line.size() < 3 || line.back() != ']')
                    return false;

                if(active) {
                    if(current.opcodes.empty()) return false;
                    out.push_back(current);
                }

                current = {};
                current.raw_name = line.substr(1, line.size() - 2);
                current.name = Trim(current.raw_name);
                if(current.name.empty()) return false;

                // NEBULOX_8E2P_PARSER_HARDENING
                for(const auto &section : out) {
                    if(section.name == current.name)
                        return false;
                }

                active = true;
            } else {
                if(!active) return false;

                size_t pos = 0;
                unsigned words = 0;

                while(pos < line.size()) {
                    while(pos < line.size() &&
                          (line[pos] == ' ' || line[pos] == '\t'))
                        ++pos;

                    if(pos == line.size()) break;

                    size_t next = line.find_first_of(" \t", pos);
                    const std::string word = line.substr(
                        pos,
                        next == std::string::npos
                            ? std::string::npos
                            : next-pos
                    );

                    if(!HexWord(word)) return false;

                    current.opcodes.push_back(word);
                    ++words;

                    if(words > 4 || current.opcodes.size() > 256)
                        return false;

                    if(next == std::string::npos) break;
                    pos = next;
                }

                if(words == 0) return false;
            }
        }

        if(end == std::string::npos) break;
        start = end + 1;
    }

    if(active) {
        if(current.opcodes.empty()) return false;
        out.push_back(current);
    }

    return !out.empty();
}

inline Result Merge(
    const std::string &existing,
    const std::string &incoming
) {
    Result result;

    std::vector<Section> old_sections;
    std::vector<Section> new_sections;

    if(!Parse(incoming, new_sections) ||
       new_sections.size() != 1) {
        result.message = "INVALID INCOMING CHEAT";
        return result;
    }

    if(existing.empty()) {
        result.status = Status::Ready;
        result.content = incoming;
        return result;
    }

    if(!Parse(existing, old_sections)) {
        result.message = "EXISTING FILE NOT SUPPORTED";
        return result;
    }

    const auto &incoming_cheat = new_sections.front();

    for(const auto &old : old_sections) {
        if(old.name != incoming_cheat.name)
            continue;

        if(old.opcodes == incoming_cheat.opcodes) {
            result.status = Status::AlreadyPresent;
            result.content = existing;
            result.message = "CHEAT ALREADY PRESENT";
            return result;
        }

        result.status = Status::NameConflict;
        result.message = "CHEAT NAME CONFLICT";
        return result;
    }

    result.status = Status::Ready;
    result.content = existing;

    if(result.content.back() != '\n')
        result.content += '\n';

    result.content += '\n';
    result.content += incoming;

    result.message = "MERGE READY";
    return result;
}

} // namespace nebulox::atmospheremerge
