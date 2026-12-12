#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mod_package {

enum class Kind { RomFs, ExeFs, Ips };
enum class PathError { NoModRoot, UnsafePath, WrongTitle, UnsupportedFile };

struct Target {
    Kind kind;
    std::string name;
    std::string patchset;
    bool titleExplicit = false;
    std::string root;
    bool emulator = false;
};

std::string asciiLower(std::string_view text);
bool hexId(std::string_view text, std::size_t length);
bool safeName(std::string_view text);
bool archiveName(std::string_view text);
bool safeArchivePath(std::string_view path);
bool documentationFile(std::string_view path);
// Atmosphère accepts IPS and IPS32 payloads under the .ips extension.
std::string patchBuild(std::string_view filename, bool allowIps32Extension = false);
bool exactBuild(std::string_view filename, std::string_view fullBuild);
bool prefixBuild(std::string_view filename, std::string_view fullBuild);
std::optional<Target> archiveTarget(std::string_view pathname, std::string_view title,
                                    PathError* error = nullptr);
bool validIps(std::string_view data);
const char* name(Kind kind);

} // namespace mod_package
