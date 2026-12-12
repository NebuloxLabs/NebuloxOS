#include "overclock_pin.hpp"

#include <bit>
#include "sd_paths.hpp"

#include <SDL.h>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>
#include <switch.h>
#include <sys/stat.h>
#include <unistd.h>

namespace overclock_pin {
namespace {
struct Paths {
    const char* directory;
    std::string current;
    std::string backup;
    std::string staging;
    std::string removed;
    const char* prompt;
};

const nebulox::sd::Layout& pinLayout(Scope scope) {
    return scope == Scope::FileManager ? nebulox::sd::Central : nebulox::sd::layout();
}

Paths paths(Scope scope, const nebulox::sd::Layout& layout) {
    const char* name = "overclock-pin";
    const char* prompt = "Overclock-PIN eingeben";
    switch (scope) {
        case Scope::Overclock: break;
        case Scope::Homebrew: name = "homebrew-pin"; prompt = "Homebrew-PIN eingeben"; break;
        case Scope::FileManager: name = "file-manager-pin"; prompt = "Dateimanager-PIN eingeben"; break;
    }
    const auto base = std::string(layout.security) + '/' + name;
    return {layout.security, base + ".bin", base + ".bak", base + ".tmp", base + ".removed", prompt};
}

Paths paths(Scope scope) {
    return paths(scope, pinLayout(scope));
}
constexpr std::array<unsigned char, 4> Magic{'N', 'B', 'P', 1};
constexpr unsigned Digits = 6;
constexpr unsigned CentralDigits = 4;
constexpr unsigned Iterations = 120'000;

void wipe(void* data, size_t size) {
    volatile auto* bytes = static_cast<volatile unsigned char*>(data);
    while (size--) *bytes++ = 0;
}

struct Secret {
    std::array<char, Digits + 1> text{};
    ~Secret() { wipe(text.data(), text.size()); }
};

struct Record {
    std::array<unsigned char, 4> version = Magic;
    std::array<unsigned char, 16> salt{};
    std::array<unsigned char, 32> key{};
};
static_assert(sizeof(Record) == 52);

struct CentralRecord {
    std::array<unsigned char, 4> version{'N', 'B', 'C', 1};
    unsigned char selectedLow = 0, selectedCheck = 0xff;
    unsigned char enabled = 1, enabledCheck = 0xfe;
    Record verifier;

    bool pinEnabled() const { return (enabled & 1) != 0; }
    Mask selected() const {
        return selectedLow | (version[3] == 3 && (enabled & 0x40) ? areaBit(Area::DeleteSave) : 0);
    }
    Mask hidden() const {
        if (version[3] == 1) return 0;
        if (version[3] == 2) return enabled >> 1;
        return ((enabled >> 1) & 0x1f) | ((enabled & 0x80) ? areaBit(Area::DeleteSave) : 0);
    }

    bool valid() const {
        if (version[0] != 'N' || version[1] != 'B' || version[2] != 'C' ||
            (version[3] != 1 && version[3] != 2 && version[3] != 3)) return false;
        if ((version[3] == 1 && enabled > 1) || (hidden() & ~HideableAreas) || (selected() & hidden())) return false;
        return verifier.version == Magic && (enabled ^ enabledCheck) == 0xff && (selectedLow ^ selectedCheck) == 0xff;
    }
    void setPolicy(bool on, Mask mask, Mask hide = 0) {
        // Preserve the v1 record for policies older HOME builds can represent.
        const auto deletion = areaBit(Area::DeleteSave);
        const bool extended = (hide | mask) & deletion;
        version[3] = extended ? 3 : (hide ? 2 : 1);
        enabled = static_cast<unsigned char>(((hide & 0x1f) << 1) | (on ? 1u : 0u));
        if (mask & deletion) enabled |= 0x40;
        if (hide & deletion) enabled |= 0x80;
        enabledCheck = enabled ^ 0xff;
        selectedLow = static_cast<unsigned char>(mask);
        selectedCheck = selectedLow ^ 0xff;
    }
};
static_assert(sizeof(CentralRecord) == 60);

bool validRecord(const Record& record) { return record.version == Magic; }
bool validRecord(const CentralRecord& record) { return record.valid(); }

Paths centralPaths() {
    const auto* folder = nebulox::sd::Central.security;
    const auto base = std::string(folder) + "/parental-controls";
    return {folder, base + ".bin", base + ".bak", base + ".tmp", base + ".removed", "Kindersicherung Â· PIN eingeben"};
}

template<class T>
Status readFile(const char* path, T& record) {
    std::FILE* file = std::fopen(path, "rb");
    if (!file) return errno == ENOENT ? Status::Unconfigured : Status::Unavailable;
    const bool valid = std::fread(&record, 1, sizeof(record), file) == sizeof(record) &&
        std::fgetc(file) == EOF && !std::ferror(file) && validRecord(record);
    const bool closed = std::fclose(file) == 0;
    return valid && closed ? Status::Protected : Status::Unavailable;
}

template<class T>
Status readLocal(const Paths& storage, T& record) {
    auto status = readFile(storage.current.c_str(), record);
    if (status == Status::Unconfigured) status = readFile(storage.backup.c_str(), record);
    if (status == Status::Unconfigured && readFile(storage.staging.c_str(), record) != Status::Unconfigured)
        return Status::Unavailable;
    return status;
}

bool confirmedRemoval(const Paths& storage) {
    auto* file = std::fopen(storage.removed.c_str(), "rb");
    if (!file) return false;
    const bool valid = std::fgetc(file) == '1' && std::fgetc(file) == EOF && !std::ferror(file);
    return std::fclose(file) == 0 && valid;
}

Status read(Scope scope, Record& record) {
    if (!fsdevGetDeviceFileSystem("sdmc")) return Status::Unavailable;
    const auto& layout = pinLayout(scope);
    const auto storage = paths(scope, layout);
    const auto status = readLocal(storage, record);
    if (status != Status::Unconfigured || scope == Scope::FileManager) return status;
    if (&layout == &nebulox::sd::Central && confirmedRemoval(storage)) return status;
    const auto& alternate = &layout == &nebulox::sd::Central ? nebulox::sd::Legacy : nebulox::sd::Central;
    Record unused;
    const auto alternateStatus = readLocal(paths(scope, alternate), unused);
    wipe(&unused, sizeof(unused));
    // A PIN in the other layout is an unresolved restore/migration state.
    return alternateStatus == Status::Unconfigured ? status : Status::Unavailable;
}

template<class T>
bool save(const Paths& storage, const T& record, bool keepBackup = false) {
    if (!nebulox::sd::ensureDirectory(storage.directory)) return false;
    if (std::remove(storage.removed.c_str()) != 0 && errno != ENOENT) return false;
    std::FILE* file = std::fopen(storage.staging.c_str(), "wb");
    if (!file) return false;
    const bool synced = std::fwrite(&record, 1, sizeof(record), file) == sizeof(record) &&
        std::fflush(file) == 0 && ::fsync(fileno(file)) == 0;
    const bool closed = std::fclose(file) == 0;
    if (!synced || !closed) {
        std::remove(storage.staging.c_str());
        return false;
    }

    // Preserve an authenticated verifier until the replacement is published.
    T previous;
    const auto current = readFile(storage.current.c_str(), previous);
    if (current == Status::Unavailable ||
        (current == Status::Protected &&
            ((std::remove(storage.backup.c_str()) != 0 && errno != ENOENT) || std::rename(storage.current.c_str(), storage.backup.c_str()) != 0))) {
        std::remove(storage.staging.c_str());
        return false;
    }
    if (std::rename(storage.staging.c_str(), storage.current.c_str()) != 0) {
        std::remove(storage.staging.c_str());
        return false;
    }
    if (!keepBackup) std::remove(storage.backup.c_str());
    return true;
}

bool derive(const Secret& pin, Record& record, unsigned digits = Digits) {
    const auto* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);
    const bool ok = info && mbedtls_md_setup(&ctx, info, 1) == 0 &&
        mbedtls_pkcs5_pbkdf2_hmac(&ctx, reinterpret_cast<const unsigned char*>(pin.text.data()),
            digits, record.salt.data(), record.salt.size(), Iterations, record.key.size(),
            record.key.data()) == 0;
    mbedtls_md_free(&ctx);
    return ok;
}

bool equal(const void* a, const void* b, size_t size) {
    const auto* left = static_cast<const unsigned char*>(a);
    const auto* right = static_cast<const unsigned char*>(b);
    unsigned diff = 0;
    for (size_t i = 0; i < size; ++i) diff |= left[i] ^ right[i];
    return diff == 0;
}

Outcome prompt(const char* title, Secret& pin, unsigned digits = Digits) {
    SwkbdConfig keyboard{};
    if (R_FAILED(swkbdCreate(&keyboard, 0))) return Outcome::Error;
    swkbdConfigMakePresetDefault(&keyboard);
    swkbdConfigSetType(&keyboard, SwkbdType_NumPad);
    swkbdConfigSetPasswordFlag(&keyboard, 1);
    swkbdConfigSetStringLenMin(&keyboard, digits);
    swkbdConfigSetStringLenMax(&keyboard, digits);
    swkbdConfigSetHeaderText(&keyboard, title);
    const auto rc = swkbdShow(&keyboard, pin.text.data(), pin.text.size());
    swkbdClose(&keyboard);
    if (R_FAILED(rc) || !pin.text.front()) return Outcome::Cancelled;
    if (pin.text[digits] != '\0') return Outcome::Error;
    for (unsigned i = 0; i < digits; ++i)
        if (pin.text[i] < '0' || pin.text[i] > '9') return Outcome::Error;
    return Outcome::Accepted;
}

Outcome createVerifier(Record& record, unsigned digits, const char* title, const char* confirmTitle) {
    Secret pin, confirmation;
    auto answer = prompt(title, pin, digits);
    if (answer != Outcome::Accepted) return answer;
    answer = prompt(confirmTitle, confirmation, digits);
    if (answer != Outcome::Accepted) return answer;
    if (!equal(pin.text.data(), confirmation.text.data(), digits)) return Outcome::Mismatch;
    randomGet(record.salt.data(), record.salt.size());
    return derive(pin, record, digits) ? Outcome::Accepted : Outcome::Error;
}

Outcome writeNewPin(const Paths& storage) {
    Record record;
    const auto outcome = createVerifier(record, Digits, "Neue PIN Â· sechs Ziffern", "Neue PIN bestÃ¤tigen");
    const bool saved = outcome == Outcome::Accepted && save(storage, record);
    wipe(record.key.data(), record.key.size());
    return outcome != Outcome::Accepted ? outcome : saved ? Outcome::Accepted : Outcome::Error;
}

Outcome verifyRecord(const Record& record, unsigned digits, const char* title, unsigned& failures, unsigned& cooldown) {
    if (failures >= 3) {
        if (SDL_GetTicks() - cooldown < 30'000) return Outcome::Wait;
        failures = 0;
    }
    Secret pin;
    const auto input = prompt(title, pin, digits);
    if (input != Outcome::Accepted) return input;
    Record calculated;
    calculated.salt = record.salt;
    const bool derived = derive(pin, calculated, digits);
    const bool valid = derived && equal(calculated.key.data(), record.key.data(), record.key.size());
    wipe(calculated.key.data(), calculated.key.size());
    if (!derived) return Outcome::Error;
    if (valid) return Outcome::Accepted;
    if (++failures == 3) cooldown = SDL_GetTicks();
    return failures == 3 ? Outcome::Wait : Outcome::Wrong;
}

struct LegacyRecords {
    Status status = Status::Unconfigured;
    std::array<Record, 2> records{};
    unsigned count = 0;
};

LegacyRecords legacyRecords(Scope scope) {
    LegacyRecords result;
    const auto& layout = pinLayout(scope);
    const auto primary = paths(scope, layout);
    result.status = readLocal(primary, result.records[0]);
    if (result.status == Status::Unavailable) return result;
    result.count = result.status == Status::Protected;
    if (scope == Scope::FileManager ||
        (result.status == Status::Unconfigured && &layout == &nebulox::sd::Central && confirmedRemoval(primary)))
        return result;

    const auto& alternate = &layout == &nebulox::sd::Central ? nebulox::sd::Legacy : nebulox::sd::Central;
    Record other;
    const auto status = readLocal(paths(scope, alternate), other);
    if (status == Status::Unavailable) result.status = Status::Unavailable;
    if (status == Status::Protected &&
        (!result.count || !equal(&other, &result.records[0], sizeof(other)))) {
        result.records[result.count++] = other;
        result.status = Status::Protected;
    }
    return result;
}

constexpr std::array LegacyAreas{Area::Performance, Area::Homebrew, Area::Files};
constexpr std::array LegacyScopes{Scope::Overclock, Scope::Homebrew, Scope::FileManager};

Status readCentral(CentralRecord& record) {
    return fsdevGetDeviceFileSystem("sdmc") ? readLocal(centralPaths(), record) : Status::Unavailable;
}

bool removeFile(const char* path) {
    return std::remove(path) == 0 || errno == ENOENT;
}
} // namespace

Status Guard::status() const {
    Record record;
    return read(scope_, record);
}

Outcome Guard::authorize(const char* title) {
    return verify(false, title);
}

Outcome Guard::verify(bool forSettings, const char* title) {
    Record expected;
    const auto& storage = paths(scope_);
    switch (read(scope_, expected)) {
        case Status::Unconfigured: return forSettings ? Outcome::Error : Outcome::Accepted;
        case Status::Unavailable: return Outcome::Error;
        case Status::Protected: break;
    }
    const auto outcome = verifyRecord(expected, Digits, title ? title : storage.prompt, failures_, cooldown_);
    if (outcome == Outcome::Accepted) {
        failures_ = 0;
        if (forSettings) settingsVerifier_ = expected.key;
    }
    return outcome;
}

Outcome Guard::configure() {
    const auto permission = authorize();
    return permission == Outcome::Accepted ? writeNewPin(paths(scope_)) : permission;
}

Outcome Guard::unlockSettings(const char* title) {
    lockSettings();
    return verify(true, title);
}

void Guard::lockSettings() {
    if (!settingsVerifier_) return;
    wipe(settingsVerifier_->data(), settingsVerifier_->size());
    settingsVerifier_.reset();
}

bool Guard::consumeSettingsUnlock() {
    if (!settingsVerifier_) return false;
    Record current;
    const bool matches = read(scope_, current) == Status::Protected &&
        equal(current.key.data(), settingsVerifier_->data(), settingsVerifier_->size());
    lockSettings();
    return matches;
}

Outcome Guard::changeSettingsPin() {
    return consumeSettingsUnlock() ? writeNewPin(paths(scope_)) : Outcome::Error;
}

Outcome Guard::removeSettingsPin() {
    if (!consumeSettingsUnlock()) return Outcome::Error;
    // The migrated legacy verifier may be kept for rollback. Record an authenticated removal.
    const auto storage = paths(scope_);
    if (!removeFile(storage.staging.c_str()) || !removeFile(storage.backup.c_str())) return Outcome::Error;
    if (&pinLayout(scope_) == &nebulox::sd::Central) {
        auto* file = std::fopen(storage.removed.c_str(), "wb");
        if (!file) return Outcome::Error;
        const bool written = std::fputc('1', file) == '1' && std::fflush(file) == 0 && fsync(fileno(file)) == 0;
        if (std::fclose(file) != 0 || !written) return Outcome::Error;
    }
    const bool removed = removeFile(storage.current.c_str());
    return removed && status() == Status::Unconfigured ? Outcome::Accepted : Outcome::Error;
}
Policy Manager::policy() const {
    CentralRecord record;
    const auto state = readCentral(record);
    if (state == Status::Protected) return {state, record.selected(), record.pinEnabled(), record.hidden()};
    Policy out{state};
    if (state == Status::Unavailable) return out;
    for (std::size_t i = 0; i < LegacyScopes.size(); ++i) {
        if (legacyRecords(LegacyScopes[i]).status != Status::Unconfigured)
            out.selected |= areaBit(LegacyAreas[i]);
    }
    return out;
}

bool Manager::locked(Area area) const { return policy().requiresPin(area); }

bool Manager::adminLocked() const {
    CentralRecord record;
    const auto status = readCentral(record);
    return status == Status::Unavailable || (status == Status::Protected && record.pinEnabled());
}

bool Manager::restrictRawAccess() const { return policy().restrictRawAccess(); }

Outcome Manager::authorize(Area area, const char* title) {
    CentralRecord record;
    switch (readCentral(record)) {
        case Status::Unavailable: return Outcome::Error;
        case Status::Protected: {
            if (record.hidden() & areaBit(area)) return Outcome::Error;
            if ((!record.pinEnabled() && area != Area::DeleteSave) || !(record.selected() & areaBit(area))) return Outcome::Accepted;
            const auto outcome = verifyRecord(record.verifier, CentralDigits, title, failures_, cooldown_);
            if (outcome == Outcome::Accepted) failures_ = 0;
            return outcome;
        }
        case Status::Unconfigured: break;
    }
    for (std::size_t i = 0; i < LegacyAreas.size(); ++i) {
        if (LegacyAreas[i] != area) continue;
        const auto persisted = legacyRecords(LegacyScopes[i]);
        if (persisted.status == Status::Unavailable) return Outcome::Error;
        for (unsigned j = 0; j < persisted.count; ++j) {
            const auto outcome = verifyRecord(persisted.records[j], Digits, title, failures_, cooldown_);
            if (outcome != Outcome::Accepted) return outcome;
        }
        if (persisted.count) failures_ = 0;
    }
    return Outcome::Accepted;
}

Outcome Manager::authorizeAdmin(const char* title) {
    CentralRecord record;
    const auto state = readCentral(record);
    if (state == Status::Unavailable) return Outcome::Error;
    if (state != Status::Protected || !record.pinEnabled()) return Outcome::Accepted;
    const auto outcome = verifyRecord(record.verifier, CentralDigits, title, failures_, cooldown_);
    if (outcome == Outcome::Accepted) failures_ = 0;
    return outcome;
}

Outcome Manager::unlockSettings(const char* title) {
    lockSettings();
    CentralRecord record;
    if (readCentral(record) != Status::Protected) return Outcome::Error;
    if (record.pinEnabled()) {
        const auto result = verifyRecord(record.verifier, CentralDigits, title, failures_, cooldown_);
        if (result != Outcome::Accepted) return result;
        failures_ = 0;
    }
    settingsUnlock_ = std::bit_cast<SettingsRecord>(record);
    return Outcome::Accepted;
}

void Manager::lockSettings() {
    if (!settingsUnlock_) return;
    wipe(settingsUnlock_->data(), settingsUnlock_->size());
    settingsUnlock_.reset();
}

bool Manager::consumeSettingsUnlock(const SettingsRecord& current) {
    const bool match = settingsUnlock_ && equal(settingsUnlock_->data(), current.data(), current.size());
    lockSettings();
    return match;
}

Outcome Manager::configure(const char* currentTitle, const char* newTitle, const char* confirmTitle) {
    CentralRecord record;
    const auto state = readCentral(record);
    if (state == Status::Unavailable) return Outcome::Error;
    if (state == Status::Protected) {
        const bool unlocked = consumeSettingsUnlock(std::bit_cast<SettingsRecord>(record));
        if (record.pinEnabled() && !unlocked) {
            const auto outcome = verifyRecord(record.verifier, CentralDigits, currentTitle, failures_, cooldown_);
            if (outcome != Outcome::Accepted) return outcome;
        }
    } else {
        Mask mask = 0;
        for (std::size_t i = 0; i < LegacyScopes.size(); ++i) {
            const auto persisted = legacyRecords(LegacyScopes[i]);
            if (persisted.status == Status::Unavailable) return Outcome::Error;
            if (persisted.count) mask |= areaBit(LegacyAreas[i]);
            for (unsigned j = 0; j < persisted.count; ++j) {
                const auto scopePaths = paths(LegacyScopes[i]);
                const auto outcome = verifyRecord(persisted.records[j], Digits, scopePaths.prompt, failures_, cooldown_);
                if (outcome != Outcome::Accepted) return outcome;
            }
        }
        record.setPolicy(true, mask);
    }
    failures_ = 0;
    const auto outcome = createVerifier(record.verifier, CentralDigits, newTitle, confirmTitle);
    const bool saved = outcome == Outcome::Accepted && save(centralPaths(), record, true);
    wipe(record.verifier.key.data(), record.verifier.key.size());
    return outcome != Outcome::Accepted ? outcome : saved ? Outcome::Accepted : Outcome::Error;
}

Outcome Manager::savePolicy(bool enabled, Mask selected, const char* title, std::optional<Mask> hidden) {
    CentralRecord record;
    if (readCentral(record) != Status::Protected) return Outcome::Error;
    const bool unlocked = consumeSettingsUnlock(std::bit_cast<SettingsRecord>(record));
    if (record.pinEnabled() && !unlocked) {
        const auto outcome = verifyRecord(record.verifier, CentralDigits, title, failures_, cooldown_);
        if (outcome != Outcome::Accepted) return outcome;
    }
    failures_ = 0;
    const auto visibility = hidden.value_or(record.hidden());
    if ((visibility & ~HideableAreas) || (visibility & selected)) return Outcome::Error;
    record.setPolicy(enabled, selected, visibility);
    return save(centralPaths(), record, true) ? Outcome::Accepted : Outcome::Error;
}
} // namespace overclock_pin
