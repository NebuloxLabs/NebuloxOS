    home_music::Player homeMusic_;
    std::vector<premium::File> musicFiles_;
    std::size_t musicPage_ = 0;
    bool musicListed_ = false, musicPowerPending_ = false, updatesBusy_ = false;
    bool musicListing_ = false, musicDirectoryAvailable_ = false;

    void refreshMusicList() {
        if (expansionTask_.busy()) return;
        musicListing_ = expansionTask_.start([this] {
            bool available = false;
            const bool directory = nebulox::sd::ensureDirectory(home_music::Directory);
            auto tracks = directory ? premium::listFiles(home_music::Directory, available) :
                std::vector<premium::File>{};
            std::erase_if(tracks, [](const premium::File& file) {
                return file.folder || !home_music::trackName(file.name);
            });
            return [this, available, tracks = std::move(tracks)]() mutable {
                musicFiles_ = std::move(tracks);
                musicPage_ = 0;
                musicDirectoryAvailable_ = available;
                musicListing_ = false;
                musicListed_ = true;
            };
        });
        if (!musicListing_) {
            musicListed_ = true;
            notice("Prüfung konnte nicht gestartet werden.");
        }
    }

    void audioSettings(int x) {
        constexpr std::size_t perPage = 4;
        refButton({x, 148, 389, 49}, preferences_.musicEnabled ? "Hintergrundmusik · Ein" : "Hintergrundmusik · Aus",
                  Action::Music, 1, 1, -1, -1);
        refButton({x + 407, 148, 102, 49}, "−", Action::Music, 1, 2, -1, -2);
        ui_.centered(std::to_string(preferences_.musicVolume) + " %", {x + 518, 148, 161, 49}, 21, White);
        refButton({x + 688, 148, 102, 49}, "+", Action::Music, 1, 3, -1, -3);
        const char* state = "Musik ausgeschaltet";
        switch (homeMusic_.state()) {
            case home_music::Player::State::Playing: state = "Wird abgespielt"; break;
            case home_music::Player::State::Unreadable: state = "WAV-Datei nicht lesbar oder Format nicht unterstützt"; break;
            case home_music::Player::State::DeviceError: state = "Audioausgabe nicht verfügbar"; break;
            default: break;
        }
        ui_.label(state, x, 215, 19, Muted, 790);
        if (!preferences_.musicTrack.empty())
            ui_.label(preferences_.musicTrack, x, 244, 20, Cyan, 790, Graphics::Content::Verbatim);
        ui_.label("WAV-Dateien unter SD:/NEBULOX/music", x, 286, 19, Muted, 790);
        const auto first = musicPage_ * perPage;
        const auto end = std::min(first + perPage, musicFiles_.size());
        for (auto index = first; index < end; ++index) {
            const auto& file = musicFiles_[index];
            expansionTextButton({x, 320 + static_cast<int>(index - first) * 55, 790, 48},
                file.name, Action::Music, static_cast<int>(index - first) + 2, 1,
                static_cast<int>(index), file.name == preferences_.musicTrack);
        }
        if (musicListing_) ui_.label("Musik wird eingelesen …", x, 351, 19, Muted, 790);
        else if (musicListed_ && musicFiles_.empty())
            ui_.label(musicDirectoryAvailable_ ? "Keine WAV-Dateien gefunden." : "Musikordner nicht lesbar.",
                      x, 351, 19, Muted, 790);
        refButton({x, 575, 262, 50}, "Neu einlesen", Action::Music, 6, 1, -1, -4);
        if (musicPage_) refButton({x + 275, 575, 250, 50}, "Vorherige", Action::Music, 6, 2, -1, -5);
        if (end < musicFiles_.size()) refButton({x + 539, 575, 250, 50}, "Nächste", Action::Music, 6, 3, -1, -6);
    }

    void musicCommand(int command) {
        if (page_ != Page::Design || settingsPane_ != 1) return;
        if (command == -1) {
            if (preferences_.musicTrack.empty()) { notice("Wähle zuerst eine WAV-Datei aus."); return; }
            preferences_.musicEnabled = !preferences_.musicEnabled;
            if (preferences_.musicEnabled) homeMusic_.stop();
        } else if (command == -2 || command == -3) {
            preferences_.musicVolume = std::clamp(preferences_.musicVolume + (command == -3 ? 5 : -5), 0, 100);
        } else if (command == -4) { refreshMusicList(); return; }
        else if (command == -5) { if (musicPage_) --musicPage_; return; }
        else if (command == -6) { if ((musicPage_ + 1) * 4 < musicFiles_.size()) ++musicPage_; return; }
        else if (command >= 0 && static_cast<std::size_t>(command) < musicFiles_.size()) {
            homeMusic_.stop();
            preferences_.musicTrack = musicFiles_[command].name;
            preferences_.musicEnabled = true;
        } else return;
        savePreferences();
    }

#include "home_update_panel.inc"
