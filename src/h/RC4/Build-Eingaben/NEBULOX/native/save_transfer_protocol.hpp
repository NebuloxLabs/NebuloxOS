#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace save_transfer {

using Digest = std::array<std::uint8_t, 32>;
constexpr std::uint64_t MaxFileBytes = 0xffffffffULL;
constexpr std::uint64_t MaxBatchBytes = 8ULL << 30;
constexpr unsigned MaxBatchFiles = 16;
constexpr std::size_t BlockBytes = 16 * 1024;
constexpr std::uint64_t ReserveBytes = 1024 * 1024;
enum class Mmc : std::uint8_t { Unknown, Sys, Emu };

struct Item {
    std::uint64_t application = 0;
    std::uint32_t version = 0;
    std::uint64_t bytes = 0;
};

constexpr bool applicationTitle(std::uint64_t id) {
    return id >= 0x0100000000010000ULL && id < 0x0200000000000000ULL && (id & 0xfff) == 0;
}

constexpr bool valid(const Item& file) {
    return applicationTitle(file.application) && file.bytes >= 73 && file.bytes <= MaxFileBytes;
}

constexpr bool fits(std::uint64_t bytes, std::uint64_t free) {
    return free >= ReserveBytes && bytes <= free - ReserveBytes;
}

constexpr bool sameMmc(Mmc source, Mmc target) {
    return (source == Mmc::Sys || source == Mmc::Emu) && source == target;
}

constexpr bool compatible(const Item& incoming, Mmc source, Mmc target,
                          std::uint64_t title, std::uint32_t installedVersion) {
    return valid(incoming) && sameMmc(source, target) && incoming.application == title &&
           incoming.version == installedVersion;
}

template<class Key>
constexpr bool permittedSlot(const Key* binding, const Key& chosen) {
    return chosen.id && (chosen.userLow || chosen.userHigh) &&
           (!binding || (binding->id == chosen.id && binding->userLow == chosen.userLow &&
                         binding->userHigh == chosen.userHigh));
}

template<std::size_t N>
constexpr auto encode(std::uint64_t value) {
    std::array<std::uint8_t, N> bytes{};
    for (std::size_t i = 0; i < N; ++i) bytes[i] = static_cast<std::uint8_t>(value >> (8 * (N - 1 - i)));
    return bytes;
}

template<std::size_t N>
constexpr std::uint64_t decode(const std::array<std::uint8_t, N>& bytes) {
    std::uint64_t value = 0;
    for (const auto byte : bytes) value = (value << 8) | byte;
    return value;
}

enum class BodyResult { Ok, Cancelled, NoSpace, ReadFailure, WriteFailure, IntegrityFailure };

// Keep a verified recovery point before issuing any writes to the save.
// Native FS changes remain uncommitted if the replacement fails.
template<class SaveBackup, class Replace, class Commit>
auto restoreChecked(SaveBackup saveBackup, Replace replace, Commit commit) {
    const auto backup = saveBackup();
    if (backup) return backup;
    const auto written = replace();
    if (written) return written;
    return commit();
}

// Completes only after the digest trailer matches the exact staged bytes.
template<class Read, class Write, class Hash, class Cancelled>
BodyResult receiveBody(std::uint64_t size, std::uint64_t free, std::span<std::uint8_t> buffer,
                       Read read, Write write, Hash& sha, Cancelled cancelled, Digest* verified = nullptr) {
    if (!fits(size, free)) return BodyResult::NoSpace;
    if (buffer.empty()) return BodyResult::WriteFailure;
    for (auto remaining = size; remaining;) {
        if (cancelled()) return BodyResult::Cancelled;
        const auto block = buffer.first(static_cast<std::size_t>(std::min<std::uint64_t>(remaining, buffer.size())));
        if (!read(block)) return cancelled() ? BodyResult::Cancelled : BodyResult::ReadFailure;
        sha.update(block);
        if (!write(block)) return BodyResult::WriteFailure;
        remaining -= block.size();
    }
    Digest expected{};
    if (cancelled()) return BodyResult::Cancelled;
    // Give by-value read callbacks a view of the original digest buffer.
    if (!read(std::span(expected))) return cancelled() ? BodyResult::Cancelled : BodyResult::ReadFailure;
    if (sha.finish() != expected) return BodyResult::IntegrityFailure;
    if (verified) *verified = expected;
    return BodyResult::Ok;
}

} // namespace save_transfer
