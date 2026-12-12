#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <switch.h>

namespace network_settings {
enum class Connection { Unknown, Disconnected, Connecting, Wifi, Ethernet };

struct State {
    std::optional<bool> wifiEnabled;
    bool canSetWifi = false;
    Connection connection = Connection::Unknown;
    std::string ssid;
    std::string ipv4;
    std::optional<u32> nifmStatus;
    std::optional<Result> statusResult;
    std::optional<Result> ipv4Result;
    std::optional<bool> automaticIpv4;
};

struct Profile {
    Uuid id{};
    std::string name;
    bool connected = false;
    std::string ssid{};
    std::optional<bool> secured{};
};

struct AccessPoint {
    std::string ssid;
    std::string name;
    u8 strength;
    bool secured;
};

struct WifiRow {
    std::string name;
    std::optional<size_t> profile;
    std::optional<u8> strength;
    std::optional<bool> secured;
    bool connected = false;
};

Result savedWifiProfiles(std::vector<Profile>& profiles);
std::vector<WifiRow> wifiRows(const std::vector<Profile>& profiles, const std::vector<AccessPoint>& accessPoints);
std::string wifiProfileKey(const Uuid& id);
std::optional<Uuid> automaticWifiProfile(const std::vector<Profile>& profiles, std::string_view remembered);
std::optional<Uuid> newlySavedWifiProfile(const std::vector<Profile>& before, const std::vector<Profile>& after);

struct WifiScanStats {
    unsigned records = 0, unnamed = 0, invalid = 0;
};

class WifiScan {
public:
    WifiScan() = default;
    ~WifiScan();
    WifiScan(const WifiScan&) = delete;
    WifiScan& operator=(const WifiScan&) = delete;
    Result start();
    Result poll(std::vector<AccessPoint>& accessPoints, bool& complete);
    bool active() const { return active_; }
    WifiScanStats stats() const { return stats_; }
    void stop();
private:
    void close();
    Service request_{};
    bool active_ = false;
    WifiScanStats stats_{};
};

class ProfileConnection {
public:
    ProfileConnection() = default;
    ~ProfileConnection();
    ProfileConnection(const ProfileConnection&) = delete;
    ProfileConnection& operator=(const ProfileConnection&) = delete;
    Result start(Uuid id);
    Result poll(bool& connected);
    bool matchesActive(const Uuid& id, const std::string& ipv4);
    bool active() const { return active_; }
    void stop();
private:
    Result pollAddress(u32& address);
    NifmRequest request_{};
    Uuid profileId_{};
    bool active_ = false;
};

State read();
Result setWifiEnabled(bool enabled);
Result openWifiSetup();
} // namespace network_settings
