#include "network_settings.hpp"
#include "wifi_scan_record.hpp"
#include "wifi_row_match.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace network_settings {
namespace {
constexpr Result Unavailable = MAKERESULT(Module_Libnx, LibnxError_NotFound);
constexpr Result NoInternetConnection = 0xD46ED;
constexpr u32 HasService = 65100;
// nn::nifm::ConnectionConfirmationOption::Prohibited, scoped to this request.
constexpr u8 NoSystemConnectionTest = 1;

bool registered(const char* name) {
    const auto service = smEncodeName(name);
    u8 present = 0;
    const auto rc = tipcDispatchInOut(smGetServiceSessionTipc(), HasService, service, present);
    return R_SUCCEEDED(rc) && (present & 1);
}

struct NifmSession {
    bool opened = false;
    ~NifmSession() { if (opened) nifmExit(); }

    Result open(NifmServiceType type) {
        if (!registered(type == NifmServiceType_System ? "nifm:s" : "nifm:u")) return Unavailable;
        const auto rc = nifmInitialize(type);
        opened = R_SUCCEEDED(rc);
        return rc;
    }
};

std::string ipAddress(u32 address) {
    if (!address) return {};
    return std::to_string(address & 255) + "." + std::to_string((address >> 8) & 255) +
           "." + std::to_string((address >> 16) & 255) + "." + std::to_string(address >> 24);
}

std::string displaySsid(std::string_view ssid) {
    std::array<u8, 68> buffer{};
    std::memcpy(buffer.data(), ssid.data(), ssid.size()); // Up to 64 profile-name bytes, plus decoder padding.
    std::string text;
    for (size_t offset = 0; offset < ssid.size();) {
        if (!buffer[offset]) {
            text.push_back(' ');
            ++offset;
            continue;
        }
        u32 point = 0;
        const auto count = decode_utf8(&point, buffer.data() + offset);
        if (count <= 0 || static_cast<size_t>(count) > ssid.size() - offset) {
            text.push_back('?');
            ++offset;
            continue;
        }
        if (point < 0x20 || (point >= 0x7f && point <= 0xa0) || point == 0xad ||
            (point >= 0x2000 && point <= 0x200f) || (point >= 0x2028 && point <= 0x202f) ||
            (point >= 0x2060 && point <= 0x206f) || point == 0x3000 || point == 0xfeff)
            text.push_back(' ');
        else
            text.append(ssid.substr(offset, static_cast<size_t>(count)));
        offset += static_cast<size_t>(count);
    }
    return text.find_first_not_of(' ') == std::string::npos ? std::string{} : text;
}
} // namespace

std::string wifiProfileKey(const Uuid& id) {
    constexpr char digits[] = "0123456789abcdef";
    std::string key;
    key.reserve(32);
    for (const auto byte : id.uuid) {
        key.push_back(digits[byte >> 4]);
        key.push_back(digits[byte & 15]);
    }
    return key;
}

std::optional<Uuid> automaticWifiProfile(const std::vector<Profile>& profiles, std::string_view remembered) {
    // Keep an already connected saved WLAN before considering a different one.
    for (const auto& profile : profiles)
        if (profile.connected) return profile.id;
    if (remembered.empty())
        return profiles.size() == 1 ? std::optional(profiles.front().id) : std::nullopt;
    for (const auto& profile : profiles)
        if (wifiProfileKey(profile.id) == remembered) return profile.id;
    return std::nullopt;
}

std::optional<Uuid> newlySavedWifiProfile(const std::vector<Profile>& before, const std::vector<Profile>& after) {
    std::optional<Uuid> added;
    for (const auto& profile : after) {
        const auto known = std::any_of(before.begin(), before.end(), [&](const Profile& prior) {
            return std::memcmp(&profile.id, &prior.id, sizeof(Uuid)) == 0;
        });
        if (known) continue;
        if (added) return std::nullopt;
        added = profile.id;
    }
    return added;
}

Result savedWifiProfiles(std::vector<Profile>& profiles) {
    // NIFM IGeneralService::EnumerateNetworkProfiles, User bit only.
    struct ProfileInfo {
        Uuid id;
        char name[64];
        u8 profileType;
        u8 interfaceType;
        u8 ssidLength;
        char ssid[32];
        u8 authentication;
        u8 encryption;
    };
    static_assert(sizeof(ProfileInfo) == 0x75);
    profiles.clear();
    NifmSession session;
    auto rc = session.open(NifmServiceType_System);
    if (R_FAILED(rc)) rc = session.open(NifmServiceType_User);
    if (R_FAILED(rc)) return rc;

    std::array<ProfileInfo, 64> entries{};
    constexpr u8 userProfiles = 1;
    s32 count = 0;
    rc = serviceDispatchInOut(nifmGetServiceSession_GeneralService(), 7, userProfiles, count,
        .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
        .buffers = {{entries.data(), sizeof(entries)}});
    if (R_FAILED(rc)) return rc;

    NifmNetworkProfileData current{};
    u32 address = 0;
    const bool haveCurrent = R_SUCCEEDED(nifmGetCurrentNetworkProfile(&current)) &&
        R_SUCCEEDED(nifmGetCurrentIpAddress(&address)) && address;
    NifmInternetConnectionType currentType{};
    NifmInternetConnectionStatus currentStatus{};
    u32 signal{};
    const auto connectedStrength = haveCurrent &&
        R_SUCCEEDED(nifmGetInternetConnectionStatus(&currentType, &signal, &currentStatus)) &&
        currentType == NifmInternetConnectionType_WiFi &&
        currentStatus == NifmInternetConnectionStatus_Connected && signal <= 3 ?
        std::optional(static_cast<u8>(signal)) : std::nullopt;

    for (s32 i = 0; i < std::clamp<s32>(count, 0, static_cast<s32>(entries.size())); ++i) {
        const auto& entry = entries[static_cast<size_t>(i)];
        if (entry.interfaceType != NifmInternetConnectionType_WiFi) continue;
        const auto length = entry.ssidLength <= sizeof(entry.ssid) ? entry.ssidLength : 0;
        std::string ssid(entry.ssid, length);
        const bool connected = haveCurrent && std::memcmp(&current.uuid, &entry.id, sizeof(Uuid)) == 0;
        const auto& wireless = current.wireless_setting_data;
        if (connected && wireless.ssid_len > 0 && wireless.ssid_len <= 32)
            ssid.assign(wireless.ssid, wireless.ssid_len);
        auto name = displaySsid(ssid);
        if (name.empty()) name = displaySsid(std::string_view(entry.name, strnlen(entry.name, sizeof(entry.name))));
        if (name.empty()) name = "Gespeichertes WLAN ohne sichtbaren Namen";
        std::optional<bool> secured;
        if (entry.encryption >= 1 && entry.encryption <= 4) secured = entry.encryption != 1;
        const auto securityProfile = secured == false ? u16{0} :
            static_cast<u16>((entry.authentication << 8) | entry.encryption);
        profiles.push_back({entry.id, std::move(name), connected, ssid, secured,
                            connected ? connectedStrength : std::nullopt, securityProfile});
    }
    return 0;
}

std::vector<WifiRow> wifiRows(const std::vector<Profile>& profiles, const std::vector<AccessPoint>& accessPoints) {
    const auto groups = wifiGroups(std::span(profiles), std::span(accessPoints));
    std::vector<WifiRow> rows;
    rows.reserve(groups.size());
    for (const auto& group : groups) {
        const auto* profile = group.profile ? &profiles[*group.profile] : nullptr;
        const auto* point = group.strongestPoint ? &accessPoints[*group.strongestPoint] : nullptr;
        const bool found = point && !point->ssid.empty();
        auto strength = profile ? profile->connectedStrength : std::nullopt;
        if (!strength && found) strength = point->strength;
        rows.push_back({profile ? profile->name : point->name, group.profile, strength, group.secured,
                        profile && profile->connected, !profile && !found, found});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const WifiRow& left, const WifiRow& right) {
        if (left.connected != right.connected) return left.connected;
        if (left.strength.has_value() != right.strength.has_value()) return left.strength.has_value();
        if (left.profile.has_value() != right.profile.has_value()) return left.profile.has_value();
        return left.strength > right.strength;
    });
    return rows;
}

WifiScan::~WifiScan() { stop(); }

Result WifiScan::start() {
    stop();
    stats_ = {};
    // The scan reader uses the modern 0x34-byte access-point format.
    if (!hosversionAtLeast(19, 0, 0)) return MAKERESULT(Module_Libnx, LibnxError_IncompatSysVer);
    NifmSession session;
    auto rc = session.open(NifmServiceType_System);
    if (R_FAILED(rc)) rc = session.open(NifmServiceType_User);
    if (R_FAILED(rc)) return rc;
    bool radio = false;
    rc = nifmIsWirelessCommunicationEnabled(&radio);
    if (R_FAILED(rc) || !radio) return R_FAILED(rc) ? rc : Unavailable;
    rc = serviceDispatch(nifmGetServiceSession_GeneralService(), 2,
        .out_num_objects = 1, .out_objects = &request_);
    if (R_FAILED(rc)) return rc;
    session.opened = false;
    active_ = true;
    rc = serviceDispatch(&request_, 0); // Submit
    if (R_FAILED(rc)) close();
    return rc;
}

Result WifiScan::poll(std::vector<AccessPoint>& accessPoints, bool& complete) {
    complete = false;
    if (!active_) return Unavailable;
    u8 processing = 0;
    auto rc = serviceDispatchOut(&request_, 1, processing);
    if (R_SUCCEEDED(rc) && processing == 1) return 0;
    if (R_SUCCEEDED(rc) && processing != 0) rc = MAKERESULT(Module_Libnx, LibnxError_BadInput);
    if (R_SUCCEEDED(rc)) rc = serviceDispatch(&request_, 2); // GetResult
    std::array<ScanRecord, 128> records{};
    s32 count = 0;
    if (R_SUCCEEDED(rc))
        rc = serviceDispatchOut(nifmGetServiceSession_GeneralService(), 35, count, // GetScanData
            .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
            .buffers = {{records.data(), sizeof(records)}});
    close();
    if (R_FAILED(rc)) return rc;
    if (count < 0) return MAKERESULT(Module_Libnx, LibnxError_BadInput);

    accessPoints.clear();
    stats_.records = static_cast<unsigned>(std::min(count, static_cast<s32>(records.size())));
    for (size_t index = 0; index < stats_.records; ++index) {
        const auto& record = records[static_cast<size_t>(index)];
        const auto decoded = readScanRecord(record);
        stats_.shortest = std::min(stats_.shortest, unsigned(decoded.length));
        stats_.longest = std::max(stats_.longest, unsigned(decoded.length));
        if (decoded.flagEncodingUnknown) ++stats_.unknownFlags;
        if (decoded.securityEncodingUnknown) ++stats_.unknownSecurity;
        switch (decoded.kind) {
            case ScanRecordKind::BadLength: ++stats_.badLength; continue;
            case ScanRecordKind::BadSignal: ++stats_.badSignal; continue;
            case ScanRecordKind::Empty: ++stats_.empty; continue;
            case ScanRecordKind::Hidden: ++stats_.hidden; continue;
            case ScanRecordKind::Named: break;
        }
        const std::string ssid(reinterpret_cast<const char*>(record.data() + 1), decoded.length);
        auto name = displaySsid(ssid);
        if (name.empty()) {
            ++stats_.unreadable;
            continue;
        }
        ++stats_.named;
        accessPoints.push_back({ssid, std::move(name), decoded.strength, decoded.secured});
    }
    if (stats_.hidden) accessPoints.push_back({{}, "Verstecktes WLAN", 0, std::nullopt});
    if (accessPoints.empty() && stats_.invalid()) return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    complete = true;
    return 0;
}

void WifiScan::close() {
    serviceClose(&request_);
    request_ = {};
    active_ = false;
    nifmExit();
}

void WifiScan::stop() {
    if (!active_) return;
    if (hosversionAtLeast(23, 0, 0)) (void)serviceDispatch(&request_, 5); // Cancel
    close();
}

ProfileConnection::~ProfileConnection() { stop(); }

Result ProfileConnection::start(Uuid id) {
    stop();
    auto rc = registered("nifm:s") ? nifmInitialize(NifmServiceType_System) : Unavailable;
    if (R_FAILED(rc) && registered("nifm:u")) rc = nifmInitialize(NifmServiceType_User);
    if (R_FAILED(rc)) return rc;

    rc = nifmCreateRequest(&request_, true);
    if (R_FAILED(rc)) {
        nifmExit();
        return rc;
    }
    active_ = true;
    profileId_ = id;
    rc = serviceDispatchIn(&request_.s, 9, profileId_); // SetNetworkProfileId
    if (R_SUCCEEDED(rc))
        rc = serviceDispatchIn(&request_.s, 11, NoSystemConnectionTest); // SetConnectionConfirmationOption
    // Older implementations may reject this option. The foreground monitor can recreate the request.
    constexpr bool persistent = true;
    if (R_SUCCEEDED(rc)) (void)serviceDispatchIn(&request_.s, 12, persistent); // SetPersistent
    if (R_SUCCEEDED(rc)) rc = serviceDispatch(&request_.s, 4); // Submit
    if (R_FAILED(rc)) stop();
    return rc;
}

Result ProfileConnection::poll(bool& connected) {
    u32 address = 0;
    const auto rc = pollAddress(address);
    connected = R_SUCCEEDED(rc) && address;
    return rc;
}

bool ProfileConnection::matchesActive(const Uuid& id, const std::string& ipv4) {
    if (!active_ || ipv4.empty() || std::memcmp(&id, &profileId_, sizeof(id)) != 0) return false;
    u32 address = 0;
    return R_SUCCEEDED(pollAddress(address)) && address && ipAddress(address) == ipv4;
}

Result ProfileConnection::pollAddress(u32& address) {
    address = 0;
    if (!active_) return Unavailable;
    u32 requestState{};
    const auto rc = serviceDispatchOut(&request_.s, 0, requestState);
    if (R_FAILED(rc)) return rc;
    if (requestState == NifmRequestState_Available) {
        NifmNetworkProfileData current{};
        const auto currentRc = nifmGetCurrentNetworkProfile(&current);
        if (R_SUCCEEDED(currentRc) && std::memcmp(&current.uuid, &profileId_, sizeof(Uuid)) == 0) {
            u32 assigned = 0;
            if (R_SUCCEEDED(nifmGetCurrentIpAddress(&assigned))) address = assigned;
        }
    }
    if (requestState == NifmRequestState_Invalid || requestState == NifmRequestState_Unknown1) {
        const auto requestResult = serviceDispatch(&request_.s, 1);
        return R_FAILED(requestResult) ? requestResult : Unavailable;
    }
    return 0;
}

void ProfileConnection::stop() {
    if (!active_) return;
    nifmRequestCancel(&request_);
    nifmRequestClose(&request_);
    request_ = {};
    active_ = false;
    nifmExit();
}

State read() {
    State state;
    NifmSession session;
    state.canSetWifi = R_SUCCEEDED(session.open(NifmServiceType_System));
    if (!state.canSetWifi && R_FAILED(session.open(NifmServiceType_User))) return state;

    bool enabled = false;
    if (R_SUCCEEDED(nifmIsWirelessCommunicationEnabled(&enabled))) state.wifiEnabled = enabled;

    NifmInternetConnectionType type{};
    NifmInternetConnectionStatus status{};
    const auto rc = nifmGetInternetConnectionStatus(&type, nullptr, &status);
    state.statusResult = rc;
    // Query the configured address even while NIFM's Internet check is pending or unavailable.
    u32 address = 0;
    state.ipv4Result = nifmGetCurrentIpAddress(&address);
    if (R_SUCCEEDED(*state.ipv4Result)) state.ipv4 = ipAddress(address);
    if (type != NifmInternetConnectionType_Ethernet && (address || R_SUCCEEDED(rc))) {
        NifmNetworkProfileData profile{};
        if (R_SUCCEEDED(nifmGetCurrentNetworkProfile(&profile))) {
            state.automaticIpv4 = profile.ip_setting_data.ip_address_setting.is_automatic != 0;
            const auto& wireless = profile.wireless_setting_data;
            const auto length = std::min<size_t>(wireless.ssid_len, 32);
            state.ssid.assign(wireless.ssid, length);
            for (auto& character : state.ssid)
                if (static_cast<unsigned char>(character) < 0x20 || character == 0x7F) character = ' ';
        }
    }
    if (R_FAILED(rc)) {
        if (R_VALUE(rc) == NoInternetConnection) state.connection = Connection::Disconnected;
        return state;
    }
    state.nifmStatus = static_cast<u32>(status);
    if (status != NifmInternetConnectionStatus_Connected) {
        state.connection = Connection::Connecting;
        return state;
    }
    if (type == NifmInternetConnectionType_WiFi) {
        state.connection = Connection::Wifi;
    } else if (type == NifmInternetConnectionType_Ethernet) {
        state.connection = Connection::Ethernet;
    }
    return state;
}

Result setWifiEnabled(bool enabled) {
    NifmSession session;
    const auto rc = session.open(NifmServiceType_System);
    if (R_FAILED(rc)) return rc;
    return nifmSetWirelessCommunicationEnabled(enabled);
}

Result openWifiSetup() {
    // NetConnect's HomeMenu mode, version 1, is the connection setup
    // entry point used by uLaunch 1.2.6 in la_Open.cpp.
    constexpr u32 homeMenuMode = 1;
    AppletHolder holder{};
    auto result = appletCreateLibraryApplet(&holder, AppletId_LibraryAppletNetConnect, LibAppletMode_AllForeground);
    if (R_FAILED(result)) return result;

    LibAppletArgs args{};
    libappletArgsCreate(&args, 1);
    result = libappletArgsPush(&args, &holder);
    if (R_SUCCEEDED(result)) result = libappletPushInData(&holder, &homeMenuMode, sizeof(homeMenuMode));
    if (R_SUCCEEDED(result)) result = appletHolderStart(&holder);
    if (R_SUCCEEDED(result)) {
        appletHolderJoin(&holder);
        const auto reason = appletHolderGetExitReason(&holder);
        if (reason != LibAppletExitReason_Normal && reason != LibAppletExitReason_Canceled)
            result = MAKERESULT(Module_Libnx, LibnxError_LibAppletBadExit);
    }
    appletHolderClose(&holder);
    return result;
}
} // namespace network_settings
