#include "home_update.hpp"
#include "home_update_key.hpp"
#include "pyro_paths.hpp"
#include "release_version.hpp"
#include "sd_paths.hpp"
#include "support_download.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <mbedtls/pk.h>
#include <memory>
#include <switch.h>
#include <sys/stat.h>
#include <utility>
#include <vector>

namespace home_update {
namespace {

home_recovery::Report bootRecovery{home_recovery::Status::Idle, "not-started"};

constexpr char Metadata[] = "sdmc:/ulaunch/bin/uMenu/main.npdm";
constexpr char Romfs[] = "sdmc:/ulaunch/bin/uMenu/romfs.bin";
constexpr char RecoveryBackend[] = "sdmc:/atmosphere/contents/0100000000001000/exefs.nsp";
constexpr std::string_view RecoveryBackendSha256 = "b0863e2367889cec3eda5757882d409ade7d86e3e866aa4933c4a1a566e6390d";
constexpr char Cache[] = "sdmc:/NEBULOX/updates/downloads";
constexpr char Prefix[] = "sdmc:/NEBULOX/updates/downloads/home-";

std::vector<std::uint8_t> read(const std::string& path, std::size_t limit) {
    const std::unique_ptr<std::FILE, decltype(&std::fclose)> f(std::fopen(path.c_str(), "rb"), std::fclose);
    if (!f || std::fseek(f.get(), 0, SEEK_END) != 0) return {};
    const long length = std::ftell(f.get());
    if (length <= 0 || static_cast<std::size_t>(length) > limit || std::fseek(f.get(), 0, SEEK_SET) != 0) return {};
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
    if (std::fread(bytes.data(), 1, bytes.size(), f.get()) != bytes.size() ||
        std::fgetc(f.get()) != EOF || std::ferror(f.get())) return {};
    return bytes;
}

Digest hash(std::span<const std::uint8_t> bytes) {
    Digest digest{};
    sha256CalculateHash(digest.data(), bytes.data(), bytes.size());
    return digest;
}

bool matches(const char* path, std::size_t limit, const Digest& expected) {
    const std::unique_ptr<std::FILE, decltype(&std::fclose)> f(std::fopen(path, "rb"), std::fclose);
    if (!f) return false;
    std::array<std::uint8_t, 16 * 1024> buffer;
    Sha256Context sha;
    sha256ContextCreate(&sha);
    std::size_t total = 0;
    for (std::size_t count; (count = std::fread(buffer.data(), 1, buffer.size(), f.get())) != 0;) {
        if (count > limit - total) return false;
        total += count;
        sha256ContextUpdate(&sha, buffer.data(), count);
    }
    Digest digest{};
    sha256ContextGetHash(&sha, digest.data());
    return total && !std::ferror(f.get()) && digest == expected;
}

Status unread(const std::string& path) {
    struct stat record{};
    return ::stat(path.c_str(), &record) == 0 ? Status::Untrusted : Status::Missing;
}

std::optional<Report> readRecovery(const char* pending, std::string_view prefix) {
    struct stat record{};
    if (::stat(pending, &record) != 0) return {};
    Report report{Status::Recovery};
    const auto bytes = read(pending, FS_MAX_PATH);
    std::string path(bytes.begin(), bytes.end());
    if (!path.starts_with(prefix) || !path.ends_with('\n')) return report;
    path.pop_back();
    std::string_view id(path);
    id.remove_prefix(prefix.size());
    if (!id.empty() && id.size() <= 20 && id.find_first_not_of("0123456789") == id.npos)
        report.storage.backupDir = std::move(path);
    return report;
}

std::optional<Report> pendingRecovery() {
    if (auto home = readRecovery("sdmc:/NEBULOX/install-backups/home-update.pending",
                                 "sdmc:/NEBULOX/install-backups/home-update-")) return home;
    const auto home = support_install::inspectHomeRecovery();
    if (home.status == home_recovery::Status::Manual || home.status == home_recovery::Status::RebootRequired) {
        Report result{Status::Recovery};
        if (!home.transaction.empty())
            result.storage.backupDir = std::string("sdmc:") + home_recovery::Root + "/tx-" + home.transaction;
        return result;
    }
    return readRecovery("sdmc:/NEBULOX/install-backups/pyro-assets.pending",
                        "sdmc:/NEBULOX/install-backups/pyro-assets-");
}

bool emummc() {
    if (R_FAILED(splInitialize())) return false;
    u64 mmc = 0;
    const auto rc = splGetConfig(static_cast<SplConfigItem>(65007), &mmc);
    splExit();
    return R_SUCCEEDED(rc) && mmc == 1;
}

bool signatureValid(const Parts& parts) {
    Digest digest{};
    Sha256Context sha;
    sha256ContextCreate(&sha);
    sha256ContextUpdate(&sha, Magic.data(), Magic.size());
    sha256ContextUpdate(&sha, parts.manifest.data(), parts.manifest.size());
    sha256ContextGetHash(&sha, digest.data());
    mbedtls_pk_context key;
    mbedtls_pk_init(&key);
    const int parsed = mbedtls_pk_parse_public_key(&key, ReleasePublicKey.data(), ReleasePublicKey.size());
    const bool success = parsed == 0 &&
        mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, digest.data(), digest.size(),
                          parts.signature.data(), parts.signature.size()) == 0;
    mbedtls_pk_free(&key);
    return success;
}

Report inspect(std::span<const std::uint8_t> bytes, bool complete) {
    const auto parts = split(bytes);
    if (!parts || parts->magic != Magic) return {Status::Untrusted};
    if (!signatureValid(*parts)) return {Status::SignatureInvalid};
    auto offer = metadata(parts->manifest);
    if (!offer || (!complete && !parts->payload.empty())) return {Status::Untrusted};
    if (!newer(offer->target, NEBULOX_RELEASE_VERSION)) return {Status::Current};
    if (offer->base != NEBULOX_RELEASE_VERSION) return {Status::Incompatible};
    if (complete && (parts->payload.size() != offer->size ||
        parts->payload.size() < 4 || std::memcmp(parts->payload.data(), "NSO0", 4) != 0 || hash(parts->payload) != offer->payload))
        return {Status::PayloadInvalid};
    if (!emummc()) return {Status::Environment};
    if (!matches(Metadata, 4096, offer->npdm) || !matches(Romfs, 8 * 1024 * 1024, offer->romfs))
        return {Status::Incompatible};
    return {Status::Ready, std::move(offer)};
}

bool ownPath(std::string_view path) {
    if (!path.starts_with(Prefix) || !path.ends_with(".nbxu")) return false;
    path.remove_prefix(sizeof(Prefix) - 1);
    path.remove_suffix(5);
    return !path.empty() && path.size() <= 20 && path.find_first_not_of("0123456789") == path.npos;
}

std::string cache(std::span<const std::uint8_t> bytes) {
    if (!nebulox::sd::ensureDirectory(Cache)) return {};
    const std::string path = std::string(Prefix) + std::to_string(armGetSystemTick()) + ".nbxu";
    auto* sd = fsdevGetDeviceFileSystem("sdmc");
    if (!sd) return {};
    std::array<char, FS_MAX_PATH> ipcPath{};
    std::memcpy(ipcPath.data(), path.data() + sizeof("sdmc:") - 1, path.size() - (sizeof("sdmc:") - 1));
    if (R_FAILED(fsFsCreateFile(sd, ipcPath.data(), bytes.size(), 0))) return {};
    FsFile file{};
    bool ok = R_SUCCEEDED(fsFsOpenFile(sd, ipcPath.data(), FsOpenMode_Write, &file));
    if (ok) {
        std::size_t written = 0;
        while (written < bytes.size()) {
            const auto part = bytes.subspan(written, std::min<std::size_t>(64 * 1024, bytes.size() - written));
            if (R_FAILED(fsFileWrite(&file, written, part.data(), part.size(), FsWriteOption_None))) { ok = false; break; }
            written += part.size();
        }
        ok = ok && R_SUCCEEDED(fsFileFlush(&file));
        fsFileClose(&file);
    }
    if (ok && R_SUCCEEDED(fsFsCommit(sd))) return path;
    fsFsDeleteFile(sd, ipcPath.data());
    fsFsCommit(sd);
    return {};
}

} // namespace

ResourceState installedResources() {
    if (readRecovery("sdmc:/NEBULOX/install-backups/pyro-assets.pending",
                     "sdmc:/NEBULOX/install-backups/pyro-assets-")) return {{}, true};
    // These are the two bundled Genesis 1.0.6 images, also present on older PYRØ cards.
    const auto wallpaper = parseDigest("17feda346bebac02c9fbf781b951f81e30262ad2517ed6680d4ee1f38064a1ce");
    const auto preview = parseDigest("3696abc26f69ff39da9510f61f1f2f829167bb595d7a99054ec3c67ebc7e672c");
    if (wallpaper && preview && matches(pyro_assets::Wallpaper, 317744, *wallpaper) &&
        matches(pyro_assets::Preview, 23527, *preview)) return {"1.0.6"};
    return {};
}

std::string cachedGitHubVersion() {
    return {};
}

Report latest() {
    if (auto recovery = pendingRecovery()) return *recovery;
    const std::string repository(Repository);
    const auto release = support_download::latestRelease(repository);
    using support_download::ReleaseStatus;
    if (release.status == ReleaseStatus::NotFound) return {Status::NoPublicRelease};
    if (release.status != ReleaseStatus::Found)
        return {release.status == ReleaseStatus::NetworkError ? Status::Network : Status::Untrusted};
    std::string_view tag(release.tag);
    if (tag.starts_with('v')) tag.remove_prefix(1);
    if (!version(tag)) return {Status::Untrusted};
    if (!OnlineInstallEnabled || !newer(tag, NEBULOX_RELEASE_VERSION)) {
        Report result{Status::VersionOnly};
        result.checkedGitHubVersion = tag;
        return result;
    }
    const auto prefix = "https://github.com/" + repository + "/releases/download/" + release.tag + "/";
    const auto header = support_download::fetchHomeAsset(prefix + "NEBULOX-UPDATE.nbxm", MaxHeader);
    if (header.empty()) return {Status::Missing};
    auto result = inspect(header, false);
    if (result.offer && result.offer->target != tag) return {Status::Untrusted};
    if (result.status == Status::Ready) {
        result.checkedGitHubVersion = result.offer->target;
        result.releaseUrl = prefix + "NEBULOX-UPDATE.nbxu";
        result.downloadBytes = header.size() + result.offer->size;
    }
    return result;
}

Report download(const Report& advertised, std::atomic_uint& percent) {
    if (!OnlineInstallEnabled) return {Status::OnlineDisabled};
    if (auto recovery = pendingRecovery()) return *recovery;
    if (!advertised.offer || advertised.releaseUrl.empty()) return {Status::Missing};
    auto bytes = support_download::fetchHomeAsset(advertised.releaseUrl, advertised.downloadBytes, &percent);
    if (bytes.empty()) return {Status::Network};
    if (bytes.size() != advertised.downloadBytes) return {Status::Untrusted};
    auto result = inspect(bytes, true);
    if (result.status != Status::Ready) return result;
    if (result.offer != advertised.offer) return {Status::Untrusted};
    result.downloadBytes = bytes.size();
    result.file = cache(bytes);
    if (result.file.empty()) return {Status::Storage};
    percent.store(100, std::memory_order_relaxed);
    return result;
}

Report check(const std::string& file) {
    if (!OnlineInstallEnabled && file != LocalFile) return {Status::OnlineDisabled};
    if (auto recovery = pendingRecovery()) return *recovery;
    if (file != LocalFile && !ownPath(file)) return {Status::Untrusted};
    const auto bytes = read(file, MaxHome + MaxHeader);
    if (bytes.empty()) return {unread(file)};
    auto result = inspect(bytes, true);
    result.file = file;
    result.downloadBytes = bytes.size();
    return result;
}

Report install(const Report& approved, std::atomic_uint& percent) {
    if (!OnlineInstallEnabled && approved.file != LocalFile) return {Status::OnlineDisabled};
    if (auto recovery = pendingRecovery()) return *recovery;
    if (!approved.offer || (approved.file != LocalFile && !ownPath(approved.file))) return {Status::Untrusted};
    auto bytes = read(approved.file, MaxHome + MaxHeader);
    if (bytes.empty()) return {unread(approved.file)};
    auto result = inspect(bytes, true);
    if (result.status != Status::Ready) return result;
    if (result.offer != approved.offer) return {Status::Untrusted};
    const auto backend = parseDigest(RecoveryBackendSha256);
    if (!backend || !matches(RecoveryBackend, 4 * 1024 * 1024, *backend)) return {Status::RecoveryBackend};
    const auto payload = split(bytes)->payload;
    const auto header = std::span<const std::uint8_t>(bytes).first(static_cast<std::size_t>(payload.data() - bytes.data()));
    percent.store(10, std::memory_order_relaxed);
    const auto recovery = support_install::installHome(payload, header, result.offer->base, result.offer->target,
                                                       result.offer->npdm, result.offer->romfs);
    if (!recovery.transaction.empty())
        result.storage.backupDir = std::string("sdmc:") + home_recovery::Root + "/tx-" + recovery.transaction;
    switch (recovery.status) {
        case home_recovery::Status::RebootRequired:
        case home_recovery::Status::Confirmed:
            percent.store(100, std::memory_order_relaxed);
            result.status = Status::Installed; break;
        case home_recovery::Status::Restored: result.status = Status::RolledBack; break;
        default: result.status = Status::Recovery; break;
    }
    result.file = approved.file;
    result.downloadBytes = approved.downloadBytes;
    return result;
}

const home_recovery::Report& recoveryAtStartup() {
    const auto observed = support_install::inspectHomeRecovery();
    if (observed.status == home_recovery::Status::Idle || observed.status == home_recovery::Status::Confirmed ||
        observed.status == home_recovery::Status::Restored) {
        bootRecovery = observed;
    } else if (emummc()) {
        bootRecovery = support_install::startHomeRecovery();
        if (bootRecovery.status == home_recovery::Status::Restored &&
            std::string_view(bootRecovery.reason) == "previous-home-restored")
            bootRecovery.reason = "restored-this-start";
    } else {
        bootRecovery = {home_recovery::Status::Manual, "not-emummc"};
    }
    return bootRecovery;
}
const home_recovery::Report& currentBootRecovery() { return bootRecovery; }
bool canConfirmRecoveryBoot() {
    return bootRecovery.status == home_recovery::Status::BootTrial &&
           bootRecovery.target == NEBULOX_RELEASE_VERSION;
}
bool confirmRecoveryBoot() {
    if (!canConfirmRecoveryBoot() || !emummc()) return false;
    bootRecovery = support_install::confirmHomeRecovery(bootRecovery.transaction);
    return bootRecovery.status == home_recovery::Status::Confirmed;
}

bool deleteDownload(const Report& approved) {
    if (!approved.offer || !ownPath(approved.file)) return false;
    const auto confirmation = check(approved.file);
    return confirmation.status == Status::Ready && confirmation.offer == approved.offer &&
           std::remove(approved.file.c_str()) == 0;
}

} // namespace home_update
