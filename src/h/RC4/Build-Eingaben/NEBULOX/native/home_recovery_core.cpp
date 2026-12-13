#include "home_recovery_core.hpp"

#include <algorithm>
#include <charconv>
#include <limits>
#include <new>
#include <optional>

namespace home_recovery {
namespace {
constexpr std::size_t MaxRecord = 512, MaxSignedHeader = 4096;
enum class State : unsigned { Prepared, Swapping, AwaitingBoot, BootAttempt, Restoring, Restored, Confirmed, PrelaunchAttempt };
struct Record {
    std::uint64_t sequence = 0, id = 0;
    State state = State::Prepared;
    std::string oldHash, newHash, npdm, romfs, headerHash, basis, target;
};
struct Journal {
    std::optional<Record> latest;
    bool unreadable = false, damaged = false;
};

std::string slot(std::uint64_t sequence) {
    return std::string(Root) + "/journal." + std::to_string(sequence % 2);
}
std::string file(const Record& record, std::string_view name) {
    return std::string(Root) + "/tx-" + std::to_string(record.id) + '/' + std::string(name);
}
bool validHash(std::string_view hash) {
    return hash.size() == 64 && std::ranges::all_of(hash, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}
bool version(std::string_view value) {
    return value.size() >= 5 && value.size() <= 24 && std::ranges::count(value, '.') == 2 &&
           value.front() != '.' && value.back() != '.' && value.find("..") == value.npos &&
           std::ranges::all_of(value, [](char c) { return c == '.' || (c >= '0' && c <= '9'); });
}
template<class Number>
bool number(std::string_view text, Number& value) {
    auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}
std::string fields(const Record& r) {
    return "NBXR1 " + std::to_string(r.sequence) + ' ' + std::to_string(r.id) + ' ' +
           std::to_string(static_cast<unsigned>(r.state)) + ' ' + r.oldHash + ' ' + r.newHash + ' ' +
           r.npdm + ' ' + r.romfs + ' ' + r.headerHash + ' ' + r.basis + ' ' + r.target;
}
std::span<const std::uint8_t> bytes(std::string_view text) {
    return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}
std::optional<Record> parse(Storage& sd, const Bytes& data, unsigned index) {
    if (data.empty() || data.size() > MaxRecord || data.back() != '\n') return {};
    std::string_view contents(reinterpret_cast<const char*>(data.data()), data.size() - 1);
    const auto checksum = contents.rfind(' ');
    if (checksum == contents.npos || hex(sd.digest(bytes(contents.substr(0, checksum)))) != contents.substr(checksum + 1))
        return {};
    Record r;
    unsigned state = 0;
    std::array<std::string_view, 11> tokens{};
    for (auto& token : tokens) {
        const auto end = contents.find(' ');
        if (end == contents.npos) return {};
        token = contents.substr(0, end);
        contents.remove_prefix(end + 1);
    }
    if (tokens[0] != "NBXR1" || !number(tokens[1], r.sequence) || !number(tokens[2], r.id) ||
        !number(tokens[3], state) || !r.id || r.id > r.sequence || r.sequence % 2 != index ||
        state > static_cast<unsigned>(State::PrelaunchAttempt) ||
        !validHash(tokens[4]) || !validHash(tokens[5]) || !validHash(tokens[6]) || !validHash(tokens[7]) ||
        !validHash(tokens[8]) || !version(tokens[9]) || !version(tokens[10])) return {};
    r.state = static_cast<State>(state);
    r.oldHash = tokens[4]; r.newHash = tokens[5]; r.npdm = tokens[6]; r.romfs = tokens[7];
    r.headerHash = tokens[8]; r.basis = tokens[9]; r.target = tokens[10];
    return r;
}
Journal load(Storage& sd) {
    Journal journal;
    std::optional<Record> earlier;
    for (unsigned index = 0; index != 2; ++index) {
        auto read = sd.read(slot(index), MaxRecord);
        if (read.kind == Kind::Missing) continue;
        if (read.kind == Kind::Error) { journal.unreadable = true; continue; }
        auto record = parse(sd, read.bytes, index);
        if (!record) { journal.damaged = true; continue; }
        if (!journal.latest || record->sequence > journal.latest->sequence) {
            earlier = std::move(journal.latest);
            journal.latest = std::move(record);
        } else {
            earlier = std::move(record);
        }
    }
    if (earlier && journal.latest) {
        const Record& newer = *journal.latest;
        const Record& older = *earlier;
        const bool same = newer.id == older.id && newer.oldHash == older.oldHash && newer.newHash == older.newHash &&
                          newer.npdm == older.npdm && newer.romfs == older.romfs &&
                          newer.headerHash == older.headerHash && newer.basis == older.basis && newer.target == older.target;
        const bool newTransaction = newer.id == newer.sequence && newer.state == State::Prepared &&
                                    (older.state == State::Confirmed || older.state == State::Restored);
        bool ordered = false;
        switch (older.state) {
            case State::Prepared: ordered = newer.state == State::Swapping || newer.state == State::Restored ||
                                            newer.state == State::Restoring; break;
            case State::Swapping: ordered = newer.state == State::AwaitingBoot || newer.state == State::Restoring; break;
            case State::AwaitingBoot: ordered = newer.state == State::BootAttempt || newer.state == State::PrelaunchAttempt ||
                                                newer.state == State::Restoring; break;
            case State::PrelaunchAttempt: ordered = newer.state == State::BootAttempt || newer.state == State::Restoring; break;
            case State::BootAttempt: ordered = newer.state == State::Confirmed || newer.state == State::Restoring; break;
            case State::Restoring: ordered = newer.state == State::Restored; break;
            default: break;
        }
        if (newer.sequence - older.sequence != 1 || (!(same && ordered) && !newTransaction))
            journal.unreadable = true;
    }
    return journal;
}
bool save(Storage& sd, Record& record, State next) {
    if (record.sequence == std::numeric_limits<std::uint64_t>::max()) return false;
    auto updated = record;
    ++updated.sequence;
    updated.state = next;
    const auto path = slot(updated.sequence);
    const auto previous = sd.read(path, MaxRecord);
    if (previous.kind == Kind::Error ||
        (previous.kind == Kind::File && (!sd.remove(path) || !sd.commit()))) return false;
    auto body = fields(updated);
    body += ' ' + hex(sd.digest(bytes(body))) + '\n';
    if (!sd.create(path, bytes(body)) || !sd.commit()) return false;
    const auto read = sd.read(path, MaxRecord);
    if (read.kind != Kind::File || !std::ranges::equal(read.bytes, bytes(body))) return false;
    record = std::move(updated);
    return true;
}
bool hashIs(const FileHash& file, std::string_view hash) {
    return file.kind == Kind::File && file.size && hex(file.digest) == hash;
}
bool nso(std::span<const std::uint8_t> data) {
    return data.size() >= 4 && std::ranges::equal(data.first(4), bytes("NSO0"));
}
bool compatible(Storage& sd, const Record& r) {
    return hashIs(sd.hashFile(Npdm, 4096), r.npdm) && hashIs(sd.hashFile(Romfs, 8 * 1024 * 1024), r.romfs);
}
Report report(Status status, const char* reason, const Record& r) {
    return {status, reason, std::to_string(r.id), r.oldHash, r.basis, r.target};
}
Report manual(const char* reason, const Record& r) { return report(Status::Manual, reason, r); }
bool terminal(State state) { return state == State::Restored || state == State::Confirmed; }

bool copyVerified(Storage& sd, std::string_view source, const std::string& path, const std::string& hash) {
    return sd.copyFile(source, path, MaxHome) && sd.commit() && hashIs(sd.hashFile(path, MaxHome), hash);
}
Report restore(Storage& sd, Record record, bool authorizeUnknown, bool repairMalformed = false) {
    const auto previous = file(record, "previous");
    const auto backup = sd.hashFile(previous, MaxHome);
    if (!hashIs(backup, record.oldHash) || !backup.nso) return manual("backup-invalid", record);
    if (!compatible(sd, record)) return manual("compatibility-changed", record);
    const auto active = sd.hashFile(Target, MaxHome);
    if (active.kind == Kind::Error) return manual("active-unreadable", record);
    const bool alreadyOld = hashIs(active, record.oldHash);
    if (!alreadyOld && active.kind == Kind::File && !hashIs(active, record.newHash) &&
        !authorizeUnknown && !(repairMalformed && !active.nso))
        return manual("active-hash-unknown", record);
    if (record.state != State::Restoring && !save(sd, record, State::Restoring))
        return manual("journal-restore", record);
    if (!alreadyOld) {
        const auto temporary = file(record, "restore");
        const auto current = sd.hashFile(temporary, MaxHome);
        if (!hashIs(current, record.oldHash)) {
            if (current.kind == Kind::Error ||
                (current.kind == Kind::File && (!sd.remove(temporary) || !sd.commit())) ||
                !copyVerified(sd, previous, temporary, record.oldHash)) return manual("stage-restore", record);
        }
        // Keep any displaced active bytes for diagnosis, including an unknown file authorized offline.
        if (active.kind == Kind::File &&
            (!sd.move(Target, file(record, "recovery-displaced")) || !sd.commit())) return manual("displace-active", record);
        if (!sd.move(temporary, Target) || !sd.commit()) return manual("publish-restore", record);
    }
    if (!hashIs(sd.hashFile(Target, MaxHome), record.oldHash) || !save(sd, record, State::Restored))
        return manual("verify-restore", record);
    return report(Status::Restored, "previous-home-restored", record);
}
Report describe(const Journal& journal) {
    if (journal.unreadable || (journal.damaged && !journal.latest)) return {Status::Manual, "journal-unreadable"};
    if (!journal.latest) return {Status::Idle, "no-transaction"};
    const auto& r = *journal.latest;
    if (journal.damaged) return manual("journal-slot-invalid", r);
    switch (r.state) {
        case State::Confirmed: return report(Status::Confirmed, "boot-confirmed", r);
        case State::Restored: return report(Status::Restored, "previous-home-restored", r);
        case State::AwaitingBoot: return report(Status::RebootRequired, "awaiting-boot", r);
        case State::BootAttempt:
        case State::PrelaunchAttempt: return manual("unconfirmed-boot", r);
        default: return manual("incomplete-transaction", r);
    }
}
} // namespace

std::string hex(const Digest& digest) {
    constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (auto byte : digest) { out += digits[byte >> 4]; out += digits[byte & 15]; }
    return out;
}

Report inspect(Storage& sd) {
    if (sd.read(LegacyPending, MaxRecord).kind != Kind::Missing) return {Status::Manual, "legacy-journal-present"};
    return describe(load(sd));
}

Report install(Storage& sd, std::span<const std::uint8_t> home, std::span<const std::uint8_t> signedHeader,
               std::string_view basis, std::string_view target,
               const Digest& expectedNpdm, const Digest& expectedRomfs) {
    const auto journal = load(sd);
    if (journal.unreadable || journal.damaged) return describe(journal);
    if (journal.latest && !terminal(journal.latest->state)) return manual("transaction-in-progress", *journal.latest);
    if (sd.read(LegacyPending, MaxRecord).kind != Kind::Missing) return {Status::Manual, "legacy-journal-present"};
    if (home.size() > MaxHome || !nso(home) || signedHeader.empty() || signedHeader.size() > MaxSignedHeader ||
        !version(basis) || !version(target) || basis == target)
        return {Status::Manual, "invalid-install-input"};
    const auto old = sd.hashFile(Target, MaxHome);
    const auto npdm = sd.hashFile(Npdm, 4096);
    const auto romfs = sd.hashFile(Romfs, 8 * 1024 * 1024);
    if (old.kind != Kind::File || !old.nso || npdm.kind != Kind::File || !npdm.size ||
        romfs.kind != Kind::File || !romfs.size || npdm.digest != expectedNpdm ||
        romfs.digest != expectedRomfs) return {Status::Manual, "baseline-invalid"};
    const auto sequence = journal.latest ? journal.latest->sequence : 0;
    if (sequence >= std::numeric_limits<std::uint64_t>::max() - 8) return {Status::Manual, "journal-limit"};
    Record r{sequence, sequence + 1, State::Prepared, hex(old.digest), hex(sd.digest(home)),
             hex(npdm.digest), hex(romfs.digest), hex(sd.digest(signedHeader)),
             std::string(basis), std::string(target)};
    if (r.oldHash == r.newHash) return report(Status::Confirmed, "already-installed", r);
    if (!save(sd, r, State::Prepared)) return manual("journal-prepare", r);
    const auto previous = file(r, "previous");
    const auto staged = file(r, "staged");
    const auto evidence = file(r, "signed-header");
    if (!copyVerified(sd, Target, previous, r.oldHash) || !sd.create(evidence, signedHeader) || !sd.commit() ||
        !hashIs(sd.hashFile(evidence, MaxSignedHeader), r.headerHash) ||
        !sd.create(staged, home) || !sd.commit() ||
        !hashIs(sd.hashFile(staged, MaxHome), r.newHash) ||
        !hashIs(sd.hashFile(Target, MaxHome), r.oldHash) || !compatible(sd, r))
        return manual("prepare-files", r);
    if (!save(sd, r, State::Swapping)) return manual("journal-swap", r);

    // Rename must not overwrite on Horizon. The durable backup is independent of both renames.
    if (!sd.move(Target, file(r, "displaced")) || !sd.move(staged, Target) || !sd.commit() ||
        !hashIs(sd.hashFile(Target, MaxHome), r.newHash) || !compatible(sd, r)) return restore(sd, r, false);
    if (!save(sd, r, State::AwaitingBoot)) return manual("journal-activation", r);
    return report(Status::RebootRequired, "awaiting-boot", r);
}

static Report start(Storage& sd, bool beforeLaunch) {
    if (sd.read(LegacyPending, MaxRecord).kind != Kind::Missing) return {Status::Manual, "legacy-journal-present"};
    const auto journal = load(sd);
    if (!journal.latest || journal.unreadable) return describe(journal);
    auto r = *journal.latest;
    if (terminal(r.state)) return describe(journal);
    if (r.state == State::Prepared && hashIs(sd.hashFile(Target, MaxHome), r.oldHash) && compatible(sd, r)) {
        if (!save(sd, r, State::Restored)) return manual("journal-close-prepare", r);
        return report(Status::Restored, "previous-home-unchanged", r);
    }
    if (!journal.damaged && (r.state == State::AwaitingBoot || (!beforeLaunch && r.state == State::PrelaunchAttempt)) &&
        hashIs(sd.hashFile(Target, MaxHome), r.newHash) &&
        hashIs(sd.hashFile(file(r, "signed-header"), MaxSignedHeader), r.headerHash) && compatible(sd, r)) {
        if (!hashIs(sd.hashFile(file(r, "previous"), MaxHome), r.oldHash)) return manual("backup-invalid", r);
        if (beforeLaunch) {
            if (!save(sd, r, State::PrelaunchAttempt)) return manual("journal-prelaunch-attempt", r);
            return report(Status::RebootRequired, "target-ready-for-home", r);
        }
        if (!save(sd, r, State::BootAttempt)) return manual("journal-boot-attempt", r);
        return report(Status::BootTrial, "confirm-boot", r);
    }
    return restore(sd, r, false, beforeLaunch);
}
Report startup(Storage& sd) { return start(sd, false); }
Report beforeHome(Storage& sd)
#if defined(__cpp_exceptions)
try
#endif
{
    auto result = start(sd, true);
    // A readable NSO is required before registering a HOME applet even without a surviving journal.
    const auto active = sd.hashFile(Target, MaxHome);
    if (result.status != Status::Manual && (active.kind != Kind::File || !active.nso))
        return {Status::Manual, "home-not-launchable"};
    return result;
}
#if defined(__cpp_exceptions)
catch (const std::bad_alloc&) {
    return {Status::Manual, "allocation-failed"};
}
#endif

Report confirm(Storage& sd, std::string_view bootTrial) {
    if (sd.read(LegacyPending, MaxRecord).kind != Kind::Missing) return {Status::Manual, "legacy-journal-present"};
    const auto journal = load(sd);
    if (journal.unreadable || journal.damaged || !journal.latest || journal.latest->state != State::BootAttempt ||
        std::to_string(journal.latest->id) != bootTrial) return {Status::Manual, "boot-trial-mismatch"};
    auto r = *journal.latest;
    if (!compatible(sd, r) || !hashIs(sd.hashFile(Target, MaxHome), r.newHash) ||
        !hashIs(sd.hashFile(file(r, "signed-header"), MaxSignedHeader), r.headerHash) ||
        !hashIs(sd.hashFile(file(r, "previous"), MaxHome), r.oldHash) ||
        !save(sd, r, State::Confirmed)) return manual("confirm-file-check", r);
    return report(Status::Confirmed, "boot-confirmed", r);
}

Report restoreOffline(Storage& sd, std::string_view expectedOldHash, std::string_view transaction) {
    if (sd.read(LegacyPending, MaxRecord).kind != Kind::Missing) return {Status::Manual, "legacy-journal-present"};
    const auto journal = load(sd);
    if (journal.unreadable || !journal.latest || terminal(journal.latest->state) || !validHash(expectedOldHash) ||
        journal.latest->oldHash != expectedOldHash || std::to_string(journal.latest->id) != transaction)
        return {Status::Manual, "offline-confirmation-mismatch"};
    return restore(sd, *journal.latest, true);
}

} // namespace home_recovery
