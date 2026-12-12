#include <ui/ui_CheatExport.hpp>
// NEBULOX_208Z_CHEAT_EXPORT_PREVIEW
// Offline Atmosphere cheat export validation.
// No automatic activation. No existing cheat files overwritten.

#include <string>
#include <vector>
#include <cctype>
#include <cstdio>

namespace ui::cheatexport {



static bool ValidBuildId(const std::string &id) {
    if(id.size() != 16) return false;

    for(unsigned char c : id) {
        if(!std::isxdigit(c)) return false;
    }

    return true;
}

static bool ValidName(const std::string &name) {
    if(name.empty() || name.size() > 60) return false;

    for(unsigned char c : name) {
        if(c < 32 || c == 127 || c == '[' || c == ']' ||
           c == '{' || c == '}') {
            return false;
        }
    }

    return true;
}

// NEBULOX_209H_ATMOSPHERE_BLOCK_FIX
// Accept a single existing [Cheat Name] header inside the JSON value.
// Preserve valid code lines and reject unexpected content.
static bool NormalizeCode(
    const std::string &input,
    std::string &output
) {
    output.clear();

    std::string line;
    bool first_nonempty = true;
    bool has_code = false;

    auto process_line = [&](const std::string &raw) -> bool {
        const size_t begin = raw.find_first_not_of(" \t\r");
        if(begin == std::string::npos) return true;

        const size_t finish = raw.find_last_not_of(" \t\r");
        const std::string current =
            raw.substr(begin, finish - begin + 1);

        // JSON values can already contain the cheat heading.
        if(first_nonempty && current.size() >= 2 &&
           current.front() == '[' && current.back() == ']') {
            first_nonempty = false;
            return true;
        }

        first_nonempty = false;

        // No nested headings, comments or master-cheat blocks.
        if(current.find('[') != std::string::npos ||
           current.find(']') != std::string::npos ||
           current.find('{') != std::string::npos ||
           current.find('}') != std::string::npos) {
            return false;
        }

        std::string word;
        std::string normalized_line;
        size_t words = 0;

        auto flush_word = [&]() -> bool {
            if(word.empty()) return true;
            if(word.size() != 8) return false;

            for(unsigned char c : word) {
                if(!std::isxdigit(c)) return false;
            }

            if(!normalized_line.empty()) {
                normalized_line += ' ';
            }

            normalized_line += word;
            word.clear();
            ++words;
            return true;
        };

        for(unsigned char c : current) {
            if(c == ' ' || c == '\t') {
                if(!flush_word()) return false;
            }
            else if(std::isxdigit(c)) {
                word += static_cast<char>(std::toupper(c));
                if(word.size() > 8) return false;
            }
            else {
                return false;
            }
        }

        if(!flush_word()) return false;
        // NEBULOX_209I_SINGLE_WORD_CODES
        // Atmosphere condition opcodes can occupy a single word.
        if(words < 1 || words > 4) return false;

        output += normalized_line;
        output += '\n';
        has_code = true;

        return output.size() <= 65536;
    };

    for(char c : input) {
        if(c == '\n') {
            if(!process_line(line)) return false;
            line.clear();
        }
        else {
            line += c;
            if(line.size() > 4096) return false;
        }
    }

    if(!process_line(line)) return false;

    return has_code;
}

bool GeneratePreview(
    const std::string &build_id,
    const std::vector<Entry> &entries,
    std::string &output,
    std::string &error
) {
    output.clear();
    error.clear();

    if(!ValidBuildId(build_id)) {
        error = "INVALID BUILD ID";
        return false;
    }

    if(entries.empty() || entries.size() > 127) {
        error = "INVALID CHEAT COUNT";
        return false;
    }

    for(const auto &entry : entries) {
        // NEBULOX_209E_NAME_FIX
        // JSON names may already include Atmosphere brackets.
        std::string checked_name = entry.name;

        if(checked_name.size() >= 2 &&
           checked_name.front() == '[' &&
           checked_name.back() == ']') {
            checked_name =
                checked_name.substr(1, checked_name.size() - 2);
        }

        if(!ValidName(checked_name)) {
            error = "INVALID CHEAT NAME";
            return false;
        }

        std::string normalized;

        if(!NormalizeCode(entry.code, normalized)) {
            error = "INVALID CHEAT CODE";
            return false;
        }

        // NEBULOX_209A_EXPORT_BRIDGE
        // Existing JSON names may already include square brackets.
        std::string name = entry.name;

        if(name.size() >= 2 &&
           name.front() == '[' &&
           name.back() == ']') {
            name = name.substr(1, name.size() - 2);
        }

        if(!ValidName(name)) {
            error = "INVALID NORMALIZED CHEAT NAME";
            return false;
        }

        output += "[" + name + "]\n";
        output += normalized;
        output += "\n";

        if(output.size() > 512 * 1024) {
            error = "EXPORT TOO LARGE";
            output.clear();
            return false;
        }
    }

    return true;
}

}
