#include "mod_package.hpp"

#include <algorithm>
#include <array>
#include <limits>

namespace mod_package {
namespace {
bool hex(char value) {
    return (value >= '0' && value <= '9') || (value >= 'A' && value <= 'F') ||
           (value >= 'a' && value <= 'f');
}

bool exefsFile(std::string_view name) {
    return name == "main" || name == "rtld" || name == "sdk" ||
           (name.starts_with("subsdk") && name.size() == 7 && name.back() >= '0' && name.back() <= '9');
}

bool romfsFile(std::string_view name) {
    static constexpr std::array blocked{".exe", ".dll", ".bat", ".cmd", ".ps1", ".vbs", ".sh", ".py", ".lua",
                                        ".js", ".jse", ".vbe", ".wsf", ".msi", ".com", ".scr", ".hta",
                                        ".nro", ".nso", ".nsp", ".npdm", ".nca", ".kip", ".xci", ".nsz"};
    return std::ranges::none_of(blocked, [name](auto suffix) { return name.ends_with(suffix); });
}
} // namespace

std::string asciiLower(std::string_view text) {
    std::string output(text);
    for (char& value : output)
        if (value >= 'A' && value <= 'Z') value += 'a' - 'A';
    return output;
}

bool hexId(std::string_view text, std::size_t length) {
    return text.size() == length && std::ranges::all_of(text, hex);
}

bool safeName(std::string_view text) {
    if (text.empty() || text.size() > 180 || text.front() == '.' || text.front() == ' ' ||
        text.back() == '.' || text.back() == ' ') return false;
    if (std::ranges::any_of(text, [](unsigned char c) {
        return c < 32 || c == 127 || std::string_view("/\\:*?\"<>|").find(c) != std::string_view::npos;
    })) return false;
    const auto base = asciiLower(text.substr(0, text.find('.')));
    return base != "con" && base != "prn" && base != "aux" && base != "nul" &&
        !(base.size() == 4 && (base.starts_with("com") || base.starts_with("lpt")) &&
          base.back() >= '0' && base.back() <= '9');
}

bool archiveName(std::string_view text) {
    const auto lower = asciiLower(text);
    return safeName(text) && (lower.ends_with(".zip") || lower.ends_with(".7z") || lower.ends_with(".rar"));
}

std::string patchBuild(std::string_view filename, bool allowIps32Extension) {
    auto id = asciiLower(filename);
    if (allowIps32Extension && id.ends_with(".ips32")) id.resize(id.size() - 6);
    else if (id.ends_with(".ips")) id.resize(id.size() - 4);
    else return {};
    if (id.size() < 16 || id.size() > 64 || id.size() % 2 || !hexId(id, id.size())) return {};
    return id;
}

bool exactBuild(std::string_view filename, std::string_view fullBuild) {
    auto expected = patchBuild(filename, true);
    if (expected.empty() || !hexId(fullBuild, 64)) return false;
    expected.resize(64, '0');
    return expected == asciiLower(fullBuild);
}

bool prefixBuild(std::string_view filename, std::string_view fullBuild) {
    const auto id = patchBuild(filename, true);
    return !id.empty() && fullBuild.size() >= 16 && id.substr(0, 16) == asciiLower(fullBuild.substr(0, 16));
}

bool safeArchivePath(std::string_view path) {
    if (path.ends_with('/')) path.remove_suffix(1);
    if (path.empty() || path.size() > 480) return false;
    for (unsigned depth = 0; depth < 18; ++depth) {
        const auto slash = path.find('/');
        if (!safeName(path.substr(0, slash))) return false;
        if (slash == std::string_view::npos) return true;
        path.remove_prefix(slash + 1);
    }
    return false;
}

bool documentationFile(std::string_view path) {
    const auto leaf = asciiLower(path.substr(path.find_last_of('/') + 1));
    return leaf == "readme.md" || leaf == "readme.txt" || leaf == "license" ||
           leaf == "license.txt" || leaf == "czytaj_mnie.txt";
}

std::optional<Target> archiveTarget(std::string_view path, std::string_view title, PathError* error) {
    const auto reject = [error](PathError reason) -> std::optional<Target> {
        if (error) *error = reason;
        return {};
    };
    if (!safeArchivePath(path) || path.ends_with('/') || !hexId(title, 16))
        return reject(PathError::UnsafePath);

    std::vector<std::string_view> parts;
    for (auto remaining = path; !remaining.empty();) {
        const auto slash = remaining.find('/');
        parts.push_back(remaining.substr(0, slash));
        if (slash == std::string_view::npos) break;
        remaining.remove_prefix(slash + 1);
    }

    std::size_t index = 0;
    bool emulator = false;
    for (; index < parts.size(); ++index) {
        const auto part = asciiLower(parts[index]);
        if (part == "atmosphere" || part == "contents" || part == "romfs" ||
            part == "exefs" || part == "exefs_patches" || hexId(part, 16)) break;
        emulator |= part == "emulator";
    }
    if (index < parts.size() && asciiLower(parts[index]) == "atmosphere") ++index;

    const auto selected = asciiLower(title);
    bool explicitTitle = false;
    if (index < parts.size() && asciiLower(parts[index]) == "contents") {
        if (++index == parts.size() || !hexId(parts[index], 16)) return reject(PathError::NoModRoot);
        if (asciiLower(parts[index++]) != selected) return reject(PathError::WrongTitle);
        explicitTitle = true;
    } else if (index < parts.size() && hexId(parts[index], 16)) {
        if (asciiLower(parts[index++]) != selected) return reject(PathError::WrongTitle);
        explicitTitle = true;
    }
    if (index + 1 >= parts.size()) return reject(PathError::NoModRoot);

    const auto rootName = asciiLower(parts[index++]);
    const auto root = std::string(path.substr(0, parts[index].data() - path.data() - 1));
    if (rootName == "exefs_patches") {
        if (explicitTitle || parts.size() != index + 2) return reject(PathError::UnsupportedFile);
        const auto build = patchBuild(parts[index + 1], true);
        if (build.empty()) return reject(PathError::UnsupportedFile);
        return Target{Kind::Ips, build + ".ips", std::string(parts[index]), false, root, emulator};
    }

    if (rootName == "exefs") {
        const auto file = asciiLower(parts.back());
        if (parts.size() != index + 1 || !exefsFile(file)) return reject(PathError::UnsupportedFile);
        return Target{Kind::ExeFs, file, {}, explicitTitle, root, emulator};
    }
    if (rootName != "romfs") return reject(PathError::NoModRoot);
    if (!romfsFile(asciiLower(parts.back()))) return reject(PathError::UnsupportedFile);
    return Target{Kind::RomFs, std::string(path.substr(parts[index].data() - path.data())), {},
                  explicitTitle, root, emulator};
}

bool validIps(std::string_view data) {
    const bool ips32 = data.starts_with("IPS32");
    if (!ips32 && !data.starts_with("PATCH")) return false;
    const auto end = ips32 ? std::string_view("EEOF") : std::string_view("EOF");
    const unsigned offsetBytes = ips32 ? 4 : 3;
    std::size_t position = 5;
    unsigned records = 0;
    const auto number = [&](unsigned n) {
        std::uint64_t result = 0;
        while (n--) result = (result << 8) | static_cast<unsigned char>(data[position++]);
        return result;
    };
    while (data.size() - position >= offsetBytes) {
        if (data.substr(position, offsetBytes) == end) return records && position + offsetBytes == data.size();
        if (data.size() - position < offsetBytes + 2 || ++records > 250000) return false;
        const auto offset = number(offsetBytes);
        auto length = number(2);
        if (!length) {
            if (data.size() - position < 3) return false;
            length = number(2);
            if (!length) return false;
            ++position;
        } else {
            if (length > data.size() - position) return false;
            position += length;
        }
        if (offset + length > std::numeric_limits<std::uint32_t>::max()) return false;
    }
    return false;
}

const char* name(Kind kind) {
    switch (kind) {
        case Kind::RomFs: return "romfs";
        case Kind::ExeFs: return "exefs";
        case Kind::Ips: return "IPS / IPS32";
    }
    return "";
}
} // namespace mod_package
