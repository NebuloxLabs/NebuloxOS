#include "sd_paths.hpp"
#include "home_session.hpp"
#include "home_entry.hpp"
#include "home_boot.hpp"
#include "home_heap.hpp"
#include "release_version.hpp"

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <malloc.h>
#include <sys/stat.h>
#include <unistd.h>

extern "C" {
u32 __nx_applet_type = AppletType_LibraryApplet;
TimeServiceType __nx_time_service_type = TimeServiceType_Menu;
size_t __nx_heap_size = 0;
extern char* fake_heap_start;
extern char* fake_heap_end;

// libnx calls this before initializing Newlib and the application services.
void __libnx_initheap() {
    using native_home::boot::result;
    native_home::boot::note("runtime", "__libnx_initheap entered");
    u64 total = 0;
    u64 used = 0;
    const Result totalRc = svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    const Result usedRc = svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    result("heap", "svcGetInfo(TotalMemorySize)", totalRc, false);
    result("heap", "svcGetInfo(UsedMemorySize)", usedRc, false);
    const auto planned = R_SUCCEEDED(totalRc) && R_SUCCEEDED(usedRc)
        ? native_home::planHeap(total, used) : native_home::DiagnosticHeap;
    auto size = planned;
    if (size < native_home::MinimumRendererHeap) size = std::min(size, native_home::DiagnosticHeap);
    if (size == 0) size = 2 * native_home::MiB;

    void* address = nullptr;
    Result rc = svcSetHeapSize(&address, size);
    result("heap", "svcSetHeapSize", rc, size <= native_home::DiagnosticHeap);
    if (R_FAILED(rc) && size > native_home::DiagnosticHeap) {
        size = native_home::DiagnosticHeap;
        rc = svcSetHeapSize(&address, size);
        result("heap", "svcSetHeapSize(diagnostic fallback)", rc);
    }
    if (R_FAILED(rc)) diagAbortWithResult(rc);
    fake_heap_start = static_cast<char*>(address);
    fake_heap_end = fake_heap_start + size;
    __nx_heap_size = size;
}
}

namespace native_home {
namespace {

// Storage interface of the pinned uSystem 1.2.6. The frontend owns only the
// session and UI state. uSystem owns the selected user and application handles.
constexpr u32 StorageMagic = 0x21494D53;
constexpr s64 CommandStorageSize = 0x8000;
constexpr u32 LoaderMagic = 0x49444C55;
constexpr Result InvalidReply = MAKERESULT(345, 1);
constexpr Result ReplyTimeout = MAKERESULT(345, 2);
constexpr Result NoUser = MAKERESULT(345, 3);
constexpr Result InvalidRequest = MAKERESULT(345, 4);

enum class Command : u32 { SelectUser = 1, Launch = 2, Resume = 3, Close = 4, Homebrew = 5 };

struct Header { u32 magic; u32 value; };

struct HomebrewTarget {
    u32 magic = LoaderMagic;
    u8 flags[4]{};
    char path[512]{};
    char args[2048]{};
    char caption[1024]{};
};

struct StatusPrefix {
    AccountUid selectedUser{};
    std::array<std::byte, sizeof(HomebrewTarget)> suspendedHomebrew{};
    u64 suspendedTitle = 0;
};

struct MenuEvent {
    u32 type;
    u32 padding;
    std::array<std::byte, (FS_MAX_PATH + 7u) & ~7u> payload;
};

static_assert(sizeof(Header) == 8);
static_assert(sizeof(HomebrewTarget) == 0xE08);
static_assert(offsetof(StatusPrefix, suspendedTitle) == 0xE18);
static_assert(sizeof(MenuEvent) == 0x310);
static_assert(sizeof(LibAppletArgs) == 0x20);

Service events{};
AppletHookCookie lifecycleHook{};
bool lifecycleHookActive = false;
StatusPrefix session{};
bool requestsReady = false;
HomeEntry entry = HomeEntry::Startup;
bool appletForegroundCheck = false;
u64 nextFocusPoll = 0;
AppletFocusState gameReturnFocus = AppletFocusState_Background;
Result gameReturnFocusResult = InvalidRequest;
u64 closeDeadline = 0;

constexpr char HandoffDirectory[] = "sdmc:/NEBULOX/cache/native-home";
constexpr char HandoffPath[] = "sdmc:/NEBULOX/cache/native-home/homebrew-return.bin";

struct HomebrewHandoff {
    u64 caller{};
    u64 tick{};
    TimeSteadyClockTimePoint clock{};
};

bool readHandoffContext(HomebrewHandoff& mark) {
    mark.tick = armGetSystemTick();
    return R_SUCCEEDED(appletGetAppletResourceUserIdOfCallerApplet(&mark.caller)) && mark.caller &&
           R_SUCCEEDED(timeGetStandardSteadyClockTimePoint(&mark.clock));
}

bool consumeHomebrewHandoff(bool eligible) {
    auto* file = std::fopen(HandoffPath, "rb");
    if (!file) return false;
    HomebrewHandoff saved{}, current{};
    const bool read = std::fread(&saved, sizeof(saved), 1, file) == 1 && std::fgetc(file) == EOF &&
        !std::ferror(file);
    std::fclose(file);
    const bool removed = std::remove(HandoffPath) == 0;
    return eligible && removed && read && readHandoffContext(current) && saved.caller == current.caller &&
        std::memcmp(&saved.clock.source_id, &current.clock.source_id, sizeof(Uuid)) == 0 &&
        current.tick >= saved.tick && current.tick - saved.tick <= armNsToTicks(12ull * 60 * 60 * 1'000'000'000) &&
        current.clock.time_point >= saved.clock.time_point;
}

void markHomebrewHandoff() {
    HomebrewHandoff mark{};
    if (!readHandoffContext(mark) || !nebulox::sd::ensureDirectory(HandoffDirectory)) return;
    if (auto* file = std::fopen(HandoffPath, "wb")) {
        const bool written = std::fwrite(&mark, sizeof(mark), 1, file) == 1 && std::fflush(file) == 0 &&
            fsync(fileno(file)) == 0;
        if (std::fclose(file) != 0 || !written) std::remove(HandoffPath);
    }
}

void onAppletEvent(AppletHookType type, void*) {
    logLifecycle("applet-event", "type=%u focus=%u", static_cast<unsigned>(type),
                 static_cast<unsigned>(appletGetFocusState()));
}

Result pop(void* output, size_t size, bool traceBoot = false) {
    AppletStorage storage{};
    Result rc = appletPopInData(&storage);
    if (traceBoot) boot::result("usystem-status", "appletPopInData", rc);
    if (R_FAILED(rc)) return rc;
    rc = appletStorageRead(&storage, 0, output, size);
    if (traceBoot) boot::result("usystem-status", "appletStorageRead", rc);
    appletStorageClose(&storage);
    return rc;
}

Result send(Command type, const void* data = nullptr, size_t size = 0) {
    if (!requestsReady || closeDeadline) return InvalidRequest;
    AppletStorage storage{};
    Result rc = appletCreateStorage(&storage, CommandStorageSize);
    if (R_FAILED(rc)) return rc;
    const Header request{StorageMagic, static_cast<u32>(type)};
    rc = appletStorageWrite(&storage, 0, &request, sizeof(request));
    if (R_SUCCEEDED(rc) && size != 0) rc = appletStorageWrite(&storage, sizeof(request), data, size);
    if (R_FAILED(rc)) {
        appletStorageClose(&storage);
        return rc;
    }
    return appletPushOutData(&storage);
}

Result command(Command type, const void* data = nullptr, size_t size = 0) {
    const Result rc = send(type, data, size);
    if (R_FAILED(rc)) return rc;

    Header reply{};
    for (unsigned attempt = 0; attempt < 150; ++attempt) {
        if (R_SUCCEEDED(pop(&reply, sizeof(reply)))) {
            if (reply.magic == StorageMagic) return reply.value;
            requestsReady = false;
            return InvalidReply;
        }
        svcSleepThread(10'000'000);
    }

    // Replies have no correlation ID. Disallow later requests after a timeout.
    requestsReady = false;
    return ReplyTimeout;
}

Result selectUser(u64 title) {
    Result rc = accountInitialize(AccountServiceType_System);
    if (R_FAILED(rc)) return rc;
    std::array<AccountUid, ACC_USER_LIST_SIZE> users{};
    s32 count = 0;
    rc = accountListAllUsers(users.data(), users.size(), &count);
    if (R_SUCCEEDED(rc) && count == 0) rc = NoUser;
    AccountUid selected = users.front();
    if (R_SUCCEEDED(rc) && count > 1) {
        const PselUserSelectionSettings settings{};
        rc = pselShowUserSelectorForLauncher(&selected, &settings, title);
    }
    accountExit();
    if (R_FAILED(rc)) return rc;
    if (!accountUidIsValid(&selected)) return NoUser;
    return command(Command::SelectUser, &selected, sizeof(selected));
}

} // namespace

Result initialize() {
    logLifecycle("session-begin");
    const bool libraryApplet = appletGetAppletType() == AppletType_LibraryApplet;
    const Result appletContext = libraryApplet ? 0 : MAKERESULT(Module_Libnx, LibnxError_BadInput);
    boot::result("admission", "appletGetAppletType: LibraryApplet required", appletContext);
    if (!libraryApplet) return appletContext;
    logLifecycle("home-firmware", "hos=0x%06X", hosversionGet());

    LibAppletArgs args{};
    logLifecycle("applet-args-begin");
    Result rc = libappletArgsPop(&args);
    boot::result("usystem-args", "libappletArgsPop", rc);
    logLifecycle("applet-args-result", "rc=0x%08X mode=%u", rc, args.LaVersion);
    if (R_FAILED(rc)) return rc;
    const Result argsVersion = args.LaVersion >= 1 && args.LaVersion <= 4 ? 0 : InvalidReply;
    boot::result("usystem-args", "LibAppletArgs.LaVersion validation", argsVersion);
    if (R_FAILED(argsVersion)) return argsVersion;
    logLifecycle("session-status-begin");
    rc = pop(&session, sizeof(session), true);
    logLifecycle("session-status-result", "rc=0x%08X suspended-game=%u",
                 rc, static_cast<unsigned>(session.suspendedTitle != 0));
    if (R_FAILED(rc)) return rc;
    logLifecycle("usystem-connect-begin");
    rc = smGetService(&events, "ulsf:p");
    boot::result("usystem-connect", "smGetService(ulsf:p)", rc);
    logLifecycle("usystem-service-result", "rc=0x%08X", rc);
    if (R_FAILED(rc)) return rc;
    const u64 placeholder = 0;
    rc = serviceDispatchIn(&events, 0, placeholder, .in_send_pid = true);
    boot::result("usystem-connect", "ulsf:p command 0 (RegisterProcess)", rc);
    if (R_FAILED(rc)) serviceClose(&events);
    requestsReady = R_SUCCEEDED(rc);
    appletForegroundCheck = requestsReady && needsAppletForeground(args.LaVersion, session.suspendedTitle);
    const bool homebrewHandoff = requestsReady && consumeHomebrewHandoff(appletForegroundCheck);
    entry = requestsReady ? homeEntry(args.LaVersion, session.suspendedTitle, homebrewHandoff) : HomeEntry::Startup;
    logLifecycle("session-context", "rc=0x%08X mode=%u suspended-game=%u return-from-game=%u return-from-applet=%u",
                 rc, args.LaVersion, static_cast<unsigned>(session.suspendedTitle != 0),
                 static_cast<unsigned>(returningFromGame()), static_cast<unsigned>(returningFromApplet()));
    if (requestsReady) {
        appletHook(&lifecycleHook, onAppletEvent, nullptr);
        boot::note("usystem-connect", "appletHook", boot::Outcome::Ok);
        lifecycleHookActive = true;
    }
    return rc;
}

void shutdown() {
    if (lifecycleHookActive) {
        appletUnhook(&lifecycleHook);
        lifecycleHookActive = false;
    }
    requestsReady = false;
    entry = HomeEntry::Startup;
    nextFocusPoll = 0;
    closeDeadline = 0;
    if (serviceIsActive(&events)) serviceClose(&events);
}

void logLifecycle(const char* phase, const char* format, ...) {
    static const u64 startTick = [] {
        nebulox::sd::ensureDirectory(nebulox::sd::layout().logs);
        return armGetSystemTick();
    }();
    static const u64 pid = [] {
        u64 processId = 0;
        svcGetProcessId(&processId, CUR_PROCESS_HANDLE);
        return processId;
    }();
    FILE* log = std::fopen(nebulox::sd::layout().lifecycleLog, "a");
    if (!log) return;

    const u64 elapsed = armTicksToNs(armGetSystemTick() - startTick) / 1'000'000;
    std::fprintf(log, "build=" NEBULOX_RELEASE_VERSION " epoch=%lld pid=%llu ms=%llu phase=%s",
                 static_cast<long long>(std::time(nullptr)), static_cast<unsigned long long>(pid),
                 static_cast<unsigned long long>(elapsed), phase);
    if (format) {
        std::fputc(' ', log);
        std::va_list args;
        va_start(args, format);
        std::vfprintf(log, format, args);
        va_end(args);
    }
    std::fputc('\n', log);
    if (std::fflush(log) == 0) fsync(fileno(log));
    std::fclose(log);
}

void logMemory(const char* phase) {
    u64 total = 0;
    u64 used = 0;
    const Result totalRc = svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    const Result usedRc = svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    nebulox::sd::ensureDirectory(nebulox::sd::layout().logs);
    if (FILE* log = std::fopen(nebulox::sd::layout().memoryLog, "a")) {
        std::fprintf(log, "%s build=" NEBULOX_RELEASE_VERSION " total=%llu rc=0x%08X used=%llu rc=0x%08X heap=%zu malloc_used=%zu\n", phase,
                     static_cast<unsigned long long>(total), totalRc,
                     static_cast<unsigned long long>(used), usedRc,
                     __nx_heap_size, static_cast<size_t>(mallinfo().uordblks));
        std::fclose(log);
    }
}

bool rendererHeapReady() { return __nx_heap_size >= MinimumRendererHeap; }

Event pollEvent(Result& eventResult) {
    eventResult = 0;
    if (!serviceIsActive(&events)) return Event::None;
    alignas(16) MenuEvent event{};
    const Result rc = serviceDispatch(&events, 1,
        .buffer_attrs = { SfBufferAttr_HipcMapAlias | SfBufferAttr_Out },
        .buffers = { { &event, sizeof(event) } });
    const auto type = R_SUCCEEDED(rc) ? static_cast<Event>(event.type) : Event::None;
    if (type == Event::GameCardMountFailure) {
        std::memcpy(&eventResult, event.payload.data(), sizeof(eventResult));
        logLifecycle("gamecard-mount-failure", "rc=0x%08X", eventResult);
    }
    if (type == Event::Home || type == Event::SdEjected || type == Event::PreviousLaunchFailed || type == Event::Awake)
        logLifecycle("usystem-event", "type=%u", event.type);
    return type;
}

bool returningFromGame() { return entry == HomeEntry::GameReturn; }
bool returningFromApplet() { return entry == HomeEntry::AppletReturn; }
bool checksAppletForeground() { return appletForegroundCheck; }

bool dashboardHasFocus() {
    const auto cachedFocus = appletGetFocusState();
    if (entry == HomeEntry::Startup && !checksAppletForeground()) return cachedFocus == AppletFocusState_InFocus;

    const u64 now = armGetSystemTick();
    const bool firstPoll = nextFocusPoll == 0;
    if (!firstPoll && now < nextFocusPoll) return gameReturnFocus == AppletFocusState_InFocus;
    nextFocusPoll = now + armNsToTicks(100'000'000);

    // GetCurrentFocusState from ICommonStateGetter, as used by libnx v4.12.0.
    // appletGetFocusState alone may stay unchanged without a focus notification.
    constexpr u32 getCurrentFocusState = 9;
    u8 focus = 0;
    Service* getter = appletGetServiceSession_CommonStateGetter();
    serviceAssumeDomain(getter);
    const Result rc = serviceDispatchOut(getter, getCurrentFocusState, focus);
    const auto state = R_SUCCEEDED(rc) ? static_cast<AppletFocusState>(focus) : cachedFocus;
    if (firstPoll || state != gameReturnFocus || rc != gameReturnFocusResult)
        logLifecycle(returningFromGame() ? "game-return-focus-state" : "applet-return-focus-state",
                     "live=%u cached=%u rc=0x%08X",
                     static_cast<unsigned>(focus), static_cast<unsigned>(cachedFocus), rc);
    gameReturnFocus = state;
    gameReturnFocusResult = rc;

    if (firstPoll && state == AppletFocusState_Background) {
        logLifecycle(returningFromGame() ? "game-return-foreground-request" : "applet-return-foreground-request");
        const Result requestRc = appletRequestToGetForeground();
        logLifecycle(returningFromGame() ? "game-return-foreground-result" : "applet-return-foreground-result",
                     "rc=0x%08X", requestRc);
    }
    return gameReturnFocus == AppletFocusState_InFocus;
}

bool waitForAppletReturnFocus() {
    const u64 start = armGetSystemTick();
    logLifecycle("applet-return-focus-wait");
    while (appletMainLoop()) {
        if (dashboardHasFocus()) {
            logLifecycle("applet-return-focus-ready");
            return true;
        }
        if (armTicksToNs(armGetSystemTick() - start) >= 12'000'000'000ULL) {
            logLifecycle("applet-return-focus-timeout");
            return false;
        }
        svcSleepThread(16'000'000);
    }
    logLifecycle("applet-return-focus-exit");
    return false;
}

u64 suspendedTitle() { return session.suspendedTitle; }

bool requiresGameUpdate(Result result) {
    const auto value = R_VALUE(result);
    return value == 0xC8A2 || value == 0xCAA2;
}

namespace {

// Observed from NS command 38 on a mounted game card. The internal name is unknown.
constexpr Result GameCardVersionCheckResult = MAKERESULT(16, 621);

GameLaunchResult checkMountedGameCard(u64 title) {
    bool inserted = false;
    const Result presence = nsIsGameCardInserted(&inserted);
    logLifecycle("gamecard-launch-service", "api=nsIsGameCardInserted rc=0x%08X inserted=%u",
                 presence, static_cast<unsigned>(inserted));
    if (R_FAILED(presence)) return {presence, GameLaunchIssue::UnreadableCard};
    if (!inserted) return {InvalidRequest, GameLaunchIssue::MissingCard};

    std::array<u64, 64> ids{};
    s32 count = 0;
    const Result list = nsListApplicationIdOnGameCard(ids.data(), ids.size(), &count);
    const bool valid = R_SUCCEEDED(list) && count > 0 && count <= static_cast<s32>(ids.size());
    const bool matched = valid && std::find(ids.begin(), ids.begin() + count, title) != ids.begin() + count;
    logLifecycle("gamecard-launch-service",
                 "api=nsListApplicationIdOnGameCard title=%016llX rc=0x%08X count=%d matched=%u",
                 static_cast<unsigned long long>(title), list, count, static_cast<unsigned>(matched));
    if (!valid) return {R_FAILED(list) ? list : InvalidRequest, GameLaunchIssue::UnreadableCard};
    return matched ? GameLaunchResult{0} : GameLaunchResult{InvalidRequest, GameLaunchIssue::MissingCard};
}

GameLaunchResult retryGameCardVersionCheck(u64 title, Result original, bool needsCard) {
    logLifecycle("gamecard-launch-request", "title=%016llX rc=0x%08X",
                 static_cast<unsigned long long>(title), original);
    const auto card = checkMountedGameCard(title);
    if (R_FAILED(card.code)) return needsCard ? card : GameLaunchResult{original, GameLaunchIssue::VersionCheck};

    const Result access = nsEnsureGameCardAccess();
    logLifecycle("gamecard-launch-service", "api=nsEnsureGameCardAccess rc=0x%08X", access);
    if (R_FAILED(access)) return {access};
    const auto refreshed = checkMountedGameCard(title);
    if (R_FAILED(refreshed.code))
        return needsCard ? refreshed : GameLaunchResult{original, GameLaunchIssue::VersionCheck};

    const Result checked = nsCheckApplicationLaunchVersion(title);
    logLifecycle("gamecard-launch-result", "api=nsCheckApplicationLaunchVersion title=%016llX rc=0x%08X",
                 static_cast<unsigned long long>(title), checked);
    return {checked, GameLaunchIssue::VersionCheck};
}

GameLaunchResult requestGameLaunch(u64 title, bool needsCard) {
    if (needsCard) {
        const auto card = checkMountedGameCard(title);
        if (R_FAILED(card.code)) return card;
    }
    logLifecycle("game-launch-request", "api=uSystem.LaunchApplication title=%016llX",
                 static_cast<unsigned long long>(title));
    const Result result = command(Command::Launch, &title, sizeof(title));
    logLifecycle("game-launch-result", "api=uSystem.LaunchApplication title=%016llX queue-rc=0x%08X",
                 static_cast<unsigned long long>(title), result);
    return {result};
}

} // namespace

GameLaunchNotice gameLaunchNotice(GameLaunchResult result) {
    if (result.issue == GameLaunchIssue::MissingCard) return GameLaunchNotice::InsertCard;
    if (result.issue == GameLaunchIssue::UnreadableCard) return GameLaunchNotice::CardReadError;
    if (requiresGameUpdate(result.code)) return GameLaunchNotice::UpdateRequired;
    if (result.issue == GameLaunchIssue::VersionCheck && R_VALUE(result.code) == GameCardVersionCheckResult)
        return GameLaunchNotice::CheckUpdate;
    return GameLaunchNotice::None;
}

GameLaunchResult checkGameVersion(u64 title, bool needsCard) {
    if (!title) return {InvalidRequest};
    if (needsCard) {
        const auto card = checkMountedGameCard(title);
        if (R_FAILED(card.code)) return card;
    }
    const auto rc = nsCheckApplicationLaunchVersion(title);
    logLifecycle("game-version-check", "api=nsCheckApplicationLaunchVersion title=%016llX rc=0x%08X",
                                  static_cast<unsigned long long>(title), rc);
    if (R_VALUE(rc) == GameCardVersionCheckResult) return retryGameCardVersionCheck(title, rc, needsCard);
    return {rc, GameLaunchIssue::VersionCheck};
}

GameLaunchResult launchGame(u64 title, bool needsCard) {
    if (!title || suspendedTitle()) return {InvalidRequest};
    const auto version = checkGameVersion(title, needsCard);
    if (R_FAILED(version.code)) return version;
    const Result rc = selectUser(title);
    if (R_FAILED(rc)) return {rc};
    return requestGameLaunch(title, needsCard);
}

GameLaunchResult launchGame(u64 title, const AccountUid& user, bool needsCard) {
    if (!title || suspendedTitle() || !accountUidIsValid(&user)) return {InvalidRequest};
    const auto version = checkGameVersion(title, needsCard);
    if (R_FAILED(version.code)) return version;
    const Result initialized = accountInitialize(AccountServiceType_System);
    if (R_FAILED(initialized)) return {initialized};
    std::array<AccountUid, ACC_USER_LIST_SIZE> users{};
    s32 count = 0;
    const Result listed = accountListAllUsers(users.data(), users.size(), &count);
    accountExit();
    if (R_FAILED(listed)) return {listed};
    if (count < 1 || count > static_cast<s32>(users.size())) return {NoUser};
    if (std::none_of(users.begin(), users.begin() + count, [&](const AccountUid& current) {
            return current.uid[0] == user.uid[0] && current.uid[1] == user.uid[1];
        })) return {NoUser};
    const Result selected = command(Command::SelectUser, &user, sizeof(user));
    if (R_FAILED(selected)) return {selected};
    return requestGameLaunch(title, needsCard);
}

Result resumeGame() {
    if (!suspendedTitle()) return InvalidRequest;
    return command(Command::Resume);
}

Result requestCloseGame() {
    if (!suspendedTitle() || closeDeadline) return InvalidRequest;
    logLifecycle("game-close-request");
    const Result rc = send(Command::Close);
    logLifecycle("game-close-dispatch", "rc=0x%08X", rc);
    if (R_SUCCEEDED(rc)) closeDeadline = armGetSystemTick() + armNsToTicks(20'000'000'000);
    return rc;
}

bool takeCloseResult(Result& result) {
    if (!closeDeadline) return false;
    Header reply{};
    if (R_SUCCEEDED(pop(&reply, sizeof(reply)))) {
        closeDeadline = 0;
        if (reply.magic == StorageMagic) {
            result = reply.value;
            if (R_SUCCEEDED(result)) session.suspendedTitle = 0;
        } else {
            requestsReady = false;
            result = InvalidReply;
        }
        return true;
    }
    if (armGetSystemTick() < closeDeadline) return false;
    closeDeadline = 0;
    requestsReady = false;
    result = ReplyTimeout;
    return true;
}

Result requestPower(PowerAction action) {
    const u32 command = static_cast<u32>(action);
    logLifecycle("power-request", "command=%u", command);
    // uLaunch 1.2.6 handles SAMS power messages on the General Channel.
    constexpr u32 systemMessageMagic = 0x534D4153;
    const std::array<u32, 4> message{systemMessageMagic, 1, command, 1};
    AppletStorage storage{};
    Result rc = appletCreateStorage(&storage, sizeof(message));
    if (R_SUCCEEDED(rc)) {
        rc = appletStorageWrite(&storage, 0, message.data(), sizeof(message));
        if (R_SUCCEEDED(rc)) rc = appletPushToGeneralChannel(&storage);
        else appletStorageClose(&storage);
    }
    logLifecycle("power-dispatch", "command=%u rc=0x%08X", command, rc);
    return rc;
}

Result launchHomebrew(const std::string& path) {
    HomebrewTarget target{};
    if (!path.starts_with("sdmc:/switch/") || path.find('"') != std::string::npos ||
        path.find("/../") != std::string::npos || path.size() >= sizeof(target.path))
        return InvalidRequest;
    std::memcpy(target.path, path.c_str(), path.size() + 1);
    std::snprintf(target.args, sizeof(target.args), "\"%s\"", target.path);
    markHomebrewHandoff();
    const Result rc = command(Command::Homebrew, &target, sizeof(target));
    if (R_FAILED(rc)) std::remove(HandoffPath);
    return rc;
}

} // namespace native_home
