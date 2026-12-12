#include "expansion_profiles.hpp"
#include <charconv>

namespace expansion {
namespace {
constexpr std::string_view Header = "NBX-DISPLAY/1\n";
std::optional<int> take(std::string_view& input, char end) {
    const auto separator = input.find(end);
    if (separator == input.npos || separator == 0) return {};
    int value = 0;
    const auto parsed = std::from_chars(input.data(), input.data() + separator, value);
    if (parsed.ec != std::errc{} || parsed.ptr != input.data() + separator) return {};
    input.remove_prefix(separator + 1);
    return value;
}
}
std::optional<DisplayProfiles> decodeProfiles(std::string_view text) {
    if (!text.starts_with(Header) || text.size() > 96) return {};
    text.remove_prefix(Header.size());
    const auto mode = take(text, '\n');
    if (!mode || *mode < 0 || *mode > 3) return {};
    DisplayProfiles result;
    result.mode = static_cast<DisplayMode>(*mode);
    for (auto& profile : result.views) {
        const auto size = take(text, ' '), reflections = take(text, ' '), animation = take(text, ' '), contrast = take(text, '\n');
        if (!size || !reflections || !animation || !contrast || *size < 85 || *size > 115 ||
            *reflections < 0 || *reflections > 100 || *animation < 0 || *animation > 100 ||
            *contrast < 0 || *contrast > 1) return {};
        profile = {*size, *reflections, *animation, *contrast != 0};
    }
    if (!text.empty()) return {};
    return result;
}
std::string encodeProfiles(const DisplayProfiles& value) {
    auto output = std::string(Header) + std::to_string(static_cast<int>(value.mode)) + '\n';
    for (const auto& profile : value.views) {
        output += std::to_string(profile.coverScale) + ' ' + std::to_string(profile.reflections) + ' ' +
                  std::to_string(profile.animation) + ' ' + (profile.contrast ? "1\n" : "0\n");
    }
    return output;
}
} // namespace expansion
