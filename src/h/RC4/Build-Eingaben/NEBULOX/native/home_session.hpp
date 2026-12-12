#pragma once

#include <switch.h>
#include <string>

namespace native_home {

enum class Event : u32 {
    None = 0,
    Home = 1,
    SdEjected = 2,
    GameCardMountFailure = 3,
    PreviousLaunchFailed = 4,
    Awake = 6,
    ApplicationRecordsChanged = 7,
};

enum class PowerAction : u32 { Standby = 3, Shutdown = 5, Restart = 6 };

Result initialize();
void shutdown();
void logMemory(const char* phase);
[[gnu::format(printf, 2, 3)]]
void logLifecycle(const char* phase, const char* format = nullptr, ...);
bool rendererHeapReady();
Event pollEvent(Result& eventResult);
bool returningFromGame();
bool returningFromApplet();
bool checksAppletForeground();
bool waitForAppletReturnFocus();
bool dashboardHasFocus();
u64 suspendedTitle();
enum class GameLaunchIssue { None, VersionCheck, MissingCard, UnreadableCard };
enum class GameLaunchNotice { None, UpdateRequired, CheckUpdate, InsertCard, CardReadError, Failed, Unconfirmed };

struct GameLaunchResult {
    Result code;
    GameLaunchIssue issue = GameLaunchIssue::None;
};

GameLaunchResult checkGameVersion(u64 title, bool needsCard = false);
bool requiresGameUpdate(Result result);
GameLaunchNotice gameLaunchNotice(GameLaunchResult result);
GameLaunchResult launchGame(u64 title, bool needsCard = false);
GameLaunchResult launchGame(u64 title, const AccountUid& user, bool needsCard = false);
Result resumeGame();
Result requestCloseGame();
Result requestPower(PowerAction action);
bool takeCloseResult(Result& result);
Result launchHomebrew(const std::string& path);

} // namespace native_home
