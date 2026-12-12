#pragma once

#include "network_shield_checks.hpp"
#include "network_shield_dns.hpp"
#include "network_shield_overview.hpp"
#include "network_shield_resume.hpp"

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <switch.h>

namespace network_shield {

enum class Action { Inspect, Test, NativeTest, Backup, Restore, Export, Disconnect, Prepare, PreparePolicy, ApplyPolicy, RevertPolicy };
enum class Mmc { Unknown, Sys, Emu };

struct Profile {
    Link link = Link::Unknown;
    bool wifiKnown = false, wifiEnabled = false;
    std::string name, dns, key, ipv4;
    std::optional<Uuid> profileId;
    bool hasGateway = false, localDns = false;
    Result result = 0;
};

struct Config {
    Mmc mmc = Mmc::Unknown;
    Status status = Status::Unverified;
    std::string expected, selected, fingerprint, notice, firmware, atmosphere;
    unsigned sdSamples = 0, loggedSamples = 0;
    bool matchingCanaries = false;
    bool policyInstalled = false, policyLoaded = false, policyRecovery = false;
    bool policyOutdated = false;
    std::string policyTarget;
};

struct Report {
    Config config;
    Profile profile;
    Resolver legacy, cares;
    std::uint64_t checked = 0;
    std::int64_t lastVerified = 0;
    DnsScan dns, lastPassedDns;
    std::uint64_t dnsTick = 0;
    Result asyncBsd = 0, asyncResolver = 0;
    bool changed = false;
    std::string notice, events;
};

ResumeContext resumeContext(const Report& report);

enum class InternetVerdict { Ready, NoConnection, RulesUnconfirmed };
inline bool loadedEmuPolicyMatches(const Report& report) {
    const auto& config = report.config;
    return config.mmc == Mmc::Emu && config.status == Status::Configured && config.policyLoaded &&
        !config.policyRecovery && !config.policyOutdated && !config.fingerprint.empty() &&
        !config.selected.empty() && config.selected == config.expected &&
        (!report.dnsTick || (!counts(report.dns.answers[0]).unblocked && !counts(report.dns.answers[1]).unblocked));
}

inline InternetVerdict internetVerdict(const Report& report, bool matchingWifiRequest = false) {
    const auto& profile = report.profile;
    // An accepted HOME request with current IPv4 and gateway permits attempting
    // a verified HTTPS download. It says nothing about the Nintendo system test.
    const bool canAttemptHttps = matchingWifiRequest && profile.link == Link::Local &&
        profile.wifiKnown && profile.wifiEnabled && profile.profileId && !profile.ipv4.empty() && profile.hasGateway;
    if (profile.key.empty() || (profile.link != Link::Wifi && profile.link != Link::Lan && !canAttemptHttps))
        return InternetVerdict::NoConnection;
    return loadedEmuPolicyMatches(report) ? InternetVerdict::Ready : InternetVerdict::RulesUnconfirmed;
}

class Worker {
public:
    ~Worker();
    Worker() = default;
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;
    bool start(Action action, const Report& previous, bool sameContextOnly = false);
    bool busy() const { return running_; }
    unsigned completedQueries() const { return completed_.load(); }
    bool take(Report& output);
    DnsScan progress() const;
    void cancel() { cancelled_.store(true); }
private:
    Thread thread_{};
    Action action_ = Action::Inspect;
    Report result_, previous_;
    std::atomic_bool done_{false}, cancelled_{false};
    std::atomic_uint completed_{0};
    std::array<std::array<std::atomic<DnsFinding>, DnsNames.size()>, 2> dnsProgress_{};
    bool running_ = false;
    bool sameContextOnly_ = false;
    static void run(void* argument);
};

Profile activeProfile();
Status status(const Report& report);
bool currentDns(const Report& report);
const char* linkName(Link link);
std::string verifiedTime(std::int64_t epoch);
void noteTransfer(bool sending, bool cancelled);

} // namespace network_shield
