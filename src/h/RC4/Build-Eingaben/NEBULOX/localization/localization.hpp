#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace localization {

enum class Language : std::uint8_t { German, English, Spanish, Polish, Russian };
enum class Content : std::uint8_t { Interface, Verbatim, LanguageName, Localized };

inline constexpr Language Languages[]{Language::German, Language::English, Language::Spanish,
                                      Language::Polish, Language::Russian};
Language fromPreference(int value);
const char* name(Language language);
std::u16string_view requiredGlyphs(Language language);

// Returns a view into the original text, the catalog, or the supplied scratch buffer.
std::string_view translate(std::string_view text, Language language, std::string& scratch);
std::string owned(std::string_view text, Language language);

} // namespace localization
