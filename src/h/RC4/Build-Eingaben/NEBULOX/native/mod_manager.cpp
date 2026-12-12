#include "sd_paths.hpp"
#include "mod_manager.hpp"
#include "shared_cheats.hpp"

#include <switch.h>
#include <archive.h>
#include <archive_entry.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace mod_manager {
namespace {
using mod_package::Kind;
constexpr std::size_t FileLimit = 512;
constexpr std::uint64_t ByteLimit = 128ULL * 1024 * 1024;
constexpr std::uint64_t IpsLimit = 4ULL * 1024 * 1024;
constexpr std::string_view Device = "sdmc:";
constexpr std::string_view Base = nebulox::sd::Mods;
using Stream = std::unique_ptr<FILE, decltype(&std::fclose)>;
using Directory = std::unique_ptr<DIR, decltype(&closedir)>;

std::string hex(const u8* bytes, std::size_t count) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string out;
    out.reserve(count * 2);
    for (std::size_t i = 0; i < count; ++i) {
        out += digits[bytes[i] >> 4];
        out += digits[bytes[i] & 15];
    }
    return out;
}

std::string titleText(std::uint64_t id) {
    char text[17]{};
    std::snprintf(text, sizeof(text), "%016llX", static_cast<unsigned long long>(id));
    return text;
}

std::string workspace(std::string_view path) { return std::string(Base) + "/" + std::string(path); }

enum class Node { Missing, File, Directory, Error };
Node inspect(const std::string& path) {
    struct stat info{};
    if (::lstat(path.c_str(), &info)) return errno == ENOENT ? Node::Missing : Node::Error;
    if (S_ISREG(info.st_mode)) return Node::File;
    if (S_ISDIR(info.st_mode)) return Node::Directory;
    return Node::Error;
}

std::string nextInstallId() {
    const auto managed = workspace("managed") + "/";
    const auto history = workspace("history") + "/";
    const auto trash = workspace("trash") + "/";
    // A restarted device can reuse a tick. Never take an ID whose manifest or
    // recoverable files already exist, even when the active mod is gone.
    for (unsigned attempt = 0; attempt < 8; ++attempt) {
        const auto id = titleText(armGetSystemTick());
        if (inspect(managed + id) == Node::Missing && inspect(history + id) == Node::Missing &&
            inspect(trash + id) == Node::Missing && inspect(managed + "partial-" + id) == Node::Missing)
            return id;
    }
    return {};
}

bool createTree(const std::string& path) {
    auto offset = path.find('/') + 1;
    while (offset <= path.size()) {
        const auto slash = path.find('/', offset);
        const auto prefix = path.substr(0, slash);
        if (::mkdir(prefix.c_str(), 0777) != 0 && (errno != EEXIST || inspect(prefix) != Node::Directory)) return false;
        if (slash == std::string::npos) return true;
        offset = slash + 1;
    }
    return false;
}

std::optional<std::vector<std::string>> children(const std::string& path, std::size_t limit) {
    if (inspect(path) == Node::Missing) return std::vector<std::string>{};
    Directory directory(opendir(path.c_str()), closedir);
    if (!directory) return {};
    std::vector<std::string> names;
    for (;;) {
        errno = 0;
        const auto* item = readdir(directory.get());
        if (!item) {
            if (errno) return {};
            std::ranges::sort(names);
            return names;
        }
        std::string_view name(item->d_name);
        if (name == "." || name == "..") continue;
        if (names.size() == limit) return {};
        names.emplace_back(name);
    }
}

bool renameDirectory(const std::string& from, const std::string& to) {
    auto* fs = fsdevGetDeviceFileSystem("sdmc");
    return fs && from.starts_with(Device) && to.starts_with(Device) &&
           R_SUCCEEDED(fsFsRenameDirectory(fs, from.c_str() + Device.size(), to.c_str() + Device.size()));
}

bool deleteOwnedTree(const std::string& path) {
    auto* fs = fsdevGetDeviceFileSystem("sdmc");
    return fs && path.starts_with(Base) &&
           R_SUCCEEDED(fsFsDeleteDirectoryRecursively(fs, path.c_str() + Device.size()));
}

bool roomFor(std::uint64_t bytes) {
    auto* fs = fsdevGetDeviceFileSystem("sdmc");
    s64 free = 0;
    return fs && R_SUCCEEDED(fsFsGetFreeSpace(fs, "/", &free)) && free > 0 &&
           static_cast<u64>(free) >= (bytes + 4ULL * 1024 * 1024);
}

Stream newFile(const std::string& path) {
    const auto fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return {nullptr, std::fclose};
    auto* file = fdopen(fd, "wb");
    if (!file) { ::close(fd); ::unlink(path.c_str()); }
    return {file, std::fclose};
}

bool finish(Stream& file) {
    if (!file) return false;
    const bool synced = std::fflush(file.get()) == 0 && fsync(fileno(file.get())) == 0;
    return std::fclose(file.release()) == 0 && synced;
}

struct Evidence {
    std::uint64_t title = 0;
    std::string gameIdentity, build;
};

Evidence evidence(const Game& game, bool allowCache = true) {
    // The management worker serializes reads and writes for these views.
    static Evidence observed;
    const auto full = shared_cheats::runningModuleId(game.title);
    const auto signature = shared_cheats::programContentIdentity(game.title);
    if (!full.empty() && !signature.empty()) observed = {game.title, signature, full};
    if (!full.empty()) return {game.title, signature, full};
    if (allowCache && observed.title == game.title && !signature.empty() && observed.gameIdentity == signature)
        return observed;
    return {game.title, signature, {}};
}

std::string clean(std::string_view text) {
    auto result = std::string(text.substr(0, 180));
    for (auto& ch : result) if (static_cast<unsigned char>(ch) < 32 || ch == 127) ch = ' ';
    return result.empty() ? "—" : result;
}

std::string target(const Game& game, std::string_view id, Kind kind, std::string_view root = Device) {
    if (kind == Kind::Ips) return std::string(root) + "/atmosphere/exefs_patches/NEBULOX-" + std::string(id);
    return std::string(root) + "/atmosphere/contents/" + titleText(game.title) + "/" + mod_package::name(kind);
}

bool wellNamed(const File& file, Kind kind, const Game& game) {
    std::string candidate;
    if (kind == Kind::Ips) candidate = "exefs_patches/set/" + file.path;
    else candidate = std::string(mod_package::name(kind)) + "/" + file.path;
    const auto parsed = mod_package::archiveTarget(candidate, titleText(game.title));
    return parsed && parsed->kind == kind && parsed->name == file.path;
}

struct Record { Game game; Plan plan; };
std::optional<Record> readRecord(const Game& game, std::string_view id, const std::string& directory) {
    if (!mod_package::hexId(id, 16) || inspect(directory + "/manifest.tsv") != Node::File) return {};
    struct stat info{};
    if (::stat((directory + "/manifest.tsv").c_str(), &info) || info.st_size <= 0 || info.st_size > 512 * 1024) return {};
    Stream input(std::fopen((directory + "/manifest.tsv").c_str(), "rb"), std::fclose);
    if (!input) return {};
    std::string text(static_cast<std::size_t>(info.st_size), '\0');
    if (std::fread(text.data(), 1, text.size(), input.get()) != text.size()) return {};
    std::istringstream lines(text);
    std::string magic, title, type, source, experimental;
    Record record{game, {}};
    auto& plan = record.plan;
    if (!std::getline(lines, magic) || magic != "NEBULOX-MOD-2" ||
        !std::getline(lines, title) || title != titleText(game.title) ||
        !std::getline(lines, type) || (type != "0" && type != "1" && type != "2") ||
        !std::getline(lines, source) || source.size() != 1 || source[0] < '0' || source[0] > '2' ||
        !std::getline(lines, experimental) || (experimental != "0" && experimental != "1") ||
        !std::getline(lines, record.game.version) || !std::getline(lines, plan.build) ||
        !std::getline(lines, plan.installedIdentity) || !std::getline(lines, plan.package.name) ||
        !std::getline(lines, plan.package.author)) return {};
    plan.package.id = id;
    plan.package.kind = static_cast<Kind>(type[0] - '0');
    plan.package.source = static_cast<Source>(source[0] - '0');
    plan.package.managed = true;
    plan.package.experimental = experimental == "1";
    plan.package.version = record.game.version;
    plan.package.build = plan.build;
    std::set<std::string> names;
    std::string row;
    while (std::getline(lines, row)) {
        std::istringstream values(row);
        File file;
        if (!(values >> file.hash >> file.size) || values.get() != '\t' ||
            !std::getline(values, file.path) || !mod_package::hexId(file.hash, 64) ||
            file.size > ByteLimit - plan.size || plan.files.size() == FileLimit ||
            !wellNamed(file, *plan.package.kind, game) ||
            !names.insert(mod_package::asciiLower(file.path)).second) return {};
        plan.size += file.size;
        plan.files.push_back(std::move(file));
    }
    if (plan.files.empty()) return {};
    plan.package.size = plan.size;
    return record;
}

bool writeRecord(const Game& game, const Plan& plan, const std::string& dir) {
    auto file = newFile(dir + "/manifest.tsv");
    if (!file) return false;
    if (std::fprintf(file.get(), "NEBULOX-MOD-2\n%s\n%d\n%d\n%d\n%s\n%s\n%s\n%s\n%s\n",
        titleText(game.title).c_str(), static_cast<int>(*plan.package.kind), static_cast<int>(plan.package.source),
        plan.package.experimental, clean(game.version).c_str(), plan.build.c_str(), plan.installedIdentity.c_str(),
        clean(plan.package.name).c_str(), clean(plan.package.author).c_str()) < 0) return false;
    for (const auto& entry : plan.files) {
        if (std::fprintf(file.get(), "%s %llu\t%s\n", entry.hash.c_str(),
                         static_cast<unsigned long long>(entry.size), entry.path.c_str()) < 0) return false;
    }
    return finish(file);
}

std::string fileHash(const std::string& path, std::uint64_t expected, const std::atomic_bool& cancel) {
    if (inspect(path) != Node::File) return {};
    Stream f(std::fopen(path.c_str(),"rb"),std::fclose);
    if (!f) return {};
    Sha256Context hash{};
    sha256ContextCreate(&hash);
    auto buffer = std::make_unique<u8[]>(32768);
    while (!cancel.load()) {
        const auto read = std::fread(buffer.get(), 1, 32768, f.get());
        if (read > expected || std::ferror(f.get())) return {};
        expected -= read;
        if (!read) {
            if (expected != 0) return {};
            u8 digest[32];
            sha256ContextGetHash(&hash,digest);
            return hex(digest,sizeof(digest));
        }
        sha256ContextUpdate(&hash,buffer.get(),read);
    }
    return {};
}

bool verifyTree(const std::string& root, const Plan& plan, const std::atomic_bool& cancel) {
    if (inspect(root) != Node::Directory) return false;
    std::map<std::string, const File*> expected;
    std::set<std::string> folders;
    for (const auto& file : plan.files) {
        expected.emplace(file.path, &file);
        for (auto slash = file.path.find('/'); slash != std::string::npos; slash = file.path.find('/',slash+1))
            folders.insert(file.path.substr(0,slash));
    }
    std::vector<std::string> todo{""};
    while (!todo.empty() && !cancel.load()) {
        const auto prefix = std::move(todo.back());
        todo.pop_back();
        const auto names = children(root + "/" + prefix, FileLimit);
        if (!names) return false;
        for (const auto& name : *names) {
            const auto relative = prefix + name;
            const auto path = root + "/" + relative;
            if (folders.contains(relative) && inspect(path) == Node::Directory) {
                todo.push_back(relative + "/");
            } else {
                const auto entry = expected.find(relative);
                if (entry == expected.end() || fileHash(path, entry->second->size, cancel) != entry->second->hash)
                    return false;
                expected.erase(entry);
            }
        }
    }
    return !cancel.load() && expected.empty();
}

State locate(Record& record, const std::string& directory, std::string_view root) {
    auto& item = record.plan.package;
    const auto active = target(record.game,item.id,*item.kind,root);
    const auto enabled = inspect(active);
    const auto stored = inspect(directory + "/stored");
    const auto removed = inspect(directory + "/removed");
    if (enabled == Node::Directory && stored == Node::Missing && removed == Node::Missing) {
        item.path = active;
        return item.state = State::Enabled;
    }
    if (stored == Node::Directory && removed == Node::Missing) {
        item.path = directory + "/stored";
        return item.state = enabled == Node::Missing ? State::Disabled : State::Conflict;
    }
    if (removed == Node::Directory && stored == Node::Missing) {
        item.path = directory + "/removed";
        return item.state = State::Removed;
    }
    item.path = directory;
    return item.state = State::Conflict;
}

// ZIP, 7z and RAR are recognized by the payload rather than the download's .part name.
std::string_view archiveFormat(const std::string& path) {
    Stream input(std::fopen(path.c_str(),"rb"),std::fclose);
    if (!input) return {};
    std::array<char,256> bytes{};
    const std::string_view first(bytes.data(),std::fread(bytes.data(),1,bytes.size(),input.get()));
    if (first.starts_with("PK\x03\x04") || first.starts_with("PK\x05\x06")) return "ZIP";
    if (first.starts_with("7z\xbc\xaf\x27\x1c")) return "7z";
    if (first.starts_with("Rar!\x1a\x07")) return "RAR";
    auto text = first;
    if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
    const auto content = text.find_first_not_of(" \t\r\n");
    if (content != std::string_view::npos && text[content] == '<') return "HTML";
    return {};
}

bool reserveTargetPath(std::map<std::string,std::pair<std::string,bool>>& paths, const std::string& path) {
    for (auto end = path.find('/');; end = path.find('/',end + 1)) {
        const bool isFile = end == std::string::npos;
        auto name = path.substr(0,end);
        const auto key = mod_package::asciiLower(name);
        const auto [entry, inserted] = paths.try_emplace(key,std::move(name),isFile);
        if (!inserted && (isFile || entry->second.second || entry->second.first != path.substr(0,end))) return false;
        if (isFile) return true;
    }
}

Reply fromMessage(std::string message, bool changed = false) { return {{},{},std::move(message),changed}; }

const char* archiveFailure(archive* package, std::string_view format) {
    const auto* raw = archive_error_string(package);
    const auto error = raw ? mod_package::asciiLower(raw) : std::string{};
    if (error.find("unsupported") != std::string::npos || error.find("not supported") != std::string::npos)
        return "Archiv verwendet ein nicht unterstütztes Format oder Kompressionsverfahren.";
    return format == "ZIP" ? "ZIP beschädigt oder unvollständig." : "Archiv beschädigt oder unvollständig.";
}

const char* targetFailure(mod_package::PathError issue) {
    switch (issue) {
        case mod_package::PathError::WrongTitle: return "Title-ID im Archiv stimmt nicht mit dem ausgewählten Spiel überein.";
        case mod_package::PathError::UnsafePath: return "Archiv enthält einen unsicheren Pfad.";
        case mod_package::PathError::UnsupportedFile: return "Mod-Ordner enthält einen nicht unterstützten Dateityp.";
        default: return "Keine eindeutige Atmosphère-Modstruktur. Unbekannte Dateien liegen außerhalb des Mod-Ordners.";
    }
}

bool readVersionClaim(std::string_view text, std::string_view title, std::string& version) {
    const auto lower = mod_package::asciiLower(text);
    std::istringstream lines(lower);
    std::string line;
    constexpr std::string_view label = "title id: ";
    const auto selected = mod_package::asciiLower(title);
    while (std::getline(lines,line)) {
        std::string_view entry(line);
        if (entry.ends_with('\r')) entry.remove_suffix(1);
        if (!entry.starts_with(label) || entry.size() < label.size() + 16) continue;
        entry.remove_prefix(label.size());
        const auto declaredTitle = entry.substr(0,16);
        entry.remove_prefix(16);
        for (const std::string_view qualifier : {", wersja gry ", ", game version "}) {
            if (!entry.starts_with(qualifier)) continue;
            const auto value = entry.substr(qualifier.size());
            if (value.empty() || value.size() > 20 || value.front() == '.' || value.back() == '.' ||
                value.find("..") != std::string_view::npos || std::ranges::count(value,'.') != 2 ||
                !std::ranges::all_of(value,[](char c) { return c == '.' || (c >= '0' && c <= '9'); })) continue;
            if (declaredTitle != selected || (!version.empty() && value != version)) return false;
            version = value;
        }
    }
    return true;
}

Reply readPackage(const Request& request, const std::string& unpack,
                  const Evidence& build, const std::atomic_bool& cancel) {
    const auto& item = request.plan ? request.plan->package : request.item;
    const auto inbox = workspace("import") + "/";
    const auto downloadRoot = workspace("downloads") + "/";
    const bool downloaded = item.path.starts_with(downloadRoot) &&
        mod_package::safeName(std::string_view(item.path).substr(downloadRoot.size()));
    if (!(downloaded || (item.path.starts_with(inbox) &&
          mod_package::safeName(std::string_view(item.path).substr(inbox.size())))) || inspect(item.path) != Node::File)
        return fromMessage("Archiv fehlt oder liegt außerhalb des Mod-Stagings.");
    struct stat info{};
    if (::lstat(item.path.c_str(), &info) || info.st_size <= 0) return fromMessage("Archiv ist leer oder nicht lesbar.");
    if (static_cast<u64>(info.st_size) > ByteLimit) return fromMessage("Archiv überschreitet die Größenbegrenzung.");
    if (downloaded && static_cast<u64>(info.st_size) != item.size)
        return fromMessage("Download unvollständig. Dateigröße weicht von der Anbieterangabe ab.");
    const auto format = archiveFormat(item.path);
    if (format == "HTML") return fromMessage("Die Datei enthält eine HTML-Antwort statt eines Archivs.");
    if (format.empty()) return fromMessage("Archivformat nicht unterstützt. Erwartet werden ZIP, 7z oder RAR.");

    using Archive = std::unique_ptr<archive, decltype(&archive_read_free)>;
    Archive package(archive_read_new(),archive_read_free);
    if (!package) return fromMessage("Nicht genügend Arbeitsspeicher für die Archivprüfung.");
    archive_read_support_format_zip_seekable(package.get());
    archive_read_support_format_7zip(package.get());
    archive_read_support_format_rar(package.get());
    archive_read_support_format_rar5(package.get());
    if (archive_read_open_filename(package.get(),item.path.c_str(),32768) != ARCHIVE_OK)
        return fromMessage(archiveFailure(package.get(),format));

    Plan result;
    result.package = item;
    result.package.kind.reset();
    result.archiveFormat = format;
    result.archiveSize = static_cast<u64>(info.st_size);
    result.installedIdentity = build.gameIdentity;
    const auto title = titleText(request.game.title);
    std::string selectedRoot;
    std::map<std::string,std::pair<std::string,bool>> destinations;
    std::set<std::string> patchIds;
    archive_entry* header = nullptr;
    auto buffer = std::make_unique<char[]>(32768);
    unsigned headers = 0;
    std::uint64_t expanded = 0;
    const bool marioSwitchPack = request.game.title == 0x0100B99019412000ULL &&
        item.source == Source::GitHub && item.author == "StevensND" && item.name == "MvsDK_Disable_DOF_IPS.zip";
    bool matchedExactPatch = false;
    bool sawForeignPatch = false;
    bool ignoredEmulator = false;
    int status = ARCHIVE_OK;
    while (!cancel.load() && (status = archive_read_next_header(package.get(), &header)) == ARCHIVE_OK) {
        const auto* raw = archive_entry_pathname_utf8(header);
        if (!raw) raw = archive_entry_pathname(header);
        if (++headers > 2048) return fromMessage("Archiv enthält zu viele Einträge.");
        if (!raw || !mod_package::safeArchivePath(raw) || archive_entry_symlink(header) || archive_entry_hardlink(header))
            return fromMessage("Archiv enthält unsichere Pfade oder Verknüpfungen.");
        if (archive_entry_is_encrypted(header) > 0) return fromMessage("Verschlüsselte Archive werden nicht unterstützt.");
        if (archive_entry_filetype(header) == AE_IFDIR) continue;
        if (archive_entry_filetype(header) != AE_IFREG) return fromMessage("Archiv enthält einen nicht unterstützten Dateityp.");
        const auto size = archive_entry_size(header);
        if (size < 0 || static_cast<u64>(size) > ByteLimit - expanded)
            return fromMessage("Entpackte Daten überschreiten die Größenbegrenzung.");
        expanded += static_cast<u64>(size);

        auto pathIssue = mod_package::PathError::NoModRoot;
        auto placement = mod_package::archiveTarget(raw,title,&pathIssue);
        const auto lower = mod_package::asciiLower(raw);
        const bool knownVersion = marioSwitchPack &&
            (lower == "1.0.0/37ce685a99f0bc0fb72132c40015f101ecb81c46.ips" ||
             lower == "1.0.1/43ae51ee9766867da5f1272ca0d3d8a60ac53296.ips");
        if (!placement && knownVersion)
            placement = mod_package::Target{Kind::Ips,lower.substr(6),"Disable DOF",true,"Disable DOF"};

        const bool documentation = !placement && pathIssue == mod_package::PathError::NoModRoot &&
                                   mod_package::documentationFile(raw);
        // A labelled emulator RomFS is ignored only if a separate title-bound
        // Switch RomFS exists. Never use it as the sole installation source.
        if (placement && placement->emulator) {
            if (placement->kind != Kind::RomFs || placement->titleExplicit)
                return fromMessage("Emulator-Ordner und Switch-Ziel sind nicht eindeutig getrennt.");
            ignoredEmulator = true;
            placement.reset();
        } else if (!placement && !documentation) {
            return fromMessage(targetFailure(pathIssue));
        }

        const bool patch = placement && placement->kind == Kind::Ips;
        Stream out(nullptr,std::fclose);
        if (placement) {
            if (result.files.size() == FileLimit) return fromMessage("Mod enthält zu viele Dateien.");
            if (result.package.kind && (*result.package.kind != placement->kind || selectedRoot != placement->root))
                return fromMessage("Mehrere Atmosphère-Installationsziele im Archiv gefunden.");
            selectedRoot = placement->root;
            result.package.kind = placement->kind;
            result.titleExplicit = placement->titleExplicit;
            if (!reserveTargetPath(destinations,placement->name))
                return fromMessage("Doppelte Dateinamen oder Datei-/Ordnerkonflikt im Mod-Ziel.");
            if (patch) {
                if (size <= 0 || static_cast<u64>(size) > IpsLimit)
                    return fromMessage("IPS-/IPS32-Datei ist leer oder zu groß.");
                if (!result.patchset.empty() && result.patchset != placement->patchset)
                    return fromMessage("Mehrere IPS-Patchsets im Archiv gefunden.");
                result.patchset = placement->patchset;
                auto id = mod_package::patchBuild(placement->name);
                id.resize(64,'0');
                if (!patchIds.insert(std::move(id)).second)
                    return fromMessage("Mehrere Patchdateien für dieselbe NSO-Build-ID gefunden.");
                const bool exact = mod_package::exactBuild(placement->name,build.build);
                matchedExactPatch |= exact;
                sawForeignPatch |= !exact && !knownVersion;
            }
            if (!unpack.empty()) {
                const std::string path = unpack + "/" + placement->name;
                if (!createTree(path.substr(0,path.find_last_of('/'))) || !(out = newFile(path)))
                    return fromMessage("Datei konnte im Staging nicht sicher angelegt werden.");
            }
        }

        Sha256Context hash{};
        if (placement) sha256ContextCreate(&hash);
        std::string patchData;
        std::string instructions;
        constexpr std::size_t InstructionLimit = 32 * 1024;
        std::uint64_t written = 0;
        std::array<char,4> magic{};
        std::size_t magicSize = 0;
        while (!cancel.load()) {
            const auto count = archive_read_data(package.get(),buffer.get(),32768);
            if (count < 0) return fromMessage(archiveFailure(package.get(),format));
            if (static_cast<u64>(count) > static_cast<u64>(size) - written)
                return fromMessage("Archivgröße stimmt nicht mit den entpackten Daten überein.");
            if (!count) break;
            written += static_cast<u64>(count);
            if (documentation && static_cast<u64>(size) <= InstructionLimit)
                instructions.append(buffer.get(),static_cast<std::size_t>(count));
            if (!placement) continue;
            if (magicSize < magic.size()) {
                const auto take = std::min(magic.size() - magicSize,static_cast<std::size_t>(count));
                std::memcpy(magic.data() + magicSize,buffer.get(),take);
                magicSize += take;
            }
            if (patch) patchData.append(buffer.get(),static_cast<std::size_t>(count));
            sha256ContextUpdate(&hash,buffer.get(),static_cast<std::size_t>(count));
            if (out && std::fwrite(buffer.get(),1,static_cast<std::size_t>(count),out.get()) != static_cast<std::size_t>(count))
                return fromMessage("Schreiben ins Staging fehlgeschlagen. microSD und freien Speicher prüfen.");
        }
        if (cancel.load()) return fromMessage("Paketprüfung abgebrochen.");
        if (written != static_cast<u64>(size)) return fromMessage(archiveFailure(package.get(),format));
        if (out && !finish(out)) return fromMessage("Staging-Datei konnte nicht sicher gespeichert werden.");
        if (!instructions.empty() && !readVersionClaim(instructions,title,result.documentedVersion))
            return fromMessage("Anleitung enthält eine abweichende Title-ID oder widersprüchliche Spielversionen.");
        if (!placement) continue;
        if (patch && !mod_package::validIps(patchData)) return fromMessage("IPS-/IPS32-Patch beschädigt oder ungültig.");
        if (placement->kind == Kind::ExeFs && std::string_view(magic.data(),4) != "NSO0")
            return fromMessage("ExeFS enthält keine gültige NSO-Datei.");
        u8 digest[32];
        sha256ContextGetHash(&hash,digest);
        result.files.push_back({placement->name,hex(digest,32),written});
        result.size += written;
    }
    if (cancel.load()) return fromMessage("Paketprüfung abgebrochen.");
    if (status != ARCHIVE_EOF) return fromMessage(archiveFailure(package.get(),format));
    if (result.files.empty() ||
        (ignoredEmulator && (!result.titleExplicit || result.package.kind != Kind::RomFs)))
        return fromMessage("Keine Atmosphère-Modstruktur für dieses Switch-Spiel gefunden.");
    if (!result.documentedVersion.empty() && !request.game.version.empty() &&
        result.documentedVersion != request.game.version)
        return fromMessage("Anleitung nennt Spielversion " + result.documentedVersion +
                           ". Installiert ist " + request.game.version + ".");
    if (result.package.kind == Kind::Ips) {
        if (build.build.empty() || build.gameIdentity.empty())
            return fromMessage("NSO-Build-ID unbekannt. Spiel starten und mit HOME zurückkehren.");
        if (!matchedExactPatch || sawForeignPatch)
            return fromMessage("IPS-Patchset enthält keine passende oder eine nicht zugeordnete NSO-Build-ID.");
    }
    result.package.experimental = result.package.kind != Kind::Ips;
    if (result.package.kind != Kind::RomFs) result.build = build.build;
    result.package.build = result.build;
    result.package.version = request.game.version;
    return {{},std::move(result),{}};
}

std::string patchConflict(const Plan& plan) {
    const std::string root = "sdmc:/atmosphere/exefs_patches";
    const auto folders = children(root,512);
    if (!folders) return "Bestehende IPS-Patchsets konnten nicht gelesen werden.";
    std::set<std::string> buildIds;
    for (const auto& file : plan.files) {
        auto id = mod_package::patchBuild(file.path);
        id.resize(64,'0');
        buildIds.insert(std::move(id));
    }
    for (const auto& folder : *folders) {
        const auto node = inspect(root + "/" + folder);
        if (node == Node::Error) return "Ein bestehendes IPS-Patchset konnte nicht geprüft werden.";
        if (node != Node::Directory) continue;
        const auto files = children(root + "/" + folder,512);
        if (!files) return "Ein bestehendes IPS-Patchset konnte nicht gelesen werden.";
        for (const auto& file : *files) {
            auto id = mod_package::patchBuild(file);
            if (id.empty()) continue;
            id.resize(64,'0');
            if (buildIds.contains(id)) return "Build-ID bereits belegt: " + root + "/" + folder + "/" + file;
        }
    }
    return {};
}

std::string installConflict(const Plan& plan, const std::string& active) {
    const auto kind = *plan.package.kind;
    if (kind == Kind::Ips) return patchConflict(plan);
    for (const auto& path : {active, active + (kind == Kind::RomFs ? ".bin" : ".nsp")}) {
        const auto node = inspect(path);
        if (node == Node::Error) return "Ziel konnte nicht geprüft werden: " + path;
        if (node != Node::Missing) return "Vorhandene Dateien belegen das Ziel: " + path;
        const auto dir = path.substr(0,path.find_last_of('/'));
        if (inspect(dir) == Node::File || inspect(dir) == Node::Error)
            return "Übergeordneter Zielordner ist belegt: " + dir;
    }
    return {};
}

Reply inspectPackage(const Request& request, const std::atomic_bool& cancel) {
    auto result = readPackage(request,{},evidence(request.game),cancel);
    if (!result.plan) return result;
    auto& plan = *result.plan;
    const auto kind = *plan.package.kind;
    plan.installTarget = target(request.game,kind == Kind::Ips ? "<Mod-ID>" : "",kind);
    plan.conflict = installConflict(plan,plan.installTarget);
    result.message = plan.conflict.empty() ? "Ziel frei. Installation legt den Mod geprüft und deaktiviert ab." : plan.conflict;
    return result;
}

Reply install(const Request& request, const std::atomic_bool& cancel) {
    if (!request.confirmed || !request.plan || request.plan->size > ByteLimit || !request.plan->package.kind)
        return fromMessage("Installation braucht eine gültige Vorschau und Bestätigung.");
    if (!roomFor(request.plan->size)) return fromMessage("Nicht genügend freier Speicher für die Installation.");
    const auto id = nextInstallId();
    if (id.empty()) return fromMessage("Freie Mod-ID im Staging konnte nicht reserviert werden.");
    const auto active = target(request.game,id,*request.plan->package.kind);
    if (const auto conflict = installConflict(*request.plan,active); !conflict.empty())
        return fromMessage(conflict);
    if (inspect(active) != Node::Missing) return fromMessage("Ziel ist bereits belegt.");
    const auto managed = workspace("managed");
    const auto stage = managed + "/partial-" + id;
    if (!createTree(managed) || ::mkdir(stage.c_str(),0777) != 0)
        return fromMessage("Staging-Ordner konnte nicht erstellt werden.");
    const auto reject = [&](std::string message) {
        if (!deleteOwnedTree(stage)) message += " Staging ist für die Wiederherstellung erhalten.";
        return fromMessage(std::move(message));
    };
    auto result = readPackage(request,stage + "/stored",evidence(request.game),cancel);
    if (!result.plan) return reject(result.message);
    const auto& plan = *result.plan;
    const auto& preview = *request.plan;
    if (plan.files != preview.files || plan.package.kind != preview.package.kind ||
        plan.package.experimental != preview.package.experimental || plan.titleExplicit != preview.titleExplicit ||
        plan.archiveFormat != preview.archiveFormat || plan.archiveSize != preview.archiveSize ||
        plan.documentedVersion != preview.documentedVersion ||
        plan.package.version != preview.package.version || plan.build != preview.build ||
        plan.installedIdentity != preview.installedIdentity)
        return reject("Paket, Spielversion oder Build-ID hat sich seit der Vorschau geändert.");
    if (const auto conflict = installConflict(plan,active); !conflict.empty()) return reject(conflict);
    if (inspect(active) != Node::Missing) return reject("Ziel ist bereits belegt. Vorhandene Dateien bleiben erhalten.");
    if (!verifyTree(stage + "/stored",plan,cancel) || !writeRecord(request.game,plan,stage) ||
        !readRecord(request.game,id,stage) || !renameDirectory(stage,managed + "/" + id))
        return reject("Dateiverifikation, Manifest oder Speichern auf der microSD fehlgeschlagen.");
    // Staging and the published disabled copy are on the same filesystem. Only
    // delete a managed temporary download after the verified copy is committed.
    if (plan.package.path.starts_with(workspace("downloads") + "/")) ::unlink(plan.package.path.c_str());
    return fromMessage("Mod installiert · AUS. Aktivieren, um ihn beim nächsten Spielstart zu laden.",true);
}

Reply manage(const Request& request, const std::atomic_bool& cancel) {
    const auto& id = request.item.id;
    if (!mod_package::hexId(id,16)) return fromMessage("Ungültige Mod-ID.");
    const auto directory = workspace("managed") + "/" + id;
    auto record = readRecord(request.game,id,directory);
    if (!record) return fromMessage("Installationsmanifest nicht lesbar.");
    const auto state = locate(*record,directory,Device);
    const auto kind = *record->plan.package.kind;
    const auto active = target(request.game,id,kind);
    const auto stored = directory + "/stored";
    const auto removed = directory + "/removed";
    const auto current = record->plan.package.path;
    if (state != request.item.state || state == State::Conflict || !verifyTree(current,record->plan,cancel))
        return fromMessage("Dateien wurden verändert oder werden anderweitig verwendet. Keine Änderung.");
    if (request.operation == Operation::Toggle) {
        if (state == State::Disabled) {
            const auto build = evidence(request.game);
            const auto& saved = record->plan;
            if (request.game.version.empty() || request.game.version != record->game.version ||
                (kind == Kind::Ips && build.gameIdentity.empty()) ||
                (kind != Kind::RomFs && !saved.installedIdentity.empty() && build.gameIdentity != saved.installedIdentity) ||
                (kind != Kind::RomFs && !saved.build.empty() && !build.build.empty() && build.build != saved.build))
                return fromMessage("Spielversion oder Build-ID hat sich geändert. Aktivierung gesperrt.");
            if (record->plan.package.experimental && !request.confirmed)
                return fromMessage("Experimentelle Aktivierung muss bestätigt werden.");
            if (const auto conflict = installConflict(record->plan,active); !conflict.empty())
                return fromMessage(conflict + " · Der Mod bleibt aus.");
            if (!createTree(active.substr(0,active.find_last_of('/'))) || !renameDirectory(stored,active))
                return fromMessage("Ziel belegt oder SD-Fehler. Der Mod bleibt aus.");
            return fromMessage("Aktivierung gespeichert. Gilt beim nächsten Spielstart.",true);
        }
        if (state == State::Enabled && renameDirectory(active,stored))
            return fromMessage("Deaktivierung gespeichert. Gilt beim nächsten Spielstart.",true);
        return fromMessage("Mod konnte nicht umgeschaltet werden.");
    }
    if (!request.confirmed) return fromMessage("Aktion braucht Bestätigung.");
    if (request.operation == Operation::Remove && (state == State::Disabled || state == State::Enabled)) {
        if (renameDirectory(current,removed))
            return fromMessage(state == State::Enabled
                ? "Mod deinstalliert. Gilt beim nächsten Spielstart. Sicherung bleibt verfügbar."
                : "Mod deinstalliert. Sicherung bleibt verfügbar.",true);
    } else if (request.operation == Operation::Restore && state == State::Removed) {
        if (renameDirectory(removed,stored)) return fromMessage("Mod wiederhergestellt · AUS.",true);
    } else if (request.operation == Operation::Purge && state == State::Removed) {
        auto nodes = children(directory,8);
        if (!nodes || *nodes != std::vector<std::string>{"manifest.tsv","removed"})
            return fromMessage("Nicht verwaltete Dateien im Paket. Löschen abgebrochen.");
        // Keep the signed-off payload out of the list only after the whole
        // private directory is isolated. Retain a separate manifest copy.
        const auto trashRoot = workspace("trash");
        const auto history = workspace("history");
        Plan copy = record->plan;
        const auto ledger = history + "/" + id;
        if (!createTree(trashRoot) || !createTree(ledger))
            return fromMessage("Löschen konnte nicht vorbereitet werden.");
        if (inspect(ledger + "/manifest.tsv") == Node::Missing && !writeRecord(record->game,copy,ledger))
            return fromMessage("Installationsnachweis konnte nicht gesichert werden.");
        const auto previous = readRecord(request.game,id,ledger);
        if (!previous || previous->plan.files != copy.files ||
            !renameDirectory(directory,trashRoot + "/" + id))
            return fromMessage("Löschen konnte nicht vorbereitet werden.");
        if (!deleteOwnedTree(trashRoot + "/" + id))
            return fromMessage("Mod ist entfernt. Restdateien befinden sich im NEBULOX-Mod-Papierkorb.",true);
        return fromMessage("Verwaltete Mod-Dateien gelöscht. Manifest bleibt im Verlauf.",true);
    }
    return fromMessage("Mod-Dateien konnten nicht an das geprüfte Ziel verschoben werden.");
}
} // namespace

std::vector<Item> installed(Game game, std::string_view sdRoot) {
    std::vector<Item> items;
    if (!game.title) return items;
    const auto managed = std::string(sdRoot) + nebulox::sd::ManagedModsSuffix;
    const auto registered = children(managed,512);
    if (registered) for (const auto& id : *registered) {
        auto record = readRecord(game,id,managed + "/" + id);
        if (!record) continue;
        locate(*record,managed + "/" + id,sdRoot);
        auto item = std::move(record->plan.package);
        item.detail = item.state == State::Enabled ? "Für nächsten Spielstart · EIN" :
                      item.state == State::Disabled ? "Für nächsten Spielstart · AUS" :
                      item.state == State::Removed ? "Deinstalliert · Sicherung vorhanden" : "Zielkonflikt";
        items.push_back(std::move(item));
    }
    const auto build = evidence(game);
    if (build.build.empty()) return items;
    const auto global = std::string(sdRoot) + "/atmosphere/exefs_patches";
    const auto sets = children(global,512);
    if (sets) for (const auto& set : *sets) {
        if (!mod_package::safeName(set) || set.starts_with("NEBULOX-") || inspect(global + "/" + set) != Node::Directory)
            continue;
        const auto files = children(global + "/" + set,256);
        if (!files) continue;
        std::string match;
        bool exact = false;
        for (const auto& file : *files) {
            if (!mod_package::prefixBuild(file,build.build) ||
                mod_package::patchBuild(file).empty() || inspect(global + "/" + set + "/" + file) != Node::File) continue;
            match = file;
            exact = mod_package::exactBuild(file,build.build);
            if (exact) break;
        }
        if (match.empty()) continue;
        Item found;
        found.name = set;
        found.path = global + "/" + set;
        found.detail = exact ? "Vollständige NSO-Build-ID stimmt · Laufzeit offen" : "Build-ID-Präfix stimmt · Zuordnung offen";
        found.build = mod_package::patchBuild(match);
        found.source = Source::Manual;
        found.experimental = !exact;
        found.state = State::Enabled;
        found.kind = Kind::Ips;
        found.size = files->size();
        items.push_back(std::move(found));
    }
    return items;
}

void Progress::resetFor(const Request& request) {
    downloaded.store(0, std::memory_order_relaxed);
    Phase initial = Phase::Apply;
    switch (request.operation) {
        case Operation::Search: initial = Phase::Search; break;
        case Operation::Import: initial = Phase::Import; break;
        case Operation::Download:
            initial = request.item.url.empty() ? Phase::FindFiles : Phase::Download;
            break;
        case Operation::Inspect: initial = Phase::Inspect; break;
        default: break;
    }
    phase.store(initial, std::memory_order_relaxed);
}

Reply run(const Request& request, const std::atomic_bool& cancel, Progress& progress) {
    if (!request.game.title) return fromMessage("Kein Spiel ausgewählt.");
    switch (request.operation) {
        case Operation::Search: return search(request.game,cancel);
        case Operation::Download:
            if (!createTree(workspace("downloads"))) return fromMessage("Download-Ordner nicht verfügbar.");
            return download(request,workspace("downloads"),cancel,progress);
        case Operation::Import: {
            auto names = children(workspace("import"),256);
            Reply reply;
            if (names) for (const auto& name : *names) {
                auto path = workspace("import") + "/" + name;
                if (!mod_package::archiveName(name) || inspect(path) != Node::File) continue;
                Item item;
                item.name = name;
                item.path = std::move(path);
                item.detail = "SD-Archiv";
                reply.items.push_back(std::move(item));
            }
            reply.message = reply.items.empty() ? "ZIP, 7z oder RAR unter NEBULOX/mods/import ablegen." : "Paket zur Vorschau auswählen.";
            return reply;
        }
        case Operation::Inspect:
            progress.phase.store(Phase::Inspect, std::memory_order_relaxed);
            return inspectPackage(request,cancel);
        case Operation::Install: return install(request,cancel);
        default: return manage(request,cancel);
    }
}

} // namespace mod_manager
