#include "release_version.hpp"
#include "sd_paths.hpp"
#include "home_music.hpp"
#include "launch_feedback.hpp"
#include "expansion_stats.hpp"
#include "expansion_collections.hpp"
#include "expansion_files.hpp"
#include "expansion_wallpaper.hpp"
#include "expansion_profiles.hpp"
#include "expansion_backup.hpp"
#include "expansion_health.hpp"
#include "expansion_rescue.hpp"
#include "expansion_task.hpp"
#include "graphics.hpp"
#include "game_favorites.hpp"
#include "game_card_library.hpp"
#include "library.hpp"
#include "coverflow.hpp"
#include "management_worker.hpp"
#include "premium_data.hpp"
#include "video_capture.hpp"
#include "home_session.hpp"
#include "home_boot.hpp"
#include "save_transfer.hpp"
#include "homebrew_usb.hpp"
#include "network_settings.hpp"
#include "network_shield.hpp"
#include "tv_size.hpp"
#include "battery_charge.hpp"
#include "home_navigation.hpp"
#include "system_memory.hpp"
#include "cover_touch.hpp"
#include "overclock_pin.hpp"
#include "overclock_focus.hpp"
#include "mission_config.hpp"
#include "mission_status.hpp"
#include "performance_clock.hpp"
#include "performance_fan.hpp"
#include "support_topics.hpp"
#include "support_install_worker.hpp"
#include "home_update.hpp"
#include "theme_engine.hpp"
#include "theme_preview.hpp"
#include "theme_center_layout.hpp"
#include <span>
#include <utility>

#include <SDL_image.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <ctime>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {
constexpr const char* BootPath = "romfs:/boot.jpg";
constexpr SDL_Color BootCyan{64, 230, 248, 255};
constexpr const char* BackgroundPath = "romfs:/dashboard.jpg";
constexpr const char* LogoPath = "romfs:/neboluxlogo_small.png";
constexpr int Margin = 42;
constexpr int FavoritesPerPage = 6;
constexpr int StarIcon = 16;
constexpr int GameCardIcon = 17;
constexpr int GridViewIcon = 18;
constexpr int CoverflowViewIcon = 19;
constexpr int FavoritesDetailRow = 8;
constexpr int TitleGalleryRow = 9;
constexpr int SystemToolsContentX = 458;
constexpr int StorageToolsPane = 3;
constexpr int GamingStatisticsTool = 6;
constexpr int BackupCenterTool = 7;
constexpr int SystemHealthTool = 8;
constexpr int RescueModeTool = 9;
constexpr int DataManagementSettingsPane = 6;
constexpr int ParentalSettingsPane = 7;
constexpr int SystemInformationSettingsPane = 8;
constexpr int UserSettingsPane = 9;
constexpr int DateTimeSettingsPane = 10;
constexpr SDL_Rect rect(themes::Box box) { return {box.x, box.y, box.w, box.h}; }
// Keep the wordmark and omit the subtitle beginning at source row 73.
constexpr SDL_Rect Wordmark{0, 20, 300, 52};

enum class Page { Home, Detail, System, Design, Apps, AppInfo, Cheats, Files, Gallery, Power, Storage, Favorites, Expansion };
enum class Overlay { None, Quick, Exit, Users, Controllers, ClockOverride, ClockReset, GameUpdateRequired, WifiProfiles, RemoveGameContent, SaveTools, SupportLinks, SupportInstallConfirm, CheatWorkflow, ModManager, NetworkShield, StorageRemoval, SaveTransfer, Credits, TvSize, HomeUpdate };
enum class ControllerTab { Status, Config, Help, Models, Credits };
enum class Action { UserEditSelect, UserEditOpen, UserEditApplet, UserCreate, DateTimeEdit, DateTimeCommit, DateTimeCancel, LibraryView, GridGame, Home, System, Design, Quick, TvSizeOpen, TvSizeCommand, ThemeCategory, ThemeReset, Details, Launch, Manage, Overview, Previous, Next, Replay, Cancel, Quit,
                    Power, Apps, AppInfo, LaunchApp, Cheats, CheatTab, CheatEntry, ApplyCheat, RefreshCheats, Search, GameSection,
                    Music, ReleaseCheck, Files, Gallery, TitleGallery, Video, OpenFile, Parent, Scroll, Reload, Pane, Theme, ActivateTheme, CancelTheme, Preference, Language, Unsupported, Resume, Standby, Restart, Hekate, Shutdown, PairController,
                    ControllerTab, MissionEdit, MissionSave, MissionPage, MissionRefresh, SelectProfile, SystemProfiles, GripOrder, SystemControllers,
                    ClockConfigure, ClockAdjust, ClockApply, ClockResetOpen, ClockResetApply, FanRefresh, FanBoost, FanAutomatic, UsbFileTransfer,
                    WifiToggle, WifiProfiles, WifiProfileSelect, WifiProfilePage, WifiProfileRefresh, WifiSetup, ParentalCommand, RemoveContentSelect, RemoveGameSelect, ForgetGameCard, RemoveConfirm, SaveSelect, SaveDeleteOpen, SaveDeleteConfirm, SaveBackup, SaveRestore, SaveRestoreConfirm, ModToggle, SupportHelp, SupportDownload, SupportCancel, SupportInstallPreview, SupportInstallStart, CheatOnline, CheatSd, CheatPreviewEntry, CheatPreviewPage, CheatCodePage, CheatCommit, CheatInstall, CheatStartup, ModOnline, ModImport, ModOpen, ModBack, ModResult, ModPage, ModTask, ModChange, ModConfirm, ModFiles, ShieldOpen, ShieldView, ShieldOperation, ShieldBackup, ShieldRestore, CheatSelectAll, CheatInstallOnline, CheatDisableAll,
                    StorageOpen, StorageFilter, StorageSort, StorageScope, StorageSearch, StorageRefresh,
                    StorageSelect, StoragePage, StorageRemove, StorageConfirm,
                    Favorites, FavoriteGame, FavoritePage, ToggleFavorite,
                    ExpansionStats, ExpansionProfile, ExpansionStatsSort, ExpansionStatsRefresh, ExpansionStatsPage,
                    ExpansionCollections, ExpansionCollectionSelect, ExpansionCollectionGame,
                    ExpansionCollectionPage, ExpansionCollectionGamesPage, ExpansionCollectionCommand,
                    ExpansionWallpaper, ExpansionWallpaperTheme, ExpansionWallpaperFile, ExpansionWallpaperCommand,
                    ExpansionDisplay, ExpansionDisplayProfile, ExpansionBackupCommand, ExpansionHealthCommand, ExpansionRescueCommand, ExpansionTool, SaveTransfer, CreditsOpen, CreditsScroll };

struct Control {
    SDL_Rect box{};
    Action action = Action::Home;
    int row = 0;
    int column = 0;
    int parameter = 0;
};

using management::Section;
constexpr size_t EntriesPerPage = 4;
constexpr std::array ManagementSections{Section::Overview, Section::Cheats, Section::Mods,
                                        Section::Updates, Section::Saves, Section::Contents};

using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;

struct ProfileChoice {
    AccountUid id{};
    std::string name;
    Texture avatar{nullptr, SDL_DestroyTexture};
};

class Dashboard {
public:
    Dashboard(SDL_Renderer* renderer, Graphics& graphics)
        : renderer_(renderer), ui_(graphics), background_(nullptr, SDL_DestroyTexture),
          boot_(native_home::returningFromGame() || native_home::returningFromApplet() ? nullptr : IMG_LoadTexture(renderer, BootPath),
                SDL_DestroyTexture),
          logo_(nullptr, SDL_DestroyTexture), coverflow_(renderer), themes_(renderer) {
        padInitializeDefault(&pad_);
        parentalPolicy_ = parental_.policy();
        preferences_ = premium::loadPreferences();
        applyPreferences();
        syncTheme();
    }

    bool run() {
        if (!boot_ && !native_home::returningFromGame() && !native_home::returningFromApplet()) return false;
        native_home::logLifecycle(boot_ ? "splash-begin" : native_home::returningFromGame() ?
                                  "game-return-wait-focus" : "applet-return-dashboard");
        bootStart_ = SDL_GetTicks();

        Uint64 lastFrame = SDL_GetPerformanceCounter();
        const double frequency = static_cast<double>(SDL_GetPerformanceFrequency());
        Uint32 lastBackendPoll = 0;
        bool firstHomeFrame = true;
        while (running_ && appletMainLoop()) {
            const Uint64 frame = SDL_GetPerformanceCounter();
            const float seconds = static_cast<float>((frame - lastFrame) / frequency);
            lastFrame = frame;
            const Uint32 tick = SDL_GetTicks();
            if (tick - lastBackendPoll >= 100) {
                lastBackendPoll = tick;
                Result closeResult = 0;
                if (native_home::takeCloseResult(closeResult)) {
                    native_home::logLifecycle("game-close-result", "rc=0x%08X", closeResult);
                    if (pendingCheatInstall_) {
                        finishCheatInstallClose(closeResult);
                    } else if (R_SUCCEEDED(closeResult)) {
                        if (page_ == Page::Cheats && cheatTab_ == 0) chooseCheatTab(0);
                        notice("Spiel geschlossen.");
                    } else {
                        char code[52]{};
                        std::snprintf(code, sizeof(code), "Schließen fehlgeschlagen (0x%08X).", closeResult);
                        notice(code);
                    }
                }
                Result eventResult = 0;
                switch (native_home::pollEvent(eventResult)) {
                    case native_home::Event::ApplicationRecordsChanged:
                        libraryRefreshQueued_ = true;
                        break;
                    case native_home::Event::GameCardMountFailure:
                        gameCardMountError_ = eventResult;
                        libraryRefreshQueued_ = true;
                        notice(gameCardErrorText("Spielkarte konnte nicht gelesen werden.", eventResult));
                        break;
                    case native_home::Event::Home:
                        shieldOnlineRequest_.reset();
                        pendingGameHandoff_ = {};
                        if (library_ && !moduleInstaller_.busy() && !removalBusy_ && !gameDataBusy_ && !modBusyWriting_ && !transferWorker_.busy()) goHome();
                        break;
                    case native_home::Event::Awake:
                        chargeMonitor_.setVisible(false);
                        musicPowerPending_ = false;
                        sealParental();
                        parentalPolicy_ = parental_.policy();
                        shieldAwoke();
                        memoryTick_.reset();
                        monitorTemperatureTick_.reset();
                        if (fanBoost_.active()) stopFanBoost();
                        native_home::logMemory("wake");
                        break;
                    case native_home::Event::PreviousLaunchFailed:
                        pendingLaunchFeedback_ = native_home::GameLaunchNotice::Failed;
                        break;
                    case native_home::Event::SdEjected:
                        running_ = false;
                        continue;
                    default: break;
                }
            }
            if (!boot_ && !native_home::dashboardHasFocus()) {
                chargeMonitor_.setVisible(false);
                navigation_.requireNeutral();
                homeMusic_.stop();
                shieldOnlineRequest_.reset();
                pendingGameHandoff_ = {};
                sealParental();
                if (fanBoost_.active()) stopFanBoost();
                homebrewUsb_.update(false, SDL_GetTicks());
                pendingHomebrewLaunch_ = false;
                if (recorder_.recording()) {
                    recorder_.stop("focus-lost");
                    native_home::logLifecycle("video-stop", "reason=focus-lost");
                }
                touchOwner_.reset();
                coverTouchActive_ = coverTouchOwned_ = false;
                padUpdate(&pad_);
                svcSleepThread(16'000'000);
                continue;
            }
            if (!boot_ && !library_) {
                native_home::logLifecycle(native_home::returningFromGame() ? "game-return-focus" : "applet-return-prepare");
                if (!prepareHome()) return false;
            }
            padUpdate(&pad_);
            const u64 buttons = padGetButtonsDown(&pad_);
            if (!boot_) reconcileParental();
            bool touchOwnsInput = touchOwner_.has_value();
            if (!coverTouchAvailable()) coverTouchActive_ = false;
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_QUIT) running_ = false;
                if (!boot_ && (event.type == SDL_FINGERDOWN || event.type == SDL_FINGERMOTION || event.type == SDL_FINGERUP)) {
                    handleFinger(event.tfinger);
                    touchOwnsInput |= touchOwner_.has_value();
                }
            }

            if (boot_) {
                if (drawBoot(buttons)) {
                    boot_.reset();
                    native_home::logLifecycle("splash-finished");
                    if (!prepareHome()) return false;
                }
                continue;
            }

            if (pendingLaunchFeedback_ != native_home::GameLaunchNotice::None && overlay_ == Overlay::None) {
                launchNotice_ = pendingLaunchFeedback_;
                pendingLaunchFeedback_ = native_home::GameLaunchNotice::None;
                showGlassDialog(Overlay::GameUpdateRequired);
            }
            pollGameCard(tick);
            prepareStatisticsCovers();
            if (firstHomeFrame) native_home::logLifecycle("first-home-frame-begin");
            drawDashboard(seconds);
            if (firstHomeFrame) {
                native_home::logLifecycle("first-home-frame-ready");
                native_home::logMemory("first-home-frame");
                rescueSaveSettings_ = !native_home::returningFromGame() && !native_home::returningFromApplet();
                firstHomeFrame = false;
            }
            const u64 pressed = navigationInput(buttons, tick, touchOwnsInput);
            if (pendingGameHandoff_) {
                if (pressed & HidNpadButton_B) cancelPendingGameHandoff();
                else if (running_ && !recorder_.busy()) {
                    auto launch = std::exchange(pendingGameHandoff_, {});
                    native_home::logLifecycle("video-handoff", "state=recorder-closed");
                    launch();
                }
            } else if (!touchOwnsInput) control(pressed);
            expansionTask_.poll();
            pollUpdates(SDL_GetTicks64());
            pollManagement();
            pollSaveTransfer();
            pollSupportInstallation();
        }
        homeMusic_.stop();
        finishDashboardRecording("applet-exit");
        return true;
    }

private:
#include "expansion_panel.inc"
#include "save_transfer_panel.inc"
#include "parental_panel.inc"
#include "audio_settings.inc"
#include "tv_size_panel.inc"
#include "theme_center_panel.inc"
#include "home_focus_panel.inc"
    bool prepareHome() {
        if (!background_) {
            native_home::logLifecycle("background-begin");
            std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> source(IMG_Load(BackgroundPath), SDL_FreeSurface);
            if (source) {
                background_.reset(SDL_CreateTextureFromSurface(renderer_, source.get()));
                source.reset(makeGlassBackdrop(source.get()));
                if (source) {
                    blueBackdrop_.reset(SDL_CreateTextureFromSurface(renderer_, source.get()));
                    if (blueBackdrop_) SDL_SetTextureBlendMode(blueBackdrop_.get(), SDL_BLENDMODE_BLEND);
                }
            }
            native_home::logLifecycle("background-result", "ready=%u", static_cast<unsigned>(!!background_));
        }
        if (!background_) return false;
        if (!logo_) {
            native_home::logLifecycle("logo-begin");
            logo_.reset(IMG_LoadTexture(renderer_, LogoPath));
            native_home::logLifecycle("logo-result", "ready=%u", static_cast<unsigned>(!!logo_));
        }
        if (!logo_) return false;
        if (preferences_.customBackground && !preferences_.backgroundPath.empty() && !customBackground_) {
            native_home::logLifecycle("custom-background-begin");
            customBackground_.reset(premium::localImage(renderer_, preferences_.backgroundPath));
            native_home::logLifecycle("custom-background-result", "ready=%u", static_cast<unsigned>(!!customBackground_));
        }
        if (!library_) {
            native_home::logLifecycle("library-begin");
            library_ = std::make_unique<Library>(renderer_);
            observeGameCard(library_->gameCard(), true);
            lastGameCardPoll_ = SDL_GetTicks();
            native_home::logLifecycle("library-result", "games=%d rc=0x%08X", library_->count(), library_->error());
            goHome();
            if (const auto title = launch_feedback::takeUnconfirmed(native_home::suspendedTitle())) {
                native_home::logLifecycle("game-launch-unconfirmed", "title=%016llX",
                                          static_cast<unsigned long long>(title));
                if (pendingLaunchFeedback_ == native_home::GameLaunchNotice::None)
                    pendingLaunchFeedback_ = native_home::GameLaunchNotice::Unconfirmed;
            }
            themes_.restore();
            native_home::logLifecycle("dashboard-ready");
            char libraryState[80]{};
            std::snprintf(libraryState, sizeof(libraryState), "dashboard-ready games=%d library-rc=0x%08X",
                          library_->count(), library_->error());
            native_home::logMemory(libraryState);
        }
        return true;
    }

    SDL_Renderer* renderer_;
    Graphics& ui_;
    Texture background_;
    Texture blueBackdrop_{nullptr, SDL_DestroyTexture};
    Texture boot_;
    Texture logo_;
    std::unique_ptr<Library> library_;
    GameCardSnapshot observedGameCard_;
    Result gameCardMountError_ = 0;
    Uint32 lastGameCardPoll_ = 0;
    bool libraryRefreshQueued_ = false;
    Coverflow coverflow_;
    themes::Engine themes_;
    std::optional<themes::Id> previewTheme_;
    float themeTime_ = 0;
    video::DashboardRecorder recorder_;
    std::function<void()> pendingGameHandoff_;
    CoverHits coverHits_;
    cover_touch::Gesture coverTouch_;
    std::optional<std::pair<SDL_TouchID, SDL_FingerID>> touchOwner_;
    bool coverTouchActive_ = false, coverTouchOwned_ = false;
    polish::SelectionLights selectionLights_;
    polish::MenuSweep menuSweep_;
    flow::DetailMotion detailMotion_;
    std::array<float, 8> tileHighlight_{};
    game_favorites::Store favorites_{nebulox::sd::layout().favorites};
    std::vector<int> favoriteGames_;
    size_t favoritePage_ = 0;
    Section section_ = Section::Overview;
    management::Worker worker_;
    unsigned reportRequest_ = 0;
    management::Report report_;
    size_t reportPage_ = 0;
    std::optional<management::RemovalRequest> removal_;
    std::string removalTitle_;
    u64 forgetCard_ = 0;
    std::string removalDetail_;
    bool removalBusy_ = false;
    bool gameDataBusy_ = false;
    size_t saveEntry_ = 0;
    std::optional<management::DataOperation> restoreOperation_;
    u64 statsTitle_ = 0;
    std::optional<unsigned> statsRequest_;
    std::optional<management::ContentSummary> stats_;
    std::optional<management::StartStatus> startStatus_;
    u64 galleryTitle_ = 0;
    bool titleAlbum_ = false;
    std::vector<premium::File> titlePictures_;
    std::vector<Texture> titleThumbnails_;
    std::optional<storage_center::Snapshot> storageSnapshot_;
    std::optional<storage_center::Request> storageRemoval_;
    std::optional<unsigned> storageRequest_;
    std::optional<size_t> storageSelection_;
    storage_center::Totals storageSelectedTotals_;
    std::vector<size_t> storageRows_;
    storage_center::Filter storageFilter_ = storage_center::Filter::All;
    storage_center::Sort storageSort_ = storage_center::Sort::Largest;
    Texture storageCover_{nullptr, SDL_DestroyTexture};
    std::string storageQuery_;
    size_t storagePage_ = 0;
    size_t storageScope_ = 0;
    bool storageRefreshPending_ = false;
    bool storageRemovalBusy_ = false;
    bool storageLibraryDirty_ = false;
    bool reportPending_ = false;
    std::optional<unsigned> visibleReadRequest_;
    Uint32 visibleReadSince_ = 0;
    std::array<Control, 48> controls_{};
    size_t controlCount_ = 0;
    PadState pad_{};
    home_nav::Input navigation_;
    Result launchError_ = 0;
    Uint32 launchErrorTime_ = 0;
    struct ViewState {
        Page page = Page::Home;
        int row = 0;
        int column = 0;
        int game = 0;
        int pane = 0;
        Section section = Section::Overview;
        size_t listPage = 0;
        size_t app = 0;
        bool backgroundPicker = false;
        bool titleAlbum = false;
        std::string path;
        int cheatTab = 0;
        int cheatGame = 0;
        int cheatEntry = -1;
        Page cheatOrigin = Page::Home;
        bool quickMenu = false;
        int quickPageRow = 0;
        int quickPageColumn = 0;
    };

    std::vector<ViewState> previousViews_;
    std::optional<std::pair<int, int>> restoredCheatFocus_;
    shared_cheats::Workflow cheatWorkflow_;
    std::vector<bool> cheatMarked_;
    std::string cheatWorkflowMessage_;
    std::optional<unsigned> cheatWorkflowRequest_;
    std::optional<shared_cheats::Workflow> pendingCheatInstall_;
    std::size_t cheatPreviewPage_ = 0;
    std::size_t cheatPreviewEntry_ = 0;
    std::size_t cheatPreviewCodePage_ = 0;
    bool cheatWorkflowWriting_ = false;
    shared_cheats::Operation cheatWorkflowOp_ = shared_cheats::Operation::InspectSd;
    std::optional<unsigned> modRequest_;
    std::optional<mod_manager::Item> modItem_;
    std::optional<mod_manager::Plan> modPlan_;
    std::optional<mod_manager::Operation> modConfirm_;
    std::vector<mod_manager::Item> modBrowser_;
    std::size_t modBrowsePage_ = 0;
    std::string modNotice_;
    int modLegacy_ = -1;
    bool modBusyWriting_ = false;
    Page page_ = Page::Home;
    Overlay overlay_ = Overlay::None;
    int row_ = 0;
    int column_ = 0;
    int selected_ = 0;
    bool running_ = true;
    premium::Preferences preferences_;
    premium::Metrics metrics_;
    bool metricsReady_ = false;
    battery::ChargeMonitor chargeMonitor_;
    bool sampledExtended_ = false;
    Uint32 metricsTick_ = 0;
    Uint32 temperatureTick_ = 0;
    std::array<float, 120> temperatures_{};
    std::array<Uint32, 120> temperatureTimes_{};
    size_t tempNext_ = 0;
    size_t tempCount_ = 0;
    std::vector<premium::App> apps_;
    bool appsScanned_ = false;
    bool appsAvailable_ = false;
    size_t appPage_ = 0;
    size_t appSelected_ = 0;
    homebrew_usb::Session homebrewUsb_;
    bool pendingHomebrewLaunch_ = false;
    std::optional<size_t> appNameFocus_;
    Uint32 appNameSince_ = 0;
    std::vector<std::pair<size_t, Texture>> appIcons_;
    std::string filePath_ = "sdmc:/";
    std::vector<premium::File> files_;
    size_t filePage_ = 0;
    bool filesAvailable_ = false;
    bool choosingBackground_ = false;
    Texture preview_{nullptr, SDL_DestroyTexture};
    std::optional<size_t> videoDetails_;
    std::string galleryPreviewPath_;
    Texture customBackground_{nullptr, SDL_DestroyTexture};
    int dialogPreviousRow_ = 0;
    int dialogPreviousColumn_ = 0;
    int quickPreviousRow_ = 0;
    int quickPreviousColumn_ = 0;
    bool dialogReturnsToQuick_ = false;
    u64 profileTitle_ = 0;
    native_home::GameLaunchNotice launchNotice_ = native_home::GameLaunchNotice::None;
    native_home::GameLaunchNotice pendingLaunchFeedback_ = native_home::GameLaunchNotice::None;
    int profileCount_ = 0;
    std::array<ProfileChoice, ACC_USER_LIST_SIZE> profiles_{};

    int systemPane_ = 0;
    int sampledPerformancePane_ = -1;
    Uint32 performanceTick_ = 0;
    performance::ClockState clockState_;
    std::optional<performance::PendingClockOverride> clockPending_;
    Uint32 clockPendingTick_ = 0;
    system_memory::Sample memory_;
    std::optional<Uint32> memoryTick_, monitorTemperatureTick_;
    performance::FanTemperatures monitorTemperatures_;
    std::optional<performance::ClockState> clockResetExpected_;
    Uint32 clockResetTick_ = 0;
    u64 clockReferenceTitle_ = 0;
    u32 clockReferenceProfile_ = ~0u;
    std::array<u32, 3> clockReferenceHz_{};
    std::array<bool, 3> clockOverrideSeen_{};
    performance::ClockChoices clockChoices_;
    performance::FanState fanState_;
    performance::FanBoost fanBoost_;
    support_links::Topic supportTopic_ = support_links::Topic::Clock;
    std::optional<support_links::Topic> activeDownload_;
    support_download::Worker download_;
    std::optional<support_links::Topic> installAfterDownload_;
    std::optional<support_links::Topic> installationTopic_;
    bool installationPending_ = false;
    bool missionArchiveFound_ = false;
    bool missionRestartRequired_ = false;
    bool missionInstallUnconfirmed_ = false;
    support_install::Worker moduleInstaller_;
    performance::Clock clockEditing_ = performance::Clock::Cpu;
    u32 clockChoiceHz_ = 0;
    u32 clockAutomaticHz_ = 0;
    ControllerTab controllerTab_ = ControllerTab::Status;
    int missionPage_ = 0;
    bool missionLoaded_ = false;
    bool missionSaved_ = false;
    mission_control::ModuleStatus missionStatus_;
    mission_control::Config missionConfig_;
    mission_control::Values missionDraft_;
    int settingsPane_ = 0;
    int settingsUser_ = -1;
    bool settingsUsersLoaded_ = false;
    std::optional<u64> pendingClock_;
    std::optional<TimeLocationName> pendingZone_;
    TimeLocationName pendingClockZone_{};
    std::string pendingDateTimeLabel_;
    std::string dateTimeResult_;
    network_settings::State networkState_;
    network_shield::Worker shieldWorker_;
    network_shield::Report shieldReport_;
    network_shield::Action shieldAction_ = network_shield::Action::Inspect;
    int shieldConfirm_ = 0, shieldView_ = 0;
    bool shieldInvalidated_ = false;
    Uint32 shieldRefreshed_ = 0;
    std::optional<network_shield::Action> queuedShieldAction_;
    std::vector<network_settings::Profile> wifiProfiles_;
    network_settings::ProfileConnection wifiConnection_;
    Result wifiProfilesResult_ = 0;
    int wifiProfilePage_ = 0;
    std::optional<Uint32> wifiConnectStart_;
    Uint32 wifiConnectPoll_ = 0;
    std::string wifiProfileStatus_;
    bool networkSampleReady_ = false;
    Uint32 networkSampleTime_ = 0;
    int cheatTab_ = 0;
    Page cheatReturn_ = Page::Home;
    int cheatGameIndex_ = 0;
    u64 cheatTitle_ = 0;
    int cheatEntry_ = -1;
    size_t cheatPage_ = 0;
    std::string cheatQuery_;
    std::string notice_;
    Uint32 noticeTick_ = 0;
    float quickProgress_ = 0;
    bool quickOpening_ = false;
    Uint32 bootStart_ = 0;

    static constexpr std::array DirectionButtons{HidNpadButton_Up, HidNpadButton_Down, HidNpadButton_Left, HidNpadButton_Right};
    static constexpr u64 DirectionMask = HidNpadButton_Up | HidNpadButton_Down | HidNpadButton_Left | HidNpadButton_Right;

    static unsigned navigationMask(u64 buttons) {
        unsigned mask = 0;
        for (std::size_t i = 0; i < DirectionButtons.size(); ++i)
            if (buttons & DirectionButtons[i]) mask |= 1U << i;
        return mask;
    }

    u64 navigationInput(u64 buttons, Uint32 now, bool touch) {
        const auto left = padGetStickPos(&pad_, 0), right = padGetStickPos(&pad_, 1);
        const auto direction = navigation_.update(navigationMask(padGetButtons(&pad_)), navigationMask(buttons),
            preferences_.analog ? home_nav::Stick{left.x, left.y} : home_nav::Stick{},
            preferences_.analog ? home_nav::Stick{right.x, right.y} : home_nav::Stick{}, now, touch);
        const auto d = static_cast<std::size_t>(direction);
        return (buttons & ~DirectionMask) | (d ? static_cast<u64>(DirectionButtons[d - 1]) : 0);
    }

    bool coverFocused() const {
        return !boot_ && page_ == Page::Home && overlay_ == Overlay::None && row_ == 1;
    }

    bool drawBoot(u64 pressed) {
        const Uint32 elapsed = SDL_GetTicks() - bootStart_;
        const Uint32 duration = preferences_.motion ? 1850 : 900;
        const bool done = elapsed >= duration || (pressed & (HidNpadButton_A | HidNpadButton_B));
        if (done) {
            controlCount_ = 0;
            return true;
        }
        ui_.setOpacity(1.0f);
        ui_.begin();
        ui_.texture(boot_.get(), {0, 0, Width, Height});
        if (preferences_.motion) {
            // Trace the progress line baked into the supplied image.
            const int progress = static_cast<int>(696 * elapsed / duration);
            ui_.rect({287, 448, progress, 3}, BootCyan);
            if (elapsed < 220) {
                const auto alpha = static_cast<Uint8>(220 - elapsed);
                ui_.rect({0, 0, Width, Height}, {0, 5, 11, alpha});
            }
        }
        ui_.end();
        return false;
    }

    void add(SDL_Rect box, Action action, int row, int column, int parameter = 0) {
        if (!hiddenAction(action, parameter) && controlCount_ < controls_.size()) controls_[controlCount_++] = {box, action, row, column, parameter};
    }

    bool focus(int row, int column) const { return row_ == row && column_ == column; }

    void button(SDL_Rect box, const std::string& text, Action action, int row, int column, int parameter = 0) {
        if (hiddenAction(action, parameter)) return;
        const bool active = focus(row, column);
        ui_.panel(box, active);
        ui_.label(text, box.x + 12, box.y + (box.h - 25) / 2, 18, active ? Cyan : White, box.w - 24);
        add(box, action, row, column, parameter);
    }

    void tile(SDL_Rect box, const std::string& title, const std::string& caption, Action action,
              int row, int column, int parameter = 0) {
        if (hiddenAction(action, parameter)) return;
        const bool active = focus(row, column);
        ui_.panel(box, active);
        if (caption.empty()) ui_.label(title, box.x + 12, box.y + (box.h - 25) / 2, 18, active ? Cyan : White, box.w - 24);
        else {
            ui_.label(title, box.x + 12, box.y + 3, 18, active ? Cyan : White, box.w - 24);
            ui_.label(caption, box.x + 12, box.y + box.h - 21, 16, Muted, box.w - 24);
        }
        add(box, action, row, column, parameter);
    }

    std::string timeText() const {
        char text[8] = "--:--";
        const auto now = std::time(nullptr);
        if (const auto* local = std::localtime(&now)) std::strftime(text, sizeof(text), "%H:%M", local);
        return text;
    }

    std::string batteryText() const {
        return metrics_.battery < 0 ? "Akku —" : std::to_string(metrics_.battery) + " %";
    }

    void mark(int kind, int x, int y, SDL_Color color) {
        const auto& theme = themes_.active();
        const auto material = theme.style.material;
        if (theme.character()) {
            const auto shine = uiColor(theme.palette.shine);
            if (material == themes::Material::Crystal) {
                ui_.line(x + 16, y + 3, x + 20, y + 3, shine);
                ui_.line(x + 18, y + 1, x + 18, y + 5, shine);
            } else if (material == themes::Material::Alloy) {
                ui_.rect({x - 3, y + 3, 1, 15}, shine);
                ui_.rect({x + 22, y + 3, 1, 15}, shine);
            } else if (material == themes::Material::Enamel || material == themes::Material::Organic) {
                auto halo = uiColor(theme.palette.secondary);
                halo.a = 105;
                ui_.roundedRect({x - 3, y - 3, 26, 26}, halo, 13);
            }
        }
        auto line = [&](int ax, int ay, int bx, int by) {
            if (material == themes::Material::Pixel) {
                const int dx = (bx - ax) / 2, dy = (by - ay) / 2;
                const int steps = std::max(std::abs(dx), std::abs(dy));
                for (int i = 0; i <= steps; ++i) {
                    const int u = ax / 2 + (steps ? i * dx / steps : 0);
                    const int v = ay / 2 + (steps ? i * dy / steps : 0);
                    ui_.rect({x + 2 * u, y + 2 * v, 2, 2}, color);
                }
            } else ui_.line(x + ax, y + ay, x + bx, y + by, color);
        };
        auto box = [&](int px, int py, int w, int h) {
            line(px, py, px + w, py);
            line(px, py, px, py + h);
            line(px + w, py, px + w, py + h);
            line(px, py + h, px + w, py + h);
        };
        auto arc = [&](int cx, int cy, int radius, float from, float to) {
            for (int i = 0; i < 12; ++i) {
                const float a = std::lerp(from, to, i / 12.0f);
                const float b = std::lerp(from, to, (i + 1) / 12.0f);
                line(cx + std::lround(radius * std::cos(a)), cy + std::lround(radius * std::sin(a)),
                     cx + std::lround(radius * std::cos(b)), cy + std::lround(radius * std::sin(b)));
            }
        };
        constexpr float Pi = 3.14159265f;
        switch (kind) {
            case 0: line(0, 9, 10, 0); line(10, 0, 20, 9); box(4, 9, 12, 10); box(8, 13, 4, 6); break;
            case 1: box(0, 5, 20, 12); line(4, 11, 10, 11); line(7, 8, 7, 14);
                line(14, 10, 15, 10); line(17, 13, 18, 13); break;
            case 2: for (int i = 0; i < 4; ++i) box((i % 2) * 10, (i / 2) * 10, 6, 6); break;
            case 3: arc(10, 10, 9, 0, 2 * Pi); line(1, 10, 19, 10); line(10, 1, 10, 19);
                arc(10, 10, 5, Pi / 2, 3 * Pi / 2); break;
            case 4: arc(10, 10, 6, 0, 2 * Pi); arc(10, 10, 2, 0, 2 * Pi);
                line(10, 0, 10, 4); line(10, 16, 10, 20); line(0, 10, 4, 10); line(16, 10, 20, 10); break;
            case 5: arc(10, 11, 8, -Pi / 3, 4 * Pi / 3); line(10, 0, 10, 10); break;
            case 6: box(0, 6, 20, 12); line(0, 6, 0, 2); line(0, 2, 8, 2); line(8, 2, 11, 6); break;
            case 7: box(0, 1, 20, 17); line(2, 15, 7, 9); line(7, 9, 12, 15); line(12, 15, 17, 11); break;
            case 8: line(0, 17, 20, 17); line(4, 16, 4, 10); line(10, 16, 10, 6); line(16, 16, 16, 2); break;
            case 9: line(1, 13, 8, 6); line(8, 6, 12, 6); line(12, 6, 16, 2);
                line(19, 7, 12, 14); line(12, 14, 8, 14); line(8, 14, 4, 18); break;
            case 10: arc(10, 15, 10, -2.4f, -0.74f); arc(10, 15, 6, -2.4f, -0.74f);
                line(9, 15, 11, 15); break;
            case 11: arc(10, 10, 8, 0.25f, 4.5f); arc(13, 6, 6, 1.0f, 3.5f); break;
            case 12: arc(10, 10, 8, -0.2f, 5.4f); line(19, 7, 19, 1); line(19, 7, 14, 6); break;
            case 13: arc(10, 12, 9, Pi, 2 * Pi); line(10, 12, 15, 6); line(4, 16, 16, 16); break;
            case 14: line(5, 2, 5, 18); line(5, 18, 17, 10); line(17, 10, 5, 2); break;
            case 15: box(4, 4, 12, 14); box(7, 1, 6, 3); break;
            case GridViewIcon:
                for (int row = 0; row < 2; ++row)
                    for (int column = 0; column < 3; ++column)
                        box(1 + column * 6, 4 + row * 7, 4, 5);
                break;
            case CoverflowViewIcon:
                box(6, 2, 8, 16);
                line(1, 6, 4, 4); line(1, 6, 1, 14); line(1, 14, 4, 16);
                line(16, 4, 19, 6); line(19, 6, 19, 14); line(19, 14, 16, 16);
                break;
            case GameCardIcon:
                line(4, 1, 12, 1); line(12, 1, 16, 5); line(16, 5, 16, 19);
                line(16, 19, 4, 19); line(4, 19, 4, 1);
                line(7, 14, 7, 17); line(10, 14, 10, 17); line(13, 14, 13, 17);
                break;
            case StarIcon: {
                constexpr SDL_Point points[]{{10, 0}, {13, 7}, {20, 7}, {15, 12}, {17, 19},
                                            {10, 15}, {3, 19}, {5, 12}, {0, 7}, {7, 7}};
                for (size_t i = 0; i < std::size(points); ++i) {
                    const auto from = points[i];
                    const auto to = points[(i + 1) % std::size(points)];
                    line(from.x, from.y, to.x, to.y);
                }
                break;
            }
            default: break;
        }
    }

    void iconButton(SDL_Rect box, const char* label, Action action, int row, int column, int symbol, int parameter = 0) {
        if (hiddenAction(action, parameter)) return;
        const bool active = focus(row, column);
        const bool iconOnly = label[0] == '\0';
        ui_.panel(box, active, false, iconOnly);
        mark(symbol, box.x + (box.w - 20) / 2, box.y + (iconOnly ? (box.h - 20) / 2 : 12),
             active ? Cyan : (iconOnly ? White : InactiveIcon));
        if (!iconOnly) ui_.centered(label, {box.x + 4, box.y + 39, box.w - 8, 24}, 16, active ? Cyan : White);
        add(box, action, row, column, parameter);
    }

    void refButton(SDL_Rect box, const char* label, Action action, int row, int column,
                   int icon = -1, int parameter = 0, bool selected = false) {
        if (hiddenAction(action, parameter)) return;
        const bool active = focus(row, column);
        ui_.panel(box, active, selected);
        const SDL_Color color = active || selected ? Cyan : White;
        if (icon < 0) ui_.centered(label, {box.x + 8, box.y, box.w - 16, box.h}, 22, color);
        else {
            mark(icon, box.x + 17, box.y + (box.h - 20) / 2, active || selected ? Cyan : InactiveIcon);
            ui_.label(label, box.x + 49, box.y + (box.h - 27) / 2, 18, color, box.w - 60);
        }
        add(box, action, row, column, parameter);
    }

    void status(int x, int y) {
        ui_.label(timeText(), x, y, 18, White, 58);
        if (metrics_.network == "WLAN") mark(10, x + 65, y + 1, White);
        else if (metrics_.network == "LAN") mark(3, x + 65, y + 1, White);
        else ui_.label("—", x + 70, y, 18, Muted, 22);
        ui_.label(metrics_.battery < 0 ? "—" : batteryText(), x + 96, y, 18, White, 66);
        const int left = x + 164, right = x + 194;
        const int top = y + 5, bottom = y + 16;
        ui_.line(left, top, right, top, White);
        ui_.line(left, bottom, right, bottom, White);
        ui_.line(left, top, left, bottom, White);
        ui_.line(right, top, right, bottom, White);
        ui_.rect({right + 2, top + 3, 3, 6}, White);
        if (metrics_.battery >= 0)
            ui_.rect({left + 3, top + 3, 25 * metrics_.battery / 100, 6}, Cyan);
        if (!chargeMonitor_.charging()) return;

        const auto& theme = themes_.active();
        const int centerX = (left + right) / 2;
        const int centerY = (top + bottom + 1) / 2;
        const auto drawBolt = [&](int cx, int cy, SDL_Color color) {
            if (theme.style.material == themes::Material::Pixel) {
                ui_.rect({cx + 1, cy - 4, 3, 3}, color);
                ui_.rect({cx - 3, cy - 1, 7, 2}, color);
                ui_.rect({cx - 3, cy + 1, 3, 3}, color);
            } else {
                ui_.line(cx + 3, cy - 4, cx - 4, cy, color);
                ui_.line(cx - 4, cy, cx + 4, cy, color);
                ui_.line(cx + 4, cy, cx - 3, cy + 3, color);
                if (theme.style.material == themes::Material::Enamel || theme.style.material == themes::Material::Organic)
                    ui_.roundedRect({cx - 2, cy - 1, 3, 3}, color, 1);
            }
        };
        const auto outline = uiColor(theme.palette.smoke);
        drawBolt(centerX - 1, centerY, outline);
        drawBolt(centerX + 1, centerY, outline);
        drawBolt(centerX, centerY - 1, outline);
        drawBolt(centerX, centerY + 1, outline);
        drawBolt(centerX, centerY, uiColor(theme.palette.shine));
    }

    void viewTitle(const char* label) {
        ui_.label(label, 42, 24, 34, White, 950);
    }

#include "glass_grid_panel.inc"

    struct HomeShortcut { const char* text; Action action; int icon; };
    static constexpr HomeShortcut homeShortcuts_[]{
        {"Cheats", Action::Cheats, 9}, {"Homebrew", Action::Apps, 2}, {"Dateimanager", Action::Files, 6},
        {"Screenshots", Action::Gallery, 7}, {"Systemtools", Action::System, 13}, {"Einstellungen", Action::Design, 4}
    };

    int homeShortcutCount() const {
        return static_cast<int>(std::ranges::count_if(homeShortcuts_, [this](const auto& shortcut) {
            return !hiddenAction(shortcut.action);
        }));
    }

    void header() {
        ui_.texture(logo_.get(), {42, 81, 230, 40}, &Wordmark);
        ui_.label("OS", 282, 82, 26, Cyan, 70);
        iconButton({Width / 2 - 129, 76, 74, 55}, "", Action::Home, 0, 0, 0);
        iconButton({Width / 2 - 37, 76, 74, 55}, "", Action::Favorites, 0, 1, StarIcon);
        iconButton({Width / 2 + 55, 76, 74, 55}, "", Action::Power, 0, 2, 5);
        if (page_ == Page::Home)
            iconButton({Width / 2 + 147, 76, 74, 55}, "", Action::LibraryView, 0, 3,
                       preferences_.libraryView.enabled ? CoverflowViewIcon : GridViewIcon);
        status(1038, 29);
    }

    size_t favoritePageCount() const {
        return std::max<size_t>(1, (favoriteGames_.size() + FavoritesPerPage - 1) / FavoritesPerPage);
    }

    void refreshFavorites() {
        favoriteGames_.clear();
        for (int i = 0; i < library_->count(); ++i)
            if (favorites_.contains(library_->idAt(i))) favoriteGames_.push_back(i);
        favoritePage_ = std::min(favoritePage_, favoritePageCount() - 1);
    }

    void favoritesView() {
        ui_.label("Spiele-Favoriten", Margin, 145, 34, White, 700);
        if (favoriteGames_.empty()) {
            ui_.panel({Margin, 198, 1186, 140});
            if (!favorites_.readable())
                ui_.label("Favoriten konnten nicht gelesen werden.", 65, 229, 22, White, 1120);
            else if (R_FAILED(library_->error()))
                ui_.label("Bibliothek nicht verfügbar", 65, 229, 22, White, 1120);
            else {
                ui_.label("Keine verfügbaren Spiele-Favoriten.", 65, 226, 22, White, 1120);
                ui_.label("Markiere ein Spiel in seinen Spieldetails als Favorit.", 65, 267, 18, Muted, 1120);
            }
            return;
        }

        const auto first = favoritePage_ * FavoritesPerPage;
        const auto games = std::span<const int>(favoriteGames_).subspan(
            first, std::min<size_t>(FavoritesPerPage, favoriteGames_.size() - first));
        library_->updateVisible(games);
        for (size_t i = 0; i < games.size(); ++i) {
            const int row = 1 + static_cast<int>(i) / 3;
            const int column = static_cast<int>(i) % 3;
            const SDL_Rect box{Margin + column * 400, 196 + (row - 1) * 188, 386, 170};
            const bool active = focus(row, column);
            ui_.panel(box, active);
            const SDL_Rect art{box.x + 16, box.y + 17, 136, 136};
            const auto* title = library_->cached(games[i]);
            if (title && title->cover) ui_.roundedImage(title->cover, art, 12);
            else {
                ui_.panel(art);
                mark(2, art.x + 58, art.y + 58, InactiveIcon);
            }
            ui_.wrappedLabel(title ? title->name : "Wird geladen …", {box.x + 166, box.y + 27, 202, 113}, 22,
                             active ? Cyan : White, title ? Graphics::Content::Verbatim : Graphics::Content::Interface);
            add(box, Action::FavoriteGame, row, column, games[i]);
        }
        if (favoritePageCount() > 1) {
            if (favoritePage_ > 0) refButton({371, 589, 205, 49}, "Vorherige", Action::FavoritePage, 3, 0, -1, -1);
            ui_.centered(std::to_string(favoritePage_ + 1) + " / " + std::to_string(favoritePageCount()),
                         {580, 589, 120, 49}, 18, Muted);
            if (favoritePage_ + 1 < favoritePageCount())
                refButton({704, 589, 205, 49}, "Nächste", Action::FavoritePage, 3, 1, -1, 1);
        }
    }

    void toggleFavorite() {
        if (page_ != Page::Detail || selected_ < 0 || selected_ >= library_->count()) return;
        const auto id = library_->idAt(selected_);
        const bool wasFavorite = favorites_.contains(id);
        if (!favorites_.toggle(id)) {
            notice("Favoriten konnten nicht gespeichert werden.");
            return;
        }
        notice(wasFavorite ? "Aus Favoriten entfernt." : "Zu Favoriten hinzugefügt.");
    }

    void themedHome(bool drawCovers) {
        const auto& theme = themes_.active();
        const auto& layout = theme.layout;
        const bool any = library_->count() > 0;
        const auto* game = library_->cached(selected_);
        if (any && drawCovers) {
            coverHits_ = coverflow_.draw(*library_, coverFocused(), selected_, selectionLights_.sweep,
                                        polish::intensity(preferences_.effectLevel));
        } else if (!any) {
            const auto box = rect(layout.stage);
            ui_.panel({box.x + 13, box.y + 64, box.w - 26, 198});
            const bool failed = R_FAILED(library_->error());
            ui_.label(failed ? "Bibliothek nicht verfügbar" : "Keine Spiele gefunden", box.x + 32, box.y + 113,
                      26, White, box.w - 65);
            if (failed) {
                char code[32]{};
                std::snprintf(code, sizeof(code), "Result 0x%08X", library_->error());
                ui_.label(code, box.x + 32, box.y + 160, 18, Muted, box.w - 65);
            }
        }

        const auto info = rect(layout.information);
        ui_.panel(info);
        const bool tall = info.h > 155;
        const auto start = rect(layout.start);
        const bool startInInfo = SDL_HasIntersection(&info, &start);
        const auto id = any ? library_->idAt(selected_) : 0;
        const bool cardOnly = id && library_->requiresGameCard(id);
        const bool inlineCard = cardOnly && info.h < 61;
        const int titleWidth = startInInfo && !tall ? layout.start.x - info.x - 36 : info.w - 34;
        if (any) {
            const std::string title = game ? game->name : "Wird geladen …";
            if (!tall || !game) {
                const auto content = game ? Graphics::Content::Verbatim : Graphics::Content::Interface;
                ui_.wrappedLabel(title, {info.x + 17, info.y + (cardOnly ? 8 : 14),
                    titleWidth - (inlineCard ? 182 : 0), info.h - (cardOnly && !inlineCard ? 32 : 20)},
                    26, White, content);
            } else {
                ui_.wrappedTitle(title, {info.x + 17, info.y + 24, titleWidth, 128});
                ui_.line(info.x + 17, info.y + 162, info.x + info.w - 17, info.y + 162, paletteDivider());
                if (!game->publisher.empty()) ui_.label(game->publisher, info.x + 17, info.y + 178, 18, Muted, titleWidth, Graphics::Content::Verbatim);
                if (!game->version.empty()) ui_.label("Version " + game->version, info.x + 17, info.y + 211, 16, Muted, titleWidth);
            }
        }
        if (cardOnly) {
            const int cardX = info.x + 17 + (inlineCard ? titleWidth - 172 : 0);
            const int cardY = info.y + (inlineCard ? 11 : (tall ? 247 : info.h - 24));
            mark(GameCardIcon, cardX, cardY, Cyan);
            ui_.label(gameCardReady(id) ? "Spielkarte eingelegt" : "Physische Spielkarte",
                      cardX + 25, cardY, 16, Cyan, inlineCard ? 147 : titleWidth - 25);
        }
        refButton(rect(layout.start), any ? "A  Starten" : "Schnellmenü", any ? Action::Launch : Action::Quick,
                  2, 0, -1, 0, any);
        const auto shortcuts = rect(layout.shortcuts);
        if (!layout.floatingShortcuts) ui_.panel(shortcuts);
        if (drawCovers) ui_.edgePulse(shortcuts, selectionLights_.pulse, polish::intensity(preferences_.effectLevel));
        const int count = homeShortcutCount();
        int slot = 0;
        for (const auto& shortcut : homeShortcuts_) {
            if (hiddenAction(shortcut.action)) continue;
            const auto button = rect(layout.shortcut(slot, count));
            if (layout.rail == themes::Rail::Bottom)
                iconButton(button, shortcut.text, shortcut.action, 3, slot, shortcut.icon);
            else refButton(button, shortcut.text, shortcut.action, 3, slot, shortcut.icon);
            ++slot;
        }
    }

    void home(bool drawCovers = true) {
        if (!gridHome() && !themes_.active().original()) { themedHome(drawCovers); return; }
        const int count = library_->count();
        const Title* selected = library_->cached(selected_);

        if (count != 0) {
            if (drawCovers && gridHome()) drawGrid();
            else if (drawCovers) {
                coverHits_ = coverflow_.draw(*library_, coverFocused(), selected_, selectionLights_.sweep,
                                            polish::intensity(preferences_.effectLevel));
            }
        } else {
            ui_.panel({Margin, 180, 1176, 355});
            const bool failed = R_FAILED(library_->error());
            ui_.label(failed ? "Bibliothek nicht verfügbar" : "Keine Spiele gefunden",
                      80, 268, 34, White, 1080);
            const std::string hint = failed ? "Der Systemdienst ist in diesem Startkontext nicht verfügbar."
                                            : "In der aktuellen Bibliothek sind keine Anwendungseinträge vorhanden.";
            ui_.label(hint, 80, 327, 22, Muted, 1090);
            if (failed) {
                char code[32]{};
                std::snprintf(code, sizeof(code), "Result 0x%08X", library_->error());
                ui_.label(code, 80, 370, 18, Muted, 380);
            }
        }

        constexpr SDL_Rect startButton{Margin, 593, 224, 62};
        constexpr int shortcutsLeft = startButton.x + startButton.w + 18;
        constexpr SDL_Rect shortcuts{shortcutsLeft, 583, 1228 - shortcutsLeft, 75};
        ui_.panel(shortcuts);
        if (drawCovers) ui_.edgePulse(shortcuts, selectionLights_.pulse, polish::intensity(preferences_.effectLevel));
        if (count > 0) {
            const auto content = selected ? Graphics::Content::Verbatim : Graphics::Content::Interface;
            const auto id = selected ? selected->id : library_->idAt(selected_);
            const bool cardOnly = library_->requiresGameCard(id);
            if (drawCovers) ui_.wrappedTitle(selected ? selected->name : "Wird geladen …",
                                            {42, cardOnly ? 502 : 510, 323, 67}, content);
            else ui_.label(selected ? selected->name : "Wird geladen …", 42, 515, 22, White, 323, content);
            if (cardOnly) {
                mark(GameCardIcon, 42, 567, Cyan);
                ui_.label(gameCardReady(id) ? "Spielkarte eingelegt" : "Physische Spielkarte",
                          69, 567, 18, Cyan, 260);
            }
            refButton(startButton, "A  Starten", Action::Launch, 2, 0, -1, 0, true);
        } else {
            refButton(startButton, "Schnellmenü", Action::Quick, 2, 0);
        }
        const int tiles = homeShortcutCount();
        constexpr int paddingX = 11;
        constexpr int paddingY = 6;
        constexpr int tileGap = 8;
        const int tileWidth = (shortcuts.w - 2 * paddingX - (tiles - 1) * tileGap) / tiles;
        int slot = 0;
        for (const auto& shortcut : homeShortcuts_) {
            if (hiddenAction(shortcut.action)) continue;
            const SDL_Rect tile{shortcuts.x + paddingX + slot * (tileWidth + tileGap), shortcuts.y + paddingY,
                                tileWidth, shortcuts.h - 2 * paddingY};
            iconButton(tile, shortcut.text, shortcut.action, 3, slot, shortcut.icon);
            ++slot;
        }
    }

    void detail() {
        const auto pose = detailMotion_.pose();
        if (pose.remainingCases > 0) {
            ui_.setOpacity(pose.remainingCases);
            home(false);
            ui_.setOpacity(1.0f);
        }
        const bool gleam = preferences_.motion && preferences_.glassEffects && preferences_.coverSweep;
        const auto sheen = gleam ? polish::Light{pose.dock, polish::ease(pose.dock * 5) *
            polish::ease((1 - pose.dock) * 3)} : polish::Light{};
        coverflow_.drawDetail(*library_, selected_, pose, sheen, polish::intensity(preferences_.effectLevel));
        if (pose.panel <= 0.001f) return;

        const auto* title = library_->cached(selected_);
        const int shift = static_cast<int>(42 * (1.0f - pose.panel));
        ui_.setOpacity(pose.panel);
        if (section_ == Section::Overview) detailOverview(title, shift);
        else {
            ui_.panel({458 + shift, 87, 770, 553});
            detailReport(title, 458 + shift);
        }
        ui_.setOpacity(1.0f);
    }

    std::string titleId() const {
        char id[17]{};
        std::snprintf(id, sizeof(id), "%016llX", static_cast<unsigned long long>(library_->idAt(selected_)));
        return id;
    }

    std::string screenshotPath() const {
        return std::string(nebulox::sd::layout().screenshots) + "/" + titleId();
    }

    void titleGallery() {
        const bool ready = detailMotion_.ready();
        if (ready && galleryTitle_ != library_->idAt(selected_)) {
            galleryTitle_ = library_->idAt(selected_);
            titleThumbnails_.clear();
            bool available = false;
            titlePictures_ = premium::listFiles(screenshotPath(), available);
            std::erase_if(titlePictures_, [](const premium::File& entry) {
                auto name = entry.name;
                for (auto& ch : name) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
                return entry.folder || !(name.ends_with(".jpg") || name.ends_with(".jpeg") || name.ends_with(".png"));
            });
        }
        const size_t count = galleryTitle_ == library_->idAt(selected_) ? std::min<size_t>(4, titlePictures_.size()) : 0;
        if (ready && titleThumbnails_.size() < count)
            titleThumbnails_.emplace_back(premium::localImage(renderer_, titlePictures_[titleThumbnails_.size()].path, 240), SDL_DestroyTexture);
        ui_.line(42, 544, 850, 544, {33, 80, 94, 154});
        if (count == 0) {
            ui_.label("Spielbilder", 43, 566, 18, White, 182);
            ui_.label("Keine Bilder zum Titel vorhanden", 43, 602, 16, Muted, 441);
        }
        for (size_t i = 0; i < count; ++i) {
            const SDL_Rect box{42 + static_cast<int>(i) * 187, 559, 173, 88};
            ui_.panel(box, focus(TitleGalleryRow, static_cast<int>(i)));
            if (i < titleThumbnails_.size()) ui_.roundedImage(titleThumbnails_[i].get(), {box.x + 3, box.y + 3, box.w - 6, box.h - 6}, 9);
            if (ready) add(box, Action::TitleGallery, TitleGalleryRow, static_cast<int>(i), static_cast<int>(i));
        }
    }

    void detailOverview(const Title* title, int shift) {
        const int x = 442 + shift;
        ui_.panel({x - 23, 86, 460, 440});
        ui_.wrappedTitle(title ? title->name : "Wird geladen …", {x, 104, 415, 84},
                         title ? Graphics::Content::Verbatim : Graphics::Content::Interface);
        if (title && !title->publisher.empty())
            ui_.wrappedLabel(title->publisher, {x, 193, 412, 39}, 18, Muted, Graphics::Content::Verbatim);
        ui_.line(x, 239, x + 411, 239, paletteDivider());
        const bool loading = statsTitle_ != library_->idAt(selected_) || statsRequest_;
        const char* unavailable = loading ? (slowGameRead() ? "Prüfung dauert länger …" : "Wird geprüft …")
                                          : "Nicht verfügbar";
        const std::string update = !stats_ ? unavailable :
            (stats_->update ? "Intern v" + std::to_string(*stats_->update) : "Keiner installiert");
        const std::string dlc = stats_ ? std::to_string(stats_->dlc) + " installiert" : unavailable;
        std::string cheats = loading ? unavailable : "Nicht bestätigt";
        std::string mods = unavailable;
        if (startStatus_) {
            if (startStatus_->liveCheats) cheats = std::to_string(*startStatus_->liveCheats) + " live aktiv";
            else if (startStatus_->startupCheats) cheats = std::to_string(*startStatus_->startupCheats) + " für den Start gespeichert";
            if (startStatus_->enabledMods)
                mods = *startStatus_->enabledMods ? std::to_string(*startStatus_->enabledMods) + " für den Spielstart" : "Keine aktiven zugeordnet";
        }
        const std::pair<const char*, std::string> info[]{
            {"Version", title && !title->version.empty() ? title->version : "Unbekannt"},
            {"Patch-Version", update}, {"DLC", dlc}, {"Cheats", cheats}, {"Mods", mods},
            {"Spielgröße", "Nicht verfügbar"}, {"Spielzeit", "Nicht verfügbar"},
            {"Zuletzt gespielt", "Nicht verfügbar"}, {"Title-ID", titleId()}
        };
        for (size_t i = 0; i < std::size(info); ++i) {
            if ((i == 3 || i == 4) && parentalPolicy_.isHidden(ProtectedArea::Cheats)) continue;
            const int y = 253 + static_cast<int>(i - (i > 4 && parentalPolicy_.isHidden(ProtectedArea::Cheats) ? 2 : 0)) * 27;
            ui_.label(info[i].first, x, y, 18, Muted, 185);
            ui_.label(info[i].second, x + 192, y, 18, White, 221);
        }
        constexpr const char* labels[]{"Starten", "Cheats", "Mods", "Updates", "Speicherdaten", "Spiel verwalten", "Dateien öffnen"};
        constexpr int icons[]{14, 9, 4, 12, 6, 15, 7};
        int detailSlot = 0;
        for (int i = 0; i < 7; ++i) {
            const auto action = i == 0 ? Action::Launch : (i == 6 ? Action::Files : Action::Manage);
            const int parameter = i == 6 ? 1 : i;
            if (hiddenAction(action, parameter)) continue;
            const SDL_Rect box{901 + shift, 96 + detailSlot++ * 64, 331, 57};
            const bool active = tileHighlight_[i] > 0.45f;
            ui_.panel(box, active);
            const auto id = library_->idAt(selected_);
            const bool cardOnly = i == 0 && library_->requiresGameCard(id);
            const bool missing = cardOnly && !gameCardReady(id);
            mark(cardOnly ? GameCardIcon : icons[i], box.x + 19, box.y + 18, active ? Cyan : InactiveIcon);
            ui_.label(cardOnly ? (missing ? "Spielkarte einlegen" : "Spielkarte starten") : labels[i],
                      box.x + 57, box.y + 14, 22, active ? Cyan : White, box.w - 69);
            if (detailMotion_.ready())
                add(box, i == 0 ? Action::Launch : (i == 6 ? Action::Files : Action::Manage), i + 1, 0, i == 6 ? 1 : i);
        }
        if (library_->count() > 0) {
            const SDL_Rect box{901 + shift, 96 + detailSlot * 64, 331, 57};
            const bool active = tileHighlight_.back() > 0.45f;
            const bool favorite = favorites_.contains(library_->idAt(selected_));
            ui_.panel(box, active, favorite);
            mark(StarIcon, box.x + 19, box.y + 18, active || favorite ? Cyan : InactiveIcon);
            ui_.label(favorite ? "Aus Favoriten entfernen" : "Zu Favoriten hinzufügen",
                      box.x + 57, box.y + 14, 18, active || favorite ? Cyan : White, box.w - 69);
            if (detailMotion_.ready()) add(box, Action::ToggleFavorite, FavoritesDetailRow, 0);
        }
        titleGallery();
    }

    size_t reportPageCount() const {
        return (report_.entries.size() + EntriesPerPage - 1) / EntriesPerPage;
    }

    void detailReport(const Title* title, int x) {
        const int inner = x + 24;
        ui_.label(management::title(section_), inner, 143, 34, White, 720);
        const bool mods = section_ == Section::Mods;
        if (title) ui_.label(title->name, inner, 191, 18, Muted, mods ? 340 : 720, Graphics::Content::Verbatim);
        if (mods && !reportPending_ && !worker_.busy()) {
            refButton({inner+360,177,174,40},"Online suchen",Action::ModOnline,0,1);
            refButton({inner+548,177,174,40},"SD-Import",Action::ModImport,0,2);
        }
        const bool uninstall = section_ == Section::Contents;
        ui_.label(management::unavailable(section_), inner, 219, 18, Cyan, 720);
        ui_.label(gameDataBusy_ && section_ == Section::Mods ? "Mod wird umgeschaltet …" :
                  (reportPending_ ? (slowGameRead() ? "Lesen dauert länger …" : "Wird gelesen …") : report_.message),
                  inner, 253, 18, White, 720);
        ui_.line(inner, 284, inner + 722, 284, {69, 160, 184, 120});
        const size_t first = reportPage_ * EntriesPerPage;
        const size_t end = std::min(first + EntriesPerPage, report_.entries.size());
        for (size_t index = first; index < end; ++index) {
            const int y = 294 + static_cast<int>(index - first) * 64;
            const auto& entry = report_.entries[index];
            const SDL_Rect box{inner, y, 722, 56};
            const int row = 2 + static_cast<int>(index - first);
            const bool removable = uninstall && report_.content && entry.installed &&
                management::removable(*entry.installed);
            const bool selectable = !reportPending_ && !gameDataBusy_ &&
                (removable || entry.save || (mods && (entry.mod || entry.package)));
            ui_.panel(box, selectable && focus(row, 0));
            ui_.label(entry.title, inner + 10, y + 2, 18, selectable && focus(row, 0) ? Cyan : White, 702);
            ui_.label(entry.detail, inner + 10, y + 28, 16, Muted, 702);
            if (selectable) {
                const auto action = removable ? Action::RemoveContentSelect :
                    (entry.save ? Action::SaveSelect : Action::ModOpen);
                add(box, action, row, 0, static_cast<int>(index));
            }
        }
        if (uninstall) {
            refButton({inner, 579, 177, 44}, "Zur Übersicht", Action::Overview, 1, 0);
            if (reportPageCount() > 1) {
                refButton({inner + 187, 579, 50, 44}, "‹", Action::Previous, 1, 1);
                refButton({inner + 244, 579, 50, 44}, "›", Action::Next, 1, 2);
                ui_.label(std::to_string(reportPage_ + 1) + " / " + std::to_string(reportPageCount()),
                          inner + 305, 592, 16, Muted, 96);
            }
            if (library_->requiresGameCard(library_->idAt(selected_)))
                refButton({inner + 405, 579, 317, 44}, "Aus Bibliothek entfernen", Action::ForgetGameCard, 1, 3);
            else if (report_.canRemoveGame && !reportPending_)
                refButton({inner + 405, 579, 317, 44}, "Ganzes Spiel deinstallieren", Action::RemoveGameSelect, 1, 3);
            return;
        }
        button({inner, 579, 214, 44}, "Zur Übersicht", Action::Overview, 1, 0);
        const size_t pages = reportPageCount();
        if (pages > 1) {
            button({inner + 226, 579, 152, 44}, "L  Vorherige", Action::Previous, 1, 1);
            button({inner + 390, 579, 144, 44}, "R  Nächste", Action::Next, 1, 2);
            ui_.label(std::to_string(reportPage_ + 1) + " / " + std::to_string(pages) +
                      (report_.limited ? " +" : ""), inner + 564, 591, 18, Muted, 154);
        } else if (report_.limited) {
            ui_.label("Liste begrenzt", inner + 515, 591, 18, Muted, 207);
        }
    }

    void changeReportPage(bool forward) {
        const auto pages = reportPageCount();
        if (pages <= 1) return;
        reportPage_ = (reportPage_ + (forward ? 1 : pages - 1)) % pages;
        if (interactiveReport() && row_ >= 2) {
            row_ = 1;
            column_ = forward ? 2 : 1;
        }
        controlCount_ = 0;
    }

    void openManagement(Section section) {
        section_ = section;
        if (section == Section::Overview) {
            statsTitle_ = 0;
            statsRequest_.reset();
            stats_.reset();
            startStatus_.reset();
        }
        ++reportRequest_;
        report_ = {};
        reportPage_ = 0;
        reportPending_ = section != Section::Overview;
        row_ = 1;
        column_ = 0;
    }

    void selectRemoval(int index) {
        if (page_ != Page::Detail || section_ != Section::Contents || overlay_ != Overlay::None ||
            reportPending_ || !report_.content || worker_.busy()) return;
        const auto id = library_->idAt(selected_);
        if (!id) return;
        if (native_home::suspendedTitle()) {
            notice("Beende zuerst das laufende Spiel.");
            return;
        }
        if (index < 0) {
            if (!report_.canRemoveGame) return;
            removal_ = management::RemovalRequest{id, {}};
            removalTitle_ = "Komplettes Spiel";
            removalDetail_ = "Basisspiel, Updates und DLC werden entfernt.";
        } else {
            if (static_cast<size_t>(index) >= report_.entries.size()) return;
            const auto& entry = report_.entries[index];
            if (!entry.installed || !management::removable(*entry.installed)) return;
            removal_ = management::RemovalRequest{id, entry.installed};
            removalTitle_ = entry.title;
            removalDetail_ = entry.detail;
        }
        showGlassDialog(Overlay::RemoveGameContent);
    }

    bool canForgetGameCard(u64 id, const GameCardSnapshot& card) {
        if (native_home::suspendedTitle() == id) {
            notice("Beende zuerst das laufende Spiel.");
            return false;
        }
        if (card.state == GameCardState::Unknown || card.state == GameCardState::Unreadable) {
            notice("Spielkartenstatus nicht verfügbar. Entnimm die Karte und versuche es erneut.");
            return false;
        }
        if (std::ranges::find(card.titles, id) != card.titles.end()) {
            notice("Entnimm die Spielkarte, bevor du den Eintrag entfernst.");
            return false;
        }
        return true;
    }

    void selectForgetGameCard() {
        if (page_ != Page::Detail || section_ != Section::Contents || overlay_ != Overlay::None) return;
        const auto id = library_->idAt(selected_);
        if (!library_->requiresGameCard(id) || !canForgetGameCard(id, readGameCard())) return;
        forgetCard_ = id;
        showGlassDialog(Overlay::RemoveGameContent);
    }

    void confirmForgetGameCard() {
        const auto id = forgetCard_;
        if (page_ != Page::Detail || section_ != Section::Contents ||
            id != library_->idAt(selected_) || !library_->requiresGameCard(id)) return;
        closeOverlay();
        auto card = readGameCard();
        if (!canForgetGameCard(id, card)) return;
        if (!game_card_library::forget(id)) {
            notice("Der Eintrag konnte nicht von der microSD entfernt werden.");
            return;
        }
        auto refreshed = std::make_unique<Library>(renderer_, card);
        observeGameCard(std::move(card));
        if (R_SUCCEEDED(refreshed->error())) library_ = std::move(refreshed);
        else libraryRefreshQueued_ = true;
        selected_ = std::clamp(selected_, 0, std::max(0, library_->count() - 1));
        goHome();
        controlCount_ = 0;
        coverHits_ = {};
        notice("Spielkarteneintrag entfernt.");
    }

    void confirmRemoval() {
        if (overlay_ == Overlay::RemoveGameContent && forgetCard_) {
            confirmForgetGameCard();
            return;
        }
        if (overlay_ != Overlay::RemoveGameContent || !removal_ || removalBusy_ || worker_.busy() ||
            page_ != Page::Detail || section_ != Section::Contents ||
            removal_->application != library_->idAt(selected_)) return;
        if (native_home::suspendedTitle()) {
            closeOverlay();
            notice("Beende zuerst das laufende Spiel.");
            return;
        }
        removalBusy_ = true;
        controlCount_ = 0;
        worker_.start(Section::Contents, removal_->application, {}, ++reportRequest_, {}, removal_);
    }

    void finishRemoval(const management::RemovalResult& result) {
        const auto request = *removal_;
        native_home::logLifecycle("game-removal-result", "title=%016llX whole=%u changed=%u rc=0x%08X",
            static_cast<unsigned long long>(request.application), static_cast<unsigned>(!request.content),
            static_cast<unsigned>(result.changed), result.result);
        removalBusy_ = false;
        closeOverlay();
        if (result.changed) {
            statsTitle_ = 0;
            stats_.reset();
            statsRequest_.reset();
            // NS may cache control data. Refresh cover and version at the same time.
            auto refreshed = std::make_unique<Library>(renderer_);
            if (R_SUCCEEDED(refreshed->error())) library_ = std::move(refreshed);
            int restored = -1;
            for (int i = 0; i < library_->count(); ++i) {
                if (library_->idAt(i) == request.application) { restored = i; break; }
            }
            if ((!request.content && R_SUCCEEDED(result.result)) || restored < 0) {
                selected_ = std::clamp(selected_, 0, std::max(0, library_->count() - 1));
                goHome();
            } else {
                selected_ = restored;
                openManagement(Section::Contents);
            }
        } else {
            openManagement(Section::Contents);
        }
        if (R_FAILED(result.result)) showActionFailure(result.message.c_str(), result.result);
        else notice(result.message);
    }

    void removalDialog() {
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 205});
        ui_.panel({235, 162, 810, 396});
        const bool forgetting = forgetCard_ != 0;
        ui_.label(forgetting ? "Spielkarte aus Bibliothek entfernen?" :
                  (removalBusy_ ? "Deinstallation läuft …" : removalTitle_ + " deinstallieren?"),
                  275, 196, 34, White, 730);
        const auto* title = library_->cached(selected_);
        if (title) ui_.label(title->name, 275, 258, 24, White, 730, Graphics::Content::Verbatim);
        ui_.wrappedLabel(forgetting ? "Beim nächsten Einlegen erscheint das Spiel erneut." : removalDetail_,
                         {275, 306, 730, 60}, 20, Muted);
        ui_.label(forgetting ? "Updates, DLC und Spielstände bleiben erhalten." : "Spielstände bleiben erhalten.",
                  275, 380, 20, White, 730);
        if (removalBusy_) return;
        refButton({275, 468, 350, 55}, "Abbrechen", Action::Cancel, 0, 0);
        refButton({653, 468, 352, 55}, forgetting ? "Eintrag entfernen" : "Deinstallieren", Action::RemoveConfirm, 0, 1);
    }

    void selectSave(int index) {
        if (page_ != Page::Detail || section_ != Section::Saves || overlay_ != Overlay::None ||
            reportPending_ || worker_.busy() || static_cast<size_t>(index) >= report_.entries.size() ||
            !report_.entries[index].save) return;
        saveEntry_ = static_cast<size_t>(index);
        restoreOperation_.reset();
        showGlassDialog(Overlay::SaveTools);
    }

    void startGameData(management::DataRequest request) {
        if (worker_.busy() || !request.application) return;
        if (native_home::suspendedTitle()) {
            notice("Beende zuerst das laufende Spiel.");
            return;
        }
        gameDataBusy_ = true;
        controlCount_ = 0;
        worker_.start(section_, request.application, {}, ++reportRequest_, {}, {}, std::move(request));
    }

    void cancelSaveRestore() {
        restoreOperation_.reset();
        row_ = column_ = 0;
        controlCount_ = 0;
    }

    void startSave(management::DataOperation operation) {
        if (overlay_ != Overlay::SaveTools || saveEntry_ >= report_.entries.size()) return;
        const auto& entry = report_.entries[saveEntry_];
        if (!entry.save) return;
        const bool restore = operation != management::DataOperation::Backup;
        const auto archive = !restore ? std::string{} :
            (operation == management::DataOperation::Restore ? entry.backups.manual : entry.backups.safety);
        if (restore && archive.empty()) return;
        startGameData({library_->idAt(selected_), operation, entry.save, {}, archive});
    }

    void toggleMod(int index) {
        if (page_ != Page::Detail || section_ != Section::Mods || overlay_ != Overlay::None ||
            reportPending_ || static_cast<size_t>(index) >= report_.entries.size()) return;
        const auto& entry = report_.entries[index];
        if (entry.mod)
            startGameData({library_->idAt(selected_), management::DataOperation::ToggleMod, {}, entry.mod, {}});
    }


    using ModOp = mod_manager::Operation;
    using ModState = mod_manager::State;

    mod_manager::Game currentModGame() const {
        const auto* game = library_->cached(selected_);
        return {library_->idAt(selected_), game ? game->name : "", game ? game->version : ""};
    }

    void startModTask(ModOp op, bool confirmed = false) {
        if (page_ != Page::Detail || section_ != Section::Mods || worker_.busy() || download_.busy()) return;
        if ((op == ModOp::Search || op == ModOp::Download) &&
            !onlineAllowed([this, op, confirmed] { startModTask(op, confirmed); })) return;
        const auto game = currentModGame();
        if (!game.title) return;
        modBusyWriting_ = op == ModOp::Install || op == ModOp::Toggle || op == ModOp::Remove ||
                          op == ModOp::Purge || op == ModOp::Restore;
        modRequest_ = ++reportRequest_;
        modConfirm_.reset();
        row_ = column_ = 0;
        worker_.start(Section::Mods, game.title, game.version, *modRequest_, {}, {}, {}, {},
            mod_manager::Request{op, game, modItem_.value_or(mod_manager::Item{}), modPlan_, confirmed});
    }

    void openModBrowser(ModOp operation) {
        if (page_ != Page::Detail || section_ != Section::Mods || overlay_ != Overlay::None ||
            worker_.busy() || download_.busy() || reportPending_) return;
        modBrowser_.clear();
        modBrowsePage_ = 0;
        modItem_.reset();
        modPlan_.reset();
        modLegacy_ = -1;
        modNotice_.clear();
        showGlassDialog(Overlay::ModManager);
        startModTask(operation);
    }

    void openModDetails(int index) {
        if (page_ != Page::Detail || section_ != Section::Mods || overlay_ != Overlay::None ||
            reportPending_ || index < 0 || static_cast<std::size_t>(index) >= report_.entries.size()) return;
        const auto& entry = report_.entries[index];
        if (!entry.mod && !entry.package) return;
        modBrowser_.clear();
        modPlan_.reset();
        modNotice_.clear();
        modLegacy_ = -1;
        if (entry.package) modItem_ = *entry.package;
        else {
            const auto game = currentModGame();
            char title[25]{};
            std::snprintf(title,sizeof(title),"%016llX",static_cast<unsigned long long>(game.title));
            modLegacy_ = index;
            mod_manager::Item item;
            item.name = entry.title;
            item.detail = "Manuell installiert · Umfang ist der gesamte angezeigte Datei- oder Ordnereintrag.";
            item.source = mod_manager::Source::Manual;
            item.path = std::string("sdmc:/atmosphere/contents/") + title + "/" + entry.title;
            const auto state = entry.mod->state;
            item.state = state == management::ModState::Enabled ? ModState::Enabled :
                         state == management::ModState::Disabled ? ModState::Disabled : ModState::Conflict;
            if (item.state == ModState::Disabled) item.path += ".nebulox-disabled";
            modItem_ = std::move(item);
        }
        showGlassDialog(Overlay::ModManager);
    }

    void completeModTask(mod_manager::Reply reply) {
        modRequest_.reset();
        modBusyWriting_ = false;
        modNotice_ = std::move(reply.message);
        if (reply.changed) {
            modItem_.reset();
            modPlan_.reset();
            modBrowser_.clear();
            openManagement(Section::Mods);
            row_ = column_ = 0;
        } else if (reply.plan) {
            modPlan_ = std::move(reply.plan);
        } else if (!reply.items.empty()) {
            modBrowser_ = std::move(reply.items);
            modBrowsePage_ = 0;
            modItem_.reset();
            row_ = 1;
            column_ = 0;
        }
    }

    void chooseModResult(int index) {
        if (modRequest_ || index < 0 || static_cast<std::size_t>(index) >= modBrowser_.size()) return;
        modItem_ = modBrowser_[index];
        modPlan_.reset();
        modNotice_.clear();
        row_ = column_ = 0;
    }

    void modBack() {
        if (modRequest_) { closeOverlay(); return; }
        if (modConfirm_) modConfirm_.reset();
        else if (modPlan_) modPlan_.reset();
        else if (modItem_ && !modBrowser_.empty()) modItem_.reset();
        else { closeOverlay(); return; }
        row_ = !modItem_ && !modBrowser_.empty() ? 1 : 0;
        column_ = 0;
    }

    void requestModChange(ModOp op) {
        if (worker_.busy() || modRequest_) return;
        if (op == ModOp::Install && (!modPlan_ || !modPlan_->conflict.empty())) return;
        if (op == ModOp::Toggle && modLegacy_ < 0 && modItem_ &&
            (modItem_->state == ModState::Enabled || !modItem_->experimental)) {
            startModTask(op);
        } else {
            modConfirm_ = op;
            row_ = column_ = 0;
        }
    }

    void confirmModChange() {
        if (!modConfirm_) return;
        if (modLegacy_ >= 0 && *modConfirm_ == ModOp::Toggle) {
            const int index = modLegacy_;
            closeOverlay();
            toggleMod(index);
            return;
        }
        startModTask(*modConfirm_,true);
    }

    void modFiles() {
        if (!modItem_ || modItem_->path.empty()) return;
        auto folder = modItem_->path;
        if (modLegacy_ >= 0 && (modItem_->name == "exefs.nsp" || modItem_->name == "romfs.bin"))
            folder.resize(folder.find_last_of('/'));
        openFileBrowser(std::move(folder));
    }

    static const char* modSource(mod_manager::Source source) {
        switch (source) {
            case mod_manager::Source::GameBanana: return "GameBanana";
            case mod_manager::Source::GitHub: return "GitHub";
            case mod_manager::Source::Manual: return "Manuell installiert";
            default: return "SD-Import";
        }
    }

    void drawModProgress() {
        using Phase = mod_manager::Phase;
        const auto& progress = worker_.modProgress();
        const auto phase = progress.phase.load(std::memory_order_relaxed);
        const char* status = "";
        switch (phase) {
            case Phase::Search: status = "Online-Mods werden gesucht …"; break;
            case Phase::Import: status = "SD-Import wird durchsucht …"; break;
            case Phase::FindFiles: status = "Download-Dateien werden gesucht …"; break;
            case Phase::Download: status = "Mod wird heruntergeladen …"; break;
            case Phase::SaveDownload: status = "Download wird auf der microSD gespeichert …"; break;
            case Phase::Inspect: status = "Mod-Paket wird geprüft …"; break;
            case Phase::Apply: status = "Mod-Änderung wird verarbeitet …"; break;
        }
        ui_.label(status,101,213,26,Cyan,1050);
        if (modItem_) ui_.label(modItem_->name,101,260,20,White,1050, Graphics::Content::Verbatim);

        constexpr SDL_Rect bar{101,317,1074,8};
        ui_.rect(bar,paletteDivider());
        if (phase == Phase::Download && modItem_ && modItem_->size) {
            const auto written = std::min(progress.downloaded.load(std::memory_order_relaxed), modItem_->size);
            const double fraction = static_cast<double>(written) / modItem_->size;
            ui_.rect({bar.x,bar.y,static_cast<int>(bar.w * fraction),bar.h},Cyan);
            ui_.label(std::to_string(static_cast<int>(fraction * 100)) + " %",101,345,18,Muted,1050);
        } else {
            constexpr int width = 156;
            const int tick = static_cast<int>(SDL_GetTicks() % 1800);
            const float cycle = 1.0f - std::abs(tick - 900) / 900.0f;
            const int x = bar.x + static_cast<int>((bar.w - width) * flow::smooth(cycle));
            ui_.rect({x,bar.y,width,bar.h},Cyan);
        }
    }

    void modManagerDialog() {
        ui_.rect({0,0,Width,Height},{0,5,12,220});
        ui_.panel({72,56,1136,609});
        ui_.label("Mod Manager",101,82,34,White,1050);
        if (const auto* game = library_->cached(selected_))
            ui_.label(game->name + (game->version.empty() ? "" : " · " + game->version),101,131,22,White,1050, Graphics::Content::Verbatim);
        ui_.line(101,171,1175,171,paletteDivider());
        if (modRequest_) {
            drawModProgress();
            if (!modBusyWriting_) refButton({101,586,204,49},"Abbrechen",Action::ModBack,0,0);
            return;
        }
        if (modConfirm_) {
            const auto operation = *modConfirm_;
            const char* title = operation == ModOp::Install ? "Mod installieren?" :
                operation == ModOp::Remove ? "Mod deinstallieren?" :
                operation == ModOp::Purge ? "Verwaltete Dateien endgültig löschen?" :
                operation == ModOp::Restore ? "Mod wiederherstellen?" : "Mod umschalten?";
            ui_.label(title,101,204,26,White,1050);
            if (modItem_) ui_.label(modItem_->name,101,250,22,Cyan,1050, Graphics::Content::Verbatim);
            std::string text;
            if (operation == ModOp::Install) text = modPlan_ && modPlan_->package.experimental
                ? "Experimentell. Die Installation legt das Paket deaktiviert ab. Aktivieren ist ein eigener Schritt."
                : "Dateien werden für den gewählten Titel geprüft und deaktiviert abgelegt.";
            else if (operation == ModOp::Purge) text = "Löscht den angezeigten, deinstallierten Paketordner. Der Installationsnachweis bleibt im Verlauf.";
            else if (operation == ModOp::Remove) text = "Entfernt die verwalteten Dateien aus dem aktiven Mod-Pfad. Die geprüfte Kopie bleibt zur Wiederherstellung erhalten.";
            else if (operation == ModOp::Toggle) text = modLegacy_ >= 0
                ? "Der gesamte angezeigte Datei- oder Ordnereintrag wird umgeschaltet. Die Änderung greift ab dem nächsten Spielstart."
                : "Experimentelle Aktivierung. Die Änderung greift ab dem nächsten Spielstart.";
            else text = "Stellt die gesicherte Installation im ausgeschalteten Zustand wieder her.";
            ui_.wrappedLabel(text,{101,301,1020,98},22,Muted);
            if (operation == ModOp::Install && modPlan_)
                ui_.wrappedLabel("Ziel beim Aktivieren  " + modPlan_->installTarget,{101,402,1020,85},16,Muted);
            else if (modItem_ && !modItem_->path.empty())
                ui_.wrappedLabel(modItem_->path,{101,402,1020,85},16,Muted, Graphics::Content::Verbatim);
            refButton({101,586,258,49},"Abbrechen",Action::ModBack,0,0);
            refButton({814,586,361,49},operation == ModOp::Purge ? "Endgültig löschen" : "Bestätigen",Action::ModConfirm,0,1);
            return;
        }

        if (modPlan_) {
            const auto& plan = *modPlan_;
            const auto& item = plan.package;
            const bool ips = item.kind == mod_package::Kind::Ips;
            const auto title = library_->idAt(selected_);
            char titleId[17]{};
            std::snprintf(titleId,sizeof(titleId),"%016llX",static_cast<unsigned long long>(title));
            ui_.label(item.modName.empty() ? item.name : item.modName,101,190,26,White,1050, Graphics::Content::Verbatim);
            ui_.label(std::string(modSource(item.source)) + (item.author.empty() ? "" : " · " + item.author) +
                      " · " + plan.archiveFormat + " · " + std::to_string(plan.archiveSize) + " Bytes",
                      101,225,18,Muted,1050);
            ui_.label(std::string(mod_package::name(*item.kind)) + " · " + std::to_string(plan.files.size()) +
                      " Dateien · Title-ID " + titleId + (plan.titleExplicit ? " (Archiv)" : " (Auswahl)"),
                      101,251,18,White,1050);
            ui_.label(ips ? "NSO-Build-ID geprüft · Laufzeit auf Switch offen" :
                      "Spielkompatibilität offen · experimentelle Installation",101,277,18,Cyan,1050);
            if (!plan.build.empty())
                ui_.label(std::string(ips ? "NSO-Build-ID " : "Ermittelte Spiel-Build-ID ") + plan.build,
                          101,301,16,Muted,1050);
            if (!plan.documentedVersion.empty())
                ui_.label("Anleitung nennt Spielversion " + plan.documentedVersion,
                          plan.build.empty() ? 101 : 800,301,16,Muted,374);
            ui_.wrappedLabel("Ziel beim Aktivieren  " + plan.installTarget,{101,331,1050,50},18,White);
            for (std::size_t i = 0; i < std::min<std::size_t>(4,plan.files.size()); ++i)
                ui_.label(plan.files[i].path,101,385+static_cast<int>(i)*23,16,Muted,1045, Graphics::Content::Verbatim);
            if (plan.files.size() > 4)
                ui_.label("Weitere Dateien " + std::to_string(plan.files.size()-4),101,478,16,Muted,1045);
            ui_.wrappedLabel(modNotice_,{101,513,1050,60},18,plan.conflict.empty() ? Muted : White);
            if (plan.conflict.empty())
                refButton({815,586,360,49},"Deaktiviert installieren",Action::ModChange,0,1,-1,static_cast<int>(ModOp::Install));
        } else if (modItem_) {
            const auto& item = *modItem_;
            ui_.label(item.name,101,204,26,White,1050, Graphics::Content::Verbatim);
            ui_.label(std::string(modSource(item.source)) + (item.author.empty() ? "" : " · " + item.author),101,251,18,Cyan,1050);
            ui_.wrappedLabel(item.detail,{101,281,1050,82},18,Muted);
            int y = 373;
            if (!item.path.empty()) {
                ui_.wrappedLabel(item.path,{101,y,1060,52},16,White, Graphics::Content::Verbatim);
                y += 55;
            }
            if (item.kind) { ui_.label(mod_package::name(*item.kind),101,y,16,White,275); }
            if (!item.build.empty()) ui_.label("Build-ID " + item.build,380,y,16,Muted,790);
            if (item.size && !item.kind) ui_.label(std::to_string(item.size) + " Bytes",101,y,16,Muted,790);
            if (!item.version.empty())
                ui_.label((item.managed ? "Spielversion " : "Mod-Version ") + item.version,101,y+23,16,Muted,1050);
            ui_.wrappedLabel(modNotice_,{101,474,1050,62},18,Muted);
            if (item.managed || modLegacy_ >= 0) {
                ui_.label("Änderungen greifen beim nächsten Spielstart.",101,544,18,Muted,1050);
                if (item.state == ModState::Disabled || item.state == ModState::Enabled)
                    refButton({379,586,254,49},item.state == ModState::Disabled ? "Aktivieren" : "Deaktivieren",
                              Action::ModChange,0,1,-1,static_cast<int>(ModOp::Toggle));
                if (item.managed && (item.state == ModState::Enabled || item.state == ModState::Disabled))
                    refButton({646,586,231,49},"Deinstallieren",Action::ModChange,0,2,-1,static_cast<int>(ModOp::Remove));
                if (item.managed && item.state == ModState::Removed) {
                    refButton({379,586,254,49},"Wiederherstellen",Action::ModChange,0,1,-1,static_cast<int>(ModOp::Restore));
                    refButton({646,586,245,49},"Endgültig löschen",Action::ModChange,0,2,-1,static_cast<int>(ModOp::Purge));
                }
            }
            if (item.managed || item.source == mod_manager::Source::Manual)
                refButton({909,586,266,49},"Dateien anzeigen",Action::ModFiles,0,3);
            else {
                const auto operation = item.source == mod_manager::Source::Sd ? ModOp::Inspect : ModOp::Download;
                const char* label = operation == ModOp::Inspect ? "Paket prüfen" : item.url.empty() ? "Dateien suchen" : "Herunterladen";
                refButton({815,586,360,49},label,Action::ModTask,0,1,-1,static_cast<int>(operation));
            }
        } else {
            ui_.wrappedLabel(modNotice_,{101,189,1055,52},18,Muted);
            constexpr std::size_t perPage = 6;
            const auto first = modBrowsePage_ * perPage;
            const auto end = std::min(first + perPage, modBrowser_.size());
            for (std::size_t i = first; i < end; ++i) {
                const auto& item = modBrowser_[i];
                const int row = static_cast<int>(i - first) + 1;
                const SDL_Rect box{101,244+(row-1)*53,1074,46};
                const bool active = focus(row,0);
                ui_.panel(box,active);
                ui_.label(item.name,115,box.y + 9,18,active ? Cyan : White,780, Graphics::Content::Verbatim);
                ui_.label(modSource(item.source),926,box.y + 12,16,Muted,222);
                add(box,Action::ModResult,row,0,static_cast<int>(i));
            }
            if (first) refButton({368,586,202,49},"Vorherige",Action::ModPage,7,1,-1,-1);
            if (end < modBrowser_.size()) refButton({586,586,202,49},"Nächste",Action::ModPage,7,2,-1,1);
        }
        refButton({101,586,204,49},"Zurück",Action::ModBack,!modItem_ && !modPlan_ && !modBrowser_.empty() ? 7 : 0,0);
    }

    #include "rc3_save_delete.inc"

    void saveToolsDialog() {
        if (saveDeletion_) { saveDeletionDialog(); return; }
        if (saveEntry_ >= report_.entries.size()) return;
        const auto& entry = report_.entries[saveEntry_];
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 205});
        ui_.panel({235, 157, 810, 400});
        ui_.label(restoreOperation_ ? "Spielstand wiederherstellen?" : "Spielstand sichern", 275, 183, 34, White, 730);
        if (const auto* title = library_->cached(selected_))
            ui_.label(title->name, 275, 239, 22, White, 730, Graphics::Content::Verbatim);
        ui_.label(entry.title + " · " + entry.detail, 275, 275, 18, Muted, 730);
        if (gameDataBusy_) {
            ui_.label(restoreOperation_ ? "Wiederherstellung läuft …" : "Backup wird erstellt …", 275, 376, 22, Cyan, 730);
            return;
        }
        if (restoreOperation_) {
            ui_.wrappedLabel("Der Spielstand dieses Profils wird ersetzt. Der aktuelle Stand wird vorher auf der microSD gesichert.",
                             {275, 331, 730, 80}, 20, Muted);
            refButton({275, 464, 350, 54}, "Abbrechen", Action::Cancel, 0, 0);
            refButton({653, 464, 352, 54}, "Wiederherstellen", Action::SaveRestoreConfirm, 0, 1);
            return;
        }
        refButton({275, 338, 352, 52}, "Backup erstellen", Action::SaveBackup, 0, 0);
        if (!entry.backups.manual.empty())
            refButton({653, 338, 352, 52}, "Letztes Backup wiederherstellen", Action::SaveRestore, 0, 1);
        if (!entry.backups.safety.empty())
            refButton({275, 404, 730, 52}, "Letzte Sicherheitskopie wiederherstellen", Action::SaveRestore, 1, 0, -1, 1);
        refButton({275, 472, 235, 46}, "Zurück", Action::Cancel, 2, 0);
        if (!parentalPolicy_.isHidden(ProtectedArea::DeleteSave))
            saveDeleteButton({653, 472, 352, 46}, "Speicherdaten löschen", Action::SaveDeleteOpen, 2, 1);
    }

    bool slowGameRead() const {
        return visibleReadRequest_ && SDL_GetTicks() - visibleReadSince_ >= 5000;
    }

    void trackGameRead() {
        std::optional<unsigned> pending;
        if (page_ == Page::Cheats || page_ == Page::Detail) {
            if (reportPending_) pending = reportRequest_;
            else if (page_ == Page::Detail && section_ == Section::Overview) pending = statsRequest_;
        }
        if (pending != visibleReadRequest_) {
            visibleReadRequest_ = pending;
            visibleReadSince_ = SDL_GetTicks();
        }
    }

    void pollManagement() {
        pumpStorage();
        if (auto done = worker_.poll()) {
            if (storageRequest_ == done->request) {
                completeStorage(*done);
                return;
            }
            if (done->modReply) {
                if (overlay_ == Overlay::ModManager && modRequest_ == done->request)
                    completeModTask(std::move(*done->modReply));
                return;
            }
            if (done->cheatWorkflow) {
                if (overlay_ == Overlay::CheatWorkflow && cheatWorkflowRequest_ == done->request)
                    completeCheatWorkflow(std::move(*done->cheatWorkflow));
                return;
            }
            if (gameDataBusy_ && done->request == reportRequest_) {
                gameDataBusy_ = false;
                if (overlay_ == Overlay::SaveTools) closeOverlay();
                if (!done->report.message.empty()) report_ = std::move(done->report);
                if (done->dataNotice) notice(*done->dataNotice);
                return;
            }
            if (removalBusy_ && removal_ && done->removal) {
                finishRemoval(*done->removal);
                return;
            }
            if (statsRequest_ && done->request == *statsRequest_) {
                native_home::logLifecycle("game-read-end", "request=%u", done->request);
                stats_ = done->report.content;
                startStatus_ = done->report.startStatus;
                statsRequest_.reset();
            } else if (reportPending_ && done->request == reportRequest_) {
                native_home::logLifecycle("game-read-end", "request=%u entries=%zu", done->request, done->report.entries.size());
                if (section_ == Section::Contents && done->report.content) {
                    statsTitle_ = library_->idAt(selected_);
                    stats_ = done->report.content;
                }
                report_ = std::move(done->report);
                reportPending_ = false;
                if (report_.cheatView) {
                    const auto& view = *report_.cheatView;
                    native_home::logLifecycle("cheat-check", "title=%016llX build=%s local=%zu status=%s",
                                              static_cast<unsigned long long>(view.title),
                                              view.build.empty() ? "-" : view.build.c_str(), view.entries.size(),
                                              view.message.c_str());
                }
                if (page_ == Page::Detail) {
                    const auto pages = reportPageCount();
                    reportPage_ = std::min(reportPage_, pages ? pages - 1 : 0);
                }
                if (!report_.cheatNotice.empty()) notice(report_.cheatNotice);
            }
        }
        if (!running_ || worker_.busy() || (page_ != Page::Cheats && !detailMotion_.ready())) return;
        const int game = page_ == Page::Cheats ? cheatGameIndex_ : selected_;
        const auto id = page_ == Page::Cheats ? cheatTitle_ : library_->idAt(game);
        if (reportPending_) {
            const auto* title = library_->cached(game);
            native_home::logLifecycle("game-read-begin", "title=%016llX section=%u request=%u",
                                      static_cast<unsigned long long>(id), static_cast<unsigned>(section_), reportRequest_);
            worker_.start(section_, id, title ? title->version : "", reportRequest_);
        } else if (page_ == Page::Detail && section_ == Section::Overview && statsTitle_ != id) {
            statsTitle_ = id;
            stats_.reset();
            startStatus_.reset();
            statsRequest_ = ++reportRequest_;
            native_home::logLifecycle("game-read-begin", "title=%016llX section=%u request=%u",
                                      static_cast<unsigned long long>(id), static_cast<unsigned>(section_), *statsRequest_);
            worker_.start(Section::Overview, id, {}, *statsRequest_);
        }
    }

    void openDetailOverview() {
        if (!previousViews_.empty() && previousViews_.back().page == Page::Detail &&
            previousViews_.back().section == Section::Overview) {
            restorePreviousView();
            return;
        }
        const auto index = std::find(ManagementSections.begin(), ManagementSections.end(), section_) -
                           ManagementSections.begin();
        openManagement(Section::Overview);
        row_ = 1 + static_cast<int>(index);
    }

    void clearProfiles() {
        for (auto& profile : profiles_) profile = {};
        profileCount_ = 0;
        profileTitle_ = 0;
    }

    bool loadProfiles(int minimumUsers = 2) {
        clearProfiles();
        if (R_FAILED(accountInitialize(AccountServiceType_System))) return false;
        std::array<AccountUid, ACC_USER_LIST_SIZE> ids{};
        s32 count = 0;
        const Result rc = accountListAllUsers(ids.data(), ids.size(), &count);
        if (R_SUCCEEDED(rc) && count >= minimumUsers && count <= static_cast<s32>(ids.size())) {
            std::vector<u8> jpeg;
            for (s32 i = 0; i < count; ++i) {
                AccountProfile profile{};
                if (!accountUidIsValid(&ids[i]) || R_FAILED(accountGetProfile(&profile, ids[i]))) break;
                AccountProfileBase data{};
                const Result readProfile = accountProfileGet(&profile, nullptr, &data);
                if (R_SUCCEEDED(readProfile)) {
                    auto& card = profiles_[profileCount_++];
                    card.id = ids[i];
                    card.name.assign(data.nickname, std::find(std::begin(data.nickname), std::end(data.nickname), '\0'));
                    if (card.name.empty()) card.name = "Profil " + std::to_string(i + 1);
                    u32 size = 0;
                    if (R_SUCCEEDED(accountProfileGetImageSize(&profile, &size)) && size && size <= 128 * 1024) {
                        jpeg.resize(size);
                        u32 loaded = 0;
                        if (R_SUCCEEDED(accountProfileLoadImage(&profile, jpeg.data(), jpeg.size(), &loaded)) &&
                            loaded && loaded <= jpeg.size()) {
                            if (auto* pixels = SDL_RWFromConstMem(jpeg.data(), static_cast<int>(loaded)))
                                card.avatar.reset(IMG_LoadTexture_RW(renderer_, pixels, 1));
                        }
                    }
                }
                accountProfileClose(&profile);
                if (R_FAILED(readProfile)) break;
            }
        }
        accountExit();
        if (R_SUCCEEDED(rc) && profileCount_ == count && count >= minimumUsers) return true;
        clearProfiles();
        return false;
    }

    void launchUpdateDialog() {
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 180});
        ui_.panel({250, 190, 780, 340});
        using Notice = native_home::GameLaunchNotice;
        const char* heading = "Spiel-Update erforderlich";
        const char* message = "Für dieses Spiel wird ein Software-Update benötigt. Bitte installiere eine passende Update-Version, bevor du das Spiel startest.";
        switch (launchNotice_) {
            case Notice::Failed:
                heading = "Spielstart fehlgeschlagen";
                message = "Der Systemdienst meldet einen fehlgeschlagenen Start. Prüfe Spieldaten und Updates. Das NEBULØX-Release enthält keine Sys-Patches.";
                break;
            case Notice::Unconfirmed:
                heading = "Spielstart nicht bestätigt";
                message = "NEBULØX ist ohne laufendes Spiel zum HOME zurückgekehrt. Prüfe Spieldaten und Updates. Das NEBULØX-Release enthält keine Sys-Patches.";
                break;
            case Notice::CheckUpdate:
                heading = "Spielstart blockiert";
                message = "Die Versionsprüfung hat den Spielstart verhindert. Bitte prüfe, ob ein erforderliches Software-Update fehlt.";
                break;
            case Notice::InsertCard:
                heading = "Spielkarte einlegen";
                message = "Bitte lege die passende Spielkarte ein und starte das Spiel erneut.";
                break;
            case Notice::CardReadError:
                heading = "Spielkarte konnte nicht gelesen werden.";
                message = "Prüfe die Spielkarte und versuche es erneut.";
                break;
            default: break;
        }
        ui_.label(heading, 290, 229, 34, White, 700);
        ui_.wrappedLabel(message, {290, 297, 700, 120}, 22, White);
        refButton({775, 446, 215, 52}, "Schließen", Action::Cancel, 0, 0);
    }

    void launchAfterRecording(std::function<void()> launch) {
        auto handoff = [this, target = std::move(launch)] {
            homeMusic_.stop();
            target();
        };
        if (!recorder_.busy()) {
            handoff();
            return;
        }
        recorder_.stop("before-game-handoff");
        native_home::logLifecycle("video-handoff", "state=waiting-for-recorder");
        pendingGameHandoff_ = std::move(handoff);
    }

    void cancelPendingGameHandoff() {
        pendingGameHandoff_ = {};
        native_home::logLifecycle("video-handoff", "state=launch-canceled");
    }

    void completeLaunch(native_home::GameLaunchResult launch, u64 title = 0) {
        const Result result = launch.code;
        launchNotice_ = native_home::gameLaunchNotice(launch);
        if (launchNotice_ != native_home::GameLaunchNotice::None) {
            native_home::logLifecycle("game-launch-notice", "title=%016llX notice=%u rc=0x%08X",
                                      static_cast<unsigned long long>(title), static_cast<unsigned>(launchNotice_), result);
            launchError_ = 0;
            showGlassDialog(Overlay::GameUpdateRequired);
            return;
        }
        launchError_ = result;
        launchErrorTime_ = SDL_GetTicks();
        if (R_SUCCEEDED(result)) {
            if (title) launch_feedback::remember(title);
            native_home::logMemory("application-handoff");
            running_ = false;
        }
    }

    void launchSelected() {
        if (selected_ < 0 || selected_ >= library_->count()) return;
        const u64 title = library_->idAt(selected_);
        const auto suspended = native_home::suspendedTitle();
        if (suspended && suspended != title) {
            notice("Schließe zuerst das pausierte Spiel im Schnellmenü.");
            return;
        }
        if (suspended) {
            launchAfterRecording([this] { completeLaunch({native_home::resumeGame()}); });
            return;
        }
        const auto* info = library_->cached(selected_);
        const bool needsCard = library_->requiresGameCard(title);
        if (info && info->localProfileSelection) {
            const auto version = native_home::checkGameVersion(title, needsCard);
            if (R_FAILED(version.code)) { completeLaunch(version, title); return; }
            if (loadProfiles()) {
                profileTitle_ = title;
                showGlassDialog(Overlay::Users);
                return;
            }
        }
        launchAfterRecording([this, title] {
            completeLaunch(native_home::launchGame(title, library_->requiresGameCard(title)), title);
        });
    }

    void launchProfile(int index) {
        if (overlay_ != Overlay::Users || index < 0 || index >= profileCount_) return;
        const auto id = profiles_[index].id;
        const auto title = profileTitle_;
        closeOverlay();
        launchAfterRecording([this, title, id] {
            completeLaunch(native_home::launchGame(title, id, library_->requiresGameCard(title)), title);
        });
    }

    void launchWithSystemProfiles() {
        if (overlay_ != Overlay::Users) return;
        const auto title = profileTitle_;
        closeOverlay();
        launchAfterRecording([this, title] {
            completeLaunch(native_home::launchGame(title, library_->requiresGameCard(title)), title);
        });
    }

    void infoLine(const std::string& label, const std::string& value, int x, int y, int width) {
        ui_.line(x, y + 43, x + width, y + 43, {61, 115, 142, 130});
        ui_.label(label, x, y, 22, Muted, 274);
        ui_.label(value, x + 287, y, 22, White, width - 287);
    }

    // App and SD views are populated from the mounted card on demand.
    void openApps() {
        if (!allowArea(ProtectedArea::Homebrew)) return;
        show(Page::Apps);
        if (!appsScanned_) {
            apps_ = premium::scanApps(appsAvailable_);
            appsScanned_ = true;
        }
        appNameFocus_.reset();
        appPage_ = 0;
        appIcons_.clear();
    }

    void appView() {
        viewTitle("Homebrew / Apps");
        constexpr size_t perPage = 10;
        constexpr int gridTop = 92;
        const size_t first = appPage_ * perPage;
        const size_t end = std::min(apps_.size(), first + perPage);
        bool loaded = false;
        bool focusedApp = false;
        for (size_t id = first; id < end; ++id) {
            const int spot = static_cast<int>(id - first);
            const int row = spot / 5 + 1;
            const int column = spot % 5;
            const int x = 42 + column * 241;
            const int y = gridTop + (row - 1) * 224;
            const auto& app = apps_[id];
            auto icon = std::find_if(appIcons_.begin(), appIcons_.end(), [id](const auto& entry) { return entry.first == id; });
            if (icon == appIcons_.end() && !loaded) {
                appIcons_.emplace_back(id, Texture(premium::appIcon(renderer_, app), SDL_DestroyTexture));
                icon = std::prev(appIcons_.end());
                loaded = true;
            }
            const SDL_Rect box{x, y, 219, 203};
            const bool active = overlay_ == Overlay::None && focus(row, column);
            ui_.panel(box, active);
            const SDL_Rect iconBox{x + 56, y + 24, 107, 107};
            if (icon != appIcons_.end() && icon->second) ui_.roundedImage(icon->second.get(), iconBox, 15);
            else {
                ui_.roundedRect(iconBox, {17, 30, 43, 213}, 15);
                mark(2, x + 99, y + 67, InactiveIcon);
            }
            const SDL_Rect nameBox{x + 10, y + 148, 199, 42};
            if (active) {
                focusedApp = true;
                const auto now = SDL_GetTicks();
                if (appNameFocus_ != id) {
                    appNameFocus_ = id;
                    appNameSince_ = now;
                }
                ui_.marquee(app.name, nameBox, 22, White, (now - appNameSince_) / 1000.0f);
            } else ui_.centered(app.name, nameBox, 22, White, Graphics::Content::Verbatim);
            add(box, Action::AppInfo, row, column, static_cast<int>(id));
        }
        if (!focusedApp) appNameFocus_.reset();
        if (apps_.empty()) {
            ui_.panel({42, gridTop, 1182, 415});
            ui_.label(appsAvailable_ ? "Keine Homebrew-Apps gefunden" : "SD-Ordner switch nicht lesbar",
                      78, gridTop + 120, 26, White, 1090);
        }
        if (appPage_ > 0) button({52, 536, 167, 42}, "Vorherige", Action::Scroll, 3, 0, -1);
        if (end < apps_.size()) button({232, 536, 167, 42}, "Nächste", Action::Scroll, 3, 1, 1);
        button({412, 536, 169, 42}, "Aktualisieren", Action::Reload, 3, 2);
        using homebrew_usb::State;
        const char* usbText = "USB-Dateizugriff wird gestartet …";
        switch (homebrewUsb_.state()) {
            case State::Idle: return;
            case State::Starting: break;
            case State::Available: usbText = "USB-Dateizugriff · Lesemodus"; break;
            case State::Stopping: usbText = "USB-Dateizugriff wird beendet …"; break;
            case State::Missing: usbText = "USB-Dateizugriff · Modul fehlt"; break;
            case State::Busy: usbText = "USB-Dateizugriff · sysHaze ist aktiv"; break;
            case State::Failed: usbText = "USB-Dateizugriff konnte nicht gestartet werden"; break;
        }
        ui_.label(usbText, 626, 548, 18, Muted, 574);
    }

    void appInfo() {
        const auto& app = apps_[appSelected_];
        ui_.panel({52, 130, 1176, 489});
        ui_.wrappedTitle(app.name, {80, 156, 1090, 136});
        ui_.label("Entwickler", 80, 310, 22, Muted, 274);
        ui_.wrappedLabel(app.author.empty() ? "Unbekannt" : app.author, {367, 310, 819, 46}, 22, White);
        infoLine("Version", app.version.empty() ? "Unbekannt" : app.version, 80, 365, 1106);
        ui_.wrappedLabel(app.path, {80, 425, 1090, 74}, 18, Muted, Graphics::Content::Verbatim);
        button({80, 518, 245, 57}, "Zur Bibliothek", Action::Apps, 1, 0);
        tile({340, 518, 286, 57}, "App starten", envHasNextLoad() ? "" : premium::Unavailable, Action::LaunchApp, 1, 1);
    }

    void refreshFiles() {
        galleryPreviewPath_.clear();
        filePage_ = 0;
        preview_.reset();
        videoDetails_.reset();
        files_ = page_ == Page::Gallery ? premium::scanAlbum(filesAvailable_)
                                       : premium::listFiles(filePath_, filesAvailable_);
    }

    void toggleVideo() {
        if (recorder_.recording()) {
            recorder_.stop("user");
            native_home::logLifecycle("video-stop", "reason=user");
            return;
        }
        if (recorder_.busy()) {
            notice("Video wird noch gespeichert.");
            return;
        }

        native_home::logLifecycle("video-start-begin");
        if (const char* error = recorder_.start(renderer_, SDL_GetTicks())) {
            native_home::logLifecycle("video-start-failed", "%s", error);
            notice(error);
            return;
        }
        native_home::logMemory("video-started");
        notice("HOME-Aufnahme läuft. Für einen Spielclip im Spiel die Capture-Taste halten.");
    }

    void pollVideo() {
        const auto saved = recorder_.poll();
        if (!saved) return;
        const auto name = saved->path.substr(saved->path.find_last_of('/') + 1);
        native_home::logLifecycle("video-finished",
            "saved=%u file=%s fps=%.2f avi_rate=%u/%u capture_span_ms=%u target_start=%u target_end=%u "
            "captured=%u encoded=%u missed_slots=%u backpressure=%u read_errors=%u fallback_reason=%u stop=%s error=%s",
            static_cast<unsigned>(saved->saved), name.c_str(), saved->actualFps(),
            saved->playbackRate.rate, saved->playbackRate.scale, saved->captureSpanMs, video::TargetFps,
            saved->finalTarget, saved->captured, saved->frames, saved->missedSlots, saved->backpressure,
            saved->readErrors, saved->fallbackReason, saved->stopReason, saved->workerError);
        native_home::logLifecycle("video-timing",
            "file=%s render_avg_ms=%.2f render_peak_us=%u read_avg_ms=%.2f read_peak_us=%u "
            "resize_avg_ms=%.2f jpeg_avg_ms=%.2f jpeg_peak_us=%u write_avg_ms=%.2f write_peak_us=%u "
            "finalize_ms=%.2f jpeg_bytes=%llu write_MiB_s=%.2f",
            name.c_str(), saved->render.averageMs(), saved->render.peakUs,
            saved->readback.averageMs(), saved->readback.peakUs, saved->resize.averageMs(),
            saved->encode.averageMs(), saved->encode.peakUs, saved->write.averageMs(), saved->write.peakUs,
            saved->finalize.averageMs(), static_cast<unsigned long long>(saved->bytes), saved->writeMiBps());
        if (!saved->saved) {
            notice(saved->path.empty() ? "Video konnte nicht gespeichert werden." : "Videodatei liegt als .avi.part auf der microSD.");
            return;
        }
        if (running_ && page_ == Page::Gallery && !titleAlbum_) refreshFiles();
        char rate[32]{};
        if (saved->frames > 1) std::snprintf(rate, sizeof(rate), "%.1f FPS · ", saved->actualFps());
        notice(std::string("HOME-Video gespeichert · ") + rate + name);
    }

    void openFileBrowser(std::string path, bool backgroundPicker = false) {
        if (!allowArea(ProtectedArea::Files)) return;
        show(Page::Files);
        choosingBackground_ = backgroundPicker;
        filePath_ = std::move(path);
        refreshFiles();
    }

    void fileView(bool gallery) {
        const bool recordings = gallery && !titleAlbum_;
        ui_.label(gallery ? (recordings ? "Screenshots & Videos" : "Screenshots") : "Dateimanager", 52, 119, 34, White, 700);
        ui_.label(gallery ? (titleAlbum_ ? screenshotPath() : "microSD / Aufnahmen") : filePath_, 52, 166, 18, Muted, 1160);
        ui_.panel({52, 199, 1176, 383});
        if (gallery && preview_) ui_.cover(preview_.get(), {774, 217, 430, 341});
        else if (recordings) {
            if (videoDetails_) {
                const auto& clip = files_[*videoDetails_];
                ui_.label("Videodatei", 774, 232, 22, White, 410);
                ui_.wrappedLabel(clip.path, {774, 271, 408, 101}, 18, Muted, Graphics::Content::Verbatim);
            }
            ui_.wrappedLabel("Spielclips bei kompatiblen Spielen speichern: Capture-Taste im Spiel halten.",
                             {774, 380, 420, 110}, 18, Muted);
        }
        if (!filesAvailable_ || files_.empty()) ui_.label(filesAvailable_ ? "Keine Einträge"
            : "Ordner in diesem Startkontext nicht verfügbar", 73, 222, 22, White, 1080);
        const size_t first = filePage_ * 6;
        const size_t end = std::min(first + 6, files_.size());
        for (size_t i = first; i < end; ++i) {
            const auto& item = files_[i];
            const int row = 1 + static_cast<int>(i - first);
            tile({72, 209 + (row - 1) * 60, gallery ? 670 : 1136, 54},
                 item.name, item.folder ? "Ordner" : (item.video ? "Video · " : "") + premium::storageSize(item.size),
                 Action::OpenFile, row, 0,
                 static_cast<int>(i));
        }
        if (!gallery && filePath_ != "sdmc:/") button({52, 600, 174, 44}, "Überordner", Action::Parent, 7, 0);
        if (filePage_) button({240, 600, 174, 44}, "Vorherige", Action::Scroll, 7, 1, -1);
        if (end < files_.size()) button({428, 600, 174, 44}, "Nächste", Action::Scroll, 7, 2, 1);
        if (recordings) {
            if (!recorder_.busy() || recorder_.recording())
                button({774, 600, 214, 44}, recorder_.recording() ? "HOME-Aufnahme aus" : "HOME aufnehmen", Action::Video, 7, 3);
        }
        if (!gallery) {
            if (choosingBackground_) {
                ui_.label("Kopieren, Löschen und Installieren · Noch nicht verfügbar", 620, 614, 18, Muted, 590);
            } else {
                ui_.wrappedLabel("Kopieren, Löschen und Installieren · Noch nicht verfügbar", {624, 602, 306, 43}, 16, Muted);
                refButton({941, 600, 267, 44}, "USB-Dateiübertragung", Action::UsbFileTransfer, 7, 3);
            }
        }
    }

    void openFile(int index) {
        if (index < 0 || index >= static_cast<int>(files_.size())) return;
        const auto& item = files_[index];
        if (item.folder && page_ == Page::Files) {
            rememberView();
            filePath_ = item.path;
            refreshFiles();
            row_ = 1;
            column_ = 0;
        } else if (page_ == Page::Gallery) {
            galleryPreviewPath_.clear();
            preview_.reset();
            videoDetails_.reset();
            if (item.video) videoDetails_ = static_cast<size_t>(index);
            else if (item.size <= 8 * 1024 * 1024) {
                preview_.reset(premium::localImage(renderer_, item.path));
                if (!preview_) notice("Bild konnte nicht geladen werden.");
            } else notice("Das Bild ist zu groß für die Vorschau.");
            if (videoDetails_ || preview_) galleryPreviewPath_ = item.path;
        } else if (choosingBackground_) {
            if (item.size > 8 * 1024 * 1024) { notice("Das Hintergrundbild ist zu groß."); return; }
            Texture result(premium::localImage(renderer_, item.path), SDL_DestroyTexture);
            if (!result) { notice("Wähle ein lesbares JPEG- oder PNG-Bild."); return; }
            customBackground_ = std::move(result);
            preferences_.backgroundPath = item.path;
            preferences_.customBackground = true;
            while (!previousViews_.empty() && previousViews_.back().page == Page::Files &&
                   previousViews_.back().backgroundPicker)
                previousViews_.pop_back();
            if (!previousViews_.empty() && previousViews_.back().page == Page::Design)
                restorePreviousView();
            else
                setPage(Page::Design);
            savePreferences();
        } else notice("Datei · " + premium::storageSize(item.size) + " · Lesemodus");
    }

    void openCheats() {
        if (!allowArea(ProtectedArea::Cheats)) return;
        if (library_->count() == 0) {
            notice("Wähle zuerst ein installiertes Spiel.");
            return;
        }
        const auto origin = page_ == Page::Detail ? Page::Detail : Page::Home;
        const bool fromGameDetails = page_ == Page::Detail && overlay_ == Overlay::None;
        if (page_ == Page::Cheats) {
            closeOverlay();
            return;
        }
        show(Page::Cheats);
        cheatReturn_ = origin;
        cheatGameIndex_ = selected_;
        if (!fromGameDetails) {
            const u64 paused = native_home::suspendedTitle();
            for (int i = 0; paused && i < library_->count(); ++i) {
                if (library_->idAt(i) != paused) continue;
                cheatGameIndex_ = i;
                break;
            }
        }
        cheatTitle_ = library_->idAt(cheatGameIndex_);
        cheatTab_ = 0;
        cheatQuery_.clear();
        chooseCheatTab(0);
    }

    void changeCheatGame(bool next) {
        const int count = library_->count();
        if (cheatReturn_ != Page::Home || count < 2) return;
        cheatGameIndex_ = (cheatGameIndex_ + (next ? 1 : count - 1)) % count;
        cheatTitle_ = library_->idAt(cheatGameIndex_);
        cheatQuery_.clear();
        chooseCheatTab(cheatTab_);
    }

    const shared_cheats::Entry* cheatState(int index) const {
        if ((cheatTab_ != 0 && cheatTab_ != 2) || !report_.cheatView || report_.cheatView->title != cheatTitle_ ||
            index < 0 || static_cast<size_t>(index) >= report_.cheatView->entries.size()) return nullptr;
        return &report_.cheatView->entries[index];
    }

    bool canApplyCheat(const shared_cheats::Entry* entry) const {
        return cheatTab_ == 0 && entry && entry->liveEnabled.has_value() && report_.cheatView->settingsWritable &&
               !worker_.busy() && !reportPending_;
    }

    void applySelectedCheat() {
        const auto* entry = cheatState(cheatEntry_);
        if (!canApplyCheat(entry)) return;
        const auto process = report_.cheatView->process;
        reportPending_ = true;
        worker_.start(Section::Cheats, cheatTitle_, {}, ++reportRequest_,
                      shared_cheats::Change{cheatTitle_, process, *entry, !*entry->liveEnabled});
    }

    void chooseCheatTab(int tab) {
        restoredCheatFocus_.reset();
        cheatTab_ = tab;
        openManagement(tab == 1 ? Section::Mods : (tab == 3 ? Section::Overview : Section::Cheats));
        column_ = tab;
        cheatPage_ = 0;
        cheatEntry_ = -1;
    }

    std::vector<int> filteredCheats() const {
        std::vector<int> filtered;
        auto lower = [](std::string value) {
            for (auto& c : value) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            return value;
        };
        const auto query = lower(cheatQuery_);
        for (size_t i = 0; i < report_.entries.size(); ++i)
            if (query.empty() || lower(report_.entries[i].title).find(query) != std::string::npos)
                filtered.push_back(static_cast<int>(i));
        return filtered;
    }

    void cheatsView() {
        viewTitle("Cheat Manager");
        const auto* title = library_->cached(cheatGameIndex_);
        if (title && title->cover) ui_.roundedImage(title->cover, {42, 81, 106, 106}, 12);
        if (title) {
            ui_.label(title->name, 170, 99, 26, White, 570, Graphics::Content::Verbatim);
            if (!title->publisher.empty()) ui_.label(title->publisher, 170, 139, 18, Muted, 570, Graphics::Content::Verbatim);
        }
        char tid[24]{};
        std::snprintf(tid, sizeof(tid), "%016llX", static_cast<unsigned long long>(cheatTitle_));
        ui_.label(std::string("Title-ID  ") + tid, 170, 169, 16, Muted, 574);

        const bool cheats = cheatTab_ == 0;
        const bool codes = cheatTab_ == 2;
        const auto* liveView = report_.cheatView && report_.cheatView->title == cheatTitle_
            ? &*report_.cheatView : nullptr;
        const bool verified = liveView && !liveView->build.empty();
        if (cheats || codes) {
            ui_.panel({765, 81, 465, 108});
            const bool fromLoader = verified && liveView->buildFromLoader;
            ui_.label(fromLoader ? "Build-ID (Loader)" : "Build-ID", 784, 98, 18, White, 170);
            ui_.label(verified ? liveView->build : "Unbestätigt", 968, 98, 18, verified && !fromLoader ? Cyan : Muted, 238);
            ui_.line(784, 134, 1212, 134, paletteDivider());
            ui_.label("Live-Zugriff", 784, 144, 18, White, 170);
            const bool live = cheats && liveView && liveView->settingsWritable &&
                std::ranges::any_of(liveView->entries, [](const auto& entry) { return entry.liveEnabled.has_value(); });
            ui_.label(reportPending_ ? "Wird geprüft …" : (live ? "Für geladene Cheats" : "Lesemodus"),
                      968, 144, 18, live ? Cyan : Muted, 238);
        }

        constexpr const char* tabs[]{"Cheats", "Mods", "Codes", "Favoriten"};
        for (int i = 0; i < 4; ++i)
            refButton({42 + 165 * i, 205, 152, 48}, tabs[i], Action::CheatTab, 1, i, -1, i, cheatTab_ == i);
        if (cheatReturn_ == Page::Home && library_->count() > 1)
            ui_.label("L / R  Spiel wählen", 520, 168, 16, Muted, 232);
        if (cheats) {
            refButton({713, 205, 247, 48}, "Online suchen", Action::CheatOnline, 1, 4);
            refButton({972, 205, 258, 48}, "SD-Import", Action::CheatSd, 1, 5);
        }
        ui_.panel({42, 271, 602, 385});
        ui_.panel({662, 271, 568, 385});
        if (cheatTab_ == 3) {
            ui_.label("Favoriten sind in diesem Stand noch nicht verfügbar.", 70, 300, 18, Muted, 545);
            return;
        }

        button({56, 283, 574, 41}, cheatQuery_.empty() ? "Einträge suchen …" : cheatQuery_, Action::Search, 2, 0);
        const auto rows = filteredCheats();
        if (!reportPending_) cheatPage_ = std::min(cheatPage_, rows.empty() ? 0 : (rows.size() - 1) / 7);
        const size_t first = cheatPage_ * 7;
        const size_t end = std::min(rows.size(), first + 7);
        if (cheats && overlay_ == Overlay::None && column_ == 0 && row_ >= 3) {
            const auto focused = first + static_cast<size_t>(row_ - 3);
            if (focused < end) cheatEntry_ = rows[focused];
        }
        if (rows.empty()) {
            std::string_view empty = "Keine lokalen Einträge für diesen Titel.";
            if (reportPending_) empty = slowGameRead() ? "Lesen dauert länger …" : "Wird gelesen …";
            else if (liveView && report_.entries.empty() && liveView->emptyMessage) empty = liveView->emptyMessage;
            else if (!cheats && !codes && report_.entries.empty()) empty = report_.message;
            else if (!liveView && report_.entries.empty() && !report_.message.empty()) empty = report_.message;
            else if (!cheatQuery_.empty()) empty = "Keine Treffer";
            ui_.wrappedLabel(std::string(empty), {70, 350, 550, 100}, 18, Muted);
        }
        for (size_t i = first; i < end; ++i) {
            const int index = rows[i];
            const int row = 3 + static_cast<int>(i - first);
            const SDL_Rect box{55, 332 + (row - 3) * 39, 576, 36};
            const bool active = focus(row, 0) || cheatEntry_ == index;
            ui_.panel(box, active);
            if (cheats) {
                const int top = box.y + 10;
                ui_.roundedRect({71, top, 16, 16}, active ? Cyan : InactiveIcon, 4);
                ui_.roundedRect({72, top + 1, 14, 14}, {11, 23, 40, 255}, 3);
                if (const auto* state = cheatState(index); state && state->liveEnabled.value_or(false))
                    ui_.roundedRect({75, top + 4, 8, 8}, Cyan, 2);
            }
            const int inset = cheats ? 47 : 15;
            ui_.label(report_.entries[index].title, box.x + inset, box.y + 3, 18, White, box.w - inset - 11, Graphics::Content::Verbatim);
            add(box, Action::CheatEntry, row, 0, index);
        }
        if (cheatPage_) button({56, 612, 156, 36}, "Vorherige", Action::Scroll, 10, 0, -1);
        if (end < rows.size()) button({222, 612, 143, 36}, "Nächste", Action::Scroll, 10, 1, 1);
        if (cheats && cheatEntry_ < 0 && first < end) cheatEntry_ = rows[first];
        const bool valid = cheatEntry_ >= 0 && cheatEntry_ < static_cast<int>(report_.entries.size());
        if (valid) ui_.wrappedTitle(report_.entries[cheatEntry_].title, {688, 292, 515, 75});
        else ui_.label("Eintrag auswählen", 688, 298, 26, White, 512);
        const auto* state = cheatState(cheatEntry_);
        if (cheats) {
            if (valid) ui_.label(report_.entries[cheatEntry_].detail, 688, 373, 18, Cyan, 510);
            if (state) {
                const char* liveStatus = state->liveEnabled ? (*state->liveEnabled ? "Live · EIN" : "Live · AUS")
                    : verified && liveView->process ? "Live · Code nicht eindeutig geladen" : "Live · Lesemodus";
                const char* savedStatus = state->savedEnabled
                    ? (*state->savedEnabled ? "Gespeichert · EIN" : "Gespeichert · AUS") : "Gespeichert · kein Eintrag";
                ui_.label(liveStatus, 688, 414, 18, Muted, 510);
                ui_.label(savedStatus, 688, 440, 18, Muted, 510);
                ui_.label(state->source, 688, 467, 18, Muted, 510);
                if (state->startupWritable)
                    ui_.label(state->startupEnabled ? (*state->startupEnabled ? "Start · EIN" : "Start · AUS")
                                                    : "Start · Atmosphère-Standard", 688, 494, 18, Cyan, 510);
            }
            if (canApplyCheat(state))
                refButton({688, 523, 515, 48}, *state->liveEnabled ? "Cheat ausschalten" : "Cheat einschalten", Action::ApplyCheat, 11, 1);
            else if (state && state->startupWritable && !reportPending_)
                refButton({688, 523, 515, 48}, state->startupEnabled.value_or(false) ? "Beim Start ausschalten" : "Beim Start einschalten",
                          Action::CheatStartup, 11, 1);
            else if (state && liveView && canInstallCheat(*liveView, *state))
                refButton({688, 523, 515, 48}, liveView->installedTxt ? "Atmosphère-TXT ergänzen" : "Atmosphère-TXT erstellen",
                          Action::CheatInstall, 11, 1);
            else ui_.wrappedLabel(reportPending_
                                  ? (slowGameRead() ? "Cheat-Prüfung dauert länger …" : "Cheat-Status wird geprüft …")
                                  : report_.message, {688, state ? 496 : 475, 515, state ? 79 : 93}, 18, Muted);
        } else if (codes && state) {
            ui_.label("Profil  " + state->build, 688, 372, 18, Cyan, 515);
            std::string_view code(state->code);
            int y = 407;
            for (; !code.empty() && y < 545; y += 22) {
                const auto lineEnd = code.find('\n');
                ui_.label(std::string(code.substr(0, lineEnd)), 688, y, 16, White, 515);
                code.remove_prefix(lineEnd == std::string_view::npos ? code.size() : lineEnd + 1);
            }
            if (!code.empty()) ui_.label("…", 688, 547, 16, Muted, 515);
        } else if (valid) {
            ui_.wrappedLabel(report_.entries[cheatEntry_].detail, {688, 382, 515, 144}, 18, Muted);
        } else if (codes) {
            ui_.wrappedLabel(reportPending_ ? "Lokale Profile werden gelesen …" : report_.message,
                             {688, 475, 515, 93}, 18, Muted);
        }
        if (!reportPending_) {
            const bool canDisableAll = cheats && liveView && !worker_.busy() &&
                (liveView->liveEnabledCount.value_or(0) > 0 || (liveView->installReady && liveView->installedTxt));
            refButton({688, 584, canDisableAll ? 205 : 515, 46}, "Erneut prüfen", Action::RefreshCheats, 12, 1);
            if (canDisableAll)
                refButton({905, 584, 298, 46}, "Alle Cheats deaktivieren", Action::CheatDisableAll, 12, 2);
        }
    }


    using CheatOp = shared_cheats::Operation;
    static constexpr std::size_t CheatPreviewPageSize = 7;

    void startCheatWorkflow(shared_cheats::Workflow request) {
        cheatWorkflowRequest_ = ++reportRequest_;
        cheatWorkflowWriting_ = request.confirmed;
        cheatWorkflowOp_ = request.operation;
        cheatWorkflowMessage_.clear();
        worker_.start(Section::Cheats, cheatTitle_, {}, *cheatWorkflowRequest_, {}, {}, {}, std::move(request));
    }

    void disableAllCheats() {
        if (page_ != Page::Cheats || cheatTab_ != 0 || worker_.busy() || reportPending_ ||
            !report_.cheatView || report_.cheatView->title != cheatTitle_) return;
        const auto& view = *report_.cheatView;
        if (!view.liveEnabledCount.value_or(0) && !(view.installReady && view.installedTxt)) return;
        cheatWorkflow_ = {};
        cheatWorkflow_.operation = CheatOp::DisableAll;
        cheatWorkflow_.title = cheatTitle_;
        cheatWorkflow_.process = view.process;
        cheatWorkflow_.build = view.build;
        cheatWorkflow_.confirmed = true;
        showGlassDialog(Overlay::CheatWorkflow);
        startCheatWorkflow(cheatWorkflow_);
    }

    void openCheatPreview(CheatOp op) {
        if (page_ != Page::Cheats || !cheatTitle_) return;
        if (reportPending_ || worker_.busy()) {
            notice("Prüfung läuft noch. Bitte versuche es gleich erneut.");
            return;
        }
        if (op == CheatOp::Online) {
            if (download_.busy()) {
                notice("Ein anderer Download läuft. Bitte danach erneut suchen.");
                return;
            }
            if (!onlineAllowed([this, op] { openCheatPreview(op); })) return;
        }
        cheatWorkflow_ = {};
        cheatWorkflow_.operation = op;
        cheatWorkflow_.title = cheatTitle_;
        cheatMarked_.clear();
        cheatPreviewPage_ = cheatPreviewEntry_ = cheatPreviewCodePage_ = 0;
        showGlassDialog(Overlay::CheatWorkflow);
        startCheatWorkflow(cheatWorkflow_);
    }

    void completeCheatWorkflow(shared_cheats::WorkflowResult result) {
        const bool wrote = cheatWorkflowWriting_;
        cheatWorkflowRequest_.reset();
        cheatWorkflowWriting_ = false;
        cheatWorkflowMessage_ = std::move(result.message);
        native_home::logLifecycle("cheat-workflow", "title=%016llX operation=%u write=%d ok=%d",
                                  static_cast<unsigned long long>(cheatTitle_),
                                  static_cast<unsigned>(cheatWorkflowOp_), wrote, result.success);
        if (wrote) {
            if (result.success || cheatWorkflow_.operation == CheatOp::DisableAll) {
                cheatWorkflow_.candidates.clear();
                cheatMarked_.clear();
                reportPending_ = true;
                ++reportRequest_;
                row_ = column_ = 0;
            }
        } else if (result.success) {
            cheatWorkflow_ = std::move(result.preview);
            cheatMarked_.assign(cheatWorkflow_.candidates.size(), false);
        }
    }

    void focusCheatPreview(std::size_t index) {
        if (cheatPreviewEntry_ != index) cheatPreviewCodePage_ = 0;
        cheatPreviewEntry_ = index;
    }

    void markCheatPreview(int index) {
        if (index < 0 || static_cast<std::size_t>(index) >= cheatMarked_.size()) return;
        const auto i = static_cast<std::size_t>(index);
        focusCheatPreview(i);
        const auto& candidate = cheatWorkflow_.candidates[i];
        if (!candidate.duplicate && !candidate.conflict) cheatMarked_[i] = !cheatMarked_[i];
    }

    void selectAllCheats() {
        if (cheatWorkflowRequest_ || cheatMarked_.size() != cheatWorkflow_.candidates.size()) return;
        const bool clear = std::ranges::any_of(cheatMarked_, [](bool marked) { return marked; }) &&
            std::ranges::count(cheatMarked_, true) == std::ranges::count_if(cheatWorkflow_.candidates,
                [](const auto& candidate) { return !candidate.duplicate && !candidate.conflict; });
        for (std::size_t i = 0; i < cheatMarked_.size(); ++i) {
            const auto& candidate = cheatWorkflow_.candidates[i];
            cheatMarked_[i] = !clear && !candidate.duplicate && !candidate.conflict;
        }
    }

    bool canPrepareCheatInstall(const shared_cheats::View& view) const {
        return view.installReady || (view.installCloseProcess && native_home::suspendedTitle() == view.title);
    }

    bool canInstallCheat(const shared_cheats::View& view, const shared_cheats::Entry& entry) const {
        return !reportPending_ && !worker_.busy() && canPrepareCheatInstall(view) &&
            entry.build == view.build && entry.source == "Datenbank" && !entry.liveEnabled;
    }

    void prepareOnlineCheatInstallation() {
        if (cheatWorkflowRequest_ || cheatWorkflow_.operation != CheatOp::Online ||
            !report_.cheatView || report_.cheatView->title != cheatTitle_ ||
            report_.cheatView->build != cheatWorkflow_.build) return;
        const auto selected = std::ranges::count(cheatMarked_, true);
        if (selected == 0) return;
        const auto& view = *report_.cheatView;
        if (!canPrepareCheatInstall(view) ||
            (cheatWorkflow_.process && cheatWorkflow_.process != view.installCloseProcess)) {
            cheatWorkflowMessage_ = "Build oder Zielordner der Atmosphère-TXT konnte nicht bestätigt werden. Bitte erneut prüfen.";
            return;
        }
        if (selected > 127) {
            cheatWorkflowMessage_ = "Eine Build-TXT kann bis zu 127 Cheats enthalten. Auswahl verkleinern oder in der Datenbank speichern.";
            return;
        }
        cheatWorkflow_.operation = CheatOp::Install;
        cheatWorkflow_.process = view.installCloseProcess;
        cheatWorkflow_.mergeExisting = view.installedTxt;
        describeCheatInstall();
        row_ = 7;
        column_ = 3;
    }

    void openCheatCommit(CheatOp op) {
        if (page_ != Page::Cheats || !cheatTitle_ || worker_.busy() || reportPending_ || cheatTab_ != 0) return;
        const auto* entry = cheatState(cheatEntry_);
        if (!entry) return;
        const auto& view = *report_.cheatView;
        if ((op == CheatOp::Startup && !entry->startupWritable) ||
            (op == CheatOp::Install && !canInstallCheat(view, *entry))) return;
        cheatWorkflowMessage_.clear();
        cheatMarked_.clear();
        cheatWorkflow_ = {};
        cheatWorkflow_.operation = op;
        cheatWorkflow_.title = cheatTitle_;
        cheatWorkflow_.build = entry->build;
        if (op == CheatOp::Install) cheatWorkflow_.process = view.installCloseProcess;
        cheatWorkflow_.mergeExisting = view.installedTxt;
        cheatPreviewEntry_ = 0;
        if (op == CheatOp::Install) {
            for (const auto& saved : view.entries) {
                if (saved.build != view.build || saved.source != "Datenbank") continue;
                if (&saved == entry) cheatPreviewEntry_ = cheatWorkflow_.candidates.size();
                cheatWorkflow_.candidates.push_back({saved, false});
                cheatMarked_.push_back(&saved == entry);
            }
            cheatPreviewPage_ = cheatPreviewEntry_ / CheatPreviewPageSize;
            cheatPreviewCodePage_ = 0;
            describeCheatInstall();
        } else {
            cheatWorkflow_.candidates.push_back({*entry, false});
            cheatWorkflow_.enabled = !entry->startupEnabled.value_or(false);
        }
        showGlassDialog(Overlay::CheatWorkflow);
        if (op == CheatOp::Install) row_ = static_cast<int>(cheatPreviewEntry_ % CheatPreviewPageSize);
    }

    void describeCheatInstall() {
        if (cheatWorkflow_.process)
            cheatWorkflowMessage_ = "Speichere zuerst deinen Spielstand. Beim Bestätigen wird das pausierte Spiel geschlossen und die TXT installiert.";
        else
            cheatWorkflowMessage_ = cheatWorkflow_.mergeExisting
                ? "Die vorhandene TXT wird gesichert. Neue Cheats starten ausgeschaltet."
                : "Auswahl installieren. Neue Cheats starten ausgeschaltet.";
    }

    void finishCheatInstallClose(Result result) {
        auto request = std::move(*pendingCheatInstall_);
        pendingCheatInstall_.reset();
        if (overlay_ != Overlay::CheatWorkflow || page_ != Page::Cheats ||
            request.title != cheatTitle_ || areaNeedsPin(ProtectedArea::Cheats)) return;
        if (R_SUCCEEDED(result) && !worker_.busy() && !native_home::suspendedTitle()) {
            startCheatWorkflow(std::move(request));
        } else {
            const auto code = static_cast<unsigned>(result);
            char detail[20]{};
            std::snprintf(detail, sizeof(detail), " (0x%08X)", code);
            cheatWorkflowMessage_ = "Schließen oder Installationsfreigabe fehlgeschlagen." + std::string(detail);
        }
    }

    void commitCheatWorkflow() {
        if (overlay_ != Overlay::CheatWorkflow || worker_.busy() || pendingCheatInstall_ ||
            cheatWorkflow_.title != cheatTitle_) return;
        auto request = cheatWorkflow_;
        if (request.operation == CheatOp::Online || request.operation == CheatOp::InspectSd ||
            request.operation == CheatOp::Install) {
            if (request.operation != CheatOp::Install) request.operation = CheatOp::Save;
            request.candidates.clear();
            for (std::size_t i = 0; i < cheatMarked_.size(); ++i)
                if (cheatMarked_[i]) request.candidates.push_back(cheatWorkflow_.candidates[i]);
        }
        if (request.candidates.empty()) return;
        request.confirmed = true;
        if (request.operation == CheatOp::Install && request.process && native_home::suspendedTitle()) {
            if (native_home::suspendedTitle() != request.title) {
                cheatWorkflowMessage_ = "Ein anderes Spiel ist pausiert. Die TXT-Installation wurde gestoppt.";
                return;
            }
            const auto result = native_home::requestCloseGame();
            if (R_FAILED(result)) {
                showActionFailure("Spiel schließen", result);
                return;
            }
            pendingCheatInstall_ = std::move(request);
            controlCount_ = 0;
            return;
        }
        startCheatWorkflow(std::move(request));
    }

    void cheatWorkflowDialog() {
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 220});
        ui_.panel({72, 56, 1136, 609});
        const auto op = cheatWorkflow_.operation;
        const auto* title = library_->cached(cheatGameIndex_);
        const char* heading = op == CheatOp::Online ? "Online-Cheats" : op == CheatOp::InspectSd ? "SD-Cheats importieren" :
                              op == CheatOp::DisableAll ? "Alle Cheats deaktivieren" :
                              op == CheatOp::Install ? (cheatWorkflow_.mergeExisting ? "Atmosphère-TXT ergänzen" : "Atmosphère-TXT erstellen")
                                                      : "Startzustand speichern";
        ui_.label(heading, 101, 82, 34, White, 1070);
        if (title) ui_.label(title->name, 101, 130, 22, White, 1074, Graphics::Content::Verbatim);
        ui_.line(101, 171, 1175, 171, paletteDivider());
        if (pendingCheatInstall_) {
            ui_.label("Spiel wird geschlossen …", 101, 204, 22, Muted, 1050);
            refButton({101, 586, 290, 50}, "TXT-Installation abbrechen", Action::Cancel, 0, 0);
            return;
        }
        if (cheatWorkflowRequest_) {
            ui_.label(cheatWorkflowWriting_ ? "Wird gespeichert und geprüft …" : "Quellen werden geprüft …",
                      101, 204, 22, Muted, 1050);
            if (!cheatWorkflowWriting_) refButton({101, 586, 204, 50}, "Abbrechen", Action::Cancel, 0, 0);
            return;
        }
        const auto& candidates = cheatWorkflow_.candidates;
        if (op == CheatOp::DisableAll) {
            ui_.wrappedLabel(cheatWorkflowMessage_, {101, 204, 1050, 150}, 22, White);
            refButton({101, 586, 204, 50}, "Zurück", Action::Cancel, 0, 0);
            return;
        }
        if (op == CheatOp::Startup) {
            if (!candidates.empty()) {
                const auto& entry = candidates.front().entry;
                ui_.label(entry.name, 101, 203, 28, White, 1050, Graphics::Content::Verbatim);
                ui_.label("Build-ID " + entry.build, 101, 255, 20, Cyan, 1050);
                const std::string explanation = "Startzustand für diesen Code auf " +
                    std::string(cheatWorkflow_.enabled ? "EIN" : "AUS") +
                    " setzen? Die Einstellung greift beim nächsten Spielstart.";
                ui_.wrappedLabel(explanation, {101, 302, 1040, 130}, 22, Muted);
                ui_.wrappedLabel(cheatWorkflowMessage_, {101, 447, 1040, 101}, 19, White);
                refButton({815, 586, 360, 50}, "Startzustand speichern",
                          Action::CheatCommit, 0, 1);
            } else ui_.wrappedLabel(cheatWorkflowMessage_, {101, 204, 1050, 150}, 22, White);
            refButton({101, 586, 204, 50}, candidates.empty() ? "Zurück" : "Abbrechen", Action::Cancel, 0, 0);
            return;
        }

        ui_.wrappedLabel(cheatWorkflowMessage_, {101, 184, 1068, 52}, 18, Muted);
        if (candidates.empty()) {
            if (op == CheatOp::InspectSd)
                ui_.wrappedLabel("SD-Eingang: NEBULOX/cheats/inbox/<Title-ID>/<Build-ID>.txt "
                                 "oder ein Breeze-Archiv im Eingangsordner.", {101, 252, 1020, 100}, 20, Muted);
            refButton({101, 586, 204, 50}, "Zurück", Action::Cancel, 0, 0);
            return;
        }
        const auto first = cheatPreviewPage_ * CheatPreviewPageSize;
        const auto end = std::min(first + CheatPreviewPageSize, candidates.size());
        for (std::size_t i = first; i < end; ++i) {
            const auto& candidate = candidates[i];
            const int row = static_cast<int>(i - first);
            const SDL_Rect rowBox{101, 235 + row * 44, 510, 40};
            const bool focused = focus(row, 0);
            const bool marked = cheatMarked_[i];
            ui_.panel(rowBox, focused, marked);
            const auto state = candidate.conflict ? "Namenskonflikt" : candidate.duplicate ? "Vorhanden" :
                               marked ? "Ausgewählt" : "";
            ui_.label(candidate.entry.name, rowBox.x + 14, rowBox.y + 8, 18, focused ? Cyan : White,
                      state[0] ? rowBox.w - 156 : rowBox.w - 28, Graphics::Content::Verbatim);
            if (state[0]) ui_.centered(state, {rowBox.x + rowBox.w - 138, rowBox.y, 126, rowBox.h},
                                       16, marked ? Cyan : Muted);
            add(rowBox, Action::CheatPreviewEntry, row, 0, static_cast<int>(i));
        }
        ui_.panel({629, 235, 546, 308});
        const auto& candidate = candidates[cheatPreviewEntry_];
        ui_.label(candidate.entry.source, 649, 250, 18, Cyan, 501);
        ui_.label("Build-ID " + candidate.entry.build, 649, 278, 16, Muted, 501);
        ui_.label(candidate.entry.name, 649, 304, 22, White, 501, Graphics::Content::Verbatim);
        std::string_view code(candidate.entry.code);
        constexpr unsigned linesPerPage = 6;
        auto advance = [&code](std::size_t newline) {
            code.remove_prefix(newline == std::string_view::npos ? code.size() : newline + 1);
        };
        for (std::size_t i = 0; i < cheatPreviewCodePage_ * linesPerPage && !code.empty(); ++i)
            advance(code.find('\n'));
        for (unsigned line = 0; line < linesPerPage && !code.empty(); ++line) {
            const auto newline = code.find('\n');
            ui_.label(std::string(code.substr(0, newline)), 649, 340 + 23 * line, 16, White, 505);
            advance(newline);
        }
        if (cheatPreviewCodePage_) refButton({649, 496, 160, 34}, "Code zurück", Action::CheatCodePage, 6, 1, -1, -1);
        if (!code.empty()) refButton({995, 496, 160, 34}, "Code weiter", Action::CheatCodePage, 6, 2, -1, 1);
        if (first) refButton({318, 586, 138, 50}, "Vorherige", Action::CheatPreviewPage, 7, 1, -1, -1);
        if (end < candidates.size()) refButton({470, 586, 138, 50}, "Nächste", Action::CheatPreviewPage, 7, 2, -1, 1);
        refButton({101, 586, 204, 50}, "Zurück", Action::Cancel, 7, 0);
        ui_.label(std::to_string(first + 1) + "–" + std::to_string(end) + " von " +
                  std::to_string(candidates.size()), 631, 602, 16, Muted, 169);
        const auto selected = std::ranges::count(cheatMarked_, true);
        if (op == CheatOp::Online || op == CheatOp::Install) {
            const auto eligible = std::ranges::count_if(candidates, [](const auto& item) {
                return !item.duplicate && !item.conflict;
            });
            if (eligible)
                refButton({101, 544, 510, 36}, selected == eligible ? "Auswahl aufheben" : "Alle auswählbaren markieren",
                          Action::CheatSelectAll, 8, 0);
            if (op == CheatOp::Online && selected)
                refButton({815, 544, 360, 36}, "Installation vorbereiten", Action::CheatInstallOnline, 8, 1);
        }
        if (selected) {
            const auto label = op == CheatOp::Install && cheatWorkflow_.process && native_home::suspendedTitle()
                ? std::string("Spiel schließen und installieren")
                : std::to_string(selected) + (op == CheatOp::Install
                    ? (cheatWorkflow_.mergeExisting ? " an TXT anhängen" : " in neuer TXT installieren")
                    : " in Datenbank speichern");
            refButton({815, 586, 360, 50}, label.c_str(), Action::CheatCommit, 7, 3);
        }
    }

    void cheatSearch() {
        SwkbdConfig keyboard{};
        if (R_FAILED(swkbdCreate(&keyboard, 0))) { notice("Tastatur nicht verfügbar."); return; }
        swkbdConfigMakePresetDefault(&keyboard);
        swkbdConfigSetGuideText(&keyboard, ui_.localized("Cheats suchen…").c_str());
        swkbdConfigSetInitialText(&keyboard, cheatQuery_.c_str());
        char query[96]{};
        const Result result = swkbdShow(&keyboard, query, sizeof(query));
        swkbdClose(&keyboard);
        if (R_SUCCEEDED(result)) { cheatQuery_ = query; cheatPage_ = 0; cheatEntry_ = -1; }
    }

    void sidebar(std::span<const char* const> names, int selected, SDL_Rect bounds, std::span<const int> icons) {
        ui_.panel(bounds);
        const int step = names.size() > 8 ? (bounds.h - 20) / static_cast<int>(names.size()) : 67;
        int slot = 0;
        for (size_t i = 0; i < names.size(); ++i) {
            const auto action = page_ == Page::System && i >= GamingStatisticsTool && i <= RescueModeTool
                ? Action::ExpansionTool : Action::Pane;
            if (hiddenAction(action, static_cast<int>(i))) continue;
            const SDL_Rect item{bounds.x + 13, bounds.y + 12 + slot++ * step, bounds.w - 26, step - 10};
            refButton(item, names[i], action, static_cast<int>(i) + 1, 0,
                      icons[i], static_cast<int>(i), selected == static_cast<int>(i));
        }
    }

    void networkView(int x) {
        using network_settings::Connection;
        const auto& state = networkState_;
        const char* connection = "Nicht verfügbar";
        switch (state.connection) {
            case Connection::Unknown: break;
            case Connection::Disconnected: connection = "Nicht verbunden"; break;
            case Connection::Connecting: connection = "Verbindet …"; break;
            case Connection::Wifi: connection = "WLAN verbunden"; break;
            case Connection::Ethernet: connection = "LAN verbunden"; break;
        }
        if (state.connection != Connection::Wifi && state.connection != Connection::Ethernet && !state.ipv4.empty())
            connection = "IPv4 vorhanden · Systemtest offen";
        else if (state.connection == Connection::Wifi && state.ipv4.empty())
            connection = "WLAN · keine IPv4 gemeldet";
        const auto wifiEnabled = state.wifiEnabled;
        infoLine("WLAN", wifiEnabled ? (*wifiEnabled ? "Ein" : "Aus") : premium::Unavailable, x, 165, 798);
        infoLine("Verbindung", connection, x, 230, 798);
        infoLine("WLAN-Name", state.ssid.empty() ? premium::Unavailable : state.ssid, x, 295, 798);
        infoLine("IPv4-Adresse", state.ipv4.empty() ? premium::Unavailable : state.ipv4, x, 360, 798);
        if (state.canSetWifi && wifiEnabled)
            refButton({x, 443, 352, 56}, *wifiEnabled ? "WLAN ausschalten" : "WLAN einschalten",
                      Action::WifiToggle, 4, 1);
        refButton({x + 367, 443, 430, 56}, "WLAN-Netzwerke", Action::WifiProfiles, 4, 2);
        const char* hint = "WLAN-Netzwerke suchen und gespeicherte Profile verbinden.";
        if (state.canSetWifi && wifiEnabled && !*wifiEnabled) hint = "Schalte WLAN ein, um nach Netzwerken zu suchen.";
        else if (!state.ipv4.empty() && state.connection != Connection::Wifi && state.connection != Connection::Ethernet)
            hint = "IPv4 ist vorhanden. DNS separat im Network Shield prüfen.";
        else if (!state.canSetWifi) hint = "Der WLAN-Schalter ist in diesem Systemkontext nicht verfügbar.";
        ui_.wrappedLabel(hint, {x, 512, 798, 28}, 18, Muted);
        refButton({x, 560, 798, 54}, "Network Shield", Action::ShieldOpen, 5, 1);
    }

    bool networkSettingsOpen() const {
        return page_ == Page::Design && settingsPane_ == 3 && overlay_ == Overlay::None;
    }

    #include "network_shield_panel.inc"
    #include "wifi_autoconnect_panel.inc"
    #include "wifi_scan_panel.inc"

    void updateNetworkSettings() {
        pollShield();
        updateWifiConnection();
        pollWifiScan();
        if (!networkSettingsOpen()) {
            networkSampleReady_ = false;
            return;
        }
        const auto now = SDL_GetTicks();
        if (networkSampleReady_ && now - networkSampleTime_ < 2000) return;
        networkState_ = network_settings::read();
        networkSampleReady_ = true;
        networkSampleTime_ = now;
    }

    void toggleWifi() {
        if (shieldWriting()) { notice("WLAN ist während der Hosts-Änderung gesperrt."); return; }
        if (shieldMode_ == ShieldMode::Offline) {
            if (!allowArea(ProtectedArea::Shield)) return;
            openShield();
            shieldCommand(11);
            return;
        }
        if (!networkSettingsOpen() || !networkState_.wifiEnabled) return;
        invalidateShield();
        const bool enabled = !*networkState_.wifiEnabled;
        if (!enabled) stopWifiConnection();
        const auto result = network_settings::setWifiEnabled(enabled);
        wifiLifecycleChanged();
        if (R_FAILED(result)) showActionFailure("WLAN umschalten", result);
    }

    void reloadWifiProfiles() {
        wifiProfilesResult_ = network_settings::savedWifiProfiles(wifiProfiles_);
        rebuildWifiRows();
    }

    static constexpr int WifiProfilesPerPage = 5;

    int wifiLastProfilePage() const {
        return wifiRows_.empty() ? 0 : (static_cast<int>(wifiRows_.size()) - 1) / WifiProfilesPerPage;
    }

    void showWifiProfiles() {
        if (!networkSettingsOpen()) return;
        wifiProfilePage_ = 0;
        wifiProfileStatus_.clear();
        showGlassDialog(Overlay::WifiProfiles);
        startWifiScan();
        if (R_SUCCEEDED(wifiProfilesResult_) && wifiProfiles_.empty())
            wifiProfileStatus_ = "Erstes WLAN: Nintendo → Manuelle Einrichtung → Speichern → Zurück.";
        row_ = wifiRows_.empty() ? 6 : 0;
        column_ = 1;
    }

    void connectWifiProfile(int index) {
        if (shieldMode_ == ShieldMode::Offline || shieldWriting()) {
            notice("WLAN kann im Offline-Modus oder während der Hosts-Änderung nicht umgeschaltet werden.");
            return;
        }
        if (overlay_ != Overlay::WifiProfiles || index < 0 || static_cast<size_t>(index) >= wifiProfiles_.size())
            return;
        const auto& profile = wifiProfiles_[index];
        if (profile.connected && !wifiConnectStart_ &&
            (networkState_.connection == network_settings::Connection::Wifi ||
             wifiConnection_.matchesActive(profile.id, networkState_.ipv4))) {
            wifiProfileStatus_ = "Mit " + profile.name + " verbunden.";
            rememberWifiProfile(profile.id);
            return;
        }
        if (networkState_.wifiEnabled == false) {
            wifiProfileStatus_ = "Schalte WLAN zuerst in den Netzwerkeinstellungen ein.";
            return;
        }
        stopWifiConnection();
        wifiAutoAttempt_ = SDL_GetTicks();
        const auto rc = wifiConnection_.start(profile.id);
        if (R_FAILED(rc)) {
            wifiProfileStatus_ = "Verbindung konnte nicht gestartet werden.";
            showActionFailure("WLAN-Verbindung", rc);
            return;
        }
        wifiManualTarget_ = profile.id;
        wifiConnectStart_ = wifiConnectPoll_ = SDL_GetTicks();
        wifiProfileStatus_ = "Verbindet mit " + profile.name + " …";
    }

    void logWifiResult(const char* phase, Result result, const network_settings::State& state) {
        native_home::logLifecycle(phase, "rc=0x%08X nifm=0x%08X status=%u ip_rc=0x%08X ipv4=%u ip_mode=%s", result,
            state.statusResult.value_or(0xFFFFFFFF), state.nifmStatus.value_or(0xFFFFFFFF),
            state.ipv4Result.value_or(0xFFFFFFFF), static_cast<unsigned>(!state.ipv4.empty()),
            !state.automaticIpv4 ? "unknown" : *state.automaticIpv4 ? "dhcp" : "static");
    }

    void pollWifiProfile() {
        if (!wifiConnectStart_) return;
        const Uint32 now = SDL_GetTicks();
        if (now - wifiConnectPoll_ < 350) return;
        wifiConnectPoll_ = now;
        bool connected = false;
        const auto rc = wifiConnection_.poll(connected);
        const bool expired = now - *wifiConnectStart_ >= 15'000;
        if (!connected && !expired && R_SUCCEEDED(rc)) return;
        wifiConnectStart_.reset();
        const auto manual = wifiManualTarget_;
        wifiManualTarget_.reset();
        networkState_ = network_settings::read();
        connected = connected && !networkState_.ipv4.empty();
        const auto phase = manual ? (expired && !connected ? "wifi-profile-timeout" : "wifi-profile-result") :
                                   (expired && !connected ? "wifi-auto-timeout" : "wifi-auto-result");
        logWifiResult(phase, rc, networkState_);
        if (connected) {
            invalidateShield();
            if (manual) rememberWifiProfile(*manual);
            wifiProfileStatus_ = networkState_.connection == network_settings::Connection::Wifi ?
                "WLAN verbunden." : "WLAN verbunden · IPv4 verfügbar. Internetzugriff wird beim Abruf geprüft.";
        } else {
            wifiConnection_.stop();
            wifiAutoAttempt_ = now;
            if (manual) {
                wifiProfileStatus_ = !networkState_.ipv4.empty() ? "IPv4 vorhanden · Systemtest offen." :
                                     expired ? "Zeitüberschreitung beim Verbinden." : "WLAN-Verbindung fehlgeschlagen.";
                if (R_FAILED(rc)) showActionFailure("WLAN-Verbindung", rc);
            }
        }
        if (overlay_ == Overlay::WifiProfiles) reloadWifiProfiles();
        networkSampleReady_ = metricsReady_ = false;
    }

    void wifiProfilesDialog() {
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 180});
        ui_.panel({170, 72, 940, 578});
        ui_.label("WLAN-Netzwerke", 204, 103, 34, White, 872);
        ui_.label(wifiScanStatus_.empty() ? "Gespeicherte und gefundene WLANs" : wifiScanStatus_,
                  204, 156, 18, Muted, 760);
        if (wifiLastProfilePage() > 0)
            ui_.label(std::to_string(wifiProfilePage_ + 1) + " / " + std::to_string(wifiLastProfilePage() + 1),
                      982, 156, 20, Muted, 90);
        if (wifiRows_.empty() && !wifiScanStart_)
            ui_.label(R_FAILED(wifiProfilesResult_) ? "WLAN-Profile sind derzeit nicht verfügbar." :
                      "Keine gespeicherten WLAN-Verbindungen.", 204, 233, 21, Muted, 872);
        const int start = wifiProfilePage_ * WifiProfilesPerPage;
        for (int i = 0; i < WifiProfilesPerPage && start + i < static_cast<int>(wifiRows_.size()); ++i)
            drawWifiRow(wifiRows_[static_cast<size_t>(start + i)], i, start + i);
        if (!wifiProfileStatus_.empty()) ui_.label(wifiProfileStatus_, 204, 493, 18, Muted, 872);
        if (wifiLastProfilePage() > 0) {
            if (wifiProfilePage_ > 0)
                refButton({204, 526, 82, 40}, "‹", Action::WifiProfilePage, 5, 0, -1, -1);
            if (wifiProfilePage_ < wifiLastProfilePage())
                refButton({293, 526, 82, 40}, "›", Action::WifiProfilePage, 5, 1, -1, 1);
        }
        refButton({204, 582, 179, 45}, "Zurück", Action::Cancel, 6, 0);
        refButton({397, 582, 242, 45}, "Erneut suchen", Action::WifiProfileRefresh, 6, 1);
        refButton({653, 582, 423, 45}, "WLAN einrichten · Nintendo", Action::WifiSetup, 6, 2);
    }

    void openWifiSetup() {
        if (shieldMode_ == ShieldMode::Offline || shieldWriting()) {
            notice("WLAN kann im Offline-Modus oder während der Hosts-Änderung nicht umgeschaltet werden.");
            return;
        }
        if (overlay_ != Overlay::WifiProfiles) return;
        networkState_ = network_settings::read();
        if (networkState_.canSetWifi && networkState_.wifiEnabled && !*networkState_.wifiEnabled) {
            notice("Schalte WLAN ein, um Netze zu suchen.");
            return;
        }
        std::vector<network_settings::Profile> before;
        const auto profilesBefore = network_settings::savedWifiProfiles(before);
        stopWifiScan();
        stopWifiConnection();
        wifiProfileStatus_.clear();
        finishDashboardRecording();
        native_home::logLifecycle("wifi-setup-begin");
        invalidateShield();
        const auto result = network_settings::openWifiSetup();
        networkState_ = network_settings::read();
        logWifiResult("wifi-setup-result", result, networkState_);
        if (!networkState_.ipv4.empty() && networkState_.connection != network_settings::Connection::Wifi &&
            networkState_.connection != network_settings::Connection::Ethernet)
            wifiProfileStatus_ = "IPv4 vorhanden · Systemtest offen.";
        wifiLifecycleChanged();
        returnFromWifiSetup(before, R_SUCCEEDED(result) && R_SUCCEEDED(profilesBefore));
        native_home::logLifecycle("wifi-setup-profiles", "before_rc=0x%08X after_rc=0x%08X before=%u after=%u new_profile=%u",
            profilesBefore, wifiProfilesResult_, static_cast<unsigned>(before.size()),
            static_cast<unsigned>(wifiProfiles_.size()), static_cast<unsigned>(wifiSetupTarget_.has_value()));
        if (R_FAILED(result))
            showActionFailure("Nintendo-WLAN-Dialog öffnen", result);
    }

    void track(SDL_Rect box, std::optional<float> value) {
        if (themes_.active().character()) {
            ui_.characterProgress(box, value.value_or(0.0f));
            return;
        }
        ui_.roundedRect(box, {41, 59, 77, 193});
        if (value) ui_.roundedRect({box.x, box.y, static_cast<int>(box.w * std::clamp(*value, 0.0f, 1.0f)), box.h}, {72, 171, 186, 235});
    }

    void refreshMissionCenter() {
        missionStatus_ = mission_control::inspectModule();
        missionArchiveFound_ = support_install::missionArchivePresent(support_links::MissionArchive);
        if (missionStatus_.installation != mission_control::Installation::Release0161 || !missionStatus_.startupFlag)
            missionRestartRequired_ = false;
        missionConfig_ = mission_control::readConfig(mission_control::ConfigPath);
        missionDraft_ = missionConfig_.values;
        missionLoaded_ = true;
    }

    bool missionConfigEditable() const {
        return missionStatus_.installation == mission_control::Installation::Release0161 &&
               missionConfig_.state != mission_control::ConfigState::Unreadable;
    }

    void missionStatusView(int x) {
        using mission_control::Installation;
        const char* module = "Datei nicht lesbar";
        switch (missionStatus_.installation) {
            case Installation::Absent: module = "Nicht installiert"; break;
            case Installation::Release0161:
                module = missionRestartRequired_ ? "Installiert · Neustart erforderlich" :
                    missionStatus_.pid ? "MissionControl aktiv" : "Dateien installiert · Prozess unbestätigt";
                break;
            case Installation::Other: module = "Vorhanden · Version nicht erkannt"; break;
            case Installation::Unreadable: break;
        }
        infoLine("MissionControl", module, x, 177, 747);
        infoLine("Autostart-Datei", missionStatus_.startupFlag ? "Vorhanden" : "Nicht gefunden", x, 236, 747);
        std::string process = missionStatus_.pid ? "Erkannt · PID " + std::to_string(missionStatus_.pid) : "Nicht bestätigt";
        if (missionStatus_.processResult) {
            char code[16]{};
            std::snprintf(code, sizeof(code), " (0x%08X)", missionStatus_.processResult);
            process += code;
        }
        infoLine("Systemprozess", process, x, 295, 747);
        infoLine("Installationsarchiv", missionArchiveFound_ ? "Installationsdatei gefunden" : "Nicht gefunden", x, 350, 747);
        refButton({x, 410, 320, 52}, "Controller öffnen", Action::PairController, 2, 1, 1);
        refButton({x + 333, 410, 318, 52}, "SD-Status neu einlesen", Action::MissionRefresh, 2, 2);
        infoLine("Aktuelle Eingabe", padIsConnected(&pad_) ? "Verbunden" : "Nicht verbunden", x, 482, 747);
        infoLine("Analog-Navigation", preferences_.analog ? "An" : "Aus", x, 539, 747);
        ui_.wrappedLabel("Release 0.16.1 · Atmosphère ab 1.12.2", {x, 593, 464, 52}, 16, Muted);
        refButton({x + 500, 584, 247, 52}, "GitHub & Hilfe", Action::SupportHelp, 9, 1, -1,
                  static_cast<int>(support_links::Topic::Mission));
    }

    void missionSettingsView(int x) {
        using mission_control::Options;
        using mission_control::ValueKind;
        constexpr int perPage = 5;
        const int begin = missionPage_ * perPage;
        const int end = std::min(begin + perPage, static_cast<int>(Options.size()));
        const bool editable = missionConfigEditable();
        for (int index = begin; index < end; ++index) {
            const auto& option = Options[index];
            const auto& data = missionDraft_[index];
            const auto value = !mission_control::validValue(option, data) ? "Ungültiger Wert" :
                option.kind == ValueKind::Toggle ? (data.front() == 't' || data.front() == 'T' ? "Ein" : "Aus") :
                data.empty() ? "Systemstandard" : data;
            const SDL_Rect item{x, 166 + (index - begin) * 61, 747, 53};
            const int row = 2 + index - begin;
            const bool active = editable && focus(row, 1);
            ui_.panel(item, active);
            ui_.label(option.label, item.x + 12, item.y + 15, 18, active ? Cyan : White, 449);
            ui_.label(value, item.x + 476, item.y + 15, 16, Muted, 257);
            if (editable) add(item, Action::MissionEdit, row, 1, index);
        }
        if (missionPage_ > 0) refButton({x, 476, 220, 46}, "Vorherige", Action::MissionPage, 8, 1, -1, -1);
        if (end < static_cast<int>(Options.size()))
            refButton({x + 232, 476, 220, 46}, "Nächste", Action::MissionPage, 8, 2, -1, 1);
        if (editable && missionDraft_ != missionConfig_.values)
            refButton({x + 464, 476, 283, 46}, "Änderungen speichern", Action::MissionSave, 8, 3);
        const char* status = "MissionControl liest die Einstellungen beim Neustart.";
        if (!editable) status = missionConfig_.state == mission_control::ConfigState::Unreadable
            ? "Die Konfigurationsdatei ist nicht lesbar." : "Bearbeitung für das erkannte Original-Release 0.16.1 verfügbar.";
        else if (missionSaved_) status = "Gespeichert · Neustart erforderlich.";
        ui_.wrappedLabel(status, {x, 543, 747, 38}, 18, Muted);
        ui_.label("Ein neuer Adaptername oder eine neue Adresse kann eine erneute Kopplung erfordern.", x, 579, 16, Muted, 747);
    }

    void controllerModels(int x) {
        struct Group { const char* label; const char* first; const char* second; };
        constexpr Group groups[]{
            {"Nintendo", "Wii-Fernbedienung, Wii U Pro", "Wii Balance Board (experimentell)"},
            {"Sony", "DualShock 3, DualShock 4", "DualSense, DualSense Edge"},
            {"Microsoft", "Xbox One S/X (Bluetooth Classic)", "Xbox Elite Wireless Series 2"},
            {"8BitDo", "SN30 Pro Xbox Cloud, ZERO", "Ultimate 2.4G Wireless"},
            {"GameSir", "G3s, G4s, G7 Pro", "T1s, T2a"},
            {"SteelSeries", "Free, Nimbus", "Stratus Duo, Stratus XL"},
            {"PowerA und Hori", "Moga Hero, Moga Pro, Moga Pro 2", "Hori Onyx"},
            {"Razer und Mad Catz", "Raiju Tournament, Ultimate, Serval", "C.T.R.L.R, L.Y.N.X 3"},
            {"Weitere Modelle", "Nvidia Shield 2017, Ouya, Xiaomi Mi", "Gamestick, Gembox, iCade, g910"},
            {"Weitere Hersteller", "Ipega, Mocute, Amazon Fire TV", "AtGames, Atari, Hyperkin, SCUF"},
        };
        for (int i = 0; i < static_cast<int>(std::size(groups)); ++i) {
            const auto& group = groups[i];
            const SDL_Rect card{x + i % 2 * 377, 164 + i / 2 * 82, 365, 74};
            ui_.panel(card);
            ui_.label(group.label, card.x + 10, card.y + 5, 17, White, 343);
            ui_.label(group.first, card.x + 10, card.y + 28, 16, Muted, 343);
            ui_.label(group.second, card.x + 10, card.y + 49, 16, Muted, 343);
        }
        ui_.label("Exakte Varianten und Kopplungshinweise findest du in der offiziellen Geräteliste.", x, 593, 16, Muted, 747);
    }

    void controllerCenter(int x) {
        if (!missionLoaded_) refreshMissionCenter();
        constexpr const char* tabs[]{"Status", "Einstellungen", "Kopplung", "Modelle", "Credits"};
        for (int i = 0; i < static_cast<int>(std::size(tabs)); ++i)
            refButton({x + i * 149, 97, 141, 46}, tabs[i], Action::ControllerTab, 1, i + 1,
                      -1, i, static_cast<int>(controllerTab_) == i);
        switch (controllerTab_) {
            case ControllerTab::Status:
                missionStatusView(x);
                break;
            case ControllerTab::Config:
                missionSettingsView(x);
                break;
            case ControllerTab::Help:
                infoLine("DualShock 3", "USB anschließen, beim Blinken trennen, PS drücken.", x, 170, 747);
                infoLine("DualShock 4", "PS und SHARE gleichzeitig halten.", x, 225, 747);
                infoLine("DualSense / Edge", "PS und Create gleichzeitig halten.", x, 280, 747);
                infoLine("Xbox One / Elite 2", "Sync-Taste halten · Bluetooth-Classic-Modelle.", x, 335, 747);
                infoLine("Wii / Wii U", "Rote SYNC-Taste drücken.", x, 390, 747);
                ui_.label("Weitere Modelle und genaue Varianten stehen in der offiziellen Geräteliste.", x, 452, 16, Muted, 747);
                refButton({x, 494, 320, 52}, "Controller öffnen", Action::PairController, 2, 1, 1);
                ui_.label("Bei unterstützten Modellen verbinden sich gekoppelte Controller danach erneut.", x, 571, 16, Muted, 747);
                break;
            case ControllerTab::Models:
                controllerModels(x);
                break;
            case ControllerTab::Credits:
                ui_.label("MissionControl – Bluetooth Controller Support", x, 183, 23, White, 745);
                ui_.label("Developed by ndeadly and contributors.", x, 235, 19, Muted, 745);
                ui_.label("Licensed under GNU GPL v2.0.", x, 274, 19, Muted, 745);
                ui_.label("https://github.com/ndeadly/MissionControl", x, 321, 19, Cyan, 745);
                ui_.label("Das Modul läuft als eigener Atmosphère-Systemprozess.", x, 396, 18, Muted, 745);
                break;
        }
    }

    void editMissionOption(int index) {
        if (!missionConfigEditable() || index < 0 ||
            static_cast<std::size_t>(index) >= mission_control::Options.size()) return;
        const auto& option = mission_control::Options[index];
        auto& value = missionDraft_[index];
        using mission_control::ValueKind;
        if (option.kind == ValueKind::Toggle) {
            value = mission_control::validValue(option, value) && (value.front() == 't' || value.front() == 'T')
                ? "false" : "true";
            return;
        }
        SwkbdConfig keyboard{};
        const Result created = swkbdCreate(&keyboard, 0);
        if (R_FAILED(created)) { showActionFailure("Tastatur öffnen", created); return; }
        swkbdConfigMakePresetDefault(&keyboard);
        swkbdConfigSetHeaderText(&keyboard, ui_.localized(option.label).c_str());
        if (option.kind == ValueKind::Number) {
            swkbdConfigSetType(&keyboard, SwkbdType_NumPad);
            swkbdConfigSetStringLenMax(&keyboard, 3);
            const std::string limits = "Gültiger Bereich " + std::to_string(option.min) + "–" + std::to_string(option.max);
            swkbdConfigSetGuideText(&keyboard, ui_.localized(limits).c_str());
        } else if (option.kind == ValueKind::HostAddress) {
            swkbdConfigSetStringLenMax(&keyboard, 17);
            swkbdConfigSetGuideText(&keyboard, ui_.localized("XX:XX:XX:XX:XX:XX oder leer").c_str());
        } else {
            swkbdConfigSetStringLenMax(&keyboard, 31);
        }
        if (mission_control::validValue(option, value)) swkbdConfigSetInitialText(&keyboard, value.c_str());
        char edited[128]{};
        const Result result = swkbdShow(&keyboard, edited, sizeof(edited));
        swkbdClose(&keyboard);
        if (R_FAILED(result)) return;
        if (!mission_control::validValue(option, edited)) { notice("Wert liegt außerhalb des gültigen Formats."); return; }
        value = edited;
    }

    void saveMissionOptions() {
        if (!missionConfigEditable()) return;
        using mission_control::SaveResult;
        switch (mission_control::writeConfig(mission_control::ConfigPath, missionConfig_, missionDraft_)) {
            case SaveResult::Saved:
                missionConfig_ = mission_control::readConfig(mission_control::ConfigPath);
                missionDraft_ = missionConfig_.values;
                missionSaved_ = true;
                row_ = 1;
                column_ = 2;
                controlCount_ = 0;
                notice("MissionControl-Einstellungen gespeichert. Neustart erforderlich.");
                break;
            case SaveResult::Unchanged: break;
            case SaveResult::Invalid: notice("MissionControl-Konfiguration enthält ungültige Werte."); break;
            case SaveResult::Conflict: notice("SD-Datei wurde geändert. Bitte Status und Konfiguration neu einlesen."); break;
            case SaveResult::IoError: notice("MissionControl-Konfiguration konnte nicht gespeichert werden."); break;
            case SaveResult::RestoreNeeded: notice("Originaldatei liegt als missioncontrol.ini.nebulox.bak.N auf der SD."); break;
        }
    }

    static std::string clockFrequency(u32 hz) {
        if (!hz) return premium::Unavailable;
        if (hz % 1'000'000 == 0) return std::to_string(hz / 1'000'000) + " MHz";
        char value[36]{};
        std::snprintf(value, sizeof(value), "%u,%03u MHz", hz / 1'000'000, (hz % 1'000'000) / 1000);
        return value;
    }

    static constexpr std::array clockNames{"CPU", "GPU", "RAM"};

    std::string clockStandard(std::size_t module) const {
        const auto hz = clockReferenceHz_[module];
        return clockState_.status == performance::ClockStatus::Ready && hz ? clockFrequency(hz) : "Automatik";
    }

    static std::string clockOverride(u32 hz) {
        return hz ? clockFrequency(hz) : "Automatik";
    }

    static bool hasClockOverrides(const performance::ClockState& state) {
        return std::any_of(state.overrideHz.begin(), state.overrideHz.end(), [](u32 hz) { return hz != 0; });
    }

    void performanceView(int x) {
        const std::array<u32, 3> observed{metrics_.cpu, metrics_.gpu, metrics_.ram};
        const bool ready = clockState_.status == performance::ClockStatus::Ready;
        ui_.label("Standard", x + 123, 146, 18, Muted, 177);
        ui_.label("Ist-Takt", x + 311, 146, 18, Muted, 196);
        ui_.label("Temporäre Vorgabe", x + 517, 146, 18, Muted, 230);
        for (std::size_t i = 0; i < clockNames.size(); ++i) {
            const int y = 192 + 64 * static_cast<int>(i);
            ui_.label(clockNames[i], x, y, 22, White, 100);
            ui_.label(clockStandard(i), x + 123, y, 22, White, 177);
            const auto hz = ready && clockState_.currentHz[i] ? clockState_.currentHz[i] : observed[i];
            ui_.label(clockFrequency(hz), x + 311, y, 22, White, 196);
            if (clockPending_ && clockPending_->module == i && clockPending_->sameContext(clockState_)) {
                ui_.label(clockOverride(clockPending_->requestedHz), x + 517, y, 22, Cyan, 230);
            } else if (ready && !clockResetExpected_ && !clockPending_) {
                const auto label = clockOverride(clockState_.overrideHz[i]);
                refButton({x + 517, y - 7, 230, 44}, label.c_str(), Action::ClockConfigure,
                          overclock_focus::Cpu.row + static_cast<int>(i), overclock_focus::Cpu.column,
                          -1, static_cast<int>(i));
            } else {
                ui_.label(ready ? clockOverride(clockState_.overrideHz[i]) : premium::Unavailable,
                          x + 517, y, 22, Muted, 230);
            }
            ui_.line(x, y + 44, x + 747, y + 44, paletteDivider());
        }
        using performance::ClockStatus;
        const char* status = "Abfrage fehlgeschlagen";
        switch (clockState_.status) {
            case ClockStatus::Ready: status = "Verbunden · API 4"; break;
            case ClockStatus::Missing: status = "Dienst nicht gefunden"; break;
            case ClockStatus::Disabled: status = "Dienst deaktiviert"; break;
            case ClockStatus::Incompatible: status = "API nicht unterstützt"; break;
            case ClockStatus::Failed: break;
        }
        infoLine("sys-clk", status, x, 395, 747);
        const char* explanation = "Zum Ändern ist ein laufender kompatibler sys-clk-Dienst erforderlich.";
        if (clockResetExpected_) explanation = "sys-clk bestätigt den Reset …";
        else if (clockPending_) explanation = "Taktvorgabe gesendet. Warte auf Bestätigung von sys-clk …";
        else if (ready) explanation = "Standard zeigt den zuletzt vor einer Vorgabe gemessenen Takt im aktiven Leistungsprofil. Automatik folgt dem System oder einem sys-clk-Profil.";
        ui_.wrappedLabel(explanation, {x, 461, 740, 56}, 18, Muted);
        refButton({x, 570, 260, 52}, "GitHub & Hilfe", Action::SupportHelp,
                  overclock_focus::Help.row, overclock_focus::Help.column, -1,
                  static_cast<int>(support_links::Topic::Clock));
        if (ready && !clockResetExpected_ && !clockPending_)
            refButton({x + 370, 570, 377, 52}, "Auf Standard zurücksetzen", Action::ClockResetOpen,
                      overclock_focus::Reset.row, overclock_focus::Reset.column);
    }

    static std::string fanTemperature(const std::optional<float>& value) {
        if (!value) return premium::Unavailable;
        char label[32]{};
        std::snprintf(label, sizeof(label), "%.1f °C", static_cast<double>(*value));
        return label;
    }

    void fanView(int x) {
        refButton({x + 527, 96, 220, 38}, "Neu einlesen", Action::FanRefresh, 8, 1);
        constexpr const char* sensors[]{"SoC", "Platine", "Gehäuse (Tskin)"};
        const std::array values{fanState_.temperatures.socC, fanState_.temperatures.boardC,
                                fanState_.temperatures.skinC};
        for (std::size_t i = 0; i < values.size(); ++i) {
            const int column = x + 249 * static_cast<int>(i);
            ui_.panel({column, 147, 232, 86});
            ui_.label(sensors[i], column + 14, 156, 16, Muted, 204);
            ui_.label(fanTemperature(values[i]), column + 14, 184, 22, White, 204);
        }

        std::string duty = premium::Unavailable;
        if (fanState_.dutyPercent) {
            char label[24]{};
            std::snprintf(label, sizeof(label), "%.1f %%", *fanState_.dutyPercent);
            duty = label;
        }
        const char* automatic = fanState_.automatic.has_value()
            ? (*fanState_.automatic ? "Systemautomatik aktiv" : "Systemautomatik aus")
            : "Systemautomatik nicht bestätigt";
        ui_.label("Lüfteransteuerung", x, 254, 18, Muted, 220);
        ui_.label(duty, x + 232, 250, 22, White, 180);
        ui_.label(automatic, x + 413, 254, 18, White, 333);
        track({x, 289, 747, 10}, fanState_.dutyPercent
            ? std::optional<float>(static_cast<float>(*fanState_.dutyPercent / 100.0)) : std::nullopt);

        ui_.label("SoC-Verlauf (°C)", x, 321, 18, Muted, 540);
        drawTemperatureTrace({x + 51, 356, 695, 99}, x, 60'000);
        ui_.label("−60 s", x + 51, 468, 16, Muted, 125);
        ui_.label("Jetzt", x + 691, 468, 16, Muted, 55);
        std::string message = "Der Boost fordert kurz 100 % an. Die Systemautomatik bleibt aktiv.";
        const bool canBoost = fanState_.automatic.value_or(false) && fanState_.temperatures.socC.has_value();
        if (fanBoost_.active()) {
            const auto remaining = (fanBoost_.remainingMs(SDL_GetTicks()) + 999) / 1000;
            message = "Kühlboost · " + std::to_string(remaining) + " s · Vorgabe 100 %";
        } else if (!canBoost) {
            message = "Kühlboost benötigt einen SoC-Messwert und aktive Systemautomatik.";
        }
        ui_.wrappedLabel(message, {x, 502, 747, 45}, 18, Muted);
        if (fanBoost_.active() || canBoost)
            refButton({x, 563, 239, 51}, fanBoost_.active() ? "Boost beenden" : "Kühlboost · 15 s",
                      Action::FanBoost, 9, 1);
        refButton({x + 250, 563, 258, 51}, "Automatik aktivieren", Action::FanAutomatic, 9, 2);
        refButton({x + 519, 563, 228, 51}, "GitHub & Hilfe", Action::SupportHelp, 9, 3, -1,
                  static_cast<int>(support_links::Topic::Fan));
    }


    static constexpr size_t StoragePageSize = 6;

    void storageBrowse() {
        storageRows_ = storageSnapshot_ ? storage_center::browse(*storageSnapshot_, storageFilter_, storageSort_,
            storageScope_ == 1 ? NcmStorageId_SdCard : storageScope_ == 2 ? NcmStorageId_BuiltInUser : 0, storageQuery_)
            : std::vector<size_t>{};
        storagePage_ = 0;
        storageSelection_.reset();
        storageCover_.reset();
    }

    void storageRefresh() {
        if (page_ != Page::Storage || storageRemovalBusy_) return;
        storageRefreshPending_ = true;
        storageCover_.reset();
    }

    void pumpStorage() {
        if (page_ == Page::Storage && storageRefreshPending_ && !storageRequest_ && !worker_.busy()) {
            storageRequest_ = ++reportRequest_;
            worker_.start(Section::Storage, 0, {}, *storageRequest_);
        }
    }

    void storageSearch() {
        SwkbdConfig keyboard{};
        if (R_FAILED(swkbdCreate(&keyboard, 0))) { notice("Tastatur nicht verfügbar."); return; }
        swkbdConfigMakePresetDefault(&keyboard);
        swkbdConfigSetGuideText(&keyboard, ui_.localized("Name oder Title-ID suchen").c_str());
        swkbdConfigSetInitialText(&keyboard, storageQuery_.c_str());
        char query[96]{};
        const Result result = swkbdShow(&keyboard, query, sizeof(query));
        swkbdClose(&keyboard);
        if (R_SUCCEEDED(result)) { storageQuery_ = query; storageBrowse(); }
    }

    const storage_center::Item* storageSelected() const {
        return storageSnapshot_ && storageSelection_ && *storageSelection_ < storageSnapshot_->items.size()
            ? &storageSnapshot_->items[*storageSelection_] : nullptr;
    }

    const char* storageFallback(const storage_center::Item& item) const {
        if (!item.versionKnown) return "Unbekannter Titel";
        switch (item.selection.type) {
            case NcmContentMetaType_AddOnContent: return "Unbekannter DLC";
            case NcmContentMetaType_Patch: return "Unbekanntes Update";
            case NcmContentMetaType_Application: return "Unbekannte Anwendung";
            default: return storage_center::typeName(item.selection.type);
        }
    }

    void selectStorage(int index) {
        if (!storageSnapshot_ || index < 0 || static_cast<size_t>(index) >= storageRows_.size()) return;
        storageSelection_ = storageRows_[index];
        const auto owner = storageSelected()->selection.owner;
        storageSelectedTotals_ = owner ? storage_center::summarize(storageSnapshot_->items, owner) :
            storage_center::Totals{};
        storageCover_.reset();
        const auto& art = storageSnapshot_->artwork;
        const auto found = std::ranges::find(art, owner, &storage_center::Artwork::owner);
        if (found != art.end()) {
            auto* image = SDL_RWFromConstMem(found->jpeg.data(), static_cast<int>(found->jpeg.size()));
            if (image) storageCover_.reset(IMG_LoadTexture_RW(renderer_, image, 1));
        }
    }

    const char* storageType(const storage_center::Item& item) const {
        if (item.demo && item.selection.type == NcmContentMetaType_Application) return "Demo";
        return storage_center::typeName(item.selection.type);
    }

    std::string storageItemSize(const storage_center::Item& item) const {
        if (!item.measured) return ui_.localized("Nicht verfügbar");
        return (item.status == storage_center::Status::Unverified ? "≥ " : "") +
            premium::storageSize(item.bytes);
    }

    void storageCapacity(const storage_center::Volume& volume, int x, int width) {
        ui_.panel({x, 76, width, 90});
        ui_.label(storage_center::volumeName(volume.id), x + 14, 83, 18, White, width - 28);
        if (!volume.total) {
            ui_.label("Kapazität nicht verfügbar", x + 14, 117, 18, Muted, width - 28);
            return;
        }
        const auto used = volume.total - volume.free;
        const auto percent = static_cast<unsigned>(100.0 * used / volume.total);
        ui_.label(premium::storageSize(used) + " / " + premium::storageSize(volume.total) +
                   " · " + std::to_string(percent) + "%", x + 14, 110, 18, White, width - 28);
        ui_.label(ui_.localized("Frei") + " " + premium::storageSize(volume.free), x + 14, 134, 18, Muted, width - 28);
    }

    void storageView() {
        using namespace storage_center;
        constexpr const char* filters[]{"Alle Inhalte", "Spiele", "Updates", "DLCs", "Anwendungen", "Nicht zugeordnete Inhalte"};
        constexpr const char* sorting[]{"Größte zuerst", "Kleinste zuerst", "Name A–Z", "Name Z–A",
                                        "Basisspiel-Größe", "Update-Größe", "DLC-Größe"};
        constexpr const char* scopes[]{"Alle Speicherorte", "microSD", "Interner Speicher"};
        viewTitle("Speicherverwaltung");
        const Volume sd{NcmStorageId_SdCard}, internal{NcmStorageId_BuiltInUser};
        storageCapacity(storageSnapshot_ ? storageSnapshot_->volumes[0] : sd, 42, 316);
        storageCapacity(storageSnapshot_ ? storageSnapshot_->volumes[1] : internal, 366, 329);
        ui_.panel({703, 76, 525, 90});
        ui_.label("Erfasste Anwendersoftware", 717, 83, 18, White, 497);
        if (storageSnapshot_) {
            const auto& t = storageSnapshot_->totals;
            auto total = std::to_string(t.titles) + " " + ui_.localized("Titel") + " · " + premium::storageSize(t.all);
            if (t.shared) total += " · " + ui_.localized("Geteilt") + " " + premium::storageSize(t.shared);
            ui_.label(total,
                      717, 110, 18, White, 497);
            ui_.label(ui_.localized("Basis") + " " + premium::storageSize(t.base) + "  ·  " +
                      ui_.localized("Updates") + " " + premium::storageSize(t.update) + "  ·  DLC " +
                      premium::storageSize(t.dlc), 717, 134, 16, Muted, 497);
        }

        constexpr int widths[]{165, 118, 126, 104, 163, 299};
        int fx = 42;
        for (int i = 0; i < 6; ++i) {
            const SDL_Rect tab{fx, 176, widths[i], 37};
            const bool active = focus(0, i);
            const bool selected = static_cast<int>(storageFilter_) == i;
            ui_.panel(tab, active, selected);
            ui_.centered(filters[i], {tab.x + 6, tab.y, tab.w - 12, tab.h}, 18,
                         active || selected ? Cyan : White);
            add(tab, Action::StorageFilter, 0, i, i);
            fx += widths[i] + 7;
        }
        refButton({fx, 176, 1228 - fx, 37}, "Aktualisieren", Action::StorageRefresh, 0, 6);
        refButton({42, 220, 253, 39}, sorting[static_cast<size_t>(storageSort_)], Action::StorageSort, 1, 0);
        refButton({303, 220, 255, 39}, scopes[storageScope_], Action::StorageScope, 1, 1);
        const char* queryLabel = storageQuery_.empty() ? "Name oder Title-ID suchen" : storageQuery_.c_str();
        refButton({566, 220, 662, 39}, queryLabel, Action::StorageSearch, 1, 2);

        ui_.panel({42, 268, 705, 381});
        ui_.panel({755, 268, 473, 381});
        if (storageRefreshPending_) {
            ui_.label("Installierte Inhalte werden geprüft …", 57, 285, 18, Muted, 675);
            return;
        }
        if (!storageSnapshot_) return;
        if (!storageSnapshot_->complete) {
            char error[16]{};
            std::snprintf(error, sizeof(error), "0x%08X", storageSnapshot_->error);
            ui_.label(ui_.localized("Inventar unvollständig") + " · " + error, 57, 285, 18, Muted, 675);
        }
        if (storageRows_.empty()) {
            ui_.label("Keine passenden Inhalte", 57, 320, 18, Muted, 675);
            return;
        }
        const size_t first = storagePage_ * StoragePageSize;
        const size_t end = std::min(first + StoragePageSize, storageRows_.size());
        for (size_t i = first; i < end; ++i) {
            const auto index = storageRows_[i];
            const auto& item = storageSnapshot_->items[index];
            const auto& key = item.selection;
            const int row = static_cast<int>(i - first) + 2;
            const int y = 311 + (row - 2) * 45;
            const bool selected = storageSelection_ == index;
            const bool active = focus(row, 0);
            ui_.panel({54, y, 681, 42}, active, selected);
            ui_.label(item.name.empty() ? ui_.localized(storageFallback(item)) : item.name,
                      65, y + 2, 18, active || selected ? Cyan : White, 455, Graphics::Content::Verbatim);
            const auto info = ui_.localized(storageType(item)) + " · " + hexId(key.id) + " · " +
                ui_.localized(item.status == Status::RecordOnly ? stateName(item.status) : volumeName(key.storage));
            ui_.label(info, 65, y + 22, 16, Muted, 475);
            ui_.label(storageItemSize(item), 555, y + 10, 18, White, 160);
            add({54, y, 681, 42}, Action::StorageSelect, row, 0, static_cast<int>(i));
        }
        if (first) refButton({54, 594, 153, 39}, "Vorherige", Action::StoragePage, 8, 0, -1, -1);
        if (end < storageRows_.size())
            refButton({215, 594, 153, 39}, "Nächste", Action::StoragePage, 8, 1, -1, 1);
        ui_.label(std::to_string(first + 1) + "–" + std::to_string(end) + " / " + std::to_string(storageRows_.size()),
                  388, 603, 18, Muted, 320);

        const auto* item = storageSelected();
        if (!item) { ui_.label("Inhalt auswählen", 770, 285, 22, White, 440); return; }
        const auto& key = item->selection;
        if (storageCover_) ui_.texture(storageCover_.get(), {770, 285, 74, 74});
        else {
            ui_.panel({770, 285, 74, 74});
            mark(6, 797, 312, Cyan);
        }
        const auto name = item->name.empty() ? ui_.localized(storageFallback(*item)) : item->name;
        ui_.wrappedLabel(name, {855, 284, 350, 49}, 22, White, Graphics::Content::Verbatim);
        ui_.label(ui_.localized(storageType(*item)) + " · " + ui_.localized(stateName(item->status)),
                  855, 335, 16, Muted, 350);
        ui_.label("Content-Title-ID " + hexId(key.id), 770, 367, 16, White, 440);
        const auto owner = key.owner ? hexId(key.owner) : ui_.localized("Unbekannt");
        ui_.label("Base-Title-ID " + owner, 770, 391, 16, Muted, 440);
        const auto metaVersion = item->versionKnown ? std::to_string(key.version) : ui_.localized("Unbekannt");
        std::string version = ui_.localized("Inhaltsversion") + " " + metaVersion;
        const bool base = key.type == NcmContentMetaType_Application;
        if (base && !item->displayVersion.empty()) version += " · " + ui_.localized("Software") + " " + item->displayVersion;
        ui_.label(version, 770, 415, 16, Muted, 440);
        ui_.label(ui_.localized(volumeName(key.storage)) + " · " + storageItemSize(*item), 770, 439, 18, Cyan, 440);
        ui_.label(baseStateName(item->base), 770, 467, 18, Muted, 440);
        if (base && item->ownerInstalled) {
            const auto& stats = storageSelectedTotals_;
            ui_.label(ui_.localized("Gesamt") + " " + premium::storageSize(stats.all) + " · " +
                      ui_.localized("Updates") + " " + premium::storageSize(stats.update) +
                      " · DLC " + premium::storageSize(stats.dlc), 770, 498, 16, Muted, 440);
        }
        if (item->canRemove && !worker_.busy()) {
            const auto action = key.type == NcmContentMetaType_Patch ? "Update deinstallieren" : "Deinstallieren";
            refButton({770, 534, 439, 42}, action, Action::StorageRemove, 6, 1, -1, 0);
            if (base && item->ownerInstalled && storageSnapshot_->complete)
                refButton({770, 584, 439, 42}, "Gesamte Software deinstallieren", Action::StorageRemove, 7, 1, -1, 1);
        } else if (!item->canRemove) {
            const char* reason = "Für diesen Eintrag ist keine sichere Deinstallation verfügbar.";
            if (item->ownershipConflict) reason = "Die Titelzuordnung ist nicht eindeutig.";
            else if (item->status == Status::RecordOnly) reason = "Lokale Inhaltsdateien konnten nicht bestätigt werden.";
            ui_.wrappedLabel(reason, {770, 534, 439, 75}, 18, Muted);
        }
    }

    void prepareStorageRemoval(bool whole) {
        const auto* item = storageSelected();
        if (page_ != Page::Storage || overlay_ != Overlay::None || worker_.busy() || storageRefreshPending_ ||
            !item || !item->canRemove) return;
        storage_center::Request request;
        request.whole = whole;
        if (whole) {
            if (item->selection.type != NcmContentMetaType_Application || !item->ownerInstalled ||
                !storageSnapshot_->complete) return;
            for (const auto& piece : storageSnapshot_->items) {
                if (piece.selection.owner != item->selection.owner) continue;
                if (!piece.canRemove) { notice("Die Software enthält nicht eindeutig entfernbare Bestandteile."); return; }
                request.selection.push_back(piece.selection);
            }
        } else request.selection.push_back(item->selection);
        storageRemoval_ = std::move(request);
        showGlassDialog(Overlay::StorageRemoval);
    }

    void storageRemovalDialog() {
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 205});
        ui_.panel({236, 155, 808, 414});
        if (!storageRemoval_) return;
        const auto* item = storageSelected();
        if (!item) return;
        const auto& key = item->selection;
        const bool update = !storageRemoval_->whole && key.type == NcmContentMetaType_Patch;
        ui_.label(storageRemovalBusy_ ? "Deinstallation läuft …" : storageRemoval_->whole ?
            "Gesamte Software deinstallieren?" : update ? "Update deinstallieren?" : "Diesen Inhalt deinstallieren?",
            268, 183, 26, White, 744);
        ui_.label(item->name.empty() ? ui_.localized(storageFallback(*item)) : item->name,
                  268, 247, 26, White, 744, Graphics::Content::Verbatim);
        ui_.label(storage_center::hexId(storageRemoval_->whole ? key.owner : key.id) + " · " +
                  (storageRemoval_->whole ? std::to_string(storageRemoval_->selection.size()) + " " + ui_.localized("Bestandteile")
                    : ui_.localized(storage_center::volumeName(key.storage)) + " · " + storageItemSize(*item)),
                  268, 286, 18, Muted, 744);
        if (storageRemoval_->whole) {
            const auto& stats = storageSelectedTotals_;
            ui_.label(ui_.localized("Basis") + " " + premium::storageSize(stats.base) + " · " +
                      ui_.localized("Updates") + " " + premium::storageSize(stats.update) + " · DLC " +
                      premium::storageSize(stats.dlc) + " · " + ui_.localized("Gesamt") + " " + premium::storageSize(stats.all),
                      268, 324, 18, Muted, 744);
        } else if (update) {
            ui_.label(ui_.localized("Inhaltsversion") + " " + std::to_string(key.version) +
                      " · Base-Title-ID " + storage_center::hexId(key.owner), 268, 324, 18, Muted, 744);
        }
        ui_.label(update ? "Nur das ausgewählte Update wird entfernt." : "Freigegeben wird nur exklusiv belegter Speicher.",
                  268, 373, 18, Muted, 744);
        ui_.label(update ? "Basisspiel, DLC und Spielstände bleiben erhalten." : "Spielstände bleiben erhalten.",
                  268, 412, 22, White, 744);
        if (storageRemovalBusy_) return;
        refButton({268, 483, 348, 52}, "Abbrechen", Action::Cancel, 0, 0);
        refButton({644, 483, 368, 52}, update ? "Update deinstallieren" : "Deinstallieren", Action::StorageConfirm, 0, 1);
    }

    void confirmStorageRemoval() {
        if (overlay_ != Overlay::StorageRemoval || !storageRemoval_ || worker_.busy() || storageRemovalBusy_) return;
        if (native_home::suspendedTitle()) {
            closeOverlay();
            notice("Beende zuerst das laufende Spiel.");
            return;
        }
        storageRemovalBusy_ = true;
        storageRequest_ = ++reportRequest_;
        worker_.start(Section::Storage, 0, {}, *storageRequest_, {}, {}, {}, {}, {}, storageRemoval_);
    }

    void completeStorage(management::Worker::Completion& done) {
        storageRequest_.reset();
        if (storageRemovalBusy_) {
            storageRemovalBusy_ = false;
            if (overlay_ == Overlay::StorageRemoval) closeOverlay();
            if (done.removal) {
                char suffix[18]{};
                if (R_FAILED(done.removal->result))
                    std::snprintf(suffix, sizeof(suffix), " (0x%08X)", done.removal->result);
                notice(ui_.localized(done.removal->message) + suffix);
                if (done.removal->changed) storageLibraryDirty_ = true;
            }
            storageRefreshPending_ = true;
            return;
        }
        storageRefreshPending_ = false;
        if (done.report.storage) {
            storageSnapshot_ = std::move(done.report.storage);
            storageBrowse();
        } else if (!done.report.message.empty()) notice(done.report.message);
    }


    std::string gameCardErrorText(const char* label, Result result) {
        std::string text = localization::owned(label, preferences_.language);
        if (R_FAILED(result)) {
            char code[24]{};
            std::snprintf(code, sizeof(code), " (0x%08X)", result);
            text += code;
        }
        return text;
    }

    std::string gameCardStatus() {
        if (observedGameCard_.state == GameCardState::Ready) {
            char id[24]{};
            std::snprintf(id, sizeof(id), " · %016llX",
                          static_cast<unsigned long long>(observedGameCard_.titles.front()));
            return localization::owned("Spielkarte erkannt", preferences_.language) + id;
        }
        if (observedGameCard_.state != GameCardState::Absent && R_FAILED(gameCardMountError_)) return gameCardErrorText("Spielkarten-Lesefehler", gameCardMountError_);
        switch (observedGameCard_.state) {
            case GameCardState::Absent: return "Keine Karte gemeldet";
            case GameCardState::Unreadable:
                return gameCardErrorText("Karte erkannt, Titel noch nicht lesbar", observedGameCard_.result);
            default: return gameCardErrorText("Spielkartenstatus nicht verfügbar", observedGameCard_.result);
        }
    }

    void observeGameCard(GameCardSnapshot card, bool initial = false) {
        if (!initial && card == observedGameCard_) return;
        const bool wasReady = observedGameCard_.state == GameCardState::Ready;
        observedGameCard_ = std::move(card);
        const auto state = observedGameCard_.state;
        const auto first = observedGameCard_.titles.empty() ? 0 : observedGameCard_.titles.front();
        native_home::logLifecycle("gamecard-status", "state=%u rc=0x%08X count=%zu first=%016llX",
                                  static_cast<unsigned>(state), observedGameCard_.result,
                                  observedGameCard_.titles.size(), static_cast<unsigned long long>(first));
        if (state == GameCardState::Ready) {
            gameCardMountError_ = 0;
            if (!initial) notice("Spielkarte erkannt");
        } else if (state == GameCardState::Absent && wasReady)
            notice("Spielkarte entfernt.");
        else if (state == GameCardState::Unreadable)
            notice(gameCardStatus());
    }

    bool gameCardReady(u64 title) const {
        return observedGameCard_.state == GameCardState::Ready &&
               std::ranges::find(observedGameCard_.titles, title) != observedGameCard_.titles.end();
    }

    void pollGameCard(Uint32 now) {
        // The library's indices can be replaced only when HOME owns the game selection.
        const bool canRefresh = page_ == Page::Home && overlay_ == Overlay::None && !pendingGameHandoff_;
        const bool showStatus = page_ == Page::Detail || overlay_ == Overlay::Users ||
                                (page_ == Page::Design && settingsPane_ == SystemInformationSettingsPane &&
                                 overlay_ == Overlay::None);
        if ((!canRefresh && !showStatus) || (now - lastGameCardPoll_ < 1800 &&
            (!canRefresh || !libraryRefreshQueued_ || now - lastGameCardPoll_ < 250))) return;
        lastGameCardPoll_ = now;
        if (R_FAILED(library_->error()) && library_->gameCard().state == GameCardState::Unknown) return;

        auto card = readGameCard();
        if (!canRefresh && card != observedGameCard_) library_->rememberGameCard(card);
        observeGameCard(std::move(card));
        if (!canRefresh) return;

        const auto& loaded = library_->gameCard();
        const bool resolved = observedGameCard_.state == GameCardState::Ready ||
                              observedGameCard_.state == GameCardState::Absent;
        const bool cardChanged = resolved && (loaded.state != observedGameCard_.state ||
                                 loaded.titles != observedGameCard_.titles);
        if (!libraryRefreshQueued_ && !cardChanged) return;
        libraryRefreshQueued_ = false;
        if (!resolved && loaded.state == GameCardState::Ready) return;

        coverTouchActive_ = false;
        auto refreshed = std::make_unique<Library>(renderer_, observedGameCard_);
        native_home::logLifecycle("gamecard-library", "games=%d rc=0x%08X", refreshed->count(), refreshed->error());
        if (R_FAILED(refreshed->error()) || (!cardChanged && library_->sameTitles(*refreshed))) return;

        const bool wasEmpty = library_->count() == 0;
        const auto newlyInserted = std::ranges::find_if(observedGameCard_.titles, [&](u64 id) {
            return std::ranges::find(loaded.titles, id) == loaded.titles.end();
        });
        const auto selectedId = newlyInserted == observedGameCard_.titles.end()
            ? library_->idAt(selected_) : *newlyInserted;
        const int index = refreshed->indexOf(selectedId);
        selected_ = index >= 0 ? index : std::clamp(selected_, 0, std::max(0, refreshed->count() - 1));
        library_ = std::move(refreshed);
        if (row_ == 1 || (wasEmpty && newlyInserted != observedGameCard_.titles.end())) {
            row_ = library_->count() ? 1 : 0;
            column_ = row_ == 1 ? selected_ : 0;
        }
        controlCount_ = 0;
        coverHits_ = {};
    }

    void systemView() {
        constexpr const char* panes[]{"Systemüberwachung", "Overclock / Performance", "Lüftersteuerung", "Speicherverwaltung",
            "Controller Center", "Akku-Informationen", "Gaming Statistics", "Backup Center", "System Health", "Rescue Mode"};
        viewTitle("Systemtools");
        constexpr int icons[]{7, 13, 4, 6, 1, 15, 7, 6, 7, 5};
        sidebar(panes, systemPane_, {38, 84, 385, 566}, icons);
        const int x = SystemToolsContentX;
        auto hz = [](std::uint32_t value) {
            return value ? std::to_string(value / 1000000) + " MHz" : std::string("Nicht verfügbar");
        };
        if (systemPane_ == 0) {
            ui_.panel({441, 84, 787, 342});
            const auto chip = [&](int y, int symbol, const char* name, std::uint32_t rate) {
                mark(symbol, x + 35, y + 25, Cyan);
                ui_.label(name, x + 107, y + 5, 18, Muted, 165);
                ui_.label(hz(rate), x + 107, y + 31, 26, White, 258);
                ui_.line(x + 102, y + 62, 1203, y + 62, {38, 75, 89, 156});
            };
            chip(105, 8, "CPU", metrics_.cpu);
            chip(188, 13, "GPU", metrics_.gpu);

            int sensorY = 108;
            auto sensor = [&](const char* name, const std::optional<float>& celsius) {
                if (!celsius) return;
                ui_.label(name, x + 461, sensorY, 18, Muted, 174);
                ui_.label(fanTemperature(celsius), x + 638, sensorY, 20, White, 98);
                sensorY += 45;
            };
            sensor("SoC-Temperatur", monitorTemperatures_.socC);
            sensor("PCB-Temperatur", monitorTemperatures_.boardC);
            sensor("Gehäusetemperatur", monitorTemperatures_.skinC);
            if (sensorY == 108)
                ui_.label("Temperatur nicht verfügbar", x + 461, sensorY, 18, Muted, 275);
            ui_.label("RAM", x + 14, 271, 18, White, 315);
            if (memory_.total) {
                const auto used = premium::storageSize(memory_.used);
                const auto available = premium::storageSize(memory_.total - memory_.used);
                const auto percent = static_cast<unsigned>(memory_.fraction() * 100.0f + 0.5f);
                ui_.label(ui_.localized("Belegt") + " " + used + " / " + premium::storageSize(memory_.total) +
                          "  ·  " + ui_.localized("Frei") + " " + available + "  ·  " + std::to_string(percent) + " %",
                          x + 178, 271, 16, White, 552);
            } else {
                ui_.label("Belegung nicht verfügbar", x + 450, 271, 16, Muted, 280);
            }
            track({x + 14, 302, 730, 12}, memory_.total ? std::optional<float>(memory_.fraction()) : std::nullopt);
            const auto used = metrics_.sdTotal >= metrics_.sdFree ? metrics_.sdTotal - metrics_.sdFree : 0;
            ui_.label("Speicher · microSD", x + 14, 337, 18, White, 315);
            const std::string capacity = metrics_.sdTotal ?
                premium::storageSize(used) + " / " + premium::storageSize(metrics_.sdTotal) : "Nicht verfügbar";
            ui_.label(capacity, x + 450, 337, 16, Muted, 280);
            track({x + 14, 369, 730, 12}, metrics_.sdTotal ?
                std::optional<float>(static_cast<float>(used) / metrics_.sdTotal) : std::nullopt);

            ui_.panel({441, 437, 787, 213});
            ui_.label("Temperaturverlauf · SoC (°C)", x + 5, 448, 18, White, 500);
            const int chartX = x + 63;
            drawTemperatureTrace({chartX, 487, 1200 - chartX, 112}, x + 11, 600'000);
            ui_.label("−10 min", chartX, 610, 16, Muted, 122);
            ui_.label("Jetzt", 1145, 610, 16, Muted, 55);
            return;
        }

        ui_.panel({441, 84, 787, 566});
        if (systemPane_ == 4) {
            controllerCenter(x);
            return;
        }
        ui_.label(panes[systemPane_], x, 102, 26, White, 748);
        if (systemPane_ == 1) {
            performanceView(x);
        } else if (systemPane_ == 2) {
            fanView(x);
        } else if (systemPane_ == StorageToolsPane) {
            const auto used = metrics_.sdTotal >= metrics_.sdFree ? metrics_.sdTotal - metrics_.sdFree : 0;
            infoLine("microSD gesamt", metrics_.sdTotal ? premium::storageSize(metrics_.sdTotal) : premium::Unavailable, x, 170, 747);
            infoLine("Belegt", metrics_.sdTotal ? premium::storageSize(used) : premium::Unavailable, x, 233, 747);
            infoLine("Frei", metrics_.sdTotal ? premium::storageSize(metrics_.sdFree) : premium::Unavailable, x, 296, 747);
            track({x, 370, 747, 12}, metrics_.sdTotal ? std::optional<float>(static_cast<float>(used) / metrics_.sdTotal) : std::nullopt);
            refButton({x, 430, 339, 55}, "Alle Inhalte", Action::StorageOpen, 1, 1, 6);
            refButton({x + 360, 430, 249, 55}, "Dateimanager", Action::Files, 1, 2, 6);
        } else if (systemPane_ == 5) {
            infoLine("Akkustand", metrics_.battery < 0 ? premium::Unavailable : batteryText(), x, 170, 747);
            infoLine("Ladegerät", metrics_.charger < 0 ? premium::Unavailable :
                     (metrics_.charger == PsmChargerType_Unconnected ? "Nicht verbunden" : "Verbunden"), x, 233, 747);
        }
    }

    void settingsView() {
        constexpr const char* panes[]{"Design & Darstellung", "Audio", "Controller", "Netzwerk",
                                     "Sprache", "Updates", "Datenverwaltung", "Kindersicherung", "Systeminformationen",
                                     "Benutzer", "Datum & Uhrzeit"};
        viewTitle("Einstellungen");
        constexpr int icons[]{7, 13, 4, 10, 1, 15, 8, 4, 5, 4, 5};
        sidebar(panes, settingsPane_, {39, 84, 307, 566}, icons);
        ui_.panel({360, 84, 869, 566});
        const int x = 386;
        if (settingsPane_ == 0) {
            const auto title = themes::center::title(x);
            ui_.label(panes[0], title.x, title.y + 5, 26, White, title.w);
        } else ui_.label(panes[settingsPane_], x, 104, 26, White, 791);
        if (settingsPane_ == 0) {
            themeGallery(x);
            if (previewTheme_) return;
            refButton(rect(themes::center::tvSize(x)), "Bildschirmgröße anpassen", Action::TvSizeOpen, 0, 5);
            const auto row = [&](int i, const char* text, const std::string& value, int control, bool effects = false) {
                const int column = effects ? 4 : 1;
                const SDL_Rect area{x + (effects ? 426 : 0), 310 + i * 39,
                                    control == 5 ? 804 : (effects ? 378 : 410), 37};
                const bool active = focus(i + 2, column);
                ui_.panel(area, active);
                const bool toggle = control == 0 || control == 1 || control == 7 ||
                                    (control >= 12 && control <= 14);
                const int valueWidth = toggle ? 46 : (effects ? 84 : 153);
                const int labelWidth = control == 5 ? 388 : area.w - valueWidth - (toggle ? 62 : 14);
                ui_.label(text, area.x + 9, area.y + 5, 18, active ? Cyan : White, labelWidth);
                if (toggle) {
                    const bool on = value == "Ein";
                    const SDL_Rect button{area.x + area.w - 54, area.y + 9, 44, 18};
                    ui_.roundedRect(button, on ? SDL_Color{41, 117, 132, 255} : SDL_Color{39, 57, 75, 255});
                    ui_.roundedRect({button.x + (on ? 25 : 4), button.y + 3, 14, 12}, on ? Cyan : InactiveIcon);
                    ui_.label(value, button.x - 42, area.y + 7, 16, Muted, 42);
                } else if (control == 5) {
                    const float fraction = (preferences_.transparency - 50) / 50.0f;
                    track({844, area.y + 17, 249, 5}, fraction);
                    ui_.roundedRect({842 + static_cast<int>(249 * fraction), area.y + 12, 9, 15}, active ? Cyan : White);
                    ui_.label(value, 1117, area.y + 5, 16, White, 57);
                } else {
                    ui_.centered(value, {area.x + area.w - valueWidth - 5, area.y, valueWidth, area.h}, 16, Muted);
                }
                add(area, Action::Preference, i + 2, column, control);
            };
            const auto state = [](bool value) { return value ? "Ein" : "Aus"; };
            row(0, "Hintergrundanimationen", state(preferences_.motion), 0);
            row(1, "Benutzerdefinierter Hintergrund", state(preferences_.customBackground), 1);
            row(2, "Spieleansicht", preferences_.libraryView.enabled ? "Glass Grid" : "3D Coverflow", 16);
            constexpr const char* gridSizes[]{"Groß · 4", "Standard · 5", "Kompakt · 6"};
            row(3, "Rastergröße", gridSizes[preferences_.libraryView.columns - 4], 17);
            row(4, "Transparenz", std::to_string(preferences_.transparency) + " %", 5);
            row(5, "Hintergrundbild auswählen", "Datei auswählen", 2);
            row(6, "Cover-Glanzreflexionen", state(preferences_.reflections), 7);
            refButton({x + 426, 505, 378, 37}, "Theme- und Hintergrundgalerie", Action::ExpansionWallpaper, 7, 4);
            refButton({x + 426, 544, 378, 37}, "Handheld- und TV-Profile", Action::ExpansionDisplay, 8, 4);
            row(0, "Premium-Glass-Effekte", state(preferences_.glassEffects), 12, true);
            row(1, "Animierter Lichtstreifen", state(preferences_.coverSweep), 13, true);
            row(2, "Glass-Leisten-Lichtimpuls", state(preferences_.shortcutPulse), 14, true);
            constexpr const char* levels[]{"Niedrig", "Mittel", "Hoch"};
            row(3, "Animationsintensität", levels[preferences_.effectLevel], 15, true);
            const SDL_Rect a{x, 590, 252, 48};
            const SDL_Rect b{x + 268, 590, 252, 48};
            const SDL_Rect c{x + 536, 590, 252, 48};
            tile(a, "Coverflow-Tempo", std::to_string(preferences_.intensity) + " %", Action::Preference, 9, 1, 6);
            tile(b, "Cover-Rundungen", std::to_string(preferences_.rounding) + " px", Action::Preference, 9, 2, 8);
            tile(c, "Schattenintensität", std::to_string(preferences_.shadows) + " %", Action::Preference, 9, 3, 9);
        } else if (settingsPane_ == 1) {
            audioSettings(x);
        } else if (settingsPane_ == 2) {
            tile({x, 245, 390, 56}, "Analogstick-Navigation", preferences_.analog ? "An" : "Aus", Action::Preference, 1, 1, 10);
            tile({x + 410, 245, 390, 56}, "Quick-Menu-Taste", preferences_.quickKey ? "ZL + ZR" : "+", Action::Preference, 1, 2, 11);
            infoLine("Controllerstatus", padIsConnected(&pad_) ? "Verbunden" : "Nicht verbunden", x, 321, 798);
            infoLine("Empfindlichkeit / Vibration", premium::Unavailable, x, 381, 798);
            refButton({x, 458, 392, 54}, "Controller verwalten", Action::PairController, 2, 1, 1);
        } else if (settingsPane_ == 3) networkView(x);
        else if (settingsPane_ == 4) {
            languageSettings(x);
        } else if (settingsPane_ == 5) {
            updateSettings(x);
        } else if (settingsPane_ == DataManagementSettingsPane) dataManagementView(x);
        else if (settingsPane_ == ParentalSettingsPane) parentalView(x);
        else if (settingsPane_ == UserSettingsPane) userSettingsView(x);
        else if (settingsPane_ == DateTimeSettingsPane) dateTimeSettingsView(x);
        else if (settingsPane_ == SystemInformationSettingsPane) {
            const auto version = hosversionGet();
            infoLine("Version", NEBULOX_RELEASE_DISPLAY, x, 148, 798);
            infoLine("Entwicklung", "NebuloxLabs", x, 196, 798);
            infoLine("Projekt", "NEBULØX OS · Homebrew-Dashboard", x, 244, 798);
            infoLine("Firmware", std::to_string(HOSVER_MAJOR(version)) + "." +
                     std::to_string(HOSVER_MINOR(version)) + "." + std::to_string(HOSVER_MICRO(version)), x, 292, 798);
            infoLine("Betriebsmodus", appletGetOperationMode() == AppletOperationMode_Console ?
                     "TV" : "Handheld", x, 340, 798);
            infoLine("Switch-Modell", premium::Unavailable, x, 388, 798);
            infoLine("Spielkarte", gameCardStatus(), x, 436, 798);
            infoLine("Bibliotheken", "libnx · SDL2 · SDL_image · SDL_ttf", x, 484, 798);
            infoLine("Installierte Ressourcen", resourceVersionLabel(), x, 532, 798);
            refButton({x + 390, 579, 365, 50}, "Credits", Action::CreditsOpen, SystemInformationSettingsPane + 1, 2);
            button({x, 579, 365, 50}, "Bootscreen ansehen", Action::Replay, SystemInformationSettingsPane + 1, 1);
        }
    }

    #include "rc2_settings.inc"
    #include "credits_panel.inc"

    void languageSettings(int x) {
        for (int i = 0; i < static_cast<int>(std::size(localization::Languages)); ++i) {
            const auto language = localization::Languages[i];
            const SDL_Rect row{x, 166 + i * 72, 797, 57};
            const bool chosen = preferences_.language == language;
            const bool focused = focus(i + 1, 1);
            ui_.panel(row, focused, chosen);
            ui_.label(localization::name(language), x + 20, row.y + 16, 22,
                      focused || chosen ? Cyan : White, 485, Graphics::Content::LanguageName);
            if (chosen) ui_.label("Aktiv", x + 578, row.y + 17, 18, Cyan, 193);
            add(row, Action::Language, i + 1, 1, i);
        }
        ui_.wrappedLabel("Änderungen gelten sofort für NEBULØX OS.", {x, 551, 797, 50}, 18, Muted);
    }

    void chooseLanguage(int value) {
        const auto language = localization::fromPreference(value);
        if (preferences_.language == language) return;
        preferences_.language = language;
        ui_.setLanguage(language);
        if (!premium::savePreferences(preferences_))
            notice("Sprache aktiv. Speichern auf microSD fehlgeschlagen.");
    }

    void notice(std::string message) {
        notice_ = std::move(message);
        noticeTick_ = SDL_GetTicks();
    }

    void finishDashboardRecording(const char* reason = "requested") {
        if (!recorder_.busy()) return;
        recorder_.stop(reason);
        recorder_.finish();
        pollVideo();
    }

    void showActionFailure(const char* label, Result rc) {
        char message[96]{};
        std::snprintf(message, sizeof(message), "%s fehlgeschlagen (0x%08X).", label, rc);
        notice(message);
    }

    void openUsbFileTransfer() {
        if (page_ != Page::Files || overlay_ != Overlay::None || choosingBackground_) return;
        if (!allowArea(ProtectedArea::Files) || !allowArea(ProtectedArea::Homebrew) || !allowRawAccess()) return;
        constexpr const char* path = "sdmc:/switch/haze.nro";
        if (!hasFileHeader(path, 0x10, "NRO0")) {
            notice("USB File Transfer fehlt oder ist ungültig. Prüfe switch/haze.nro.");
            return;
        }
        finishDashboardRecording();
        homeMusic_.stop();
        const Result rc = native_home::launchHomebrew(path);
        if (R_FAILED(rc)) showActionFailure("USB-Dateiübertragung", rc);
        else running_ = false;
    }

    void requestPower(native_home::PowerAction action, const char* label) {
        if (shieldWriting()) { notice("Warte, bis die Hosts-Änderung abgeschlossen ist."); return; }
        finishDashboardRecording();
        homeMusic_.stop();
        musicPowerPending_ = true;
        const Result rc = native_home::requestPower(action);
        if (R_FAILED(rc)) {
            musicPowerPending_ = false;
            showActionFailure(label, rc);
        }
    }

    static bool hasFileHeader(const char* path, long offset, std::string_view magic, long maxSize = 0) {
        const std::unique_ptr<std::FILE, decltype(&std::fclose)> file(std::fopen(path, "rb"), std::fclose);
        if (!file) return false;
        if (maxSize) {
            if (std::fseek(file.get(), 0, SEEK_END) != 0) return false;
            const long size = std::ftell(file.get());
            if (size <= offset || size > maxSize) return false;
        }
        std::array<char, 4> header{};
        return std::fseek(file.get(), offset, SEEK_SET) == 0 &&
               std::fread(header.data(), 1, header.size(), file.get()) == header.size() &&
               std::string_view(header.data(), header.size()) == magic;
    }

    void openHekateTool() {
        if (!allowArea(ProtectedArea::Homebrew)) return;
        constexpr char tool[] = "sdmc:/switch/reboot_to_payload.nro";
        if (!hasFileHeader(tool, 0x10, "NRO0")) {
            notice("Atmosphère-Tool fehlt: switch/reboot_to_payload.nro");
            return;
        }
        if (!hasFileHeader("sdmc:/atmosphere/reboot_payload.bin", 0x118, "ICTC", 0x24000)) {
            notice("Kein gültiger Hekate-Payload unter atmosphere/reboot_payload.bin.");
            return;
        }
        finishDashboardRecording();
        homeMusic_.stop();
        const Result rc = native_home::launchHomebrew(tool);
        native_home::logLifecycle("hekate-tool-dispatch", "rc=0x%08X", rc);
        if (R_SUCCEEDED(rc)) running_ = false;
        else showActionFailure("Hekate-Tool starten", rc);
    }

    void pairController(bool systemMenu) {
        HidLaControllerSupportArg args{};
        hidLaCreateControllerSupportArg(&args);
        if (!systemMenu) {
            // The pairing applet supports tinting the player-box outlines.
            args.hdr.enable_identification_color = 1;
            for (auto& color : args.identification_color) color = {Cyan.r, Cyan.g, Cyan.b, 255};
        }
        native_home::logLifecycle("controller-pair-begin", "system-menu=%u", static_cast<unsigned>(systemMenu));
        const Result rc = hidLaShowControllerSupportForSystem(nullptr, &args, systemMenu);
        native_home::logLifecycle("controller-pair-result", "rc=0x%08X", rc);
        if (R_FAILED(rc) && R_VALUE(rc) != MAKERESULT(Module_Libnx, LibnxError_LibAppletBadExit))
            showActionFailure("Controller-Kopplung", rc);
    }

    void power() {
        viewTitle("Power-Menü");
        ui_.texture(logo_.get(), {486, 101, 308, 53}, &Wordmark);
        ui_.panel({338, 180, 604, 395});
        constexpr const char* names[]{"Standby", "Neustart", "Zurück zu Hekate", "Ausschalten"};
        constexpr int icons[]{11, 12, 0, 5};
        constexpr Action actions[]{Action::Standby, Action::Restart, Action::Hekate, Action::Shutdown};
        int slot = 0;
        for (int i = 0; i < 4; ++i) {
            if (hiddenAction(actions[i])) continue;
            refButton({365, 204 + slot++ * 83, 550, 68}, names[i], actions[i], 1 + i, 0, icons[i]);
        }
        if (!hiddenAction(Action::Hekate)) ui_.centered("Hekate-Neustart im Atmosphère-Tool mit Minus bestätigen", {359, 528, 562, 35}, 16, Muted);
        refButton({464, 605, 352, 49}, "Zurück zu HOME", Action::Home, 5, 0);
    }

    void refreshClockState() {
        clockState_ = performance::readClockState();
        if (clockState_.status != performance::ClockStatus::Ready) return;
        if (clockReferenceTitle_ != clockState_.applicationId || clockReferenceProfile_ != clockState_.profile) {
            clockReferenceTitle_ = clockState_.applicationId;
            clockReferenceProfile_ = clockState_.profile;
            clockReferenceHz_.fill(0);
            clockOverrideSeen_.fill(false);
        }
        for (std::size_t i = 0; i < clockNames.size(); ++i) {
            if (clockState_.overrideHz[i]) clockOverrideSeen_[i] = true;
            if (!clockOverrideSeen_[i] && clockState_.currentHz[i])
                clockReferenceHz_[i] = clockState_.currentHz[i];
        }
    }

    void checkClockReset(Uint32 now) {
        if (!clockResetExpected_) return;
        const bool sameContext = clockState_.status == performance::ClockStatus::Ready &&
            clockState_.applicationId == clockResetExpected_->applicationId &&
            clockState_.profile == clockResetExpected_->profile;
        if (sameContext && !hasClockOverrides(clockState_)) {
            clockResetExpected_.reset();
            notice("Temporäre Vorgaben entfernt. Die Automatik ist ausgewählt.");
        } else if ((clockState_.status == performance::ClockStatus::Ready && !sameContext) ||
                   now - clockResetTick_ >= 6000) {
            clockResetExpected_.reset();
            notice("Reset wurde gesendet. sys-clk hat ihn bisher nicht bestätigt.");
        }
    }

    void checkClockOverride(Uint32 now) {
        if (!clockPending_) return;
        if (clockPending_->confirmed(clockState_)) {
            const auto requested = clockPending_->requestedHz;
            clockPending_.reset();
            notice(requested ? "Taktvorgabe bestätigt." : "Automatik bestätigt.");
        } else if (clockPending_->conflicts(clockState_) || now - clockPendingTick_ >= 6000) {
            clockPending_.reset();
            notice("sys-clk hat die Taktvorgabe nicht bestätigt.");
        }
    }

    void drawTemperatureTrace(SDL_Rect chart, int labelX, Uint32 windowMs) {
        if (!tempCount_) {
            ui_.label(premium::Unavailable, chart.x, chart.y + 16, 18, Muted, chart.w);
            return;
        }
        for (int i = 0; i <= 4; ++i) {
            const int gridY = chart.y + chart.h * i / 4;
            ui_.label(std::to_string(100 - 25 * i), labelX, gridY - 10, 16, Muted, 47);
            ui_.line(chart.x, gridY, chart.x + chart.w, gridY, paletteDivider());
        }
        const auto now = SDL_GetTicks();
        const auto start = (tempNext_ + temperatures_.size() - tempCount_) % temperatures_.size();
        const auto y = [&](float celsius) {
            return chart.y + chart.h - static_cast<int>(std::clamp(celsius, 0.0f, 100.0f) * chart.h / 100);
        };
        for (std::size_t i = 0; i < tempCount_; ++i) {
            const auto index = (start + i) % temperatures_.size();
            const auto age = now - temperatureTimes_[index];
            if (age > windowMs) continue;
            const auto x = [&](Uint32 t) { return chart.x + chart.w - static_cast<int>(t * chart.w / windowMs); };
            const auto previous = (index + temperatures_.size() - 1) % temperatures_.size();
            const auto previousAge = now - temperatureTimes_[previous];
            if (i && previousAge <= windowMs && previousAge - age <= 10'000)
                ui_.line(x(previousAge), y(temperatures_[previous]), x(age), y(temperatures_[index]), Cyan);
            else
                ui_.rect({x(age), y(temperatures_[index]), 3, 3}, Cyan);
        }
    }

    void addTemperatureSample(const std::optional<float>& temperature, Uint32 now) {
        if (!temperature || (tempCount_ && now - temperatureTick_ < 5000)) return;
        temperatureTick_ = now;
        temperatures_[tempNext_] = *temperature;
        temperatureTimes_[tempNext_] = now;
        tempNext_ = (tempNext_ + 1) % temperatures_.size();
        tempCount_ = std::min(tempCount_ + 1, temperatures_.size());
    }

    void stopFanBoost() {
        const auto result = fanBoost_.stop();
        sampledPerformancePane_ = -1;
        if (R_FAILED(result)) showActionFailure("Lüfterautomatik bestätigen", result);
        else notice("Systemautomatik aktiv.");
    }

    void toggleFanBoost() {
        if (page_ != Page::System || systemPane_ != 2 || overlay_ != Overlay::None) return;
        if (fanBoost_.active()) {
            stopFanBoost();
        } else {
            const auto result = fanBoost_.start(SDL_GetTicks());
            if (R_FAILED(result)) showActionFailure("Kühlboost", result);
            sampledPerformancePane_ = -1;
        }
    }

    void updatePerformance() {
        const auto now = SDL_GetTicks();
        const bool fanVisible = page_ == Page::System && systemPane_ == 2 && overlay_ == Overlay::None;
        if (fanBoost_.active() && (!fanVisible || !fanBoost_.remainingMs(now))) stopFanBoost();
        if (page_ != Page::System || (systemPane_ != 1 && systemPane_ != 2)) {
            sampledPerformancePane_ = -1;
            return;
        }
        if (overlay_ != Overlay::None) return;
        const Uint32 interval = systemPane_ == 1 && (clockResetExpected_ || clockPending_) ? 350 :
            (systemPane_ == 2 && fanBoost_.active() ? 1000 : 3000);
        if (sampledPerformancePane_ == systemPane_ && now - performanceTick_ < interval) return;
        performanceTick_ = now;
        sampledPerformancePane_ = systemPane_;
        if (systemPane_ == 1) {
            refreshClockState();
            checkClockReset(now);
            checkClockOverride(now);
        } else {
            fanState_ = fanBoost_.refresh();
            addTemperatureSample(fanState_.temperatures.socC, now);
            if (fanBoost_.active() && R_FAILED(fanState_.result)) stopFanBoost();
        }
    }

    void updateMetrics() {
        const bool extended = page_ == Page::System;
        const Uint32 now = SDL_GetTicks();
        if (extended && systemPane_ == 0) {
            if (!monitorTemperatureTick_ || now - *monitorTemperatureTick_ >= 5000) {
                monitorTemperatures_ = performance::readFanTemperatures();
                monitorTemperatureTick_ = now;
                addTemperatureSample(monitorTemperatures_.socC, now);
            }
            if (!memoryTick_ || now - *memoryTick_ >= 1000) {
                const auto next = system_memory::read();
                if (R_FAILED(next.result) && (!memoryTick_ || next.result != memory_.result))
                    native_home::logLifecycle("memory-system", "rc=0x%08X pool=%u", next.result, next.pool);
                memory_ = next;
                memoryTick_ = now;
            }
        } else {
            memoryTick_.reset();
            monitorTemperatureTick_.reset();
        }
        if (metricsReady_ && extended == sampledExtended_ && now - metricsTick_ < (extended ? 5000 : 2500)) return;
        metrics_ = premium::sample(extended);
        if (metrics_.network != "WLAN" && metrics_.network != "LAN" && shieldMode_ != ShieldMode::Offline) {
            bool localWifi = false;
            if (R_SUCCEEDED(wifiConnection_.poll(localWifi)) && localWifi) metrics_.network = "WLAN";
        }
        metricsReady_ = true;
        sampledExtended_ = extended;
        metricsTick_ = now;
    }


    SDL_Color paletteDivider() const {
        if (themes_.active().original()) return uiColor(glass::Divider);
        const auto c = themes_.active().palette.icon;
        return {c.r, c.g, c.b, glass::Divider.a};
    }

    void syncTheme() {
        const auto& spec = themes_.active();
        Cyan = uiColor(spec.palette.accent);
        White = uiColor(spec.palette.text);
        Muted = uiColor(spec.palette.muted);
        InactiveIcon = uiColor(spec.palette.icon);
        coverflow_.setTheme(spec);
        themeTime_ = 0;
    }

    void applyPreferences() {
        ui_.setLanguage(preferences_.language);
        applyProfileRender();
        coverflow_.setStyle(preferences_.reflections, preferences_.rounding, preferences_.shadows, preferences_.intensity);
    }

    void savePreferences() {
        applyPreferences();
        if (!premium::savePreferences(preferences_)) notice("Einstellung aktiv. Speichern auf microSD fehlgeschlagen.");
    }

    void editPreference(int setting) {
        auto& p = preferences_;
        switch (setting) {
            case 0: p.motion = !p.motion; break;
            case 1:
                if (!p.customBackground) {
                    if (!p.backgroundPath.empty()) customBackground_.reset(premium::localImage(renderer_, p.backgroundPath));
                    if (!customBackground_) {
                        notice("Wähle zuerst ein lesbares Hintergrundbild.");
                        return;
                    }
                }
                p.customBackground = !p.customBackground;
                break;
            case 2:
                openFileBrowser("sdmc:/", true);
                return;
            case 5: p.transparency = p.transparency >= 100 ? 50 : std::min(100, p.transparency + 10); break;
            case 6: p.intensity = p.intensity >= 150 ? 50 : std::min(150, p.intensity + 25); break;
            case 7: p.reflections = !p.reflections; break;
            case 8: p.rounding = p.rounding >= 20 ? 0 : p.rounding + 4; break;
            case 9: p.shadows = p.shadows == 100 ? 0 : p.shadows + 25; break;
            case 10: p.analog = !p.analog; break;
            case 11: p.quickKey = !p.quickKey; break;
            case 12: p.glassEffects = !p.glassEffects; break;
            case 13: p.coverSweep = !p.coverSweep; break;
            case 14: p.shortcutPulse = !p.shortcutPulse; break;
            case 15: p.effectLevel = (p.effectLevel + 1) % 3; break;
            case 16: flipLibraryView(); return;
            case 17:
                p.libraryView.columns = p.libraryView.columns == 6 ? 4 : p.libraryView.columns + 1;
                resetGridScroll();
                break;
            default: notice(premium::Unavailable); return;
        }
        savePreferences();
    }

    void scroll(int direction) {
        auto turn = [direction](size_t& page) {
            if (direction > 0) ++page;
            else if (page) --page;
        };
        if (page_ == Page::Apps) { turn(appPage_); appIcons_.clear(); }
        else if (page_ == Page::Cheats) turn(cheatPage_);
        else { turn(filePage_); preview_.reset(); videoDetails_.reset(); }
        row_ = 1;
        column_ = page_ == Page::Cheats ? cheatTab_ : 0;
    }

    bool interactiveReport() const {
        return section_ == Section::Contents || section_ == Section::Saves || section_ == Section::Mods;
    }

    bool spatialPage() const {
        return overlay_ == Overlay::None && page_ != Page::Home &&
            (page_ != Page::Detail || interactiveReport());
    }

    bool focusCheatControl(Action action) {
        const auto end = controls_.begin() + controlCount_;
        const auto target = std::find_if(controls_.begin(), end, [&](const Control& item) {
            return item.action == action && (action != Action::CheatEntry || item.parameter == cheatEntry_);
        });
        if (target == end) return false;
        row_ = target->row;
        column_ = target->column;
        return true;
    }

    bool moveDesignShortcut(const Control& current, int dx, int dy) {
        if (page_ != Page::Design || settingsPane_ != 0 || overlay_ != Overlay::None || previewTheme_)
            return false;
        int row = 0;
        int column = 0;
        if (!dy && dx > 0 && current.action == Action::Pane && current.parameter == 0) {
            row = 1;
            column = 1;
        } else if (dy > 0 && (current.action == Action::ThemeCategory || current.action == Action::TvSizeOpen)) {
            row = 1;
            column = current.action == Action::ThemeCategory ? 3 : 5;
        } else if (dy < 0 && current.action == Action::Theme) {
            row = 0;
            column = current.column <= 3 ? 3 : 5;
        } else if (dy > 0 && current.action == Action::Theme) {
            row = 2;
            column = current.column <= 3 ? 1 : 4;
        } else if (dy < 0 && current.action == Action::Preference &&
                   (current.parameter == 0 || current.parameter == 12)) {
            row = 1;
            column = current.parameter == 0 ? 1 : 4;
        } else return false;
        const auto end = controls_.begin() + controlCount_;
        const auto target = std::find_if(controls_.begin(), end, [&](const Control& item) {
            return item.row == row && item.column == column;
        });
        if (target == end) return false;
        row_ = target->row;
        column_ = target->column;
        return true;
    }

    void moveSpatial(int dx, int dy) {
        if (overlay_ == Overlay::Credits && dy) { scrollCredits(dy); return; }
        if ((!dx && !dy) || !controlCount_) return;
        const Control* current = nullptr;
        for (size_t i = 0; i < controlCount_; ++i)
            if (focus(controls_[i].row, controls_[i].column)) { current = &controls_[i]; break; }
        const bool parentalContent = parentalContentFocused();
        if (!current && parentalContent) {
            const auto end = controls_.begin() + controlCount_;
            const auto first = std::find_if(controls_.begin(), end, [](const Control& item) {
                return item.action == Action::ParentalCommand;
            });
            if (first == end) return;
            row_ = first->row;
            column_ = first->column;
            current = &*first;
        }
        if (!current) { focusControl(controls_[0]); return; }
        const bool currentPaneLocked = current->action == Action::Pane && paneNeedsPin(page_, current->parameter);
        const bool split = splitNavigation();
        const bool inSidebar = split && sidebarControl(*current);
        if (inSidebar && !dy && dx < 0) return;
        if (inSidebar && !dy && dx > 0 && !currentPaneLocked && restoreContentFocus()) return;
        if (moveDesignShortcut(*current, dx, dy)) return;
        if (page_ == Page::Cheats && overlay_ == Overlay::None && cheatTab_ == 0 && !dy) {
            if (dx > 0 && current->action == Action::RefreshCheats &&
                focusCheatControl(Action::CheatDisableAll)) return;
            if (dx < 0 && current->action == Action::CheatDisableAll &&
                focusCheatControl(Action::RefreshCheats)) return;
            const bool fromSearch = current->action == Action::Search && cheatEntry_ >= 0;
            if (dx > 0 && (current->action == Action::CheatEntry || fromSearch)) {
                if ((current->parameter == cheatEntry_ || fromSearch) &&
                    (focusCheatControl(Action::ApplyCheat) || focusCheatControl(Action::CheatInstall) ||
                     focusCheatControl(Action::CheatStartup))) return;
                focusCheatControl(Action::RefreshCheats);
                return;
            }
            if (dx < 0 && (current->action == Action::ApplyCheat || current->action == Action::CheatInstall ||
                           current->action == Action::CheatStartup || current->action == Action::RefreshCheats) &&
                focusCheatControl(Action::CheatEntry)) return;
        }
        if (followPagedList(*current, dy)) return;
        const Control* best = nullptr;
        std::optional<home_nav::Rank> bestRank;
        for (size_t i = 0; i < controlCount_; ++i) {
            const auto& candidate = controls_[i];
            if (currentPaneLocked && !sidebarControl(candidate)) continue;
            if (parentalContent && candidate.action != Action::ParentalCommand) continue;
            if (split) {
                const bool sidebar = sidebarControl(candidate);
                if (dy && sidebar != inSidebar) continue;
                if (!dy && sidebar) continue;
            }
            const auto score = home_nav::rank(current->box, candidate.box, dx, dy);
            if (!score || (split && !inSidebar && !dy && score->lane != 0)) continue;
            if (!bestRank || *score < *bestRank) { bestRank = score; best = &candidate; }
        }
        if (!best && split && !inSidebar && !dy && dx < 0 && !parentalContent) {
            focusSidebar(*current);
            return;
        }
        if (best) {
            row_ = best->row;
            column_ = best->column;
            if (best->action == Action::CheatPreviewEntry)
                focusCheatPreview(static_cast<std::size_t>(best->parameter));
            else if (best->action == Action::ControllerTab ||
                     (best->action == Action::Pane && !paneNeedsPin(page_, best->parameter))) execute(*best);
        }
    }

    bool glassDialogOpen() const {
        return overlay_ == Overlay::Credits || overlay_ == Overlay::StorageRemoval || overlay_ == Overlay::Users || overlay_ == Overlay::Controllers ||
               overlay_ == Overlay::ClockOverride || overlay_ == Overlay::ClockReset || overlay_ == Overlay::TvSize ||
               overlay_ == Overlay::GameUpdateRequired ||
               overlay_ == Overlay::WifiProfiles || overlay_ == Overlay::NetworkShield || overlay_ == Overlay::RemoveGameContent || overlay_ == Overlay::SaveTools ||
               overlay_ == Overlay::SupportLinks ||
               overlay_ == Overlay::SupportInstallConfirm || overlay_ == Overlay::CheatWorkflow || overlay_ == Overlay::ModManager ||
               overlay_ == Overlay::SaveTransfer || overlay_ == Overlay::HomeUpdate;
    }

    void showGlassDialog(Overlay overlay) {
        dialogPreviousRow_ = row_;
        dialogPreviousColumn_ = column_;
        showOverlay(overlay);
        controlCount_ = 0;
    }

    void profileDialog() {
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 170});
        ui_.panel({100, 69, 1080, 582});
        const auto* title = library_->cached(selected_);
        if (title && title->cover) ui_.roundedImage(title->cover, {135, 103, 68, 68}, 10);
        const int textX = title && title->cover ? 224 : 135;
        ui_.label("Benutzer auswählen", textX, 102, 34, White, 860);
        if (title) ui_.label(title->name, textX, 146, 20, Muted, 860, Graphics::Content::Verbatim);
        ui_.line(135, 190, 1145, 190, paletteDivider());

        constexpr int perRow = 4;
        constexpr int pitch = 224;
        const int firstY = profileCount_ <= perRow ? 263 : 215;
        for (int i = 0; i < profileCount_; ++i) {
            const int gridRow = i / perRow;
            const int gridColumn = i % perRow;
            const int rowCount = std::min(perRow, profileCount_ - gridRow * perRow);
            const SDL_Rect card{640 - (rowCount * pitch - 14) / 2 + gridColumn * pitch,
                                firstY + gridRow * 159, 210, 142};
            const bool selected = focus(gridRow, gridColumn);
            ui_.panel(card, selected);
            const SDL_Rect avatar{card.x + 63, card.y + 12, 84, 84};
            if (profiles_[i].avatar) ui_.roundedImage(profiles_[i].avatar.get(), avatar, 16);
            else {
                ui_.roundedRect(avatar, {21, 58, 79, 230});
                ui_.centered(std::to_string(i + 1), avatar, 37, selected ? Cyan : White);
            }
            ui_.centered(profiles_[i].name, {card.x + 10, card.y + 101, 190, 31}, 20, selected ? Cyan : White, Graphics::Content::Verbatim);
            add(card, Action::SelectProfile, gridRow, gridColumn, i);
        }
        ui_.line(135, 545, 1145, 545, paletteDivider());
        ui_.label("A  Auswählen     B  Zurück", 135, 574, 18, Muted, 487);
        refButton({753, 566, 392, 55}, "Nintendo-Benutzerauswahl öffnen", Action::SystemProfiles, 2, 0);
    }

    void controllerDialog() {
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 170});
        ui_.panel({108, 72, 1064, 568});
        ui_.panel({138, 101, 56, 54}, false, true);
        mark(1, 156, 118, Cyan);
        ui_.label("Controller", 211, 94, 34, White, 665);
        ui_.label("Verbundene Eingabegeräte", 212, 137, 18, Muted, 661);
        ui_.line(138, 180, 1140, 180, paletteDivider());

        int connected = 0;
        for (int i = 0; i < 9; ++i) {
            const auto id = i == 0 ? HidNpadIdType_Handheld : static_cast<HidNpadIdType>(i - 1);
            const auto styles = hidGetNpadStyleSet(id);
            if (!styles) continue;
            using ReadState = size_t (*)(HidNpadIdType, HidNpadCommonState*, size_t);
            ReadState readState = nullptr;
            const char* type = nullptr;
            if (styles & HidNpadStyleTag_NpadHandheld) {
                readState = hidGetNpadStatesHandheld;
                type = "Joy-Con an der Konsole";
            } else if (styles & HidNpadStyleTag_NpadJoyDual) {
                readState = hidGetNpadStatesJoyDual;
                type = "Joy-Con-Paar";
            } else if (styles & HidNpadStyleTag_NpadJoyLeft) {
                readState = hidGetNpadStatesJoyLeft;
                type = "Joy-Con links";
            } else if (styles & HidNpadStyleTag_NpadJoyRight) {
                readState = hidGetNpadStatesJoyRight;
                type = "Joy-Con rechts";
            } else if (styles & HidNpadStyleTag_NpadFullKey) {
                readState = hidGetNpadStatesFullKey;
                type = "Controller im Pro-Layout";
            }
            HidNpadCommonState state{};
            if (!readState || readState(id, &state, 1) == 0 || !(state.attributes & HidNpadAttribute_IsConnected))
                continue;

            const SDL_Rect card{138 + connected % 3 * 338, 204 + connected / 3 * 86, 326, 72};
            ++connected;
            ui_.panel(card);
            mark(1, card.x + 17, card.y + 25, Cyan);
            ui_.label(type, card.x + 52, card.y + 10, 18, White, card.w - 66);
            const std::string slot = i == 0 ? "Handheld" : "Spieler " + std::to_string(i);
            ui_.label(slot, card.x + 52, card.y + 41, 16, Muted, 120);
            HidPowerInfo power{};
            hidGetNpadPowerInfoSingle(id, &power);
            if (power.is_powered || power.is_charging) {
                if (power.is_charging) ui_.label("Lädt", card.x + 206, card.y + 41, 16, Muted, 39);
                const auto level = std::min(power.battery_level, 4u);
                for (unsigned bar = 0; bar < 4; ++bar)
                    ui_.roundedRect({card.x + 249 + static_cast<int>(bar) * 15, card.y + 47, 10, 8},
                                    bar < level ? Cyan : paletteDivider());
            }
        }

        const auto count = std::to_string(connected) + (connected == 1 ? " Gerät erkannt" : " Geräte erkannt");
        ui_.centered(count, {894, 108, 246, 36}, 16, connected ? Cyan : Muted);
        if (!connected) {
            ui_.panel({138, 234, 1002, 137});
            ui_.centered("Keine Eingabegeräte in dieser HOME-Sitzung erkannt.", {158, 264, 962, 45}, 22, Muted);
        }

        ui_.line(138, 468, 1140, 468, paletteDivider());
        ui_.label("Für Kopplung und weitere Optionen öffnet sich das Nintendo-Systemfenster.",
                  138, 485, 18, Muted, 1002);
        refButton({138, 530, 320, 58}, "Koppeln / Reihenfolge", Action::GripOrder, 0, 0, 1);
        refButton({474, 530, 410, 58}, "Nintendo-Controlleroptionen", Action::SystemControllers, 0, 1, 4);
        refButton({900, 530, 240, 58}, "Zurück", Action::Cancel, 0, 2);
    }

    bool handlePin(overclock_pin::Outcome outcome) {
        using overclock_pin::Outcome;
        switch (outcome) {
            case Outcome::Accepted: return true;
            case Outcome::Cancelled: break;
            case Outcome::Wrong: notice("Die PIN ist falsch."); break;
            case Outcome::Mismatch: notice("Die beiden PIN-Eingaben stimmen nicht überein."); break;
            case Outcome::Wait: notice("Zu viele falsche PIN-Eingaben. Warte 30 Sekunden."); break;
            case Outcome::Error: notice("PIN-Aktion fehlgeschlagen."); break;
        }
        return false;
    }


    void openClockDialog(int module) {
        if (page_ != Page::System || systemPane_ != 1 || overlay_ != Overlay::None ||
            clockResetExpected_ || clockPending_ || module < 0 || module >= static_cast<int>(clockNames.size())) return;
        if (!allowArea(ProtectedArea::Performance)) return;
        clockEditing_ = static_cast<performance::Clock>(module);
        refreshClockState();
        if (clockState_.status != performance::ClockStatus::Ready) {
            notice("Der sys-clk-Dienst ist zurzeit nicht verfügbar.");
            return;
        }
        const auto rc = performance::readClockChoices(clockEditing_, clockState_, clockChoices_);
        if (R_FAILED(rc)) {
            showActionFailure("Taktliste", rc);
            return;
        }
        const auto index = static_cast<std::size_t>(clockEditing_);
        clockChoiceHz_ = clockState_.overrideHz[index];
        clockAutomaticHz_ = clockChoiceHz_ ? clockReferenceHz_[index] : clockState_.currentHz[index];
        showGlassDialog(Overlay::ClockOverride);
    }

    void applyClockDialog() {
        if (overlay_ != Overlay::ClockOverride) return;
        const auto selected = clockChoiceHz_;
        const auto module = static_cast<std::size_t>(clockEditing_);
        const auto previous = clockState_.overrideHz[module];
        closeOverlay();
        if (selected == previous) return;
        const auto rc = performance::applyClockOverride(clockEditing_, selected, clockState_);
        sampledPerformancePane_ = -1;
        if (R_FAILED(rc)) showActionFailure("Taktänderung", rc);
        else {
            if (selected) clockOverrideSeen_[module] = true;
            clockPending_ = performance::PendingClockOverride{
                clockState_.applicationId, clockState_.profile, module, selected, previous};
            clockPendingTick_ = SDL_GetTicks();
        }
    }

    void openClockReset() {
        if (page_ != Page::System || systemPane_ != 1 || overlay_ != Overlay::None || clockResetExpected_ || clockPending_) return;
        refreshClockState();
        if (clockState_.status != performance::ClockStatus::Ready) {
            notice("Der sys-clk-Dienst ist zurzeit nicht verfügbar.");
        } else if (!hasClockOverrides(clockState_)) {
            notice("CPU, GPU und RAM stehen bereits auf Automatik.");
        } else if (allowArea(ProtectedArea::Performance)) {
            showGlassDialog(Overlay::ClockReset);
        }
    }

    void applyClockReset() {
        if (overlay_ != Overlay::ClockReset) return;
        const auto requested = clockState_;
        const auto outcome = performance::resetClockOverrides(requested);
        closeOverlay();
        sampledPerformancePane_ = -1;
        if (R_FAILED(outcome.result)) {
            showActionFailure(outcome.accepted ? "Reset nur teilweise übergeben" : "Takt-Reset", outcome.result);
            return;
        }
        clockResetExpected_ = requested;
        clockResetTick_ = SDL_GetTicks();
    }

    void clockDialog() {
        const auto module = static_cast<std::size_t>(clockEditing_);
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 210});
        ui_.panel({237, 114, 806, 492});
        ui_.label(std::string(clockNames[module]) + "-Takt einstellen", 278, 148, 34, White, 714);
        ui_.label("Übertakten auf eigene Gefahr", 278, 198, 22, {255, 196, 127, 255}, 714);
        ui_.wrappedLabel("Höhere Taktraten können zu stärkerer Erwärmung, Abstürzen, Datenverlust oder Schäden führen. "
                         "Die Vorgabe gilt systemweit bis zum Entfernen oder Neustart.",
                         {278, 239, 725, 72}, 18, White);
        ui_.line(278, 313, 1003, 313, paletteDivider());
        const auto current = clockFrequency(clockState_.currentHz[module]);
        ui_.centered("Ist-Takt: " + current + "    ·    Aktive Vorgabe: " + clockOverride(clockState_.overrideHz[module]),
                     {278, 325, 725, 44}, 18, Muted);
        ui_.centered("Standard  −  neue Vorgabe", {384, 373, 513, 29}, 18, Muted);
        ui_.centered(clockStandard(module) + "  −  " + clockOverride(clockChoiceHz_), {384, 411, 513, 54}, 26, White);
        // Keep both buttons in the focus order when the selection reaches a limit.
        refButton({278, 403, 96, 63}, "−", Action::ClockAdjust, 1, 0, -1, -1);
        refButton({907, 403, 96, 63}, "+", Action::ClockAdjust, 1, 1, -1, 1);
        refButton({278, 506, 348, 58}, "Abbrechen", Action::Cancel, 0, 0);
        refButton({653, 506, 350, 58}, "Übernehmen", Action::ClockApply, 0, 1);
    }

    void clockResetDialog() {
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 210});
        ui_.panel({237, 128, 806, 478});
        ui_.label("Auf Standard zurücksetzen", 278, 167, 34, White, 725);
        ui_.wrappedLabel("Die temporären Vorgaben für CPU, GPU und RAM werden entfernt. "
                         "Gespeicherte sys-clk-Profile bleiben erhalten.",
                         {278, 224, 725, 74}, 22, White);
        for (std::size_t i = 0; i < clockNames.size(); ++i) {
            const int y = 311 + 48 * static_cast<int>(i);
            const auto hz = clockState_.overrideHz[i];
            ui_.label(clockNames[i], 278, y, 22, Muted, 110);
            ui_.label(hz ? clockFrequency(hz) + "  −  Automatik" : "Automatik",
                      427, y, 22, White, 574);
        }
        refButton({278, 506, 348, 58}, "Abbrechen", Action::Cancel, 0, 0);
        refButton({653, 506, 350, 58}, "Zurücksetzen", Action::ClockResetApply, 0, 1);
    }

    void openSupportLinks(int topic) {
        if (page_ != Page::System || overlay_ != Overlay::None ||
            topic < 0 || topic >= static_cast<int>(support_links::Topics.size())) return;
        supportTopic_ = static_cast<support_links::Topic>(topic);
        showGlassDialog(Overlay::SupportLinks);
    }

    void startSupportDownload(bool install) {
        const auto expectedOverlay = install ? Overlay::SupportInstallConfirm : Overlay::SupportLinks;
        if (overlay_ != expectedOverlay || download_.busy() || moduleInstaller_.busy()) return;
        const auto& info = support_links::Topics[static_cast<std::size_t>(supportTopic_)];
        if (!info.asset) return;
        if (install && supportTopic_ == support_links::Topic::Mission &&
            support_install::missionArchivePresent(*info.asset)) {
            showOverlay(Overlay::SupportLinks);
            controlCount_ = 0;
            installationTopic_ = supportTopic_;
            missionInstallUnconfirmed_ = false;
            installationPending_ = moduleInstaller_.start(support_install::Module::Mission, *info.asset);
            return;
        }
        if (worker_.busy()) { notice("Eine andere NEBULØX-Aufgabe läuft. Bitte danach erneut versuchen."); return; }
        const auto topic = supportTopic_;
        if (!onlineAllowed([this, install, topic] {
                if (supportTopic_ == topic) startSupportDownload(install);
            })) return;
        if (install) {
            showOverlay(Overlay::SupportLinks);
            controlCount_ = 0;
        }
        if (installationTopic_ == supportTopic_) installationTopic_.reset();
        activeDownload_ = supportTopic_;
        if (download_.start(*info.asset)) {
            supportHttpsScope_ = shieldHttpsScope();
            if (install) installAfterDownload_ = supportTopic_;
        } else notice("Download konnte nicht gestartet werden.");
    }

    void cancelSupportDownload() {
        installAfterDownload_.reset();
        download_.cancel();
    }

    void openSupportInstallPreview() {
        if (overlay_ != Overlay::SupportLinks || download_.busy() || moduleInstaller_.busy()) return;
        if (!support_links::Topics[static_cast<std::size_t>(supportTopic_)].asset) return;
        showOverlay(Overlay::SupportInstallConfirm);
        controlCount_ = 0;
    }

    void pollSupportInstallation() {
        if (supportHttpsScope_ && !download_.busy()) {
            const auto result = download_.state();
            if (result == support_download::State::Saved)
                noteShieldHttps(*supportHttpsScope_, true);
            else if (result == support_download::State::NetworkError)
                noteShieldHttps(*supportHttpsScope_, false);
            supportHttpsScope_.reset();
        }
        if (installAfterDownload_ && !download_.busy()) {
            const auto topic = *installAfterDownload_;
            installAfterDownload_.reset();
            const auto status = download_.state();
            if (status == support_download::State::Saved || status == support_download::State::AlreadyPresent) {
                const auto module = topic == support_links::Topic::Clock ? support_install::Module::Clock
                                                                        : support_install::Module::Mission;
                const auto& info = support_links::Topics[static_cast<std::size_t>(topic)];
                installationTopic_ = topic;
                installationPending_ = moduleInstaller_.start(module, *info.asset);
            }
        }
        if (installationPending_ && !moduleInstaller_.busy()) {
            installationPending_ = false;
            if (installationTopic_ == support_links::Topic::Mission) {
                refreshMissionCenter();
                const auto state = moduleInstaller_.state();
                if (state == support_install::State::Installed || state == support_install::State::AlreadyPresent) {
                    missionInstallUnconfirmed_ =
                        missionStatus_.installation != mission_control::Installation::Release0161 || !missionStatus_.startupFlag;
                    missionRestartRequired_ = !missionInstallUnconfirmed_ &&
                        (state == support_install::State::Installed || missionRestartRequired_);
                    native_home::logLifecycle("mission-post-install", "sd=%d boot=%d process=0x%08X",
                        static_cast<int>(missionStatus_.installation), missionStatus_.startupFlag, missionStatus_.processResult);
                }
            }
            if (moduleInstaller_.state() == support_install::State::Installed && !missionInstallUnconfirmed_)
                notice("Neustart erforderlich");
        }
    }

    std::string supportInstallationStatus() const {
        if (installationTopic_ != supportTopic_) return {};
        using support_install::State;
        if (supportTopic_ == support_links::Topic::Mission && missionInstallUnconfirmed_)
            return "Installation auf der microSD konnte nicht bestätigt werden.";
        switch (moduleInstaller_.state()) {
            case State::Running: return "Installation läuft · Dateien werden geprüft";
            case State::Installed: return supportTopic_ == support_links::Topic::Mission
                ? "Installation erfolgreich · Neustart erforderlich" : "Neustart erforderlich";
            case State::AlreadyPresent: return "Die Moduldateien sind bereits vorhanden.";
            case State::ArchiveMissing: return "Installationsarchiv fehlt.";
            case State::VerificationFailed: return "ZIP-Prüfsumme weicht ab. Installation gestoppt.";
            case State::ContentRejected: return "ZIP-Inhalt weicht vom Originalpaket ab.";
            case State::SourceArchive: return "Quellcode-Archiv erkannt. Verwende das offizielle MissionControl-Release-ZIP.";
            case State::Incompatible: return "Firmware oder Atmosphère ist für dieses MissionControl-Paket nicht freigegeben.";
            case State::CompatibilityUnknown: return "Atmosphère konnte nicht bestätigt werden. Installation gestoppt.";
            case State::StorageError: return "Installation vor dem Schreiben der Zieldateien gestoppt.";
            case State::RolledBack: return "Installation fehlgeschlagen. Änderungen wurden zurückgenommen.";
            case State::RecoveryRequired: return "Installationszustand prüfen. Wiederherstellung kann erforderlich sein.";
            case State::Idle: return {};
        }
        return {};
    }

    void supportInstallConfirmDialog() {
        const auto& info = support_links::Topics[static_cast<std::size_t>(supportTopic_)];
        const bool clock = supportTopic_ == support_links::Topic::Clock;
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 183});
        ui_.panel({125, 90, 1030, 539});
        ui_.label(clock ? "sys-clk installieren" : "MissionControl installieren", 167, 121, 34, White, 945);
        ui_.label(info.asset->fileName, 167, 178, 22, Cyan, 945, Graphics::Content::Verbatim);
        ui_.wrappedLabel(clock ? "Gleiche Firmware und Atmosphère zuerst mit den offiziellen Release-Hinweisen ab. "
                         "NEBULØX bestätigt die Kompatibilität deiner Kombination nicht." :
                         "Das offizielle Release-ZIP wird von GitHub geladen, falls es lokal fehlt. Die Installation prüft Firmware und Atmosphère.",
                         {167, 225, 945, 86}, 22, White);
        ui_.label(clock ? "SD: atmosphere/contents/00FF0000636C6BFF, config/sys-clk und switch"
                        : "SD: atmosphere/contents/010000000000bd00, exefs_patches und config/MissionControl",
                  167, 327, 18, Muted, 945);
        ui_.wrappedLabel("Vorhandene Moduldateien werden vor dem Austausch gesichert. "
                         "Die Dateien gelten für Atmosphère-Starts von dieser SD-Karte.",
                         {167, 389, 945, 95}, 18, Muted);
        refButton({167, 542, 266, 54}, "Abbrechen", Action::Cancel, 0, 0);
        refButton({710, 542, 400, 54}, "Prüfen und installieren", Action::SupportInstallStart, 0, 1);
    }

    std::string supportDownloadStatus() const {
        if (activeDownload_ != supportTopic_)
            return download_.busy() ? "Ein anderer Download läuft." : "";
        using support_download::State;
        switch (download_.state()) {
            case State::Running: return "Download läuft · " + std::to_string(download_.percent()) + " %";
            case State::Saved: return "ZIP geprüft und in NEBULOX/downloads gespeichert.";
            case State::AlreadyPresent: return "Die Datei liegt bereits in NEBULOX/downloads.";
            case State::StorageError: return "Speichern fehlgeschlagen. Prüfe die microSD.";
            case State::NetworkError: {
                constexpr u64 FirstPlausibleTimestamp = 1'577'836'800; // 2020-01-01 UTC
                u64 timestamp = 0;
                if (R_SUCCEEDED(timeGetCurrentTime(TimeType_UserSystemClock, &timestamp)) &&
                    timestamp < FirstPlausibleTimestamp)
                    return "Bitte überprüfe Datum und Uhrzeit deiner Konsole. Ein falsches Systemdatum kann sichere Downloads verhindern.";
                return "GitHub konnte nicht erreicht werden. Nutze den QR-Code.";
            }
            case State::VerificationFailed: return "Prüfsumme weicht ab. Öffne die Release-Seite.";
            case State::Canceled: return "Download abgebrochen.";
            case State::Idle: return "";
        }
        return "";
    }

    void drawSupportQr(const support_links::Qr& qr, int centerX, int top) {
        constexpr int cell = 5;
        constexpr int quiet = 4 * cell;
        const int width = qr.size * cell + 2 * quiet;
        const int left = centerX - width / 2;
        ui_.rect({left, top, width, width}, {255, 255, 255, 255});
        for (int row = 0; row < qr.size; ++row) {
            const auto bits = qr.rows[row];
            for (int col = 0; col < qr.size;) {
                if (((bits >> col) & 1u) == 0) { ++col; continue; }
                const int start = col;
                while (col < qr.size && ((bits >> col) & 1u)) ++col;
                ui_.rect({left + quiet + start * cell, top + quiet + row * cell, (col - start) * cell, cell},
                         {0, 0, 0, 255});
            }
        }
    }


    void drawInstallFailure(const support_install::CommitResult& details) {
        const auto verbatim = Graphics::Content::Verbatim;
        const auto detailLine = [&](const support_install::InstallFailure& failure, int y) {
            constexpr std::pair<std::string_view, const char*> phases[]{
                {"archive-read", "ZIP lesen"}, {"worker", "Installationsstart"},
                {"preflight", "Ziele und Speicherplatz prüfen"}, {"staging", "Dateien vorbereiten"},
                {"backup", "Sicherung erstellen"}, {"journal", "Transaktion protokollieren"},
                {"deactivate", "Alten Autostart sichern"}, {"publish", "Dateien übernehmen"},
                {"activate", "Autostart einrichten"}, {"finalize", "Installation abschließen"},
                {"rollback", "Vorherigen Stand wiederherstellen"},
            };
            const auto phase = std::ranges::find_if(phases, [&](const auto& phase) { return phase.first == failure.phase; });
            ui_.label(phase == std::end(phases) ? failure.phase : phase->second, 161, y, 22, White, 958);
            char result[16]{};
            if (failure.result) std::snprintf(result, sizeof(result), "0x%08X", failure.result);
            std::string diagnostic = failure.operation;
            diagnostic += " · ";
            if (failure.code) diagnostic += failure.code;
            if (failure.result) {
                if (failure.code) diagnostic += ' ';
                diagnostic += result;
            }
            ui_.label(diagnostic, 161, y + 31, 18, Cyan, 958, verbatim);
            ui_.wrappedLabel(failure.path, {161, y + 57, 958, 40}, 18, Muted, verbatim);
        };

        ui_.panel({142, 206, 995, 325});
        detailLine(details.failure, 223);
        if (details.recoveryFailure.operation) detailLine(details.recoveryFailure, 322);
        if (!details.backupDir.empty()) {
            ui_.label(details.backupVerified ? "Wiederherstellungsprotokoll geprüft" : "Sicherungsordner noch ungeprüft",
                      161, 446, 18, White, 958);
            ui_.label(details.backupDir, 161, 475, 18, Muted, 958, verbatim);
        }
    }

    void supportLinksDialog() {
        const auto& info = support_links::Topics[static_cast<std::size_t>(supportTopic_)];
        ui_.rect({0, 0, Width, Height}, {0, 5, 12, 183});
        ui_.panel({100, 52, 1080, 606});
        ui_.label(info.title, 142, 82, 34, White, 995);
        ui_.wrappedLabel(info.description, {142, 137, 995, 65}, 21, Muted);
        const auto* details = installationTopic_ == supportTopic_ ? moduleInstaller_.details() : nullptr;
        if (details && details->failure.operation) drawInstallFailure(*details);
        for (std::size_t i = 0; (!details || !details->failure.operation) && i < info.sources.size(); ++i) {
            const auto& link = info.sources[i];
            const int left = 142 + static_cast<int>(i) * 510;
            ui_.panel({left, 206, 485, 329});
            ui_.centered(link.label, {left + 8, 213, 469, 37}, 21, White);
            drawSupportQr(link.qr, left + 242, 253);
            ui_.centered(link.address, {left + 8, 499, 469, 30}, 16, Cyan, Graphics::Content::Verbatim);
        }
        if (info.asset) {
            const auto installStatus = supportInstallationStatus();
            const auto transferStatus = supportDownloadStatus();
            const auto status = installStatus.empty() ? transferStatus : installStatus;
            const auto backup = details && !details->failure.operation ? details->backupDir : std::string{};
            ui_.wrappedLabel(status.empty() ? info.asset->fileName : status,
                             {142, 539, 995, backup.empty() ? 43 : 25}, 18,
                             installStatus.empty() ? Muted : Cyan);
            if (!backup.empty()) ui_.label(backup, 142, 566, 16, Muted, 995, Graphics::Content::Verbatim);
        } else ui_.label("QR-Code mit dem Handy scannen.", 142, 548, 19, Muted, 995);
        if (moduleInstaller_.busy()) return;
        refButton({142, 588, 240, 50}, "Schließen", Action::Cancel, 0, 0);
        if (info.asset && download_.busy() && activeDownload_ == supportTopic_)
            refButton({845, 588, 292, 50}, "Download abbrechen", Action::SupportCancel, 0, 1);
        else if (info.asset && !download_.busy()) {
            refButton({459, 588, 240, 50}, "Nur ZIP laden", Action::SupportDownload, 0, 1);
            refButton({772, 588, 365, 50}, supportTopic_ == support_links::Topic::Mission && missionArchiveFound_
                      ? "Von microSD installieren" : "Herunterladen & installieren", Action::SupportInstallPreview, 0, 2);
        }
    }

    void modal() {
        controlCount_ = 0;
        if (overlay_ == Overlay::Credits) { creditsDialog(); return; }
        if (overlay_ == Overlay::TvSize) { tvSizeDialog(); return; }
        if (overlay_ == Overlay::HomeUpdate) { renderUpdateDialog(); return; }
        if (overlay_ == Overlay::ModManager) { modManagerDialog(); return; }
        if (overlay_ == Overlay::CheatWorkflow) { cheatWorkflowDialog(); return; }
        if (overlay_ == Overlay::Users) { profileDialog(); return; }
        if (overlay_ == Overlay::Controllers) { controllerDialog(); return; }
        if (overlay_ == Overlay::ClockOverride) { clockDialog(); return; }
        if (overlay_ == Overlay::ClockReset) { clockResetDialog(); return; }
        if (overlay_ == Overlay::GameUpdateRequired) { launchUpdateDialog(); return; }
        if (overlay_ == Overlay::WifiProfiles) { wifiProfilesDialog(); return; }
        if (overlay_ == Overlay::NetworkShield) { shieldDialog(); return; }
        if (overlay_ == Overlay::RemoveGameContent) { removalDialog(); return; }
        if (overlay_ == Overlay::StorageRemoval) { storageRemovalDialog(); return; }
        if (overlay_ == Overlay::SaveTools) { saveToolsDialog(); return; }
        if (overlay_ == Overlay::SaveTransfer) { transferDialog(); return; }
        if (overlay_ == Overlay::SupportLinks) { supportLinksDialog(); return; }
        if (overlay_ == Overlay::SupportInstallConfirm) { supportInstallConfirmDialog(); return; }
        if (overlay_ == Overlay::Quick) {
            const float progress = flow::smooth(quickProgress_);
            const int x = 1280 - static_cast<int>(545 * progress);
            ui_.rect({0, 0, Width, Height}, {0, 6, 10, static_cast<Uint8>(110 * progress)});
            ui_.setOpacity(progress);
            ui_.panel({x, 82, 509, 592});
            ui_.setOpacity(1);
            ui_.texture(logo_.get(), {x + 23, 106, 174, 31}, &Wordmark);
            status(x + 280, 106);
            ui_.line(x + 10, 149, x + 499, 149, paletteDivider());
            const auto* title = library_->count() ? library_->cached(selected_) : nullptr;
            if (title && title->cover) {
                ui_.setOpacity(0.85f);
                ui_.roundedImage(title->cover, {x + 247, 155, 253, 505}, 11);
                ui_.setOpacity(1);
                ui_.panel({x + 252, 543, 243, 103});
                ui_.centered(title->name, {x + 263, 573, 217, 55}, 18, White, Graphics::Content::Verbatim);
            }
            const char* names[]{"Spiel fortsetzen", "Cheats", "Mods", "Speicherdaten",
                                           "Screenshot", "Controller", "Leistung & Lüfter", "Beenden"};
            constexpr Action actions[]{Action::Resume, Action::Cheats, Action::GameSection, Action::GameSection,
                                         Action::Gallery, Action::PairController, Action::System, Action::Quit};
            int params[]{0, 0, static_cast<int>(Section::Mods), static_cast<int>(Section::Saves), 0, 0, 1, 0};
            constexpr int icons[]{14, 9, 4, 6, 7, 1, 13, 5};
            const bool performance = !parentalPolicy_.isHidden(ProtectedArea::Performance);
            const bool fan = !parentalPolicy_.isHidden(ProtectedArea::Fan);
            if (!performance && fan) {
                names[6] = "Lüftersteuerung";
                params[6] = 2;
            } else if (performance && !fan) names[6] = "Leistung";
            int slot = 0;
            for (int i = 0; i < 8; ++i) {
                if (hiddenAction(actions[i], params[i])) continue;
                const SDL_Rect box{x + 13, 155 + slot++ * 63, 227, 57};
                if (i == 0) tile(box, names[i], native_home::suspendedTitle() ? "Pausiertes Spiel" : "Kein pausiertes Spiel", actions[i], i, 0);
                else refButton(box, names[i], actions[i], i, 0, icons[i], params[i]);
            }
            return;
        }

        ui_.rect({0, 0, Width, Height}, {0, 6, 10, 179});
        ui_.panel({382, 211, 516, 270});
        ui_.label("Pausiertes Spiel schließen?", 406, 235, 34, White, 468);
        ui_.label("Nicht gespeicherter Fortschritt kann verloren gehen.", 406, 302, 22, Muted, 452);
        button({406, 371, 222, 56}, "Abbrechen", Action::Cancel, 0, 0);
        button({648, 371, 222, 56}, "Beenden", Action::Quit, 0, 1);
    }

    void launchSelectedHomebrew() {
        if (!allowArea(ProtectedArea::Homebrew)) return;
        const auto& path = apps_[appSelected_].path;
        homeMusic_.stop();
        const Result rc = native_home::launchHomebrew(path);
        if (R_SUCCEEDED(rc)) running_ = false;
        else showActionFailure("Homebrew-Start", rc);
    }

    void drawMenuSweep(float seconds) {
        const bool enabled = preferences_.glassEffects &&
            (page_ != Page::Detail || detailMotion_.ready()) &&
            (overlay_ != Overlay::Quick || (quickOpening_ && quickProgress_ >= .88f));
        const auto end = controls_.begin() + controlCount_;
        const auto active = std::find_if(controls_.begin(), end,
            [&](const Control& item) { return focus(item.row, item.column); });
        std::optional<polish::MenuFocus> key;
        if (active != end)
            key = polish::MenuFocus{static_cast<int>(page_), static_cast<int>(overlay_), active->row,
                                   active->column, static_cast<int>(active->action), active->parameter};
        const float animation = page_ == Page::Detail ? 1.f : profileAnimation();
        const auto light = menuSweep_.update(key, seconds, enabled && animation > 0);
        if (key && light.opacity > 0)
            ui_.panelSweep(active->box, light, animation * polish::intensity(preferences_.effectLevel));
    }

    void drawDashboard(float seconds) {
        chargeMonitor_.setVisible(true);
        homeMusic_.update(!musicPowerPending_ && preferences_.musicEnabled,
                          preferences_.musicTrack, preferences_.musicVolume);
        if (page_ == Page::Design && settingsPane_ == 1 && !musicListed_ && !musicListing_) refreshMusicList();
        const auto previousUsbState = homebrewUsb_.state();
        homebrewUsb_.update(page_ == Page::Apps && overlay_ == Overlay::None && !rawRestricted(), SDL_GetTicks());
        if (homebrewUsb_.state() == homebrew_usb::State::Failed &&
            previousUsbState != homebrew_usb::State::Failed) {
            native_home::logLifecycle("homebrew-usb-failed", "rc=0x%08X", homebrewUsb_.lastError());
        }
        if (pendingHomebrewLaunch_ && !homebrewUsb_.active()) {
            pendingHomebrewLaunch_ = false;
            launchSelectedHomebrew();
        }
        switch (themes_.poll(ui_)) {
            case themes::Engine::Result::Applied: syncTheme(); rescueSaveTheme_ = true; break;
            case themes::Engine::Result::Fallback:
                syncTheme();
                notice("Theme konnte nicht geladen werden. Blue Original ist aktiv.");
                break;
            case themes::Engine::Result::SaveFailed:
                syncTheme();
                notice("Theme aktiv. Speichern auf microSD fehlgeschlagen.");
                break;
            default: break;
        }
        updateThemeCenter();
        refreshThemeWallpaper();
        updateProfile();
        checkpointRescue();
        pollVideo();
        updateMetrics();
        updatePerformance();
        updateNetworkSettings();
        if (overlay_ == Overlay::Quick) {
            const float step = std::min(seconds, 0.066f) * 4;
            quickProgress_ = std::clamp(quickProgress_ + (quickOpening_ ? step : -step), 0.0f, 1.0f);
            if (!quickOpening_ && quickProgress_ == 0) closeOverlay();
        }
        if (page_ == Page::Detail) {
            detailMotion_.advance(seconds * themes_.active().layout.detailPace);
            const float blend = -std::expm1(-18.0f * std::clamp(seconds, 0.0f, 0.066f));
            for (size_t i = 0; i < tileHighlight_.size(); ++i) {
                const bool highlighted = overlay_ == Overlay::None && section_ == Section::Overview &&
                    detailMotion_.ready() && focus(1 + static_cast<int>(i), 0);
                tileHighlight_[i] = std::lerp(tileHighlight_[i], highlighted ? 1.0f : 0.0f, blend);
            }
            if (detailMotion_.closed()) restorePreviousView();
        }
        trackGameRead();
        controlCount_ = 0;
        coverHits_ = {};
        ui_.begin();
        const float animation = profileAnimation();
        const int drift = preferences_.motion ? static_cast<int>(5.0f * animation * std::sin(SDL_GetTicks() * 0.00045f)) : 0;
        const auto& activeTheme = themes_.active();
        const bool character = activeTheme.character();
        ui_.setCharacterMotion(preferences_.motion && animation > 0);
        const bool usingGallery = wallpaperThemeLoaded_ == static_cast<int>(themes_.active().id) && activeWallpaper_;
        const bool stockWallpaper = wallpaperThemeLoaded_ == static_cast<int>(themes_.active().id) && wallpaperDefault_;
        const bool usingCustom = !character && !stockWallpaper && preferences_.customBackground && customBackground_;
        const SDL_Rect backgroundBox = character ? SDL_Rect{0, 0, Width, Height} : SDL_Rect{-5 + drift, 0, Width + 10, Height};
        if (usingGallery) {
            ui_.useThemeBackdrop(seconds, wallpaperBackdrop_.get(), backgroundBox);
            ui_.texture(activeWallpaper_.get(), backgroundBox);
        } else if (!usingCustom && !themes_.active().original()) {
            ui_.useThemeBackdrop(seconds, themes_.backdrop(), backgroundBox);
            ui_.texture(themes_.image(), backgroundBox);
            if (themes_.active().id == themes::Id::Aurora && preferences_.motion && animation > 0 && !coverflow_.reduced()) {
                themeTime_ = std::fmod(themeTime_ + animation * std::clamp(seconds, 0.0f, 0.1f), 628.0f);
                themes::drawAuroraLight(renderer_, themeTime_);
            } else if (character && preferences_.motion && animation > 0 && !coverflow_.reduced()) {
                themeTime_ = std::fmod(themeTime_ + animation * std::clamp(seconds, 0.0f, 0.1f), 60.0f);
                themes::drawCharacterLight(renderer_, activeTheme, themeTime_);
            }
        } else if (usingCustom) {
            ui_.setGlassScene(seconds, preferences_.backgroundPath, backgroundBox);
            ui_.texture(customBackground_.get(), backgroundBox);
        } else {
            ui_.useThemeBackdrop(seconds, blueBackdrop_.get(), backgroundBox);
            ui_.texture(background_.get(), backgroundBox);
        }
        auto veil = uiColor(glass::Background);
        veil.a = character ? (page_ == Page::Home ? 62 : 101) : (page_ == Page::Power ? 25 : 44);
        ui_.rect({0, 0, Width, Height}, veil);
        if (gridHome()) gridTick(seconds);
        else if (page_ == Page::Home || page_ == Page::Detail || page_ == Page::Cheats) {
            const int game = page_ == Page::Cheats ? cheatGameIndex_ : selected_;
            const auto drag = coverTouchActive_ && coverTouchAvailable() && coverTouch_.dragging()
                ? std::optional<float>(coverTouch_.position()) : std::nullopt;
            coverflow_.update(*library_, game, seconds, drag);
            if (library_->count() > 0) coverflow_.background(library_->cached(game), seconds);
        }
        if (page_ == Page::Detail) {
            const auto shade = static_cast<Uint8>(105 * detailMotion_.pose().lift);
            ui_.rect({0, 102, Width, 555}, {1, 8, 16, shade});
        }
        if (page_ == Page::Home || page_ == Page::Favorites || page_ == Page::Files ||
            page_ == Page::Gallery || page_ == Page::AppInfo) header();
        else if (page_ != Page::Power) status(1038, 27);
        const bool homeActive = page_ == Page::Home && overlay_ == Overlay::None;
        const bool homeHasSelection = homeActive && selected_ >= 0 && selected_ < library_->count();
        selectionLights_.update(homeHasSelection ? library_->idAt(selected_) : 0, homeHasSelection && coverFocused(),
                                seconds, preferences_.coverSweep && animation > 0, preferences_.shortcutPulse && animation > 0, themes_.active().layout.sweepSeconds);
        if (page_ != Page::Apps || overlay_ != Overlay::None) appNameFocus_.reset();
        if (page_ == Page::Detail) viewTitle("Spieldetails");
        if (page_ == Page::Cheats && !reportPending_ && restoredCheatFocus_) {
            row_ = restoredCheatFocus_->first;
            column_ = restoredCheatFocus_->second;
            restoredCheatFocus_.reset();
        }
        switch (page_) {
            case Page::Home: home(); break;
            case Page::Favorites: favoritesView(); expansionFavoritesControls(); break;
            case Page::Detail: detail(); expansionDetailControls(); break;
            case Page::Expansion: expansionView(); break;
            case Page::System:
                ui_.setCompactMenuBars(true);
                systemView();
                ui_.setCompactMenuBars(false);
                break;
            case Page::Storage: storageView(); break;
            case Page::Design:
                ui_.setCompactMenuBars(true);
                settingsView();
                ui_.setCompactMenuBars(false);
                break;
            case Page::Apps: appView(); break;
            case Page::AppInfo: appInfo(); break;
            case Page::Cheats: cheatsView(); break;
            case Page::Files: fileView(false); break;
            case Page::Gallery: fileView(true); break;
            case Page::Power: power(); break;
        }
        if (character) ui_.rect({0, 660, Width, Height - 660}, {5, 12, 19, 222});
        const auto footerText = character ? White : Muted;
        ui_.line(Margin, 659, 1228, 659, paletteDivider());
        ui_.label("Steuerkreuz / Stick  Navigieren     A  Auswählen     B  Zurück",
                  Margin, 674, 18, footerText, 745);
        if (quickMenuAvailable())
            ui_.label(preferences_.quickKey ? "ZL + ZR  Schnellmenü" : "+  Schnellmenü", 996, 674, 18, footerText, 231);
        const bool recording = recorder_.recording();
        const char* videoLabel = recorder_.busy() ? "HOME-Video speichern …" : "− HOME aufnehmen";
        if (recording) videoLabel = "− HOME-Aufnahme aus";
        ui_.label(videoLabel, 795, 674, 18, recording ? SDL_Color{255, 150, 145, 255} : footerText, 193);
        if (R_FAILED(launchError_) && SDL_GetTicks() - launchErrorTime_ < 5500 &&
            (page_ == Page::Home || page_ == Page::Detail)) {
            char status[80]{};
            std::snprintf(status, sizeof(status), "Spielstart fehlgeschlagen (0x%08X)", launchError_);
            ui_.panel({Margin, 662, 1176, 42});
            ui_.label(status, Margin + 12, 673, 18, {255, 157, 145, 255}, 1152);
        }
        if (overlay_ != Overlay::None) modal();
        if (pendingGameHandoff_) {
            ui_.rect({0, 0, Width, Height}, {0, 5, 12, 180});
            ui_.panel({291, 232, 698, 236});
            ui_.label("HOME-Aufnahme wird gespeichert", 321, 263, 28, White, 640);
            ui_.wrappedLabel("Das Spiel öffnet sich, sobald die Videodatei geschlossen ist.",
                             {321, 318, 631, 60}, 20, Muted);
            ui_.panel({730, 397, 222, 46}, true);
            ui_.label("B  Start abbrechen", 749, 410, 20, Cyan, 201);
        }
        if (!notice_.empty() && SDL_GetTicks() - noticeTick_ < 4200) {
            ui_.panel({52, 660, 1176, 44});
            ui_.label(notice_, 68, 672, 18, White, 1140);
        }
        settleListFocus();
        if (spatialPage()) {
            bool focused = false;
            for (size_t i = 0; i < controlCount_; ++i) focused |= focus(controls_[i].row, controls_[i].column);
            if (!focused && controlCount_) {
                const auto end = controls_.begin() + controlCount_;
                const auto match = std::find_if(controls_.begin(), end, [](const Control& item) { return item.row > 0; });
                const auto& next = match == end ? controls_[0] : *match;
                row_ = next.row;
                column_ = next.column;
            }
        }
        rememberContentFocus();
        drawMenuSweep(seconds);
        if (recorder_.recording()) recorder_.capture(renderer_, SDL_GetTicks(), seconds);
        ui_.end();
    }

    void rememberView() {
        ViewState view;
        view.page = page_;
        view.row = row_;
        view.column = column_;
        view.game = selected_;
        view.quickMenu = overlay_ == Overlay::Quick;
        view.quickPageRow = quickPreviousRow_;
        view.quickPageColumn = quickPreviousColumn_;
        switch (page_) {
            case Page::System: view.pane = systemPane_; break;
            case Page::Design: view.pane = settingsPane_; break;
            case Page::Detail:
                view.section = section_;
                view.listPage = reportPage_;
                break;
            case Page::Apps: view.listPage = appPage_; break;
            case Page::Favorites: view.listPage = favoritePage_; break;
            case Page::AppInfo: view.app = appSelected_; break;
            case Page::Files:
                view.path = filePath_;
                view.listPage = filePage_;
                view.backgroundPicker = choosingBackground_;
                break;
            case Page::Gallery:
                view.listPage = filePage_;
                view.titleAlbum = titleAlbum_;
                view.path = galleryPreviewPath_;
                break;
            case Page::Cheats:
                view.listPage = cheatPage_;
                view.path = cheatQuery_;
                view.cheatTab = cheatTab_;
                view.cheatGame = cheatGameIndex_;
                view.cheatEntry = cheatEntry_;
                view.cheatOrigin = cheatReturn_;
                break;
            default: break;
        }
        constexpr size_t maxHistory = 48;
        // Keep the root reachable even when a file path has many components.
        if (previousViews_.size() == maxHistory) previousViews_.erase(previousViews_.begin() + 1);
        previousViews_.push_back(std::move(view));
    }

    void show(Page page) {
        if (page != page_) rememberView();
        setPage(page);
    }

    void goHome() {
        if (backupMutation_) return;
        previousViews_.clear();
        setPage(Page::Home);
    }

    void restorePreviousView() {
        if (previousViews_.empty()) {
            if (page_ != Page::Home) goHome();
            return;
        }
        ViewState view = std::move(previousViews_.back());
        previousViews_.pop_back();
        if (paneNeedsPin(view.page, view.pane)) {
            view.row = view.pane + 1;
            view.column = 0;
            view.pane = 0;
        }
        if (!allowMask(viewProtection(view.page, view.pane, view.section))) {
            goHome();
            return;
        }
        selected_ = std::clamp(view.game, 0, std::max(0, library_->count() - 1));
        if (view.page == Page::System) systemPane_ = view.pane;
        if (view.page == Page::Design) settingsPane_ = view.pane;
        if (view.page == Page::AppInfo) {
            if (view.app >= apps_.size()) {
                restorePreviousView();
                return;
            }
            appSelected_ = view.app;
        }
        setPage(view.page);
        switch (view.page) {
            case Page::Detail:
                openManagement(view.section);
                reportPage_ = view.listPage;
                break;
            case Page::Favorites:
                favoritePage_ = std::min(view.listPage, favoritePageCount() - 1);
                break;
            case Page::Apps:
                appPage_ = std::min(view.listPage, apps_.empty() ? 0 : (apps_.size() - 1) / 10);
                appIcons_.clear();
                break;
            case Page::Files:
                choosingBackground_ = view.backgroundPicker;
                filePath_ = std::move(view.path);
                refreshFiles();
                filePage_ = std::min(view.listPage, files_.empty() ? 0 : (files_.size() - 1) / 6);
                break;
            case Page::Gallery:
                titleAlbum_ = view.titleAlbum;
                if (titleAlbum_) {
                    files_ = titlePictures_;
                    preview_.reset();
                    videoDetails_.reset();
                    filesAvailable_ = true;
                } else refreshFiles();
                galleryPreviewPath_.clear();
                filePage_ = std::min(view.listPage, files_.empty() ? 0 : (files_.size() - 1) / 6);
                if (!view.path.empty()) {
                    const auto image = std::find_if(files_.begin(), files_.end(),
                        [&](const auto& item) { return item.path == view.path; });
                    if (image != files_.end()) openFile(static_cast<int>(image - files_.begin()));
                }
                break;
            case Page::Cheats:
                cheatReturn_ = view.cheatOrigin;
                cheatGameIndex_ = std::clamp(view.cheatGame, 0, std::max(0, library_->count() - 1));
                cheatTitle_ = library_->idAt(cheatGameIndex_);
                cheatQuery_ = std::move(view.path);
                chooseCheatTab(view.cheatTab);
                cheatPage_ = view.listPage;
                cheatEntry_ = view.cheatEntry;
                if (reportPending_ && !view.quickMenu) restoredCheatFocus_ = {view.row, view.column};
                break;
            default: break;
        }
        if (view.quickMenu) {
            row_ = view.quickPageRow;
            column_ = view.quickPageColumn;
            showOverlay(Overlay::Quick);
            quickProgress_ = 1;
        }
        row_ = view.row;
        column_ = view.column;
    }

    void navigateBack() {
        if (parentalContentFocused()) {
            parentalCommand(LeaveParental);
            return;
        }
        if (leaveExpansionSubpage()) return;
        if (page_ == Page::Detail &&
            (previousViews_.empty() || previousViews_.back().page != Page::Detail))
            detailMotion_.close();
        else restorePreviousView();
    }

    void setPage(Page page) {
        if (page != Page::Design) cancelDateTimeEdit();
        if (page_ == Page::Expansion && page != Page::Expansion)
            statsCanceled_.store(true, std::memory_order_relaxed);
        if (page_ == Page::Storage && storageRemovalBusy_) return;
        if (page != page_) {
            gridTouchOwned_ = gridDragging_ = false;
            shieldOnlineRequest_.reset();
            navigation_.blockHeld();
            pendingListFocus_.reset();
        }
        if (page == Page::Home && storageLibraryDirty_) {
            auto refreshed = std::make_unique<Library>(renderer_);
            if (R_SUCCEEDED(refreshed->error())) {
                library_ = std::move(refreshed);
                selected_ = std::clamp(selected_, 0, std::max(0, library_->count() - 1));
                storageLibraryDirty_ = false;
            }
        }
        controlCount_ = 0;
        restoredCheatFocus_.reset();
        if (page != Page::Files) choosingBackground_ = false;
        if (page != Page::Apps) homebrewUsb_.leave();
        if (page != Page::AppInfo) pendingHomebrewLaunch_ = false;
        if (page != Page::Design) previewTheme_.reset();
        if (page == Page::Design && page_ != Page::Design) originalThemeCategory_ = false;
        if (glassDialogOpen()) closeOverlay();
        if (page == Page::Detail) {
            if (page_ != Page::Detail) openManagement(Section::Overview);
            detailMotion_.open();
        } else {
            detailMotion_.reset();
            if (page_ == Page::Detail || page_ == Page::Cheats) openManagement(Section::Overview);
        }
        page_ = page;
        overlay_ = Overlay::None;
        if (page == Page::Favorites) refreshFavorites();
        if (page == Page::Design && settingsPane_ == UserSettingsPane) refreshSettingsUsers();
        row_ = 1;
        if (page == Page::Design) row_ = settingsPane_ + 1;
        else if (page == Page::System) row_ = systemPane_ + 1;
        column_ = page == Page::Home ? selected_ : 0;
        if (page == Page::Home && library_->count() == 0) {
            row_ = 0;
            column_ = 0;
        }
    }

    void showOverlay(Overlay overlay) {
        navigation_.blockHeld();
        pendingListFocus_.reset();
        if (overlay == Overlay::Quick) {
            quickPreviousRow_ = row_;
            quickPreviousColumn_ = column_;
            quickProgress_ = 0;
            quickOpening_ = true;
        } else if (overlay_ == Overlay::Quick || overlay_ == Overlay::None) {
            dialogReturnsToQuick_ = overlay_ == Overlay::Quick;
            dialogPreviousRow_ = row_;
            dialogPreviousColumn_ = column_;
        }
        overlay_ = overlay;
        row_ = 0;
        column_ = 0;
    }

    void closeOverlay() {
        shieldOnlineRequest_.reset();
        if (overlay_ == Overlay::StorageRemoval) {
            if (storageRemovalBusy_) return;
            storageRemoval_.reset();
        }
        if (overlay_ == Overlay::NetworkShield) {
            queuedShieldAction_.reset();
            if (shieldAction_ == network_shield::Action::Test && shieldWorker_.busy()) invalidateShield();
            if (shieldAction_ == network_shield::Action::NativeTest && shieldWorker_.busy() &&
                shieldWake_ != ShieldWake::Testing) shieldWorker_.cancel();
        }
        if (overlay_ == Overlay::ModManager) {
            if (modBusyWriting_) return;
            if (modRequest_) worker_.cancelCheatPreview();
            modRequest_.reset();
            modItem_.reset();
            modPlan_.reset();
            modConfirm_.reset();
            modBrowser_.clear();
        }
        if (overlay_ == Overlay::CheatWorkflow) {
            if (cheatWorkflowWriting_) return;
            if (cheatWorkflowRequest_) worker_.cancelCheatPreview();
            cheatWorkflowRequest_.reset();
            pendingCheatInstall_.reset();
            cheatWorkflow_ = {};
            cheatMarked_.clear();
        }
        if (gameDataBusy_) return;
        if (overlay_ == Overlay::SaveTools) { restoreOperation_.reset(); saveDeletion_.reset(); }
        if (overlay_ == Overlay::RemoveGameContent) {
            if (removalBusy_) return;
            removal_.reset();
            forgetCard_ = 0;
        }
        if (overlay_ == Overlay::SupportInstallConfirm) {
            showOverlay(Overlay::SupportLinks);
            controlCount_ = 0;
            return;
        }
        if (overlay_ == Overlay::SupportLinks) {
            if (moduleInstaller_.busy()) return;
            if (installAfterDownload_) cancelSupportDownload();
        }
        if (overlay_ == Overlay::None) return;
        navigation_.blockHeld();
        pendingListFocus_.reset();
        if (overlay_ == Overlay::Quick) {
            row_ = quickPreviousRow_;
            column_ = quickPreviousColumn_;
            overlay_ = Overlay::None;
        } else {
            if (overlay_ == Overlay::Users) clearProfiles();
            if (overlay_ == Overlay::WifiProfiles) stopWifiScan();
            if (overlay_ == Overlay::WifiProfiles && wifiManualTarget_) {
                stopWifiConnection();
                wifiAutoAttempt_ = SDL_GetTicks();
            }
            row_ = dialogPreviousRow_;
            column_ = dialogPreviousColumn_;
            overlay_ = dialogReturnsToQuick_ ? Overlay::Quick : Overlay::None;
        }
        dialogReturnsToQuick_ = false;
        controlCount_ = 0;
    }

    void execute(const Control& item) {
        if (item.action == Action::SaveDeleteConfirm) {
            if (overlay_ == Overlay::SaveTools && saveDeletion_) confirmSaveDeletion();
            return;
        }
        if (backupMutation_ || !allowMask(actionProtection(item))) return;
        executeAction(item);
        reconcileParental();
    }

    void executeAction(const Control& item) {
        switch (item.action) {
            case Action::SaveTransfer:
                if (static_cast<TransferButton>(item.parameter / 4096) == TransferButton::ShowUpdates &&
                    !allowArea(ProtectedArea::Updates)) break;
                executeTransfer(static_cast<TransferButton>(item.parameter / 4096), item.parameter % 4096 - 1);
                break;
            case Action::CreditsOpen:
                creditsPage_ = 0;
                showGlassDialog(Overlay::Credits);
                break;
            case Action::CreditsScroll: scrollCredits(item.parameter); break;
            case Action::ExpansionTool:
                switch (item.parameter) {
                    case GamingStatisticsTool: openStatistics(0); break;
                    case BackupCenterTool: openBackupCenter(); break;
                    case SystemHealthTool: openHealthCenter(); break;
                    case RescueModeTool: openRescueCenter(); break;
                }
                break;
            case Action::ExpansionRescueCommand: rescueCommand(static_cast<RescueAction>(item.parameter)); break;
            case Action::ExpansionHealthCommand: healthCommand(static_cast<HealthAction>(item.parameter)); break;
            case Action::ExpansionBackupCommand:
                if ((static_cast<BackupAction>(item.parameter / 2048) == BackupAction::Apply ||
                     static_cast<BackupAction>(item.parameter / 2048) == BackupAction::Recover) && !allowRawAccess()) break;
                backupCommand(static_cast<BackupAction>(item.parameter / 2048), item.parameter % 2048);
                break;
            case Action::ExpansionDisplay: openDisplayProfiles(); break;
            case Action::ExpansionDisplayProfile: profileCommand(static_cast<ProfileAction>(item.parameter)); break;
            case Action::ExpansionWallpaper: openWallpaperGallery(); break;
            case Action::ExpansionWallpaperTheme:
                galleryTheme_ = item.parameter;
                wallpaperPreview_.reset();
                wallpaperPreviewTexture_.reset();
                break;
            case Action::ExpansionWallpaperFile: selectWallpaper(item.parameter); break;
            case Action::ExpansionWallpaperCommand:
                switch (static_cast<GalleryAction>(item.parameter)) {
                    case GalleryAction::Previous: if (wallpaperPage_) --wallpaperPage_; break;
                    case GalleryAction::Next: ++wallpaperPage_; break;
                    case GalleryAction::Apply: storeWallpaper(false); break;
                    case GalleryAction::Default: storeWallpaper(true); break;
                    case GalleryAction::Refresh: listWallpapers(); break;
                }
                break;
            case Action::ExpansionCollections: openCollections(item.parameter != 0); break;
            case Action::ExpansionCollectionSelect: collectionSelect(item.parameter); break;
            case Action::ExpansionCollectionGame: collectionGame_ = item.parameter; break;
            case Action::ExpansionCollectionPage:
                if (item.parameter > 0) ++collectionPage_;
                else if (collectionPage_) --collectionPage_;
                break;
            case Action::ExpansionCollectionGamesPage:
                if (item.parameter > 0) ++collectionGamesPage_;
                else if (collectionGamesPage_) --collectionGamesPage_;
                collectionGame_ = collectionGamesPage_ * 5;
                prepareCollectionCovers();
                break;
            case Action::ExpansionCollectionCommand: collectionCommand(static_cast<CollectionAction>(item.parameter)); break;
            case Action::ExpansionStats:
                if (const auto title = statisticsTarget(item.parameter); title || item.parameter == 0)
                    openStatistics(title);
                break;
            case Action::ExpansionProfile: expansionProfile(); break;
            case Action::ExpansionStatsSort:
                statsRecent_ = !statsRecent_;
                statsListPage_ = 0;
                expansion::rank(expansionStats_.plays, statsRecent_);
                break;
            case Action::ExpansionStatsRefresh: refreshStatistics(); break;
            case Action::ExpansionStatsPage:
                statsListPage_ = 1 - statsListPage_;
                break;
            case Action::Home: goHome(); break;
            case Action::System:
                if (page_ != Page::System || systemPane_ != item.parameter) {
                    if (page_ == Page::System) rememberView();
                    show(Page::System);
                    systemPane_ = item.parameter;
                    row_ = systemPane_ + 1;
                } else closeOverlay();
                break;
            case Action::Design:
                if (page_ != Page::Design && paneNeedsPin(Page::Design, settingsPane_))
                    settingsPane_ = 0;
                show(Page::Design);
                break;
            case Action::Quick: showOverlay(Overlay::Quick); break;
            case Action::Launch: launchSelected(); break;
            case Action::Details: show(Page::Detail); break;
            case Action::LibraryView: flipLibraryView(); break;
            case Action::GridGame:
                if (item.parameter == selected_) show(Page::Detail);
                else selectTouchedCover(item.parameter);
                break;
            case Action::Favorites:
                if (page_ != Page::Favorites) {
                    favoritePage_ = 0;
                    show(Page::Favorites);
                }
                break;
            case Action::FavoriteGame:
                if (page_ == Page::Favorites && item.parameter >= 0 && item.parameter < library_->count()) {
                    rememberView();
                    selected_ = item.parameter;
                    setPage(Page::Detail);
                }
                break;
            case Action::FavoritePage:
                if (page_ == Page::Favorites) {
                    if (item.parameter > 0 && favoritePage_ + 1 < favoritePageCount()) ++favoritePage_;
                    else if (item.parameter < 0 && favoritePage_ > 0) --favoritePage_;
                    row_ = 1;
                    column_ = 0;
                    controlCount_ = 0;
                }
                break;
            case Action::ToggleFavorite: toggleFavorite(); break;
            case Action::Manage:
                if (const auto section = ManagementSections[static_cast<size_t>(item.parameter)];
                    section == Section::Cheats) openCheats();
                else { rememberView(); openManagement(section); }
                break;
            case Action::Overview: openDetailOverview(); break;
            case Action::Previous: changeReportPage(false); break;
            case Action::Next: changeReportPage(true); break;
            case Action::Power: show(Page::Power); break;
            case Action::Apps:
                if (page_ == Page::AppInfo) navigateBack();
                else openApps();
                break;
            case Action::AppInfo: appSelected_ = item.parameter; show(Page::AppInfo); break;
            case Action::LaunchApp:
                if (homebrewUsb_.active()) {
                    pendingHomebrewLaunch_ = true;
                    notice("USB-Dateizugriff wird beendet …");
                } else {
                    launchSelectedHomebrew();
                }
                break;
            case Action::Cheats: openCheats(); break;
            case Action::CheatTab: chooseCheatTab(item.parameter); break;
            case Action::CheatEntry: cheatEntry_ = item.parameter; break;
            case Action::ApplyCheat:
                applySelectedCheat();
                focusCheatControl(Action::CheatEntry);
                break;
            case Action::CheatOnline: openCheatPreview(CheatOp::Online); break;
            case Action::CheatSd: openCheatPreview(CheatOp::InspectSd); break;
            case Action::CheatPreviewEntry: markCheatPreview(item.parameter); break;
            case Action::CheatSelectAll: selectAllCheats(); break;
            case Action::CheatInstallOnline: prepareOnlineCheatInstallation(); break;
            case Action::CheatPreviewPage:
                cheatPreviewPage_ = item.parameter < 0 ? cheatPreviewPage_ - 1 : cheatPreviewPage_ + 1;
                cheatPreviewEntry_ = cheatPreviewPage_ * CheatPreviewPageSize;
                cheatPreviewCodePage_ = 0;
                row_ = column_ = 0;
                break;
            case Action::CheatCodePage:
                cheatPreviewCodePage_ = item.parameter < 0 ? cheatPreviewCodePage_ - 1 : cheatPreviewCodePage_ + 1;
                break;
            case Action::CheatCommit: commitCheatWorkflow(); break;
            case Action::CheatInstall: openCheatCommit(CheatOp::Install); break;
            case Action::CheatStartup: openCheatCommit(CheatOp::Startup); break;
            case Action::CheatDisableAll: disableAllCheats(); break;
            case Action::RefreshCheats: chooseCheatTab(cheatTab_); break;
            case Action::Search: cheatSearch(); break;
            case Action::GameSection:
                if (!library_->count()) {
                    notice("Wähle zuerst ein installiertes Spiel.");
                } else {
                    const auto target = static_cast<Section>(item.parameter);
                    if (page_ != Page::Detail) {
                        show(Page::Detail);
                        openManagement(target);
                    } else {
                        const bool newSection = section_ != target;
                        if (newSection) rememberView();
                        closeOverlay();
                        if (newSection) openManagement(target);
                    }
                }
                break;
            case Action::Files: {
                std::string folder = "sdmc:/";
                if (item.parameter == 1 && library_->count()) {
                    char id[17]{};
                    std::snprintf(id, sizeof(id), "%016llX", static_cast<unsigned long long>(library_->idAt(selected_)));
                    folder = std::string("sdmc:/atmosphere/contents/") + id;
                }
                openFileBrowser(std::move(folder));
                break;
            }
            case Action::Gallery:
                if (page_ != Page::Gallery || titleAlbum_) {
                    if (page_ == Page::Gallery) rememberView();
                    show(Page::Gallery);
                    titleAlbum_ = false;
                    refreshFiles();
                } else closeOverlay();
                break;
            case Action::TitleGallery:
                show(Page::Gallery);
                titleAlbum_ = true;
                files_ = titlePictures_;
                preview_.reset();
                videoDetails_.reset();
                galleryPreviewPath_.clear();
                filesAvailable_ = true;
                filePage_ = 0;
                openFile(item.parameter);
                break;
            case Action::Video: toggleVideo(); break;
            case Action::OpenFile: openFile(item.parameter); break;
            case Action::Parent: {
                const auto parent = filePath_.substr(0, std::max<size_t>(6, filePath_.find_last_of('/')));
                if (!previousViews_.empty() && previousViews_.back().page == Page::Files &&
                    previousViews_.back().path == parent) {
                    restorePreviousView();
                } else if (parent != filePath_) {
                    rememberView();
                    filePath_ = parent;
                    refreshFiles();
                    row_ = 1;
                    column_ = 0;
                }
                break;
            }
            case Action::Scroll: scroll(item.parameter); break;
            case Action::Reload: appsScanned_ = false; openApps(); break;
            case Action::Pane: {
                auto& activePane = page_ == Page::System ? systemPane_ : settingsPane_;
                if (activePane != item.parameter) {
                    shieldOnlineRequest_.reset();
                    activePane = item.parameter;
                    if (page_ == Page::Design) {
                        cancelDateTimeEdit();
                        if (settingsPane_ == DateTimeSettingsPane) dateTimeResult_.clear();
                        if (settingsPane_ == UserSettingsPane) refreshSettingsUsers();
                        previewTheme_.reset();
                        if (settingsPane_ == 0) originalThemeCategory_ = false;
                    }
                    controlCount_ = 0;
                }
                break;
            }
            case Action::Theme:
                navigation_.blockHeld();
                previewTheme_ = static_cast<themes::Id>(item.parameter);
                row_ = 10;
                column_ = 2;
                controlCount_ = 0;
                break;
            case Action::ActivateTheme: activateTheme(); break;
            case Action::CancelTheme: dismissThemePreview(); break;
            case Action::Preference: editPreference(item.parameter); break;
            case Action::TvSizeOpen: openTvSize(); break;
            case Action::ThemeCategory: flipThemeCategory(); break;
            case Action::ThemeReset: activateTheme(true); break;
            case Action::TvSizeCommand: tvSizeCommand(static_cast<TvSizeAction>(item.parameter)); break;
            case Action::Language: chooseLanguage(item.parameter); break;
            case Action::Music: musicCommand(item.parameter); break;
            case Action::ReleaseCheck: releaseCommand(item.parameter); break;
            case Action::Resume: {
                if (!native_home::suspendedTitle()) { notice("Kein pausiertes Spiel."); break; }
                launchAfterRecording([this] {
                    const Result rc = native_home::resumeGame();
                    if (R_SUCCEEDED(rc)) running_ = false;
                    else {
                        char code[52]{};
                        std::snprintf(code, sizeof(code), "Fortsetzen fehlgeschlagen (0x%08X).", rc);
                        notice(code);
                    }
                });
                break;
            }
            case Action::Standby: sealParental(); invalidateShield(); requestPower(native_home::PowerAction::Standby, "Standby"); break;
            case Action::Restart: requestPower(native_home::PowerAction::Restart, "Neustart"); break;
            case Action::Shutdown: requestPower(native_home::PowerAction::Shutdown, "Ausschalten"); break;
            case Action::Hekate: openHekateTool(); break;
            case Action::PairController:
                if (overlay_ == Overlay::Quick) closeOverlay();
                showGlassDialog(Overlay::Controllers);
                break;
            case Action::GripOrder: pairController(false); break;
            case Action::SystemControllers: pairController(true); break;
            case Action::UserEditOpen:
                refreshSettingsUsers();
                break;
            case Action::UserEditSelect:
                if (item.parameter >= 0 && item.parameter < profileCount_) settingsUser_ = item.parameter;
                break;
            case Action::UserEditApplet: openSettingsProfileEditor(item.parameter == 1); break;
            case Action::UserCreate: createSettingsUser(); break;
            case Action::DateTimeEdit: editDateTime(item.parameter == 1); break;
            case Action::DateTimeCommit: commitDateTimeEdit(); break;
            case Action::DateTimeCancel: cancelDateTimeEdit(); controlCount_ = 0; break;
            case Action::SelectProfile: launchProfile(item.parameter); break;
            case Action::SystemProfiles: launchWithSystemProfiles(); break;
            case Action::ControllerTab:
                if (controllerTab_ != static_cast<ControllerTab>(item.parameter)) {
                    controllerTab_ = static_cast<ControllerTab>(item.parameter);
                    controlCount_ = 0;
                }
                break;
            case Action::MissionEdit: editMissionOption(item.parameter); break;
            case Action::MissionSave: saveMissionOptions(); break;
            case Action::MissionPage:
                missionPage_ += item.parameter;
                row_ = 1;
                column_ = 2;
                controlCount_ = 0;
                break;
            case Action::MissionRefresh:
                refreshMissionCenter();
                notice("MissionControl-Status und Konfiguration neu eingelesen.");
                break;
            case Action::Unsupported: notice(premium::Unavailable); break;
            case Action::Replay:
                homeMusic_.stop();
                recorder_.stop();
                boot_.reset(IMG_LoadTexture(renderer_, BootPath));
                bootStart_ = SDL_GetTicks();
                if (boot_ && overlay_ != Overlay::None) closeOverlay();
                break;
            case Action::ClockConfigure: openClockDialog(item.parameter); break;
            case Action::ClockAdjust:
                if (overlay_ == Overlay::ClockOverride)
                    clockChoiceHz_ = performance::stepClockChoice(clockChoices_, clockChoiceHz_,
                                                                  clockAutomaticHz_, item.parameter);
                break;
            case Action::ClockApply: applyClockDialog(); break;
            case Action::ClockResetOpen: openClockReset(); break;
            case Action::ClockResetApply: applyClockReset(); break;
            case Action::UsbFileTransfer: openUsbFileTransfer(); break;
            case Action::FanRefresh: sampledPerformancePane_ = -1; break;
            case Action::FanBoost: toggleFanBoost(); break;
            case Action::FanAutomatic: stopFanBoost(); break;
            case Action::WifiToggle: toggleWifi(); break;
            case Action::WifiProfiles: showWifiProfiles(); break;
            case Action::ShieldOpen: openShield(); break;
            case Action::ShieldView:
                shieldView_ = item.parameter;
                break;
            case Action::ShieldOperation:
                if (item.parameter == 0) runShield(network_shield::Action::Prepare);
                if (item.parameter == 1) runShield(network_shield::Action::PreparePolicy);
                if (item.parameter == 2) runShield(network_shield::Action::Export);
                if (item.parameter == 3 || item.parameter == 4) {
                    constexpr int last = static_cast<int>(network_shield::DnsNames.size() - 1) / 6;
                    shieldDnsPage_ = std::clamp(shieldDnsPage_ + (item.parameter == 3 ? -1 : 1), 0, last);
                }
                if (item.parameter == 5 && shieldAction_ == network_shield::Action::NativeTest) shieldWorker_.cancel();
                break;
            case Action::ShieldBackup: runShield(network_shield::Action::Backup); break;
            case Action::ShieldRestore: shieldCommand(item.parameter); break;
            case Action::WifiProfileSelect: selectWifiRow(item.parameter); break;
            case Action::WifiProfilePage:
                wifiProfilePage_ = std::clamp(wifiProfilePage_ + item.parameter, 0, wifiLastProfilePage());
                row_ = 0;
                column_ = 1;
                controlCount_ = 0;
                break;
            case Action::WifiProfileRefresh: startWifiScan(); break;
            case Action::WifiSetup: openWifiSetup(); break;
            case Action::ParentalCommand: parentalCommand(item.parameter); break;
            case Action::SaveSelect: selectSave(item.parameter); break;
            case Action::SaveDeleteOpen: prepareSaveDeletion(); break;
            case Action::SaveDeleteConfirm: break;
            case Action::SaveBackup: startSave(management::DataOperation::Backup); break;
            case Action::SaveRestore:
                restoreOperation_ = item.parameter ? management::DataOperation::RestoreSafety : management::DataOperation::Restore;
                row_ = column_ = 0;
                controlCount_ = 0;
                break;
            case Action::SaveRestoreConfirm:
                if (restoreOperation_) startSave(*restoreOperation_);
                break;
            case Action::ModToggle: toggleMod(item.parameter); break;
            case Action::ModOpen: openModDetails(item.parameter); break;
            case Action::ModOnline: openModBrowser(ModOp::Search); break;
            case Action::ModImport: openModBrowser(ModOp::Import); break;
            case Action::ModBack: modBack(); break;
            case Action::ModResult: chooseModResult(item.parameter); break;
            case Action::ModPage:
                item.parameter < 0 ? --modBrowsePage_ : ++modBrowsePage_;
                row_ = 1; column_ = 0;
                break;
            case Action::ModTask: startModTask(static_cast<ModOp>(item.parameter)); break;
            case Action::ModChange: requestModChange(static_cast<ModOp>(item.parameter)); break;
            case Action::ModConfirm: confirmModChange(); break;
            case Action::ModFiles: modFiles(); break;
            case Action::RemoveContentSelect: selectRemoval(item.parameter); break;
            case Action::RemoveGameSelect: selectRemoval(-1); break;
            case Action::ForgetGameCard: selectForgetGameCard(); break;
            case Action::RemoveConfirm: confirmRemoval(); break;
            case Action::StorageOpen: show(Page::Storage); storageRefresh(); break;
            case Action::StorageFilter: storageFilter_ = static_cast<storage_center::Filter>(item.parameter); storageBrowse(); break;
            case Action::StorageSort:
                storageSort_ = static_cast<storage_center::Sort>((static_cast<int>(storageSort_) + 1) % 7);
                storageBrowse();
                break;
            case Action::StorageScope: storageScope_ = (storageScope_ + 1) % 3; storageBrowse(); break;
            case Action::StorageSearch: storageSearch(); break;
            case Action::StorageRefresh: storageRefresh(); break;
            case Action::StorageSelect: selectStorage(item.parameter); break;
            case Action::StoragePage:
                if (item.parameter < 0 && storagePage_) --storagePage_;
                else if (item.parameter > 0 && (storagePage_ + 1) * StoragePageSize < storageRows_.size()) ++storagePage_;
                row_ = 2;
                column_ = 0;
                break;
            case Action::StorageRemove: prepareStorageRemoval(item.parameter != 0); break;
            case Action::StorageConfirm: confirmStorageRemoval(); break;
            case Action::SupportHelp: openSupportLinks(item.parameter); break;
            case Action::SupportDownload: startSupportDownload(false); break;
            case Action::SupportInstallPreview: openSupportInstallPreview(); break;
            case Action::SupportInstallStart: startSupportDownload(true); break;
            case Action::SupportCancel:
                if (overlay_ == Overlay::SupportLinks && activeDownload_ == supportTopic_) cancelSupportDownload();
                break;
            case Action::Cancel:
                if (overlay_ == Overlay::SaveTransfer) transferBack();
                else if (overlay_ == Overlay::SaveTools && saveDeletion_) cancelSaveDeletion();
                else if (overlay_ == Overlay::SaveTools && restoreOperation_) cancelSaveRestore();
                else closeOverlay();
                break;
            case Action::Quit:
                if (!native_home::suspendedTitle()) {
                    notice("Kein pausiertes Spiel.");
                } else if (overlay_ != Overlay::Exit) {
                    showOverlay(Overlay::Exit);
                } else {
                    const Result rc = native_home::requestCloseGame();
                    closeOverlay();
                    if (R_FAILED(rc)) {
                        char code[52]{};
                        std::snprintf(code, sizeof(code), "Schließen fehlgeschlagen (0x%08X).", rc);
                        notice(code);
                    } else {
                        notice("Spiel wird geschlossen …");
                    }
                }
                break;
        }
    }

    bool rowExists(int row) const {
        if (overlay_ == Overlay::Quick || page_ == Page::Power)
            return std::ranges::any_of(std::span(controls_.data(), controlCount_),
                [row](const Control& item) { return item.row == row; });
        if (overlay_ == Overlay::Exit) return row == 0;
        if (page_ == Page::Home && row >= 1 && row <= 3) return row != 1 || library_->count() > 0;
        if (page_ == Page::Detail && section_ == Section::Overview) {
            if (row == 10) return detailMotion_.ready() && library_->idAt(selected_);
            return row >= 1 && (row <= FavoritesDetailRow || (row == TitleGalleryRow && !titlePictures_.empty()));
        }
        return page_ == Page::Detail ? row == 1 : row == 0 || row == 1;
    }

    int maxColumn(int row) const {
        if (overlay_ == Overlay::Quick) return 0;
        if (overlay_ == Overlay::Exit) return 1;
        if (page_ == Page::Home) {
            if (row == 0) return 3;
            if (row == 1) return library_->count() - 1;
            if (row == 3) return homeShortcutCount() - 1;
            return 0;
        }
        if (page_ == Page::Detail && section_ == Section::Overview && row == 10) return 1;
        if (page_ == Page::Detail)
            return section_ == Section::Overview ? (row == TitleGalleryRow ? std::max(0, static_cast<int>(std::min<size_t>(4, titlePictures_.size())) - 1) : 0) : (reportPageCount() > 1 ? 2 : 0);
        return page_ == Page::Design ? 1 : 0;
    }

    void move(int dx, int dy) {
        if (overlay_ == Overlay::TvSize && row_ == 0 && dx && !dy) {
            adjustTvSize(dx);
            return;
        }
        if (overlay_ == Overlay::ClockOverride) {
            if (dy) row_ = std::clamp(row_ - dy, 0, 1);
            else column_ = std::clamp(column_ + dx, 0, 1);
            return;
        }
        if (spatialPage() || glassDialogOpen()) { moveSpatial(dx, dy); return; }
        const bool home = page_ == Page::Home && overlay_ == Overlay::None;
        if (home && gridHome() && row_ == 1 && (dx || dy)) {
            const int target = glass_grid::move(selected_, library_->count(), preferences_.libraryView.columns, dx, dy);
            if (target >= 0) {
                selectTouchedCover(target);
                return;
            }
        }
        if (home && !gridHome()) {
            const auto next = themes::railMove(themes_.active().layout.rail, {row_, column_}, dx, dy,
                                               selected_, library_->count() > 0, homeShortcutCount());
            if (next) { row_ = next->row; column_ = next->column; return; }
        }
        if (home && row_ == 1 && dy > 0) {
            row_ = 3;
            column_ = 0;
            return;
        }
        if (home && row_ == 3 && dy < 0 && library_->count() > 0) {
            row_ = 1;
            column_ = selected_;
            return;
        }
        if (dy) {
            int next = row_ + dy;
            if (overlay_ == Overlay::Quick || (overlay_ == Overlay::None &&
                ((page_ == Page::Detail && section_ == Section::Overview) || page_ == Page::Power))) {
                int best = row_;
                for (const auto& candidate : std::span(controls_.data(), controlCount_))
                    if ((candidate.row - row_) * dy > 0 &&
                        (best == row_ || (candidate.row - best) * dy < 0)) best = candidate.row;
                if (best != row_) { row_ = best; column_ = 0; }
                return;
            }
            if (page_ == Page::Detail && section_ == Section::Overview &&
                next == TitleGalleryRow && titlePictures_.empty()) next += dy;
            // The empty home view skips its game tiles and retains the footer action.
            if (home && next == 1 && library_->count() == 0) next += dy;
            if (rowExists(next)) {
                row_ = next;
                column_ = home && row_ == 1 ? selected_ : 0;
            }
        } else if (home) {
            if (row_ == 2 && dx > 0) {
                row_ = 3;
                column_ = 0;
                return;
            }
            if (row_ == 3 && column_ == 0 && dx < 0) {
                row_ = 2;
                return;
            }
        }
        column_ = std::clamp(column_ + dx, 0, maxColumn(row_));
        if (home && row_ == 1) selected_ = column_;
    }

    bool quickMenuAvailable() const { return page_ != Page::Apps && page_ != Page::AppInfo; }

    void control(u64 pressed) {
        if (overlay_ == Overlay::HomeUpdate && (pressed & HidNpadButton_B)) { updateBack(); return; }
        if (removalBusy_ || gameDataBusy_) return;
        if (overlay_ == Overlay::SaveTransfer && transferWorker_.busy()) {
            if (pressed & HidNpadButton_B) transferBack();
            else if (transferPairPhase_ == save_transfer::PairPhase::Confirm) {
                if (pressed & HidNpadButton_A) {
                    if (focus(0, 1)) executeTransfer(TransferButton::ApprovePeer, 0);
                    else transferBack();
                } else {
                    move(!!(pressed & HidNpadButton_Right) - !!(pressed & HidNpadButton_Left), 0);
                }
            }
            return;
        }
        if (page_ == Page::Detail && !detailMotion_.ready()) {
            if (pressed & HidNpadButton_B) navigateBack();
            return;
        }
        const u64 combination = HidNpadButton_ZL | HidNpadButton_ZR;
        const bool quick = quickMenuAvailable() && (preferences_.quickKey == 0 ? !!(pressed & HidNpadButton_Plus)
            : ((padGetButtons(&pad_) & combination) == combination && (pressed & combination)));
        if (overlay_ == Overlay::Quick && (quickProgress_ < 0.88f || !quickOpening_)) {
            if ((pressed & HidNpadButton_B) || quick) quickOpening_ = false;
            return;
        }
        if ((pressed & HidNpadButton_B) && page_ == Page::Design && overlay_ == Overlay::None &&
            settingsPane_ == DateTimeSettingsPane && (pendingClock_ || pendingZone_)) {
            cancelDateTimeEdit();
            row_ = 1;
            column_ = 1;
            controlCount_ = 0;
            return;
        }
        if (pressed & HidNpadButton_B) {
            if (previewTheme_ && overlay_ == Overlay::None) dismissThemePreview();
            else if (overlay_ == Overlay::Quick) quickOpening_ = false;
            else if (overlay_ == Overlay::SaveTransfer) transferBack();
            else if (overlay_ == Overlay::SaveTools && saveDeletion_) cancelSaveDeletion();
            else if (overlay_ == Overlay::SaveTools && restoreOperation_) cancelSaveRestore();
            else if (overlay_ == Overlay::ModManager) modBack();
            else if (overlay_ != Overlay::None) closeOverlay();
            else navigateBack();
        } else if (pressed & HidNpadButton_Minus) {
            toggleVideo();
        } else if (quick) {
            if (overlay_ == Overlay::None) showOverlay(Overlay::Quick);
            else if (overlay_ == Overlay::Quick) quickOpening_ = false;
            else closeOverlay();
        } else if (page_ == Page::Cheats && cheatReturn_ == Page::Home &&
                   overlay_ == Overlay::None && (pressed & (HidNpadButton_L | HidNpadButton_R))) {
            changeCheatGame((pressed & HidNpadButton_R) != 0);
        } else if (page_ == Page::Detail && section_ != Section::Overview &&
                   overlay_ == Overlay::None && (pressed & (HidNpadButton_L | HidNpadButton_R))) {
            changeReportPage((pressed & HidNpadButton_R) != 0);
        } else if ((pressed & HidNpadButton_X) && overlay_ == Overlay::None &&
                   (page_ == Page::Home || page_ == Page::Detail)) {
            if (page_ == Page::Home && native_home::suspendedTitle()) {
                showOverlay(Overlay::Exit);
                column_ = 1;
                controlCount_ = 0;
            } else {
                launchSelected();
            }
        } else if (pressed & HidNpadButton_A) {
            if (coverFocused()) {
                show(Page::Detail);
                return;
            }
            for (size_t idx = 0; idx < controlCount_; ++idx) {
                const auto& item = controls_[idx];
                if (focus(item.row, item.column)) {
                    execute(item);
                    break;
                }
            }
        } else {
            const int dx = !!(pressed & HidNpadButton_Right) - !!(pressed & HidNpadButton_Left);
            const int dy = !!(pressed & HidNpadButton_Down) - !!(pressed & HidNpadButton_Up);
            move(dx, dy);
        }
    }

    bool coverTouchAvailable() const {
        return library_ && library_->count() > 0 && !boot_ && page_ == Page::Home && !gridHome() &&
               overlay_ == Overlay::None && !pendingGameHandoff_ && !removalBusy_ && !gameDataBusy_;
    }

    void selectTouchedCover(int index) {
        selected_ = index;
        row_ = 1;
        column_ = index;
    }

    void handleFinger(const SDL_TouchFingerEvent& event) {
        const auto owner = std::pair{event.touchId, event.fingerId};
        if (!std::isfinite(event.x) || !std::isfinite(event.y)) {
            if (touchOwner_ == owner && event.type == SDL_FINGERUP) {
                touchOwner_.reset();
                coverTouchActive_ = coverTouchOwned_ = false;
                gridTouchOwned_ = gridDragging_ = false;
            }
            return;
        }
        const float x = Width * event.x, y = Height * event.y;
        if (gridFinger(event, static_cast<int>(x), static_cast<int>(y))) return;
        const auto stage = coverflow_.stage();
        const bool inside = x >= stage.x && x < stage.x + stage.w &&
                            y >= stage.y && y < stage.y + stage.h;
        if (event.type == SDL_FINGERDOWN) {
            if (touchOwner_) return;
            touchOwner_ = owner;
            coverTouchActive_ = coverTouchOwned_ = coverTouchAvailable() && inside;
            if (coverTouchActive_)
                coverTouch_.begin(x, y, coverflow_.touchPosition(), stage.w / 6.0f, event.timestamp);
            return;
        }
        if (touchOwner_ != owner) return;
        if (event.type == SDL_FINGERMOTION) {
            if (coverTouchActive_ && coverTouchAvailable() && coverTouch_.move(x, y, library_->count(), event.timestamp))
                selectTouchedCover(coverTouch_.nearest());
            return;
        }

        touchOwner_.reset();
        const bool coverOwned = std::exchange(coverTouchOwned_, false);
        const bool coverActive = std::exchange(coverTouchActive_, false);
        if (!coverOwned) {
            if (!coverTouchAvailable() || !inside) touch(event.x, event.y);
            return;
        }
        if (!coverActive || !coverTouchAvailable()) return;
        const auto released = coverTouch_.finish(x, y, library_->count(), event.timestamp);
        if (released.kind == cover_touch::End::Kind::Drag) {
            coverflow_.placeFromTouch(released.position, released.velocity, library_->count());
            selectTouchedCover(released.target);
            controlCount_ = 0;
            coverHits_ = {};
        } else if (released.kind == cover_touch::End::Kind::Tap && inside) {
            for (size_t i = coverHits_.count; i > 0; --i) {
                const auto& hit = coverHits_.items[i - 1];
                if (!flow::contains(hit.face, {x, y})) continue;
                if (hit.index == selected_) show(Page::Detail);
                else selectTouchedCover(hit.index);
                controlCount_ = 0;
                coverHits_ = {};
                return;
            }
        }
    }

    void touch(float x, float y) {
        if (pendingGameHandoff_) {
            if (x * Width >= 730 && x * Width < 952 && y * Height >= 397 && y * Height < 443)
                cancelPendingGameHandoff();
            return;
        }
        if (removalBusy_ || gameDataBusy_) return;
        if ((page_ == Page::Detail && !detailMotion_.ready()) ||
            (overlay_ == Overlay::Quick && (quickProgress_ < 0.88f || !quickOpening_))) return;
        const SDL_Point point{static_cast<int>(Width * x), static_cast<int>(Height * y)};
        if (touchTvSizeSlider(point)) return;
        for (size_t idx = 0; idx < controlCount_; ++idx) {
            const auto& item = controls_[idx];
            if (SDL_PointInRect(&point, &item.box)) {
                if (parentalContentFocused() && item.action != Action::ParentalCommand) return;
                row_ = item.row;
                column_ = item.column;
                if (page_ == Page::Design && settingsPane_ == 0 && item.action == Action::Preference &&
                    item.parameter == 5 && point.x >= 841 && point.x <= 1097) {
                    preferences_.transparency = 50 + std::clamp((point.x - 844) * 50 / 249, 0, 50);
                    savePreferences();
                } else execute(item);
                // The next frame rebuilds hit targets for the new state.
                controlCount_ = 0;
                break;
            }
        }
    }
};

bool startDashboard() {
    namespace boot = native_home::boot;
    using native_home::logLifecycle;
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    logLifecycle("sdl2-begin");
    const int sdlRc = SDL_Init(SDL_INIT_VIDEO);
    boot::native("graphics", "SDL_Init(SDL_INIT_VIDEO)", sdlRc, sdlRc >= 0);
    logLifecycle("sdl2-result", "rc=%d", sdlRc);
    if (sdlRc < 0) return false;

    bool okay = false;
    constexpr int imageFormats = IMG_INIT_JPG | IMG_INIT_PNG;
    logLifecycle("sdl-image-begin");
    const int imageMask = IMG_Init(imageFormats);
    const bool imagesReady = (imageMask & imageFormats) == imageFormats;
    boot::native("graphics", "IMG_Init: JPG and PNG mask", imageMask, imagesReady);
    logLifecycle("sdl-image-result", "ready=%u", static_cast<unsigned>(imagesReady));
    logLifecycle("sdl-ttf-begin");
    const int fontRc = TTF_Init();
    const bool fontsReady = fontRc == 0;
    boot::native("graphics", "TTF_Init", fontRc, fontsReady);
    logLifecycle("sdl-ttf-result", "ready=%u", static_cast<unsigned>(fontsReady));
    logLifecycle("font-service-begin");
    const Result fontServiceRc = plInitialize(PlServiceType_User);
    const bool fontService = R_SUCCEEDED(fontServiceRc);
    boot::result("graphics", "plInitialize(pl:u)", fontServiceRc);
    logLifecycle("font-service-result", "rc=0x%08X", fontServiceRc);
    logLifecycle("romfs-mount-begin");
    const Result romfsRc = romfsMountFromFsdev("sdmc:/ulaunch/bin/uMenu/romfs.bin", 0, "romfs");
    const bool romfsReady = R_SUCCEEDED(romfsRc);
    boot::result("assets", "romfsMountFromFsdev(uMenu/romfs.bin)", romfsRc);
    logLifecycle("romfs-mount-result", "rc=0x%08X", romfsRc);
    PlFontData font{};
    bool sharedFontReady = false;
    if (imagesReady && fontsReady && fontService && romfsReady) {
        logLifecycle("shared-font-begin");
        const Result fontRc = plGetSharedFontByType(&font, PlSharedFontType_Standard);
        sharedFontReady = R_SUCCEEDED(fontRc);
        boot::result("graphics", "plGetSharedFontByType(Standard)", fontRc);
        logLifecycle("shared-font-result", "rc=0x%08X", fontRc);
    }
    if (sharedFontReady) {
        using Window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;
        using Renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>;
        logLifecycle("sdl-window-begin");
        Window window(SDL_CreateWindow("NEBULOX OS", 0, 0, Width, Height, 0), SDL_DestroyWindow);
        boot::native("graphics", "SDL_CreateWindow", window ? 0 : -1, static_cast<bool>(window));
        logLifecycle("sdl-window-result", "ready=%u", static_cast<unsigned>(!!window));
        if (window) {
            logLifecycle("renderer-begin");
            native_home::logMemory("renderer-begin");
            Renderer renderer(SDL_CreateRenderer(window.get(), -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC),
                              SDL_DestroyRenderer);
            boot::native("graphics", "SDL_CreateRenderer", renderer ? 0 : -1, static_cast<bool>(renderer));
            logLifecycle("renderer-result", "ready=%u", static_cast<unsigned>(!!renderer));
            if (renderer) {
                logLifecycle("renderer-logical-size-begin");
                const int sizeRc = SDL_RenderSetLogicalSize(renderer.get(), Width, Height);
                boot::native("graphics", "SDL_RenderSetLogicalSize", sizeRc, sizeRc == 0);
                logLifecycle("renderer-logical-size-result", "rc=%d", sizeRc);
                if (sizeRc == 0) {
                    native_home::logMemory("sdl-renderer");
                    logLifecycle("graphics-begin");
                    Graphics graphics(renderer.get(), font.address, static_cast<int>(font.size));
                    const bool graphicsReady = graphics.ready();
                    boot::native("graphics", "Graphics::ready", graphicsReady ? 0 : -1, graphicsReady);
                    logLifecycle("graphics-result", "ready=%u", static_cast<unsigned>(graphicsReady));
                    if (graphicsReady) {
                        logLifecycle("dashboard-create-begin");
                        Dashboard dashboard(renderer.get(), graphics);
                        logLifecycle("dashboard-created");
                        boot::note("dashboard", "Dashboard constructed", boot::Outcome::Ok);
                        boot::saveReport();
                        okay = dashboard.run();
                        if (!okay) boot::native("dashboard", "Dashboard::run", -1, false);
                    }
                }
            }
        }
    }

    if (romfsReady) romfsExit();
    if (fontService) plExit();
    if (fontsReady) TTF_Quit();
    IMG_Quit();
    SDL_Quit();
    return okay;
}
} // namespace

int main() {
    namespace boot = native_home::boot;
    boot::note("runtime", "main entered");
    boot::note("later-use", "NS, accounts, network and tools", boot::Outcome::Deferred);
    native_home::logLifecycle("applet-start", "type=%u focus=%u",
                              static_cast<unsigned>(appletGetAppletType()),
                              static_cast<unsigned>(appletGetFocusState()));
    native_home::logMemory("applet-start");
    const Result session = native_home::initialize();
    const bool rendererHeapReady = native_home::rendererHeapReady();
    boot::native("heap", "rendererHeapReady", rendererHeapReady ? 0 : -1, rendererHeapReady);
    native_home::logLifecycle("startup-prerequisites", "session-rc=0x%08X heap-ready=%u",
                              session, static_cast<unsigned>(rendererHeapReady));
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    boot::note("input", "padConfigureInput: returned");
    if (R_SUCCEEDED(session) && rendererHeapReady && native_home::checksAppletForeground() &&
        !native_home::waitForAppletReturnFocus()) {
        native_home::shutdown();
        return 0;
    }
    if (R_SUCCEEDED(session) && rendererHeapReady && startDashboard()) {
        native_home::logLifecycle("dashboard-exit");
        native_home::shutdown();
        return 0;
    }
    native_home::logLifecycle("startup-failed");
    native_home::shutdown();

    native_home::logMemory(rendererHeapReady ? "startup-failed" : "renderer-heap-too-small");
    boot::saveReport();
    consoleInit(nullptr);
    boot::printFailure();
    if (!rendererHeapReady) std::puts("Fuer den Grafiktest stehen weniger als 192 MiB Heap bereit.");
    PadState pad{};
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        consoleUpdate(nullptr);
    }
    consoleExit(nullptr);
    return 1;
}
