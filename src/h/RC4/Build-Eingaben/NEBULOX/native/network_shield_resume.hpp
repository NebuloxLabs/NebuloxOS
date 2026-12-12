#pragma once

#include <string>

namespace network_shield {

struct ResumeContext {
    std::string network;
    std::string configuration;
    bool connected = false;
    bool eligible = false;
    bool activeRules = false;
};

enum class ResumeMatch { Unknown, NetworkChanged, ConfigurationChanged, Same };

inline ResumeMatch compareResume(const ResumeContext& before, const ResumeContext& after) {
    if (!before.connected || !after.connected || before.network.empty() || after.network.empty() ||
        before.configuration.empty() || after.configuration.empty()) return ResumeMatch::Unknown;
    if (before.network != after.network) return ResumeMatch::NetworkChanged;
    if (before.configuration != after.configuration) return ResumeMatch::ConfigurationChanged;
    return ResumeMatch::Same;
}

inline bool mayRetest(const ResumeContext& consent, const ResumeContext& current) {
    return consent.eligible && current.eligible && compareResume(consent, current) == ResumeMatch::Same;
}

inline bool mayRetainActivation(const ResumeContext& measured, const ResumeContext& current) {
    return measured.activeRules && current.activeRules && compareResume(measured, current) == ResumeMatch::Same;
}

} // namespace network_shield
