#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace save_transfer {

constexpr std::string_view PairAlphabet = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
constexpr std::size_t PairSymbols = 20;
constexpr std::size_t PairCodeMaxLength = PairSymbols + 3;
constexpr std::uint64_t PairingWindowMs = 180'000;
constexpr std::uint64_t ApprovalWindowMs = 35'000;
using PairKey = std::array<std::uint8_t, PairSymbols>;

static_assert(PairAlphabet.size() == 32);

enum class PairPhase { Idle, Confirm, Wait, Accepted };

constexpr PairPhase pairPhase(bool peer, bool confirmed, bool approved) {
    if (approved) return PairPhase::Accepted;
    if (!peer) return PairPhase::Idle;
    return confirmed ? PairPhase::Wait : PairPhase::Confirm;
}

constexpr bool decodePairCode(std::string_view code, PairKey& key) {
    std::size_t index = 0;
    if (code.size() > PairCodeMaxLength) return false;
    for (char symbol : code) {
        if (symbol == ' ' || symbol == '-') continue;
        if (symbol >= 'a' && symbol <= 'z') symbol -= 'a' - 'A';
        const auto value = PairAlphabet.find(symbol);
        if (value == std::string_view::npos || index == key.size()) return false;
        key[index++] = static_cast<std::uint8_t>(value);
    }
    return index == key.size();
}

struct PairAttempts {
    unsigned count = 0;
    std::uint64_t retryAfter = 0;
    bool allowed(std::uint64_t now) {
        if (retryAfter && now >= retryAfter) *this = {};
        return retryAfter == 0;
    }
    bool failed(std::uint64_t now) {
        if (++count < 3) return false;
        retryAfter = now + 30'000;
        return true;
    }
};

} // namespace save_transfer
