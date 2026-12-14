#include "localization.hpp"

#include <algorithm>
#include <array>

namespace localization {
namespace {
struct Entry {
    std::string_view original;
    std::array<std::string_view, 4> translation;
};

constexpr Entry catalog[]{
#include "catalog.inc"
};
struct GermanOverride {
    std::string_view original;
    std::string_view translation;
};
constexpr GermanOverride germanOverrides[]{
    {"Release Notes", "Versionshinweise"},
    {"Gaming Statistics", "Spielstatistik"},
    {"Support Center", "Hilfe"},
    {"Created by NebuloxLabs", "Entwickelt von NebuloxLabs"},
};
constexpr Entry patterns[]{
#include "patterns.inc"
};

std::string_view expand(const Entry& pattern, std::string_view text, std::size_t language,
                        std::string& scratch) {
    std::array<std::string_view, 4> values{};
    auto source = pattern.original;
    while (!source.empty()) {
        const auto open = source.find('{');
        if (open == std::string_view::npos) {
            if (source != text) return {};
            text = {};
            break;
        }
        if (open + 2 >= source.size() || !text.starts_with(source.substr(0, open))) return {};
        text.remove_prefix(open);
        const auto index = static_cast<std::size_t>(source[open + 1] - '0');
        if (index >= values.size() || source[open + 2] != '}') return {};
        source.remove_prefix(open + 3);
        if (source.empty()) {
            if (text.empty()) return {};
            values[index] = text;
            text = {};
            break;
        }
        const auto next = source.find('{');
        const auto separator = source.substr(0, next);
        if (separator.empty()) return {};
        if (next == std::string_view::npos) {
            if (!text.ends_with(separator) || text.size() <= separator.size()) return {};
            values[index] = text.substr(0, text.size() - separator.size());
            text.remove_prefix(values[index].size());
        } else {
            const auto length = text.find(separator);
            if (length == 0 || length == std::string_view::npos) return {};
            values[index] = text.substr(0, length);
            text.remove_prefix(length);
        }
    }
    if (!text.empty()) return {};

    scratch.clear();
    auto message = pattern.translation[language];
    while (!message.empty()) {
        const auto open = message.find('{');
        scratch.append(message.substr(0, open));
        if (open == std::string_view::npos) break;
        if (open + 2 >= message.size()) return {};
        const auto index = static_cast<std::size_t>(message[open + 1] - '0');
        if (index >= values.size() || message[open + 2] != '}' || values[index].empty()) return {};
        scratch.append(values[index]);
        message.remove_prefix(open + 3);
    }
    return scratch;
}
} // namespace

Language fromPreference(int value) {
    if (value < 0 || value >= static_cast<int>(std::size(Languages))) return Language::German;
    return Languages[value];
}

const char* name(Language language) {
    constexpr const char* names[]{"Deutsch", "English", "Español", "Polski", "Русский"};
    return names[static_cast<unsigned>(fromPreference(static_cast<int>(language)))];
}

std::u16string_view requiredGlyphs(Language language) {
    switch (language) {
        case Language::Spanish: return u"áéíóúüñÁÉÍÓÚÜÑ¿¡";
        case Language::Polish: return u"ąćęłńóśźżĄĆĘŁŃÓŚŹŻ";
        case Language::Russian:
            return u"АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯабвгдеёжзийклмнопрстуфхцчшщъыьэюя";
        default: return {};
    }
}

std::string_view translate(std::string_view text, Language language, std::string& scratch) {
    const auto value = static_cast<unsigned>(language);
    if (value >= std::size(Languages) || text.empty()) return text;
    if (language == Language::German) {
        for (const auto& entry : germanOverrides) {
            if (entry.original == text) return entry.translation;
        }
        return text;
    }
    const auto column = value - 1;
    const auto match = std::lower_bound(std::begin(catalog), std::end(catalog), text,
        [](const Entry& entry, std::string_view key) { return entry.original < key; });
    if (match != std::end(catalog) && match->original == text && !match->translation[column].empty())
        return match->translation[column];
    for (const auto& pattern : patterns) {
        const auto prefix = pattern.original.substr(0, pattern.original.find('{'));
        if (pattern.translation[column].empty() || !text.starts_with(prefix)) continue;
        const auto expanded = expand(pattern, text, column, scratch);
        if (!expanded.empty()) return expanded;
    }
    return text;
}

std::string owned(std::string_view text, Language language) {
    std::string scratch;
    return std::string(translate(text, language, scratch));
}

} // namespace localization
