#pragma once

// NEBULOX_8E2N_STRICT_OPCODE_IDENTITY
#include <switch.h>
#include <string>
#include <vector>
#include <sstream>
#include <cctype>

namespace nebulox::opcodecheck {

inline std::string NormalizeName(const std::string &input) {
    if(input.size() >= 2 &&
       input.front() == '[' && input.back() == ']') {
        return input.substr(1, input.size() - 2);
    }
    return input;
}

inline bool Parse(
    const std::string &input,
    std::vector<u32> &words
) {
    words.clear();

    if(input.empty() || input.size() > 65536)
        return false;

    std::istringstream lines(input);
    std::string line;
    bool first_nonempty = true;

    while(std::getline(lines, line)) {
        const auto begin = line.find_first_not_of(" \t\r");

        if(begin == std::string::npos)
            continue;

        const auto end = line.find_last_not_of(" \t\r");
        line = line.substr(begin, end - begin + 1);

        if(first_nonempty && line.size() >= 2 &&
           line.front() == '[' && line.back() == ']') {
            first_nonempty = false;
            continue;
        }

        first_nonempty = false;

        if(line.size() > 256)
            return false;

        std::istringstream tokens(line);
        std::string token;
        unsigned count = 0;

        while(tokens >> token) {
            if(token.size() != 8 || words.size() >= 256) {
                words.clear();
                return false;
            }

            u32 value = 0;

            for(unsigned char c : token) {
                unsigned digit;

                if(c >= '0' && c <= '9')
                    digit = c - '0';
                else if(c >= 'A' && c <= 'F')
                    digit = c - 'A' + 10;
                else if(c >= 'a' && c <= 'f')
                    digit = c - 'a' + 10;
                else {
                    words.clear();
                    return false;
                }

                value = (value << 4) | digit;
            }

            words.push_back(value);
            ++count;
        }

        if(count < 1 || count > 4) {
            words.clear();
            return false;
        }
    }

    return !words.empty();
}

} // namespace nebulox::opcodecheck
