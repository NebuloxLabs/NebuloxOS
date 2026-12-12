#include "expansion_health.hpp"
#include <charconv>

namespace expansion::health {
std::string atmosphereVersion(std::uint64_t bits) {
    return std::to_string((bits >> 56) & 255) + '.' + std::to_string((bits >> 48) & 255) + '.' +
           std::to_string((bits >> 40) & 255);
}

std::vector<Error> errorsFromLog(std::string_view contents) {
    std::vector<Error> errors;
    while (!contents.empty()) {
        const auto end = contents.rfind('\n');
        const auto start = end == contents.npos ? end : contents.rfind('\n', end == 0 ? 0 : end - 1);
        if (end == contents.npos || end == 0) break;
        const auto from = start == contents.npos ? 0 : start + 1;
        auto line = contents.substr(from, end - from);
        contents = contents.substr(0, from);
        const auto phasePos = line.find(" phase=");
        const auto codePos = line.find(" rc=0x");
        if (phasePos == line.npos || codePos == line.npos) continue;
        auto phase = line.substr(phasePos + 7);
        phase = phase.substr(0, phase.find(' '));
        auto code = line.substr(codePos + 6);
        code = code.substr(0, code.find(' '));
        std::uint32_t value = 0;
        if (phase.empty() || phase.size() > 42 ||
            phase.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != phase.npos ||
            code.size() != 8) continue;
        const auto parsed = std::from_chars(code.data(), code.data() + code.size(), value, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != code.data() + code.size() || !value) continue;
        errors.push_back({std::string(phase), value});
        if (errors.size() == 24) break;
    }
    return errors;
}
} // namespace expansion::health
