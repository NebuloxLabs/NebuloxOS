#include "support_download.hpp"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <optional>
#include <curl/curl.h>
#include <json-c/json.h>
#include <string_view>
#include <sys/stat.h>

namespace support_download {
namespace {

constexpr std::size_t MaxBytes = 8 * 1024 * 1024;
constexpr u64 DownloadTimeoutNs = 45'000'000'000;
constexpr int RedirectLimit = 3;
constexpr Result PathNotFound = MAKERESULT(2, 1);

bool allowedUrl(std::string_view url) {
    return url.starts_with("https://github.com/") ||
           url.starts_with("https://release-assets.githubusercontent.com/") ||
           url.starts_with("https://objects.githubusercontent.com/");
}

bool validFileName(std::string_view name) {
    return name.size() > 4 && name.size() <= 96 &&
           !name.starts_with(".") && name.ends_with(".zip") &&
           std::ranges::all_of(name, [](char c) {
               return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                      (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
           });
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool readDigest(std::string_view sha, std::array<u8, 32>& out) {
    if (sha.size() != 2 * out.size()) return false;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const int high = hexDigit(sha[i * 2]);
        const int low = hexDigit(sha[i * 2 + 1]);
        if (high < 0 || low < 0) return false;
        out[i] = static_cast<u8>(high * 16 + low);
    }
    return true;
}

bool createDirectory(const char* path) {
    if (::mkdir(path, 0777) == 0) return true;
    if (errno != EEXIST) return false;
    struct stat record{};
    return ::stat(path, &record) == 0 && S_ISDIR(record.st_mode);
}

struct Destination {
    FsFileSystem* sd = nullptr;
    std::string final;
    std::string pending;
    FsFile file{};
    bool owned = false;
    bool open = false;

    ~Destination() {
        if (open) fsFileClose(&file);
        if (owned) fsFsDeleteFile(sd, pending.c_str());
    }

    State create(std::string_view fileName) {
        if (!createDirectory(nebulox::sd::Root) || !createDirectory(Directory)) return State::StorageError;
        sd = fsdevGetDeviceFileSystem("sdmc");
        if (!sd) return State::StorageError;
        final = std::string(Directory + sizeof("sdmc:") - 1) + "/" + std::string(fileName);

        FsDirEntryType type{};
        const auto result = fsFsGetEntryType(sd, final.c_str(), &type);
        if (R_SUCCEEDED(result)) return type == FsDirEntryType_File ? State::AlreadyPresent : State::StorageError;
        if (R_VALUE(result) != PathNotFound) return State::StorageError;

        pending = final + "." + std::to_string(armGetSystemTick()) + ".part";
        if (R_FAILED(fsFsCreateFile(sd, pending.c_str(), 0, 0))) return State::StorageError;
        owned = true;
        if (R_FAILED(fsFsOpenFile(sd, pending.c_str(), FsOpenMode_Write | FsOpenMode_Append, &file)))
            return State::StorageError;
        open = true;
        return State::Running;
    }

    State publish(const std::atomic_bool& canceled) {
        if (R_FAILED(fsFileFlush(&file))) return State::StorageError;
        fsFileClose(&file);
        open = false;
        if (canceled.load(std::memory_order_relaxed)) return State::Canceled;

        FsDirEntryType type{};
        const auto result = fsFsGetEntryType(sd, final.c_str(), &type);
        if (R_SUCCEEDED(result)) return type == FsDirEntryType_File ? State::AlreadyPresent : State::StorageError;
        if (R_VALUE(result) != PathNotFound) return State::StorageError;
        // Horizon's filesystem rename rejects an existing destination.
        if (R_FAILED(fsFsRenameFile(sd, pending.c_str(), final.c_str()))) return State::StorageError;
        owned = false;
        return State::Saved;
    }
};

struct Network {
    bool socketReady = false;
    bool curlReady = false;
    CURL* curl = nullptr;

    ~Network() {
        if (curl) curl_easy_cleanup(curl);
        if (curlReady) curl_global_cleanup();
        if (socketReady) socketExit();
    }

    bool init() {
        socketReady = R_SUCCEEDED(socketInitializeDefault());
        if (!socketReady) return false;
        curlReady = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
        if (!curlReady) return false;
        curl = curl_easy_init();
        return curl != nullptr;
    }
};

struct Transfer {
    FsFile* file;
    std::atomic_bool& canceled;
    std::atomic_uint& percent;
    std::size_t limit;
    Sha256Context hash{};
    std::size_t written = 0;
    long status = 0;
    bool ioError = false;
    bool tooLarge = false;
};

std::size_t headers(char* data, std::size_t size, std::size_t count, void* user) {
    auto& transfer = *static_cast<Transfer*>(user);
    const std::string_view text(data, size * count);
    if (text.starts_with("HTTP/")) {
        transfer.status = 0;
        const auto space = text.find(' ');
        if (space != std::string_view::npos && text.size() - space >= 4) {
            for (char c : text.substr(space + 1, 3)) {
                if (c < '0' || c > '9') {
                    transfer.status = 0;
                    break;
                }
                transfer.status = transfer.status * 10 + c - '0';
            }
        }
    }
    return text.size();
}

std::size_t writeData(char* data, std::size_t size, std::size_t count, void* user) {
    auto& transfer = *static_cast<Transfer*>(user);
    if (transfer.canceled.load(std::memory_order_relaxed)) return 0;
    if (size && count > SIZE_MAX / size) return 0;
    const auto bytes = size * count;
    // Ignore the response body of a redirect or an HTTP error.
    if (transfer.status != 200 || !bytes) return bytes;
    if (bytes > transfer.limit - transfer.written) {
        transfer.tooLarge = true;
        return 0;
    }
    if (R_FAILED(fsFileWrite(transfer.file, static_cast<s64>(transfer.written), data, bytes, FsWriteOption_None))) {
        transfer.ioError = true;
        return 0;
    }
    sha256ContextUpdate(&transfer.hash, data, bytes);
    transfer.written += bytes;
    return bytes;
}

int progress(void* user, curl_off_t total, curl_off_t current, curl_off_t, curl_off_t) {
    auto& transfer = *static_cast<Transfer*>(user);
    if (transfer.canceled.load(std::memory_order_relaxed)) return 1;
    if (transfer.status == 200 && total > 0 && current >= 0) {
        const auto sent = std::min<std::size_t>(static_cast<std::size_t>(current), transfer.limit);
        const auto target = std::min<std::size_t>(static_cast<std::size_t>(total), transfer.limit);
        transfer.percent.store(static_cast<unsigned>(std::min<std::size_t>(99, sent * 100 / target)),
                               std::memory_order_relaxed);
    }
    return 0;
}

bool configure(CURL* curl, Transfer& transfer) {
    const auto limit = static_cast<curl_off_t>(transfer.limit);
    return curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS)) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_PROXY, "") == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_USERAGENT, "NEBULOX-OS") == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 8000L) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1024L) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 10L) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_MAXFILESIZE_LARGE, limit) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, headers) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_HEADERDATA, &transfer) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeData) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_WRITEDATA, &transfer) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &transfer) == CURLE_OK;
}

State receive(CURL* curl, Transfer& transfer, std::string url) {
    if (!configure(curl, transfer)) return State::NetworkError;

    const auto start = armGetSystemTick();
    for (int attempt = 0; attempt <= RedirectLimit; ++attempt) {
        if (transfer.canceled.load(std::memory_order_relaxed)) return State::Canceled;
        const auto elapsed = armTicksToNs(armGetSystemTick() - start);
        if (elapsed >= DownloadTimeoutNs) return State::NetworkError;
        const auto timeout = static_cast<long>((DownloadTimeoutNs - elapsed + 999'999) / 1'000'000);
        if (!allowedUrl(url) || curl_easy_setopt(curl, CURLOPT_URL, url.c_str()) != CURLE_OK ||
            curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, timeout) != CURLE_OK) return State::NetworkError;

        transfer.status = 0;
        const auto result = curl_easy_perform(curl);
        if (transfer.canceled.load(std::memory_order_relaxed)) return State::Canceled;
        if (transfer.ioError) return State::StorageError;
        if (transfer.tooLarge || result == CURLE_FILESIZE_EXCEEDED) return State::VerificationFailed;
        if (result != CURLE_OK) return State::NetworkError;
        if (transfer.status == 200) return State::Running;
        if (transfer.status < 300 || transfer.status >= 400) return State::NetworkError;

        char* next = nullptr;
        if (curl_easy_getinfo(curl, CURLINFO_REDIRECT_URL, &next) != CURLE_OK || !next)
            return State::NetworkError;
        url = next;
    }
    return State::NetworkError;
}

State download(std::string_view url, std::string_view fileName, std::size_t size,
               const std::array<u8, 32>& digest, std::atomic_bool& canceled, std::atomic_uint& percent) {
    if (canceled.load(std::memory_order_relaxed)) return State::Canceled;
    Destination destination;
    const auto opened = destination.create(fileName);
    if (opened != State::Running) return opened;

    Network network;
    if (!network.init()) return State::NetworkError;

    Transfer transfer{&destination.file, canceled, percent, size ? size : MaxBytes};
    sha256ContextCreate(&transfer.hash);
    const auto received = receive(network.curl, transfer, std::string(url));
    if (received != State::Running) return received;

    std::array<u8, 32> actual{};
    sha256ContextGetHash(&transfer.hash, actual.data());
    if (!transfer.written || (size && transfer.written != size) || actual != digest)
        return State::VerificationFailed;

    return destination.publish(canceled);
}

} // namespace

Worker::~Worker() {
    cancel();
    join();
}

bool Worker::start(const Asset& asset) {
    if (busy()) return false;
    join();

    if (!asset.url || !asset.fileName || !asset.sha256 ||
        !std::string_view(asset.url).starts_with("https://github.com/") ||
        !validFileName(asset.fileName) || asset.size > MaxBytes || !readDigest(asset.sha256, digest_)) {
        state_.store(State::VerificationFailed, std::memory_order_release);
        return false;
    }
    url_ = asset.url;
    fileName_ = asset.fileName;
    size_ = asset.size;
    percent_.store(0, std::memory_order_relaxed);
    canceled_.store(false, std::memory_order_relaxed);
    state_.store(State::Running, std::memory_order_release);

    if (R_SUCCEEDED(threadCreate(&thread_, run, this, nullptr, 0x20000, 0x2C, -2))) {
        if (R_SUCCEEDED(threadStart(&thread_))) {
            started_ = true;
            return true;
        }
        threadClose(&thread_);
    }
    state_.store(State::Idle, std::memory_order_release);
    return false;
}

void Worker::cancel() { canceled_.store(true, std::memory_order_relaxed); }

bool Worker::busy() const { return state() == State::Running; }

State Worker::state() const { return state_.load(std::memory_order_acquire); }

unsigned Worker::percent() const { return percent_.load(std::memory_order_relaxed); }

void Worker::join() {
    if (!started_) return;
    threadWaitForExit(&thread_);
    threadClose(&thread_);
    started_ = false;
}

void Worker::run(void* context) {
    auto& worker = *static_cast<Worker*>(context);
    const auto result = download(worker.url_, worker.fileName_, worker.size_, worker.digest_,
                                 worker.canceled_, worker.percent_);
    if (result == State::Saved) worker.percent_.store(100, std::memory_order_relaxed);
    worker.state_.store(result, std::memory_order_release);
}


bool validRepository(std::string_view repo) {
    const auto middle = repo.find('/');
    const auto component = [](std::string_view text, std::size_t limit) {
        return !text.empty() && text.size() <= limit && text.front() != '.' &&
            std::ranges::all_of(text, [](char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                       (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
            });
    };
    return middle != repo.npos && component(repo.substr(0, middle), 39) &&
           component(repo.substr(middle + 1), 100);
}

ReleaseComparison compareRelease(std::string_view latest, std::string_view installed) {
    const auto parse = [](std::string_view tag) -> std::optional<std::array<unsigned, 5>> {
        if (tag.starts_with('v')) tag.remove_prefix(1);
        std::array<unsigned, 5> out{};
        const auto read = [&](unsigned& value) {
            if (tag.empty()) return false;
            const auto parsed = std::from_chars(tag.data(), tag.data() + tag.size(), value);
            if (parsed.ec != std::errc{}) return false;
            tag.remove_prefix(static_cast<std::size_t>(parsed.ptr - tag.data()));
            return true;
        };
        for (unsigned i = 0; i < 3; ++i) {
            if (!read(out[i])) return {};
            if (i < 2) {
                if (!tag.starts_with('.')) return {};
                tag.remove_prefix(1);
            }
        }
        if (tag.empty()) { out[3] = 1; return out; }
        if (!tag.starts_with("-test")) return {};
        tag.remove_prefix(5);
        if (!read(out[4]) || !tag.empty()) return {};
        return out;
    };
    const auto available = parse(latest);
    const auto current = parse(installed);
    if (!available || !current) return ReleaseComparison::Unknown;
    return *available > *current ? ReleaseComparison::Newer : ReleaseComparison::CurrentOrOlder;
}

std::vector<std::uint8_t> fetchHomeAsset(std::string url, std::size_t limit, std::atomic_uint* percent) {
    if (!limit || limit > 17 * 1024 * 1024 || !url.starts_with("https://github.com/")) return {};
    Network network;
    if (!network.init()) return {};
    struct Response {
        std::vector<std::uint8_t> bytes;
        std::size_t limit;
        std::atomic_uint* percent;
        bool overflow = false;
        bool success = false;
    } response{{}, limit, percent};
    response.bytes.reserve(limit);
    auto* curl = network.curl;
    const auto header = +[](char* data, std::size_t size, std::size_t count, void* context) -> std::size_t {
        auto& current = *static_cast<Response*>(context);
        const std::string_view value(data, size * count);
        if (value.starts_with("HTTP/")) {
            const auto space = value.find(' ');
            current.success = space != value.npos && value.substr(space + 1, 3) == "200";
        }
        return value.size();
    };
    const auto write = +[](char* data, std::size_t size, std::size_t count, void* context) -> std::size_t {
        auto& current = *static_cast<Response*>(context);
        if (size && count > SIZE_MAX / size) return 0;
        const auto received = size * count;
        if (!current.success) return received;
        if (received > current.limit - current.bytes.size()) { current.overflow = true; return 0; }
        const auto* start = reinterpret_cast<const std::uint8_t*>(data);
        current.bytes.insert(current.bytes.end(), start, start + received);
        if (current.percent) current.percent->store(static_cast<unsigned>(std::min<std::size_t>(
            99, current.bytes.size() * 100 / current.limit)), std::memory_order_relaxed);
        return received;
    };
    if (curl_easy_setopt(curl, CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS)) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_PROXY, "") != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "NEBULOX-OS") != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 6000L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_HEADERDATA, &response) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response) != CURLE_OK) return {};
    const auto start = armGetSystemTick();
    for (int attempt = 0; attempt <= RedirectLimit; ++attempt) {
        const auto elapsed = armTicksToNs(armGetSystemTick() - start);
        if (elapsed >= DownloadTimeoutNs || !allowedUrl(url)) return {};
        const auto timeout = static_cast<long>((DownloadTimeoutNs - elapsed + 999'999) / 1'000'000);
        response.success = false;
        if (curl_easy_setopt(curl, CURLOPT_URL, url.c_str()) != CURLE_OK ||
            curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, timeout) != CURLE_OK ||
            curl_easy_perform(curl) != CURLE_OK || response.overflow) return {};
        long status = 0;
        if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK) return {};
        if (status == 200) return std::move(response.bytes);
        char* next = nullptr;
        if (status < 300 || status >= 400 ||
            curl_easy_getinfo(curl, CURLINFO_REDIRECT_URL, &next) != CURLE_OK || !next) return {};
        url = next;
    }
    return {};
}

Release latestRelease(const std::string& repo) {
    if (!validRepository(repo)) return {ReleaseStatus::InvalidResponse, {}};
    Network network;
    if (!network.init()) return {};
    std::string body;
    const auto receive = +[](char* data, std::size_t size, std::size_t count, void* context) -> std::size_t {
        auto& text = *static_cast<std::string*>(context);
        constexpr std::size_t limit = 128 * 1024;
        if (!size || count > (limit - text.size()) / size) return 0;
        const auto bytes = size * count;
        text.append(data, bytes);
        return bytes;
    };
    const auto url = "https://api.github.com/repos/" + repo + "/releases/latest";
    CURL* curl = network.curl;
    if (curl_easy_setopt(curl, CURLOPT_URL, url.c_str()) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS)) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_PROXY, "") != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "NEBULOX-OS") != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 5000L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 10000L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body) != CURLE_OK ||
        curl_easy_perform(curl) != CURLE_OK) return {};
    long status = 0;
    if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK) return {};
    if (status == 404) return {ReleaseStatus::NotFound, {}};
    if (status != 200) return {};
    auto* response = json_tokener_parse(body.c_str());
    json_object* field = nullptr;
    std::string tag;
    if (response && json_object_object_get_ex(response, "tag_name", &field) &&
        json_object_is_type(field, json_type_string)) {
        const auto size = json_object_get_string_len(field);
        if (size > 0 && size <= 64) tag.assign(json_object_get_string(field), static_cast<std::size_t>(size));
    }
    if (response) json_object_put(response);
    if (tag.empty() || !std::ranges::all_of(tag, [](unsigned char ch) {
        return ch >= 0x21 && ch <= 0x7e;
    })) return {ReleaseStatus::InvalidResponse, {}};
    return {ReleaseStatus::Found, std::move(tag)};
}

} // namespace support_download
