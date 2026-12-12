#pragma once

#include "network_shield_checks.hpp"
#include "network_shield_dns.hpp"

#include <cstdint>
#include <string>

namespace network_shield {

// A successful HTTPS operation is evidence only for the same observed route and DNS rules.
struct HttpsScope {
    std::string network, rules;
    std::uint64_t generation = 0;
    bool operator==(const HttpsScope&) const = default;
};

struct HttpsEvidence {
    HttpsScope scope;
    std::uint64_t completedMs;

    bool current(const HttpsScope& observed, std::uint64_t nowMs) const {
        return !scope.network.empty() && !scope.rules.empty() && scope == observed &&
               nowMs >= completedMs && nowMs - completedMs < 120'000;
    }
};

enum class Overview { Reading, Active, Configured, Inactive, Restart, Unconfirmed };

inline Overview overview(Status config, bool reading, bool needsRepair, bool current,
                         DnsCounts legacy, DnsCounts cares, bool activeConfiguration = false) {
    if (reading) return Overview::Reading;
    if (current && legacy.blocked == DnsNames.size() && cares.blocked == DnsNames.size())
        return Overview::Active;
    if (current && (legacy.unblocked || cares.unblocked)) return Overview::Inactive;
    if (!current && activeConfiguration && config == Status::Configured && !needsRepair) return Overview::Active;
    if (config == Status::RestartRequired) return Overview::Restart;
    if (config == Status::Disabled || config == Status::Failed) return Overview::Inactive;
    if (!needsRepair && config == Status::Configured) return Overview::Configured;
    return Overview::Unconfirmed;
}

} // namespace network_shield
