#include "mod_manager.hpp"

#include <curl/curl.h>
#include <json-c/json.h>
#include <mbedtls/md5.h>
#include <switch.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <memory>
#include <unistd.h>

namespace mod_manager {
namespace {
constexpr std::string_view Gb = "https://gamebanana.com/apiv11/";
constexpr std::string_view Gh = "https://api.github.com/repos/StevensND/switch-port-mods/";
constexpr std::string_view GhRaw = "https://raw.githubusercontent.com/StevensND/switch-port-mods/main/";
constexpr std::uint64_t MaxDownload = 64 * 1024 * 1024;
constexpr std::size_t MaxMetadata = 1024 * 1024;

using Json = std::unique_ptr<json_object, decltype(&json_object_put)>;

std::string encode(std::string_view raw, bool slash = false) {
    constexpr char digits[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char ch : raw) {
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
            ch == '.' || ch == '-' || ch == '_' || ch == '~' || (slash && ch == '/')) out += ch;
        else { out += '%'; out += digits[ch >> 4]; out += digits[ch & 15]; }
    }
    return out;
}

std::string comparable(std::string_view text) {
    auto name = mod_package::asciiLower(text);
    if (name.ends_with(" (switch)")) name.resize(name.size() - 9);
    if (name.ends_with(" (nintendo switch)")) name.resize(name.size() - 18);
    std::erase_if(name, [](unsigned char c) {
        return c < 128 && !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'));
    });
    return name;
}

std::string limited(std::string text, std::size_t maximum = 180) {
    if (text.size() > maximum) {
        while (maximum && (static_cast<unsigned char>(text[maximum]) & 0xC0) == 0x80) --maximum;
        text.resize(maximum);
    }
    for (auto& c : text) if (static_cast<unsigned char>(c) < 32 || c == 127) c = ' ';
    return text;
}

std::string plain(std::string_view html) {
    std::string clean;
    bool tag = false;
    for (char c : html) {
        if (c == '<') { tag = true; continue; }
        if (c == '>') { if (tag) clean += ' '; tag = false; continue; }
        if (!tag) clean += c;
        if (clean.size() > 450) break;
    }
    return limited(std::move(clean),400);
}

json_object* get(json_object* input,const char* name) {
    json_object* value = nullptr;
    return input && json_object_object_get_ex(input,name,&value) ? value : nullptr;
}
std::string str(json_object* input,const char* name) {
    auto* value = get(input,name);
    return value && json_object_is_type(value,json_type_string) ?
        std::string(json_object_get_string(value),json_object_get_string_len(value)) : std::string{};
}
std::uint64_t number(json_object* input,const char* name) {
    auto* value = get(input,name);
    auto n = value && json_object_is_type(value,json_type_int) ? json_object_get_int64(value) : 0;
    return n > 0 ? static_cast<unsigned long long>(n) : 0;
}
bool flag(json_object* input,const char* name) {
    auto* value = get(input,name);
    return value && json_object_get_boolean(value);
}
std::size_t count(json_object* array) {
    return array && json_object_is_type(array,json_type_array) ? json_object_array_length(array) : 0;
}

bool permitted(std::string_view url) {
    if (url.size() > 800 || std::ranges::any_of(url,[](unsigned char c) { return c <= 32 || c == 127 || c == '\\'; })) return false;
    constexpr std::string_view CachePrefix = "https://filecache";
    if (url.starts_with(CachePrefix)) {
        const auto endpoint = url.substr(CachePrefix.size());
        return endpoint.size() >= 2 && endpoint[0] >= '0' && endpoint[0] <= '9' &&
               endpoint[1] >= '0' && endpoint[1] <= '9' &&
               endpoint.substr(2).starts_with(".gamebanana.com/mods/");
    }
    return url.starts_with(Gb) || url.starts_with(Gh) || url.starts_with(GhRaw) ||
           url.starts_with("https://gamebanana.com/dl/") || url.starts_with("https://gamebanana.com/mmdl/") ||
           url.starts_with("https://files.gamebanana.com/mods/");
}

struct Transfer {
    const std::atomic_bool& stop;
    std::string memory;
    FILE* file = nullptr;
    std::uint64_t count = 0;
    std::uint64_t cap = MaxMetadata;
    long status = 0;
    Progress* progress = nullptr;
    CURLcode error = CURLE_OK;
    bool writeFailed = false;
    bool html = false;
};

std::size_t responseHeader(char* data, std::size_t n, std::size_t count, void* context) {
    auto& transfer = *static_cast<Transfer*>(context);
    const std::string_view header(data,n*count);
    if (header.starts_with("HTTP/")) {
        transfer.status = 0;
        const auto pos = header.find(' ');
        if (pos != std::string_view::npos && header.size() - pos >= 4) {
            for (char c : header.substr(pos+1,3)) {
                if (c < '0' || c > '9') { transfer.status = 0; break; }
                transfer.status = transfer.status * 10 + c - '0';
            }
        }
    }
    return header.size();
}

std::size_t receive(char* data, std::size_t n, std::size_t count, void* context) {
    auto& transfer = *static_cast<Transfer*>(context);
    if (transfer.stop.load() || (n && count > SIZE_MAX / n)) return 0;
    const auto bytes = n * count;
    if (transfer.status != 200) return bytes;
    if (bytes > transfer.cap - transfer.count) return 0;
    if (transfer.file) {
        if (std::fwrite(data,1,bytes,transfer.file) != bytes) {
            transfer.writeFailed = true;
            return 0;
        }
    } else transfer.memory.append(data,bytes);
    transfer.count += bytes;
    if (transfer.progress) transfer.progress->downloaded.store(transfer.count, std::memory_order_relaxed);
    return bytes;
}

class Network {
public:
    explicit Network(const std::atomic_bool& stop) : stop_(stop) {
        sockets_ = R_SUCCEEDED(socketInitializeDefault());
        global_ = sockets_ && curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
        if (global_) curl_ = curl_easy_init();
    }
    ~Network() {
        if (curl_) curl_easy_cleanup(curl_);
        if (global_) curl_global_cleanup();
        if (sockets_) socketExit();
    }

    long fetch(std::string url, Transfer& response) {
        if (!curl_) return 0;
        curl_easy_reset(curl_);
        curl_easy_setopt(curl_, CURLOPT_USERAGENT, "NEBULOX-ModManager/2.0");
        curl_easy_setopt(curl_, CURLOPT_FOLLOWLOCATION, 0L);
#if LIBCURL_VERSION_NUM >= 0x075500
        curl_easy_setopt(curl_, CURLOPT_PROTOCOLS_STR, "https");
#else
        curl_easy_setopt(curl_, CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS));
#endif
        curl_easy_setopt(curl_, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl_, CURLOPT_SSL_VERIFYHOST, 2L);
        curl_easy_setopt(curl_, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl_, CURLOPT_PROXY, "");
        curl_easy_setopt(curl_, CURLOPT_TIMEOUT, response.file ? 90L : 12L);
        curl_easy_setopt(curl_, CURLOPT_CONNECTTIMEOUT, 5L);
        curl_easy_setopt(curl_, CURLOPT_MAXFILESIZE_LARGE, static_cast<curl_off_t>(response.cap));
        curl_easy_setopt(curl_, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl_, CURLOPT_XFERINFODATA, &stop_);
        curl_easy_setopt(curl_, CURLOPT_XFERINFOFUNCTION, +[](void* raw,curl_off_t,curl_off_t,curl_off_t,curl_off_t) {
            return static_cast<int>(static_cast<const std::atomic_bool*>(raw)->load());
        });
        curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, receive);
        curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &response);
        curl_easy_setopt(curl_, CURLOPT_HEADERFUNCTION, responseHeader);
        curl_easy_setopt(curl_, CURLOPT_HEADERDATA, &response);
        for (unsigned redirects = 0; redirects <= 3; ++redirects) {
            if (!permitted(url) || stop_.load()) return 0;
            curl_easy_setopt(curl_, CURLOPT_URL, url.c_str());
            response.status = 0;
            response.error = curl_easy_perform(curl_);
            char* contentType = nullptr;
            if (curl_easy_getinfo(curl_,CURLINFO_CONTENT_TYPE,&contentType) == CURLE_OK && contentType) {
                const auto type = mod_package::asciiLower(contentType);
                response.html = type.starts_with("text/html") || type.starts_with("application/xhtml+xml");
            }
            if (response.error != CURLE_OK) return response.status;
            if (response.status < 300 || response.status >= 400) return response.status;
            char* next = nullptr;
            if (curl_easy_getinfo(curl_,CURLINFO_REDIRECT_URL,&next) != CURLE_OK || !next) return 0;
            url = next;
        }
        return 0;
    }

    Json json(const std::string& url) {
        Transfer transfer{stop_,{},nullptr,0,MaxMetadata,0};
        lastStatus = fetch(url,transfer);
        if (lastStatus != 200 || transfer.error != CURLE_OK) return {nullptr,json_object_put};
        json_tokener* parser = json_tokener_new_ex(40);
        if (!parser) return {nullptr,json_object_put};
        auto* value = json_tokener_parse_ex(parser,transfer.memory.data(),static_cast<int>(transfer.memory.size()));
        const bool valid = json_tokener_get_error(parser) == json_tokener_success &&
            transfer.memory.find_first_not_of(" \t\r\n",json_tokener_get_parse_end(parser)) == std::string::npos;
        json_tokener_free(parser);
        if (!valid) { if (value) json_object_put(value); value = nullptr; }
        return {value,json_object_put};
    }
    long lastStatus = 0;
private:
    const std::atomic_bool& stop_;
    CURL* curl_ = nullptr;
    bool sockets_ = false, global_ = false;
};

void gameBanana(Network& net,const Game& game,Reply& result) {
    const auto match = comparable(game.name);
    auto lookup = net.json(std::string(Gb) + "Util/Search/Results?_sModelName=Game&_sSearchString=" + encode(game.name));
    auto* games = get(lookup.get(),"_aRecords");
    std::uint64_t id = 0;
    for (std::size_t i = 0; i < count(games); ++i) {
        auto* node = json_object_array_get_idx(games,i);
        const auto candidate = number(node,"_idRow");
        if (str(node,"_sModelName") != "Game" || !candidate || comparable(str(node,"_sName")) != match) continue;
        if (id && id != candidate) return; // Refuse ambiguous editions.
        id = candidate;
    }
    if (!id) return;
    auto feed = net.json(std::string(Gb) + "Game/" + std::to_string(id) + "/Subfeed?_sModelName=Mod&_nPage=1");
    auto* records = get(feed.get(),"_aRecords");
    for (std::size_t i = 0; i < count(records) && result.items.size() < 14; ++i) {
        auto* node = json_object_array_get_idx(records,i);
        const auto mod = number(node,"_idRow");
        const auto gameId = number(get(node,"_aGame"),"_idRow");
        if (!mod || str(node,"_sModelName") != "Mod" || (gameId && gameId != id) ||
            flag(node,"_bIsWithheld") || flag(node,"_bIsTrashed") || flag(node,"_bIsPrivate") ||
            flag(node,"_bHasContentRatings") || flag(node,"_bIsNsfw")) continue;
        Item item;
        item.id = std::to_string(mod) + "/" + std::to_string(id);
        item.name = limited(str(node,"_sName"));
        if (item.name.empty()) continue;
        item.author = limited(str(get(node,"_aSubmitter"),"_sName"));
        item.detail = limited(str(node,"_sDescription"),350);
        if (item.detail.empty()) item.detail = "Version und Konsolen-Kompatibilität offen.";
        item.source = Source::GameBanana;
        item.sourcePage = "https://gamebanana.com/mods/" + std::to_string(mod);
        result.items.push_back(std::move(item));
    }
}

void github(Network& net,const Game& game,Reply& result) {
    const auto match = comparable(game.name);
    auto root = net.json(std::string(Gh) + "contents");
    char title[17]{};
    std::snprintf(title,sizeof(title),"%016llX",static_cast<unsigned long long>(game.title));
    const std::string marker = "[" + mod_package::asciiLower(title) + "]/";
    for (std::size_t i = 0; i < count(root.get()); ++i) {
        auto* node = json_object_array_get_idx(root.get(),i);
        const auto folder = str(node,"name");
        const auto key = str(node,"sha");
        if (comparable(folder) != match || !mod_package::safeName(folder) ||
            !mod_package::hexId(key,40) || str(node,"type") != "dir") continue;
        auto index = net.json(std::string(Gh) + "git/trees/" + key + "?recursive=1");
        auto* entries = get(index.get(),"tree");
        if (flag(index.get(),"truncated")) return;
        for (std::size_t n = 0; n < count(entries) && result.items.size() < 32; ++n) {
            auto* asset = json_object_array_get_idx(entries,n);
            const auto relative = str(asset,"path");
            const auto lower = mod_package::asciiLower(relative);
            if (!lower.starts_with(marker) || str(asset,"type") != "blob") continue;
            const auto filename = relative.substr(relative.find_last_of('/') + 1);
            const auto size = number(asset,"size");
            if (!size || size > MaxDownload || !mod_package::archiveName(filename) ||
                relative.find("..") != std::string::npos) continue;
            Item record;
            record.name = filename;
            record.author = "StevensND";
            record.detail = lower.find("(for switch users)/") != std::string::npos ?
                "Vom Autor für Switch angeboten · noch nicht hardwaregetestet" : "Emulator-Quelle · Switch-Kompatibilität offen";
            record.source = Source::GitHub;
            record.url = std::string(GhRaw) + encode(folder + "/" + relative,true);
            record.sourcePage = "https://github.com/StevensND/switch-port-mods/tree/main/" + encode(folder,true);
            record.size = size;
            result.items.push_back(std::move(record));
        }
        return;
    }
}

Reply gameBananaFiles(Network& net,const Item& mod) {
    Reply result;
    const auto split = mod.id.find('/');
    const auto digits = [](std::string_view value) {
        return !value.empty() && value.size() <= 15 &&
            std::ranges::all_of(value,[](char c){ return c >= '0' && c <= '9'; });
    };
    if (split == std::string::npos || !digits(std::string_view(mod.id).substr(0,split)) ||
        !digits(std::string_view(mod.id).substr(split+1))) {
        result.message = "Ungültige GameBanana-ID.";
        return result;
    }
    auto profile = net.json(std::string(Gb) + "Mod/" + mod.id.substr(0,split) + "/ProfilePage");
    auto* node = profile.get();
    if (!node || flag(node,"_bIsPrivate") || flag(node,"_bIsWithheld") || flag(node,"_bIsTrashed") ||
        flag(node,"_bIsObsolete") || flag(node,"_bIsNsfw") ||
        std::to_string(number(get(node,"_aGame"),"_idRow")) != mod.id.substr(split+1)) {
        result.message = "Mod-Profil nicht verfügbar oder Spielzuordnung widersprüchlich.";
        return result;
    }
    auto* files = get(node,"_aFiles");
    for (std::size_t i = 0; i < count(files) && result.items.size() < 20; ++i) {
        auto* file = json_object_array_get_idx(files,i);
        const auto url = str(file,"_sDownloadUrl");
        const auto filename = str(file,"_sFile");
        const auto size = number(file,"_nFilesize");
        if (!mod_package::archiveName(filename) || !permitted(url) || !size || size > MaxDownload ||
            flag(file,"_bIsArchived") || str(file,"_sAnalysisResult") != "ok" ||
            str(file,"_sAvResult") != "clean") continue;
        auto row = mod;
        row.modName = mod.name;
        row.name = limited(filename);
        row.archiveMd5 = mod_package::asciiLower(str(file,"_sMd5Checksum"));
        row.detail = plain(str(node,"_sText"));
        row.version = limited(str(node,"_sVersion")); // Provider mod version, not installed game version.
        row.size = size;
        row.url = url;
        result.items.push_back(std::move(row));
    }
    result.message = result.items.empty() ? "Keine geprüften ZIP-, 7z- oder RAR-Downloads gefunden." :
                                            "Datei auswählen. Das Archiv wird vor der Installation geprüft.";
    return result;
}
bool downloadChecksumMatches(const std::string& path, std::string_view expected,
                             const std::atomic_bool& cancel) {
    if (expected.empty()) return true;
    if (!mod_package::hexId(expected,32)) return false;
    std::unique_ptr<FILE,decltype(&std::fclose)> file(std::fopen(path.c_str(),"rb"),std::fclose);
    if (!file) return false;
    auto buffer = std::make_unique<unsigned char[]>(32768);
    mbedtls_md5_context md5;
    mbedtls_md5_init(&md5);
    int status = mbedtls_md5_starts_ret(&md5);
    while (!status && !cancel.load()) {
        const auto read = std::fread(buffer.get(),1,32768,file.get());
        if (!read) break;
        status = mbedtls_md5_update_ret(&md5,buffer.get(),read);
    }
    std::array<unsigned char,16> digest{};
    if (!status) status = mbedtls_md5_finish_ret(&md5,digest.data());
    mbedtls_md5_free(&md5);
    if (status || cancel.load() || std::ferror(file.get())) return false;

    constexpr std::string_view hex = "0123456789abcdef";
    std::string actual;
    actual.reserve(32);
    for (const auto byte : digest) {
        actual += hex[byte >> 4];
        actual += hex[byte & 15];
    }
    return actual == expected;
}
} // namespace

Reply search(Game game, const std::atomic_bool& cancel) {
    Reply result;
    if (game.name.empty() || game.name.size() > 180) {
        result.message = "Spielname für die Suche nicht verfügbar.";
        return result;
    }
    Network net(cancel);
    gameBanana(net,game,result);
    const auto first = net.lastStatus;
    if (!cancel.load()) github(net,game,result);
    const auto second = net.lastStatus;
    if (cancel.load()) return {{},{},"Suche abgebrochen.",false};
    result.message = !result.items.empty() ? "Mods zum gewählten Titel. Verifizierte Build-Zuordnung folgt in der Paketprüfung." :
        (first == 403 || first == 429 || second == 403 || second == 429 ?
        "Ein Anbieter begrenzt die Abfragen. Später erneut versuchen." :
        "Keine eindeutig zugeordneten Online-Mods oder Quelle nicht erreichbar.");
    return result;
}

Reply download(const Request& request, std::string_view directory, const std::atomic_bool& cancel,
               Progress& progress) {
    Network net(cancel);
    const auto& item = request.item;
    if (item.source == Source::GameBanana && item.url.empty()) return gameBananaFiles(net,item);
    Reply result;
    if ((item.source != Source::GameBanana && item.source != Source::GitHub) || !permitted(item.url) ||
        !item.size || item.size > MaxDownload) {
        result.message = "Datei oder Quelle nicht verfügbar.";
        return result;
    }
    auto* sd = fsdevGetDeviceFileSystem("sdmc");
    s64 free = 0;
    if (!sd || R_FAILED(fsFsGetFreeSpace(sd,"/",&free)) || free < 0 ||
        static_cast<u64>(free) < item.size + 4 * 1024 * 1024) {
        result.message = "Zu wenig freier Speicher für den Download.";
        return result;
    }
    auto pending = std::string(directory) + "/" + std::to_string(armGetSystemTick()) + ".part";
    const int fd = ::open(pending.c_str(),O_WRONLY | O_CREAT | O_EXCL,0600);
    FILE* file = fd < 0 ? nullptr : fdopen(fd,"wb");
    if (!file) {
        if (fd >= 0) { ::close(fd); ::unlink(pending.c_str()); }
        result.message = "Temporäre Datei konnte nicht geöffnet werden.";
        return result;
    }
    Transfer transfer{cancel,{},file,0,item.size,0,&progress};
    const auto status = net.fetch(item.url,transfer);
    if (status == 200 && transfer.error == CURLE_OK && !cancel.load() && transfer.count == item.size)
        progress.phase.store(Phase::SaveDownload, std::memory_order_relaxed);
    const bool synced = std::fflush(file) == 0 && fsync(fileno(file)) == 0;
    const bool closed = std::fclose(file) == 0;
    const auto reject = [&](const char* message) {
        ::unlink(pending.c_str());
        return Reply{{},{},message};
    };
    if (cancel.load()) return reject("Download abgebrochen.");
    if (transfer.writeFailed || !synced || !closed) return reject("Download konnte nicht auf der microSD gespeichert werden.");
    if (status == 200 && transfer.html) return reject("Die Quelle lieferte HTML statt des erwarteten Archivs.");
    if (status != 200) return reject("Mod-Datei nicht erreichbar. Serverantwort oder Weiterleitung prüfen.");
    if (transfer.count != item.size || transfer.error != CURLE_OK)
        return reject("Download unvollständig oder Dateigröße weicht von der Anbieterangabe ab.");
    progress.phase.store(Phase::Inspect, std::memory_order_relaxed);
    if (!downloadChecksumMatches(pending,item.archiveMd5,cancel))
        return reject(cancel.load() ? "Downloadprüfung abgebrochen." : "Prüfsumme stimmt nicht mit der Anbieterangabe überein.");
    auto checked = request;
    checked.operation = Operation::Inspect;
    checked.item.path = pending;
    result = run(checked,cancel,progress);
    if (!result.plan) ::unlink(pending.c_str());
    return result;
}
} // namespace mod_manager
