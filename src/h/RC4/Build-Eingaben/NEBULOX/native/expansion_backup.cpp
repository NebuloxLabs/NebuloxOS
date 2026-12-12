#include "expansion_backup.hpp"
#include "expansion_files.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <dirent.h>
#include <memory>
#include <set>
#include <sys/stat.h>

namespace expansion::backup {
namespace {
constexpr size_t MaxFiles = 1024;
constexpr size_t MaxFileSize = 8 * 1024 * 1024;
constexpr std::uint64_t MaxBytes = 80 * 1024 * 1024;
constexpr std::string_view Archive = "NBX-BACKUP/1 ";
constexpr std::string_view Journal = "NBX-RECOVERY/1 ";
constexpr std::string_view Pending = "backups/native-home/pending-restore.nbxrollback";
constexpr std::string_view Staging = "backups/native-home/.staging";
constexpr std::string_view ShieldGate = "network-shield/online-gate";
using Stream = std::unique_ptr<FILE, decltype(&std::fclose)>;

std::string join(const std::string& base, std::string_view path) {
    return base + '/' + std::string(path);
}
bool hex(std::string_view value, size_t size) {
    return value.size() == size && value.find_first_not_of("0123456789abcdefABCDEF") == value.npos;
}
bool number(std::string_view input, std::uint64_t& value) {
    const auto parsed = std::from_chars(input.data(), input.data() + input.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == input.data() + input.size();
}
std::string hash(std::string_view bytes) {
    constexpr char digits[] = "0123456789abcdef";
    std::string text;
    text.reserve(64);
    for (const auto byte : digest(bytes)) {
        text += digits[byte >> 4];
        text += digits[byte & 15];
    }
    return text;
}
std::string lower(std::string value) {
    for (auto& c : value) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return value;
}
enum class Node { File, Directory, Missing, Invalid };
Node inspectPath(const std::string& path) {
    struct stat info{};
    if (lstat(path.c_str(), &info) != 0) return errno == ENOENT ? Node::Missing : Node::Invalid;
    if (S_ISREG(info.st_mode)) return Node::File;
    if (S_ISDIR(info.st_mode)) return Node::Directory;
    return Node::Invalid;
}
bool parents(const std::string& root, std::string_view path, bool create) {
    if (inspectPath(root) == Node::Missing && create && mkdir(root.c_str(), 0777) != 0) return false;
    if (inspectPath(root) != Node::Directory) return false;
    for (auto next = path.find('/'); next != path.npos; next = path.find('/', next + 1)) {
        const auto part = join(root, path.substr(0, next));
        const auto state = inspectPath(part);
        if (state == Node::Directory) continue;
        if (state == Node::Missing && (!create || mkdir(part.c_str(), 0777) == 0)) continue;
        return false;
    }
    return true;
}
bool validName(std::string_view name, bool recovery) {
    const auto suffix = recovery ? ".nbxrollback" : ".nbxbackup";
    if (recovery && name == "pending-restore.nbxrollback") return true;
    if (recovery) {
        if (!name.starts_with("rollback-")) return false;
        name.remove_prefix(9);
    } else {
        if (!name.starts_with("backup-")) return false;
        name.remove_prefix(7);
    }
    const auto ending = std::string_view(suffix);
    if (!name.ends_with(ending)) return false;
    name.remove_suffix(ending.size());
    return !name.empty() && name.size() <= 30 &&
           name.find_first_not_of("0123456789-") == name.npos;
}
std::vector<std::string> children(const std::string& directory) {
    std::vector<std::string> result;
    if (inspectPath(directory) != Node::Directory) return result;
    auto* dir = opendir(directory.c_str());
    if (!dir) return result;
    while (auto* item = readdir(dir)) {
        const std::string_view name(item->d_name);
        if (name == "." || name == "..") continue;
        result.emplace_back(name);
        if (result.size() > MaxFiles) break;
    }
    closedir(dir);
    return result;
}
std::optional<std::string> line(FILE* file) {
    char buffer[288];
    if (!std::fgets(buffer, sizeof(buffer), file)) return {};
    const std::string text(buffer);
    if (text.empty() || text.back() != '\n') return {};
    return text;
}
bool put(FILE* file, std::string_view bytes) {
    return std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
}
bool dataAt(FILE* file, const Entry& entry, std::string& bytes) {
    if (entry.absent) return true;
    if (std::fseek(file, static_cast<long>(entry.offset), SEEK_SET) != 0) return false;
    bytes.resize(entry.size);
    return std::fread(bytes.data(), 1, bytes.size(), file) == bytes.size() && hash(bytes) == entry.checksum;
}
std::optional<Manifest> readManifest(const std::string& path, bool recovery) {
    if (inspectPath(path) != Node::File) return {};
    Stream file(std::fopen(path.c_str(), "rb"), std::fclose);
    if (!file) return {};
    const auto title = line(file.get());
    const auto magic = recovery ? Journal : Archive;
    Manifest result;
    result.recovery = recovery;
    if (!title || !title->starts_with(magic) ||
        !number(std::string_view(*title).substr(magic.size(), title->size() - magic.size() - 1), result.created))
        return {};
    std::string signing = *title;
    std::set<std::string> recorded;
    std::uint64_t total = 0;
    std::string payload;
    for (;;) {
        const auto record = line(file.get());
        if (!record) return {};
        std::string_view fields(*record);
        fields.remove_suffix(1);
        if (fields.starts_with("END ")) {
            result.identity = hash(signing);
            if (result.files.empty() || fields.substr(4) != result.identity ||
                std::fgetc(file.get()) != EOF || std::ferror(file.get())) return {};
            return result;
        }
        const auto a = fields.find(' ');
        const auto b = a == fields.npos ? a : fields.find(' ', a + 1);
        if (b == fields.npos || result.files.size() == MaxFiles) return {};
        Entry entry;
        entry.path = std::string(fields.substr(b + 1));
        entry.scope = scope(entry.path);
        entry.checksum = std::string(fields.substr(0, a));
        entry.absent = (recovery || entry.path == ShieldGate) && entry.checksum == "-";
        const auto offset = std::ftell(file.get());
        if (offset < 0 || !entry.scope || (recovery && !(entry.scope & Restorable)) ||
            !recorded.insert(lower(entry.path)).second ||
            (!entry.absent && !hex(entry.checksum, 64)) || !number(fields.substr(a + 1, b - a - 1), entry.size) ||
            entry.size > MaxFileSize || entry.size > MaxBytes - total || (entry.absent && entry.size != 0)) return {};
        entry.offset = static_cast<std::uint64_t>(offset);
        if (!dataAt(file.get(), entry, payload) || std::fgetc(file.get()) != '\n') return {};
        total += entry.size;
        result.scopes |= entry.scope;
        result.files.push_back(std::move(entry));
        signing += *record;
    }
}
std::string location(std::string_view name) { return std::string(Directory) + '/' + std::string(name); }

std::optional<std::string> uniqueName(const std::string& root, bool recovery, std::uint64_t now) {
    for (unsigned i = 0; i < 100; ++i) {
        const auto name = std::string(recovery ? "rollback-" : "backup-") + std::to_string(now) +
            "-" + std::to_string(i) + (recovery ? ".nbxrollback" : ".nbxbackup");
        if (inspectPath(join(root, location(name))) == Node::Missing) return name;
    }
    return {};
}

bool snapshot(const std::string& root, const std::string& destination, const std::vector<std::string>& paths,
              std::uint64_t now, bool recovery) {
    if (paths.empty() || paths.size() > MaxFiles || !parents(root, Staging, true)) return false;
    const auto temp = join(root, Staging);
    const auto staging = inspectPath(temp);
    if (staging != Node::Missing && staging != Node::File) return false;
    Stream out(std::fopen(temp.c_str(), "wb"), std::fclose);
    if (!out) return false;
    std::string signing = std::string(recovery ? Journal : Archive) + std::to_string(now) + '\n';
    if (!put(out.get(), signing)) return false;
    bool any = false;
    std::uint64_t total = 0;
    for (const auto& path : paths) {
        if (!scope(path) || !parents(root, path, false)) return false;
        const auto full = join(root, path);
        const auto state = inspectPath(full);
        if (!recovery && state == Node::Missing && path != ShieldGate) continue;
        if (state != Node::Missing && state != Node::File) return false;
        std::string data;
        if (state == Node::File && readFile(full, data, MaxFileSize) != ReadFile::Valid) return false;
        if (data.size() > MaxBytes - total) return false;
        total += data.size();
        const auto row = (state == Node::Missing ? "-" : hash(data)) + " " +
            std::to_string(data.size()) + " " + path + '\n';
        if (!put(out.get(), row) || !put(out.get(), data) || !put(out.get(), "\n")) return false;
        signing += row;
        any = true;
    }
    if (!any || !put(out.get(), "END " + hash(signing) + '\n') || std::fclose(out.release()) != 0) return false;
    if (!readManifest(temp, recovery)) return false;
    return inspectPath(destination) == Node::Missing && std::rename(temp.c_str(), destination.c_str()) == 0;
}

bool publishEntry(const std::string& root, const Entry& entry, const std::string& bytes) {
    if (!parents(root, entry.path, !entry.absent)) return false;
    const auto target = join(root, entry.path);
    const auto current = inspectPath(target);
    if (current != Node::File && current != Node::Missing) return false;
    if (entry.absent) return current == Node::Missing || std::remove(target.c_str()) == 0;
    for (const auto* suffix : {".next", ".previous", ".rejected"}) {
        const auto sidecar = inspectPath(target + suffix);
        if (sidecar != Node::Missing && sidecar != Node::File) return false;
    }
    return publishFile(target, bytes);
}

bool apply(const std::string& root, const std::string& path, const Manifest& manifest, unsigned selected) {
    Stream in(std::fopen(path.c_str(), "rb"), std::fclose);
    if (!in) return false;
    for (const auto& entry : manifest.files) {
        if (!(entry.scope & selected)) continue;
        std::string bytes;
        if (!dataAt(in.get(), entry, bytes) || !publishEntry(root, entry, bytes)) return false;
    }
    return true;
}

bool finishJournal(const std::string& root, std::uint64_t now) {
    const auto name = uniqueName(root, true, now);
    return name && std::rename(join(root, Pending).c_str(), join(root, location(*name)).c_str()) == 0;
}
} // namespace

unsigned scope(std::string_view path) {
    if (path == "config/settings" || path == "config/display-profiles-v1") return Settings;
    if (path == "config/theme-v1.cfg") return Themes;
    for (const auto* slug : {"blue", "eclipse", "aurora", "crimson", "galaxy"}) {
        if (path == std::string("themes/wallpapers/") + slug + ".image") return Themes;
    }
    if (path == "config/game-favorites" || path == "config/game-collections-v1") return Library;
    if (path == ShieldGate) return Network;
    if (path == "cheats/settings/toggles_v2.json") return Cheats;
    constexpr std::string_view db = "cheats/database/";
    if (path.starts_with(db) && path.ends_with(".json") &&
        hex(path.substr(db.size(), path.size() - db.size() - 5), 16)) return Cheats;
    for (const std::string_view dir : {"mods/managed/", "mods/history/"}) {
        constexpr std::string_view meta = "/manifest.tsv";
        if (path.starts_with(dir) && path.ends_with(meta) &&
            hex(path.substr(dir.size(), path.size() - dir.size() - meta.size()), 16)) return Mods;
    }
    return 0;
}

std::vector<std::string> list(const std::string& root) {
    if (!parents(root, location("sample"), false)) return {};
    auto names = children(join(root, Directory));
    std::erase_if(names, [&](const auto& name) {
        return (!validName(name, false) && !validName(name, true)) ||
               name == "pending-restore.nbxrollback" ||
               inspectPath(join(root, location(name))) != Node::File;
    });
    std::ranges::sort(names, std::greater{});
    return names;
}

std::optional<std::string> create(const std::string& root, unsigned selected, std::uint64_t now) {
    if (!(selected & All) || (selected & ~All) || pending(root)) return {};
    const auto name = uniqueName(root, false, now);
    if (!name) return {};
    std::vector<std::string> paths;
    for (const auto* path : {"config/settings", "config/display-profiles-v1", "config/theme-v1.cfg",
                            "config/game-favorites", "config/game-collections-v1", "network-shield/online-gate",
                            "cheats/settings/toggles_v2.json"})
        if (scope(path) & selected) paths.emplace_back(path);
    if (selected & Themes) for (const auto* slug : {"blue", "eclipse", "aurora", "crimson", "galaxy"})
        paths.push_back(std::string("themes/wallpapers/") + slug + ".image");
    if (selected & Cheats) for (const auto& leaf : children(join(root, "cheats/database"))) {
        auto path = "cheats/database/" + leaf;
        if (scope(path) == Cheats) paths.push_back(std::move(path));
    }
    if (selected & Mods) for (const std::string_view dir : {"mods/managed/", "mods/history/"})
        for (const auto& leaf : children(join(root, dir.substr(0, dir.size() - 1)))) {
            auto path = std::string(dir) + leaf + "/manifest.tsv";
            if (scope(path) == Mods) paths.push_back(std::move(path));
        }
    std::ranges::sort(paths);
    return snapshot(root, join(root, location(*name)), paths, now, false) ? name : std::nullopt;
}

std::optional<Manifest> inspect(const std::string& root, const std::string& name) {
    const bool recovery = validName(name, true);
    if ((!recovery && !validName(name, false)) || !parents(root, location(name), false)) return {};
    return readManifest(join(root, location(name)), recovery);
}

bool pending(const std::string& root) {
    return parents(root, Pending, false) && inspectPath(join(root, Pending)) != Node::Missing;
}

bool recover(const std::string& root, std::uint64_t now) {
    if (!pending(root)) return false;
    const auto path = join(root, Pending);
    const auto manifest = readManifest(path, true);
    return manifest && apply(root, path, *manifest, Restorable) && finishJournal(root, now);
}

Restore restore(const std::string& root, const std::string& name, std::string_view identity,
                unsigned selected, std::uint64_t now) {
    if (pending(root) || (selected & ~Restorable) || name == "pending-restore.nbxrollback") return Restore::Rejected;
    const auto manifest = inspect(root, name);
    if (!manifest || manifest->identity != identity) return Restore::Rejected;
    selected &= manifest->scopes;
    if (!selected) return Restore::Rejected;
    std::vector<std::string> paths;
    for (const auto& entry : manifest->files)
        if (entry.scope & selected) paths.push_back(entry.path);
    if (!snapshot(root, join(root, Pending), paths, now, true)) return Restore::BackupFailed;
    if (apply(root, join(root, location(name)), *manifest, selected) && finishJournal(root, now)) return Restore::Success;
    return recover(root, now) ? Restore::Rejected : Restore::RecoveryRequired;
}
} // namespace expansion::backup
