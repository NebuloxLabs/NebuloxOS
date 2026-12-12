    enum class ExpansionPage { Statistics, Collections, Wallpaper, Display, Backup, Health, Rescue };
    ExpansionPage expansionPage_ = ExpansionPage::Statistics;
    expansion::Statistics expansionStats_;
    expansion::Player statsPlayer_;
    std::map<u64, Texture> statsCovers_;
    u64 statsGame_ = 0;
    bool statsReady_ = false;
    bool statsRecent_ = false;
    bool statsReturnToList_ = false;
    int statsListPage_ = 0;
    unsigned expansionGeneration_ = 0;
    std::atomic<bool> statsCanceled_{false};

    void openStatistics(u64 title) {
        if (expansionTask_.busy()) { notice("Anfrage läuft …"); return; }
        statsReturnToList_ = title && page_ == Page::Expansion;
        expansionPage_ = ExpansionPage::Statistics;
        if (!statsReturnToList_) statsPlayer_ = {};
        statsGame_ = title;
        statsListPage_ = 0;
        statsRecent_ = false;
        show(Page::Expansion);
        refreshStatistics();
    }

    void refreshStatistics() {
        if (expansionTask_.busy()) return;
        statsReady_ = false;
        statsListPage_ = 0;
        std::vector<expansion::TitleId> ids;
        if (statsGame_) ids.push_back(statsGame_);
        else {
            ids.reserve(library_->count());
            for (int i = 0; i < library_->count(); ++i) ids.push_back(library_->idAt(i));
        }
        const auto generation = ++expansionGeneration_;
        statsCanceled_.store(false, std::memory_order_relaxed);
        if (expansionTask_.start([this, ids = std::move(ids), detail = statsGame_, player = statsPlayer_, generation]() mutable {
            auto result = expansion::readStatistics(std::move(ids), detail, std::move(player), statsCanceled_);
            return [this, generation, result = std::move(result)]() mutable {
                if (generation != expansionGeneration_) return;
                statsCovers_.clear();
                expansionStats_ = std::move(result);
                expansion::rank(expansionStats_.plays, statsRecent_);
                statsReady_ = true;
            };
        })) return;
        statsReady_ = true;
        expansionStats_ = {};
        notice("Prüfung konnte nicht gestartet werden.");
    }

    void prepareStatisticsCovers() {
        if (page_ != Page::Expansion || expansionPage_ != ExpansionPage::Statistics || !statsReady_) return;
        const size_t first = statsGame_ ? 0 : static_cast<size_t>(statsListPage_ * 5);
        const size_t end = std::min(first + 5, expansionStats_.plays.size());
        for (size_t i = first; i < end; ++i) {
            const auto id = expansionStats_.plays[i].id;
            if (statsCovers_.contains(id)) continue;
            const int index = library_->indexOf(id);
            if (index >= 0) {
                if (const auto* item = library_->cached(index); item && item->cover) continue;
            }
            Texture texture(nullptr, SDL_DestroyTexture);
            if (const auto at = expansionStats_.metadata.find(id); at != expansionStats_.metadata.end()) {
                const auto& metadata = at->second;
                for (const auto* image : {&metadata.controlCover, &metadata.cardCover, &metadata.cachedCover}) {
                    if (image->empty()) continue;
                    if (auto* stream = SDL_RWFromConstMem(image->data(), static_cast<int>(image->size())))
                        texture.reset(IMG_LoadTexture_RW(renderer_, stream, 1));
                    if (texture) break;
                }
            }
            statsCovers_.emplace(id, std::move(texture));
            // Bound graphics work to one title per frame, including failed decodes.
            break;
        }
    }

    u64 statisticsTarget(int parameter) const {
        if (parameter == 1) return library_->idAt(selected_);
        if (parameter < 2) return 0;
        const auto index = static_cast<size_t>(parameter - 2);
        return index < expansionStats_.plays.size() ? expansionStats_.plays[index].id : 0;
    }

    std::string statisticsName(u64 id) const {
        if (const auto* game = library_->cached(library_->indexOf(id)); game && !game->name.empty() &&
            game->name != storage_center::hexId(id)) return game->name;
        const auto at = expansionStats_.metadata.find(id);
        if (at != expansionStats_.metadata.end() && !at->second.name.empty()) return at->second.name;
        return storage_center::hexId(id);
    }

    void statisticsCover(u64 id, SDL_Rect bounds, int radius) {
        if (const auto* game = library_->cached(library_->indexOf(id)); game && game->cover) {
            ui_.roundedImage(game->cover, bounds, radius);
            return;
        }
        const auto at = statsCovers_.find(id);
        if (at != statsCovers_.end() && at->second) {
            ui_.roundedImage(at->second.get(), bounds, radius);
            return;
        }
        ui_.panel(bounds);
        ui_.centered(bounds.w > 100 ? "NEBULØX" : "Ø", bounds, bounds.w > 100 ? 26 : 22, Muted,
                     Graphics::Content::Verbatim);
    }

    bool leaveExpansionSubpage() {
        if (page_ == Page::Expansion && expansionPage_ == ExpansionPage::Backup) {
            if (backupMutation_) return true;
            if (!expansionTask_.busy() && backupPreview_) {
                backupCommand(BackupAction::Cancel);
                return true;
            }
            if (backupReturnRescue_) {
                backupReturnRescue_ = false;
                expansionPage_ = ExpansionPage::Rescue;
                return true;
            }
        }
        if (page_ == Page::Expansion && expansionPage_ == ExpansionPage::Collections &&
            (collectionPicker_ || collectionDeleting_)) {
            collectionCommand(CollectionAction::Cancel);
            return true;
        }
        if (page_ != Page::Expansion || !statsReturnToList_ || expansionTask_.busy()) return false;
        statsReturnToList_ = false;
        statsGame_ = 0;
        refreshStatistics();
        return true;
    }

    static std::string playDuration(u64 ns) {
        const auto minutes = ns / 60'000'000'000ULL;
        if (!minutes && ns) return "< 1 min";
        return std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
    }

    static std::string playDate(u64 seconds) {
        if (!seconds || seconds > 253402300799ULL) return "Nicht verfügbar";
        const auto time = static_cast<std::time_t>(seconds);
        std::tm date{};
        char text[40]{};
        if (!localtime_r(&time, &date) || !std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &date))
            return "Nicht verfügbar";
        return text;
    }

    void expansionDetailControls() {
        if (section_ != Section::Overview || !detailMotion_.ready() || !library_->idAt(selected_)) return;
        refButton({901, 607, 155, 42}, "Spielstatistik", Action::ExpansionStats, 10, 0, -1, 1);
        refButton({1063, 607, 169, 42}, "Sammlungen", Action::ExpansionCollections, 10, 1, -1, 1);
    }

    void expansionView() {
        if (expansionPage_ == ExpansionPage::Collections) { expansionCollectionView(); return; }
        if (expansionPage_ == ExpansionPage::Wallpaper) { expansionWallpaperView(); return; }
        if (expansionPage_ == ExpansionPage::Display) { expansionProfileView(); return; }
        if (expansionPage_ == ExpansionPage::Backup) { expansionBackupView(); return; }
        if (expansionPage_ == ExpansionPage::Health) { expansionHealthView(); return; }
        if (expansionPage_ == ExpansionPage::Rescue) { expansionRescueView(); return; }
        viewTitle(statsGame_ ? "Spielstatistik" : "Gaming Statistics");
        ui_.panel({42, 84, 1186, 563});
        if (!statsReady_) {
            ui_.label("Wird gelesen …", 66, 112, 26, White, 1100);
            return;
        }
        const auto& report = expansionStats_;
        const auto profile = !statsPlayer_.low && !statsPlayer_.high ? ui_.localized("Alle Profile") :
            statsPlayer_.name.empty() ? ui_.localized("Profil") : statsPlayer_.name;
        const SDL_Rect profileBox{65, 104, 270, 47};
        ui_.panel(profileBox, focus(1, 0));
        ui_.centered(profile, profileBox, 22, White, Graphics::Content::Verbatim);
        add(profileBox, Action::ExpansionProfile, 1, 0);
        if (!statsGame_) refButton({350, 104, 290, 47}, statsRecent_ ? "Zuletzt gespielt" : "Top 10 · Spielzeit",
                                   Action::ExpansionStatsSort, 1, 1);
        refButton({981, 104, 220, 47}, "Neu einlesen", Action::ExpansionStatsRefresh, 1, 2);
        if (report.plays.empty()) {
            ui_.label("Keine bestätigten Spielstatistiken verfügbar.", 68, 200, 26, White, 1100);
            if (report.serviceResult) {
                char code[17]{};
                std::snprintf(code, sizeof(code), "0x%08X", report.serviceResult);
                ui_.label(code, 68, 243, 18, Muted, 500);
            }
            return;
        }
        const auto total = playDuration(expansion::totalPlay(report.plays));
        ui_.label(ui_.localized(report.partial ? "Erfasste Spielzeit" : "Spielzeit der Bibliothek") + " · " + total,
                  68, 168, 22, Cyan, 720);
        if (report.partial) ui_.label("Einige Titel liefern keine Daten.", 781, 170, 18, Muted, 416);

        if (statsGame_) {
            statisticsCover(statsGame_, {68, 228, 225, 225}, 12);
            ui_.wrappedLabel(statisticsName(statsGame_), {320, 229, 850, 90}, 34, White, Graphics::Content::Verbatim);
            if (const auto at = report.metadata.find(statsGame_); at != report.metadata.end()) {
                const auto& metadata = at->second;
                const auto byline = metadata.publisher +
                    (metadata.publisher.empty() || metadata.version.empty() ? "" : " · ") + metadata.version;
                if (!byline.empty()) ui_.label(byline, 320, 308, 18, Muted, 850, Graphics::Content::Verbatim);
            }
            infoLine("Spielzeit", total, 320, 330, 750);
            infoLine("Spielstarts", std::to_string(report.plays.front().launches), 320, 400, 750);
            infoLine("Zuletzt gespielt", playDate(report.plays.front().last), 320, 470, 750);
            return;
        }

        const auto shown = std::min<size_t>(10, report.plays.size());
        const auto first = std::min<size_t>(statsListPage_ * 5, shown - 1);
        const auto end = std::min(first + 5, shown);
        const u64 maximum = std::ranges::max_element(report.plays, {}, &expansion::Play::nanoseconds)->nanoseconds;
        for (size_t i = first; i < end; ++i) {
            const auto& play = report.plays[i];
            const int row = 2 + static_cast<int>(i - first);
            const int y = 205 + static_cast<int>(i - first) * 73;
            const SDL_Rect card{65, y, 1136, 66};
            ui_.panel(card, focus(row, 0));
            statisticsCover(play.id, {75, y + 6, 54, 54}, 7);
            ui_.label(statisticsName(play.id), 143, y + 6, 22, White, 575, Graphics::Content::Verbatim);
            ui_.label(playDate(play.last), 143, y + 35, 16, Muted, 300);
            ui_.label(playDuration(play.nanoseconds), 832, y + 8, 18, Cyan, 345);
            track({833, y + 39, 340, 8}, maximum ? std::optional<float>(static_cast<double>(play.nanoseconds) / maximum) : std::nullopt);
            add(card, Action::ExpansionStats, row, 0, static_cast<int>(i) + 2);
        }
        if (shown > 5) refButton({65, 590, 220, 44}, statsListPage_ ? "Vorherige" : "Nächste",
                                 Action::ExpansionStatsPage, 7, 0);
    }

    void expansionProfile() {
        if (!statsReady_ || expansionTask_.busy() || expansionStats_.players.empty()) {
            notice("Keine Benutzerprofile verfügbar.");
            return;
        }
        const auto& profiles = expansionStats_.players;
        const auto at = std::ranges::find_if(profiles, [&](const auto& profile) {
            return profile.low == statsPlayer_.low && profile.high == statsPlayer_.high;
        });
        if (at == profiles.end()) statsPlayer_ = profiles.front();
        else statsPlayer_ = at + 1 == profiles.end() ? expansion::Player{} : *(at + 1);
        refreshStatistics();
    }

    enum class CollectionAction { New, Rename, AskDelete, Delete, Cancel, Pick, Add, Open, Remove, Up, Down, Sort };
    std::optional<expansion::Collections> collections_;
    size_t collection_ = 0, collectionGame_ = 0, collectionPage_ = 0, collectionGamesPage_ = 0;
    bool collectionPicker_ = false, collectionDeleting_ = false;
    u64 collectionTitle_ = 0;

    void openCollections(bool fromDetails) {
        if (expansionTask_.busy()) { notice("Anfrage läuft …"); return; }
        expansionPage_ = ExpansionPage::Collections;
        collectionTitle_ = fromDetails ? library_->idAt(selected_) : 0;
        collections_ = expansion::loadCollections(nebulox::sd::Collections);
        collection_ = collectionGame_ = collectionPage_ = collectionGamesPage_ = 0;
        collectionPicker_ = collectionDeleting_ = false;
        show(Page::Expansion);
        prepareCollectionCovers();
    }

    void expansionFavoritesControls() {
        refButton({926, 130, 302, 50}, "Spielsammlungen", Action::ExpansionCollections, 0, 1);
    }

    void expansionTextButton(SDL_Rect box, const std::string& label, Action action, int row, int column,
                             int parameter, bool selected = false) {
        const bool active = focus(row, column);
        ui_.panel(box, active, selected);
        ui_.label(label, box.x + 15, box.y + (box.h - 27) / 2, 18, active || selected ? Cyan : White,
                  box.w - 30, Graphics::Content::Verbatim);
        add(box, action, row, column, parameter);
    }

    std::optional<std::string> expansionKeyboard(const char* heading, const std::string& current, int limit = 32) {
        SwkbdConfig keyboard{};
        if (R_FAILED(swkbdCreate(&keyboard, 0))) { notice("Tastatur nicht verfügbar."); return {}; }
        swkbdConfigMakePresetDefault(&keyboard);
        swkbdConfigSetHeaderText(&keyboard, ui_.localized(heading).c_str());
        swkbdConfigSetStringLenMax(&keyboard, limit);
        swkbdConfigSetInitialText(&keyboard, current.c_str());
        char name[129]{};
        const auto result = swkbdShow(&keyboard, name, sizeof(name));
        swkbdClose(&keyboard);
        if (R_FAILED(result)) return {};
        return std::string(name);
    }

    void prepareCollectionCovers() {
        if (!collections_ || collection_ >= collections_->size()) return;
        std::array<int, 6> indices{};
        size_t count = 0;
        auto addIndex = [&](int i) { if (i >= 0 && count < indices.size()) indices[count++] = i; };
        if (collectionTitle_) addIndex(library_->indexOf(collectionTitle_));
        const auto& games = (*collections_)[collection_].games;
        const size_t start = collectionGamesPage_ * 5;
        const size_t size = collectionPicker_ ? static_cast<size_t>(library_->count()) : games.size();
        for (size_t i = start; i < std::min(start + 5, size); ++i)
            addIndex(collectionPicker_ ? static_cast<int>(i) : library_->indexOf(games[i]));
        if (count) library_->updateVisible(std::span(indices).first(count));
    }

    void collectionSelect(size_t index) {
        if (!collections_ || index >= collections_->size()) return;
        collection_ = index;
        collectionGame_ = collectionGamesPage_ = 0;
        collectionPicker_ = collectionDeleting_ = false;
        prepareCollectionCovers();
    }

    enum class GalleryAction { Previous, Next, Apply, Default, Refresh };
    using SurfacePtr = std::shared_ptr<SDL_Surface>;
    std::vector<premium::File> wallpaperFiles_;
    std::optional<expansion::Wallpaper> wallpaperPreview_;
    Texture wallpaperPreviewTexture_{nullptr, SDL_DestroyTexture};
    Texture activeWallpaper_{nullptr, SDL_DestroyTexture};
    Texture wallpaperBackdrop_{nullptr, SDL_DestroyTexture};
    int galleryTheme_ = 0, wallpaperPage_ = 0, wallpaperThemeLoaded_ = -1;
    bool wallpaperDefault_ = false, wallpaperFolderReady_ = false;

    static std::string wallpaperPath(int theme) {
        return std::string(nebulox::sd::Wallpapers) + "/" +
               std::string(themes::Catalog[theme].slug) + ".image";
    }

    static SurfacePtr wallpaperSurface(const std::string& image) {
        if (!expansion::supportedImage(image)) return {};
        auto* stream = SDL_RWFromConstMem(image.data(), static_cast<int>(image.size()));
        if (!stream) return {};
        SurfacePtr surface(IMG_Load_RW(stream, 1), SDL_FreeSurface);
        if (!surface || surface->w <= 0 || surface->h <= 0 || surface->w > 2048 || surface->h > 2048) return {};
        return surface;
    }

    void refreshThemeWallpaper() {
        if (themes_.active().character()) {
            activeWallpaper_.reset();
            wallpaperBackdrop_.reset();
            wallpaperThemeLoaded_ = -1;
            return;
        }
        const int theme = static_cast<int>(themes_.active().id);
        if (wallpaperThemeLoaded_ == theme || expansionTask_.busy()) return;
        if (!expansionTask_.start([this, theme, path = wallpaperPath(theme)] {
            std::string bytes;
            auto read = expansion::readFile(path, bytes, expansion::WallpaperLimit);
            auto image = read == expansion::ReadFile::Valid ? wallpaperSurface(bytes) : SurfacePtr{};
            const bool stock = bytes == expansion::DefaultWallpaper;
            if (!image && !stock && expansion::readFile(path + ".previous", bytes, expansion::WallpaperLimit) ==
                                     expansion::ReadFile::Valid) {
                image = wallpaperSurface(bytes);
            }
            SurfacePtr blur(image ? makeGlassBackdrop(image.get()) : nullptr, SDL_FreeSurface);
            return [this, theme, image = std::move(image), blur = std::move(blur), stock] {
                if (theme != static_cast<int>(themes_.active().id)) return;
                wallpaperThemeLoaded_ = theme;
                wallpaperDefault_ = stock;
                activeWallpaper_.reset(image ? SDL_CreateTextureFromSurface(renderer_, image.get()) : nullptr);
                wallpaperBackdrop_.reset(blur ? SDL_CreateTextureFromSurface(renderer_, blur.get()) : nullptr);
                if (wallpaperBackdrop_) SDL_SetTextureBlendMode(wallpaperBackdrop_.get(), SDL_BLENDMODE_BLEND);
            };
        })) wallpaperThemeLoaded_ = theme;
    }

    void openWallpaperGallery() {
        if (expansionTask_.busy()) { notice("Anfrage läuft …"); return; }
        expansionPage_ = ExpansionPage::Wallpaper;
        galleryTheme_ = static_cast<int>(themes_.active().id);
        wallpaperPage_ = 0;
        wallpaperPreview_.reset();
        wallpaperPreviewTexture_.reset();
        show(Page::Expansion);
        listWallpapers();
    }

    void listWallpapers() {
        if (expansionTask_.busy()) return;
        if (!expansionTask_.start([this] {
            bool ready = false;
            auto files = premium::listFiles(nebulox::sd::Backgrounds, ready);
            std::erase_if(files, [](const auto& file) {
                return file.folder || !expansion::wallpaperCandidate(file.name) || file.size > expansion::WallpaperLimit + 64;
            });
            if (files.size() > 240) files.resize(240);
            return [this, files = std::move(files), ready]() mutable {
                wallpaperFiles_ = std::move(files);
                wallpaperFolderReady_ = ready;
                wallpaperPage_ = 0;
            };
        })) notice("Prüfung konnte nicht gestartet werden.");
    }

    void selectWallpaper(int index) {
        if (expansionTask_.busy() || index < 0 || static_cast<size_t>(index) >= wallpaperFiles_.size()) return;
        const auto path = wallpaperFiles_[index].path;
        wallpaperPreview_.reset();
        wallpaperPreviewTexture_.reset();
        if (!expansionTask_.start([this, path] {
            std::string bytes;
            auto preview = expansion::readFile(path, bytes, expansion::WallpaperLimit + 64) == expansion::ReadFile::Valid
                               ? expansion::parseWallpaper(std::move(bytes)) : std::nullopt;
            auto surface = preview && !preview->image.empty() ? wallpaperSurface(preview->image) : SurfacePtr{};
            if (preview && !preview->image.empty() && !surface) preview.reset();
            return [this, preview = std::move(preview), surface = std::move(surface)]() mutable {
                if (page_ != Page::Expansion || expansionPage_ != ExpansionPage::Wallpaper) return;
                if (!preview) { notice("Bild oder Paket ist ungültig."); return; }
                if (surface) wallpaperPreviewTexture_.reset(SDL_CreateTextureFromSurface(renderer_, surface.get()));
                if (surface && !wallpaperPreviewTexture_) { notice("Bild oder Paket ist ungültig."); return; }
                if (preview->theme >= 0) galleryTheme_ = preview->theme;
                wallpaperPreview_ = std::move(preview);
            };
        })) notice("Prüfung konnte nicht gestartet werden.");
    }

    void storeWallpaper(bool stock) {
        if (expansionTask_.busy() || themes_.busy()) return;
        if (!stock && (!wallpaperPreview_ || wallpaperPreview_->image.empty())) {
            if (themes_.select(themes::Catalog[galleryTheme_].id)) notice("Theme wird geladen …");
            return;
        }
        const int theme = galleryTheme_;
        const bool select = !stock && wallpaperPreview_->selectTheme;
        auto bytes = stock ? std::string(expansion::DefaultWallpaper) : wallpaperPreview_->image;
        if (!expansionTask_.start([this, theme, select, bytes = std::move(bytes)] {
            const auto saved = nebulox::sd::ensureDirectory(nebulox::sd::Wallpapers) &&
                               expansion::publishFile(wallpaperPath(theme), bytes);
            return [this, theme, select, saved] {
                if (!saved) { notice("Hintergrundbild konnte nicht gespeichert werden."); return; }
                wallpaperThemeLoaded_ = -1;
                if (select && !themes_.busy()) themes_.select(themes::Catalog[theme].id);
                notice("Theme-Hintergrund gespeichert.");
            };
        })) notice("Prüfung konnte nicht gestartet werden.");
    }

    void expansionWallpaperView() {
        viewTitle("Theme- und Hintergrundgalerie");
        ui_.panel({42, 84, 348, 564});
        ui_.panel({406, 84, 822, 564});
        const auto command = [&](SDL_Rect box, const char* label, int row, int col, GalleryAction action) {
            refButton(box, label, Action::ExpansionWallpaperCommand, row, col, -1, static_cast<int>(action));
        };
        const auto first = static_cast<size_t>(wallpaperPage_ * 7);
        const auto end = std::min(first + 7, wallpaperFiles_.size());
        for (size_t i = first; i < end; ++i)
            expansionTextButton({56, 106 + static_cast<int>(i - first) * 59, 320, 48}, wallpaperFiles_[i].name,
                Action::ExpansionWallpaperFile, static_cast<int>(i - first) + 2, 0, static_cast<int>(i));
        if (wallpaperPage_) command({56, 533, 152, 40}, "Vorherige", 9, 0, GalleryAction::Previous);
        if (end < wallpaperFiles_.size()) command({220, 533, 156, 40}, "Nächste", 9, 1, GalleryAction::Next);
        command({56, 589, 320, 43}, "Neu einlesen", 10, 0, GalleryAction::Refresh);
        if (wallpaperFiles_.empty())
            ui_.wrappedLabel(wallpaperFolderReady_ ? "Keine lokalen Hintergrundbilder oder Pakete." :
                "Hintergründe liegen in NEBULOX/Hintergrundbilder.", {58, 124, 310, 128}, 18, Muted);

        themes_.preparePreviews();
        for (size_t i = 0; i < themes::Catalog.size(); ++i) {
            const auto& spec = themes::Catalog[i];
            const SDL_Rect box{424 + static_cast<int>(i) * 155, 101, 147, 78};
            ui_.panel(box, focus(1, static_cast<int>(i) + 1), galleryTheme_ == static_cast<int>(i));
            themes::drawPreview(renderer_, themes_.previews(), spec, {box.x + 28, box.y + 5, 90, 48});
            ui_.centered(spec.name, {box.x + 3, box.y + 52, box.w - 6, 23}, 16, White, Graphics::Content::Verbatim);
            add(box, Action::ExpansionWallpaperTheme, 1, static_cast<int>(i) + 1, static_cast<int>(i));
        }
        const SDL_Rect view{502, 200, 622, 350};
        if (wallpaperPreviewTexture_) {
            SDL_Rect fitted = view;
            int w = 0, h = 0;
            if (SDL_QueryTexture(wallpaperPreviewTexture_.get(), nullptr, nullptr, &w, &h) == 0 && w > 0 && h > 0) {
                const float scale = std::min(view.w / static_cast<float>(w), view.h / static_cast<float>(h));
                fitted.w = static_cast<int>(w * scale);
                fitted.h = static_cast<int>(h * scale);
                fitted.x += (view.w - fitted.w) / 2;
                fitted.y += (view.h - fitted.h) / 2;
            }
            ui_.texture(wallpaperPreviewTexture_.get(), fitted);
        } else themes::drawPreview(renderer_, themes_.previews(), themes::Catalog[galleryTheme_], view);
        if (expansionTask_.busy()) ui_.label("Wird gelesen …", 600, 554, 18, Muted, 420);
        else {
            command({424, 586, 367, 45}, wallpaperPreviewTexture_ ? "Hintergrund übernehmen" : "Theme aktivieren",
                    10, 1, GalleryAction::Apply);
            command({805, 586, 395, 45}, "Standardhintergrund verwenden", 10, 2, GalleryAction::Default);
        }
    }

    enum class ProfileAction { Mode, Edit, CoverUp, CoverDown, ReflectionsUp, ReflectionsDown, MotionUp, MotionDown, Contrast };
    expansion::DisplayProfiles displayProfiles_;
    int profileEditing_ = 0;
    bool displayProfilesLoaded_ = false;
    bool appliedDocked_ = false;
    bool profileApplied_ = false;

    void updateProfile() {
        if (!displayProfilesLoaded_) {
            if (expansionTask_.busy()) return;
            if (expansionTask_.start([this] {
                std::optional<expansion::DisplayProfiles> loaded;
                bool damaged = false;
                std::string contents;
                auto read = expansion::readFile(nebulox::sd::DisplayProfiles, contents, 96);
                if (read == expansion::ReadFile::Valid) loaded = expansion::decodeProfiles(contents);
                damaged = read == expansion::ReadFile::Invalid || (read == expansion::ReadFile::Valid && !loaded);
                if (!loaded && expansion::readFile(std::string(nebulox::sd::DisplayProfiles) + ".previous", contents, 96) ==
                                   expansion::ReadFile::Valid)
                    loaded = expansion::decodeProfiles(contents);
                return [this, loaded, damaged] {
                    if (loaded) displayProfiles_ = *loaded;
                    if (damaged) notice(loaded ? "Anzeigeprofil wurde aus gültigen Einstellungen wiederhergestellt." :
                                                "Ungültiges Anzeigeprofil. Globale Einstellungen sind aktiv.");
                    profileApplied_ = false;
                };
            })) displayProfilesLoaded_ = true;
            return;
        }
        const bool docked = appletGetOperationMode() == AppletOperationMode_Console;
        if (profileApplied_ && appliedDocked_ == docked) return;
        appliedDocked_ = docked;
        applyProfileRender();
    }

    void applyProfileRender() {
        const auto* profile = expansion::selectedProfile(displayProfiles_, appliedDocked_);
        const int transparency = profile && profile->contrast ? std::max(preferences_.transparency, 93) :
                                                                 preferences_.transparency;
        ui_.setGlass(transparency, preferences_.glassEffects);
        coverflow_.setHomeProfile(profile ? profile->coverScale / 100.f : 1.f,
                                  profile ? profile->reflections / 100.f : 1.f);
        profileApplied_ = true;
    }

    float profileAnimation() const {
        const auto* profile = expansion::selectedProfile(displayProfiles_, appliedDocked_);
        return profile ? profile->animation / 100.f : 1.f;
    }

    void openDisplayProfiles() {
        if (expansionTask_.busy()) { notice("Anfrage läuft …"); return; }
        expansionPage_ = ExpansionPage::Display;
        profileEditing_ = appliedDocked_ ? 1 : 0;
        show(Page::Expansion);
    }

    void profileCommand(ProfileAction action) {
        if (expansionTask_.busy()) return;
        if (action == ProfileAction::Edit) { profileEditing_ = 1 - profileEditing_; return; }
        auto next = displayProfiles_;
        auto& profile = next.views[profileEditing_];
        switch (action) {
            case ProfileAction::Mode:
                next.mode = static_cast<expansion::DisplayMode>((static_cast<int>(next.mode) + 1) % 4);
                break;
            case ProfileAction::CoverUp: profile.coverScale = std::min(115, profile.coverScale + 5); break;
            case ProfileAction::CoverDown: profile.coverScale = std::max(85, profile.coverScale - 5); break;
            case ProfileAction::ReflectionsUp: profile.reflections = std::min(100, profile.reflections + 10); break;
            case ProfileAction::ReflectionsDown: profile.reflections = std::max(0, profile.reflections - 10); break;
            case ProfileAction::MotionUp: profile.animation = std::min(100, profile.animation + 10); break;
            case ProfileAction::MotionDown: profile.animation = std::max(0, profile.animation - 10); break;
            case ProfileAction::Contrast: profile.contrast = !profile.contrast; break;
            case ProfileAction::Edit: break;
        }
        if (next == displayProfiles_) return;
        if (!expansionTask_.start([this, next] {
            std::string current;
            const auto state = expansion::readFile(nebulox::sd::DisplayProfiles, current, 96);
            const bool keep = state == expansion::ReadFile::Invalid ||
                (state == expansion::ReadFile::Valid && !expansion::decodeProfiles(current));
            const bool saved = nebulox::sd::ensureDirectory(nebulox::sd::Central.config) &&
                expansion::publishFile(nebulox::sd::DisplayProfiles, expansion::encodeProfiles(next), keep);
            return [this, next, saved] {
                if (!saved) { notice("Anzeigeprofil konnte nicht gespeichert werden."); return; }
                displayProfiles_ = next;
                applyProfileRender();
            };
        })) notice("Prüfung konnte nicht gestartet werden.");
    }

    void expansionProfileView() {
        viewTitle("Handheld- und TV-Profile");
        ui_.panel({42, 84, 1186, 563});
        constexpr const char* modes[]{"Globale Einstellungen", "Automatisch", "Handheld", "TV-Modus"};
        const auto command = [&](SDL_Rect box, const char* label, int row, int column, ProfileAction action) {
            refButton(box, label, Action::ExpansionDisplayProfile, row, column, -1, static_cast<int>(action));
        };
        const auto mode = static_cast<int>(displayProfiles_.mode);
        ui_.label("Profilauswahl", 72, 121, 22, Muted, 400);
        command({486, 110, 710, 49}, modes[mode], 1, 0, ProfileAction::Mode);
        const bool dock = profileEditing_ == 1;
        ui_.label("Profil bearbeiten", 72, 195, 22, Muted, 400);
        command({486, 184, 710, 49}, dock ? "TV-Modus" : "Handheld", 2, 0, ProfileAction::Edit);
        const auto& profile = displayProfiles_.views[profileEditing_];
        const auto slider = [&](int row, const char* label, int value, ProfileAction down, ProfileAction up) {
            const int y = 259 + 69 * (row - 3);
            ui_.label(label, 72, y + 6, 22, White, 380);
            command({486, y, 94, 42}, "−", row, 0, down);
            ui_.label(std::to_string(value) + " %", 613, y + 2, 22, Cyan, 105);
            track({753, y + 17, 313, 9}, std::min(1.f, value / 100.f));
            command({1102, y, 94, 42}, "+", row, 1, up);
        };
        slider(3, "Cover-Größe", profile.coverScale, ProfileAction::CoverDown, ProfileAction::CoverUp);
        slider(4, "Cover-Glanzreflexionen", profile.reflections, ProfileAction::ReflectionsDown, ProfileAction::ReflectionsUp);
        slider(5, "Animationsintensität", profile.animation, ProfileAction::MotionDown, ProfileAction::MotionUp);
        ui_.label("Hoher Panel-Kontrast", 72, 484, 22, White, 400);
        command({486, 471, 710, 49}, profile.contrast ? "Ein" : "Aus", 6, 0, ProfileAction::Contrast);
        ui_.label(ui_.localized("Erkannter Modus") + " · " + ui_.localized(appliedDocked_ ? "TV-Modus" : "Handheld"),
                  72, 579, 18, Muted, 800);
    }

    enum class BackupAction { Create, Select, Previous, Next, Toggle, All, Confirm, Cancel, Apply, Recover };
    std::vector<std::string> backupFiles_;
    std::optional<expansion::backup::Manifest> backupPreview_;
    std::string backupName_;
    size_t backupPage_ = 0;
    unsigned backupScopes_ = expansion::backup::All;
    bool backupConfirm_ = false, backupPending_ = false, backupMutation_ = false, backupReturnRescue_ = false;

    void openBackupCenter() {
        if (expansionTask_.busy()) { notice("Anfrage läuft …"); return; }
        backupReturnRescue_ = page_ == Page::Expansion && expansionPage_ == ExpansionPage::Rescue;
        expansionPage_ = ExpansionPage::Backup;
        backupPage_ = 0;
        backupConfirm_ = false;
        backupName_.clear();
        backupPreview_.reset();
        backupScopes_ = expansion::backup::All;
        show(Page::Expansion);
        if (&nebulox::sd::layout() == &nebulox::sd::Central) refreshBackups();
    }

    void refreshBackups() {
        if (expansionTask_.busy()) return;
        if (!expansionTask_.start([this] {
            auto list = expansion::backup::list(nebulox::sd::Root);
            const bool pending = expansion::backup::pending(nebulox::sd::Root);
            return [this, list = std::move(list), pending]() mutable {
                backupFiles_ = std::move(list);
                backupPending_ = pending;
                backupPage_ = std::min(backupPage_, backupFiles_.empty() ? 0 : (backupFiles_.size() - 1) / 7);
            };
        })) notice("Prüfung konnte nicht gestartet werden.");
    }

    void chooseBackup(size_t index) {
        if (expansionTask_.busy() || index >= backupFiles_.size()) return;
        backupName_ = backupFiles_[index];
        backupPreview_.reset();
        backupConfirm_ = false;
        if (!expansionTask_.start([this, name = backupName_] {
            auto result = expansion::backup::inspect(nebulox::sd::Root, name);
            return [this, result = std::move(result)]() mutable {
                if (!result) {
                    backupName_.clear();
                    notice("Sicherung ungültig oder SHA256-Prüfung fehlgeschlagen.");
                    return;
                }
                backupScopes_ = result->scopes & expansion::backup::Restorable;
                backupPreview_ = std::move(result);
            };
        })) notice("Prüfung konnte nicht gestartet werden.");
    }

    void backupCreate() {
        if (expansionTask_.busy() || !backupScopes_ || backupPending_ || backupPreview_) return;
        if (!expansionTask_.start([this, scopes = backupScopes_] {
            const auto name = expansion::backup::create(nebulox::sd::Root, scopes, std::time(nullptr));
            auto list = expansion::backup::list(nebulox::sd::Root);
            return [this, name, list = std::move(list)]() mutable {
                backupFiles_ = std::move(list);
                backupPage_ = 0;
                notice(name ? "Sicherung erstellt und geprüft." : "Sicherung konnte nicht erstellt werden.");
            };
        })) notice("Prüfung konnte nicht gestartet werden.");
    }

    void backupRestore(bool pending) {
        using namespace expansion::backup;
        if (expansionTask_.busy() || backupPending_ != pending ||
            (!pending && (!backupConfirm_ || !backupPreview_ || !backupScopes_))) return;
        if (themes_.busy() || worker_.busy() || recorder_.busy()) { notice("Anfrage läuft …"); return; }
        const auto identity = pending ? std::string{} : backupPreview_->identity;
        backupMutation_ = true;
        if (expansionTask_.start([this, name = backupName_, identity, scopes = backupScopes_, pending] {
            const auto now = std::time(nullptr);
            const auto result = pending ? (recover(nebulox::sd::Root, now) ? Restore::Success : Restore::RecoveryRequired) :
                                          restore(nebulox::sd::Root, name, identity, scopes, now);
            const bool recovery = expansion::backup::pending(nebulox::sd::Root);
            auto list = expansion::backup::list(nebulox::sd::Root);
            const auto settings = result == Restore::Success ? std::optional(premium::loadPreferences()) : std::nullopt;
            return [this, result, recovery, settings, list = std::move(list)]() mutable {
                backupMutation_ = false;
                backupPending_ = recovery;
                backupFiles_ = std::move(list);
                backupPage_ = 0;
                backupConfirm_ = false;
                backupPreview_.reset();
                backupName_.clear();
                backupScopes_ = expansion::backup::All;
                if (settings) {
                    preferences_ = *settings;
                    favorites_ = game_favorites::Store(nebulox::sd::layout().favorites);
                    displayProfilesLoaded_ = false;
                    wallpaperThemeLoaded_ = -1;
                    applyPreferences();
                    themes_.restore();
                    notice("Sicherung wurde wiederhergestellt.");
                } else notice(result == Restore::RecoveryRequired ? "Rückfall erforderlich. Öffne das Backup Center." :
                                                                    "Wiederherstellung abgebrochen.");
            };
        })) return;
        backupMutation_ = false;
        notice("Prüfung konnte nicht gestartet werden.");
    }

    void backupCommand(BackupAction action, unsigned scope = 0) {
        if (expansionTask_.busy()) return;
        switch (action) {
            case BackupAction::Create: backupCreate(); break;
            case BackupAction::Select: chooseBackup(scope); break;
            case BackupAction::Previous: if (backupPage_) --backupPage_; break;
            case BackupAction::Next: ++backupPage_; break;
            case BackupAction::Toggle: backupScopes_ ^= scope; break;
            case BackupAction::All:
                backupScopes_ = backupPreview_ ? backupPreview_->scopes & expansion::backup::Restorable :
                                               expansion::backup::All;
                break;
            case BackupAction::Confirm:
                if (backupPreview_ && backupScopes_ && !backupPending_) {
                    backupConfirm_ = true;
                    navigation_.blockHeld();
                    controlCount_ = 0;
                    row_ = 4;
                    column_ = 1;
                }
                break;
            case BackupAction::Cancel:
                if (backupConfirm_) {
                    backupConfirm_ = false;
                    controlCount_ = 0;
                    row_ = 8;
                    column_ = 4;
                } else {
                    backupName_.clear();
                    backupPreview_.reset();
                    backupScopes_ = expansion::backup::All;
                }
                break;
            case BackupAction::Apply: backupRestore(false); break;
            case BackupAction::Recover: backupRestore(true); break;
        }
    }

    void expansionBackupView() {
        using namespace expansion::backup;
        viewTitle("Backup Center");
        ui_.panel({42, 84, 447, 564});
        ui_.panel({501, 84, 727, 564});
        const auto command = [&](SDL_Rect box, const char* label, int row, int column, BackupAction action,
                                 unsigned parameter = 0, bool selected = false) {
            refButton(box, label, Action::ExpansionBackupCommand, row, column, -1,
                      static_cast<int>(action) * 2048 + static_cast<int>(parameter), selected);
        };
        if (&nebulox::sd::layout() != &nebulox::sd::Central) {
            ui_.wrappedLabel("Backup Center benötigt die zentrale SD-Struktur.", {537, 127, 642, 94}, 26, White);
            return;
        }
        if (expansionTask_.busy()) {
            ui_.label(backupMutation_ ? "Wiederherstellung läuft …" : "Anfrage läuft …", 531, 125, 26, White, 665);
            return;
        }
        if (backupPending_) {
            ui_.wrappedLabel("Eine Wiederherstellung wurde unterbrochen. Stelle zuerst den vorherigen Stand wieder her.",
                             {531, 123, 665, 136}, 26, White);
            command({531, 373, 667, 53}, "Gesicherten Stand zurückholen", 2, 1, BackupAction::Recover);
            return;
        }

        const auto first = backupPage_ * 7;
        const auto end = std::min(first + 7, backupFiles_.size());
        for (size_t i = first; i < end; ++i)
            expansionTextButton({56, 107 + static_cast<int>(i - first) * 57, 419, 45}, backupFiles_[i],
                Action::ExpansionBackupCommand, static_cast<int>(i - first) + 1, 0,
                static_cast<int>(BackupAction::Select) * 2048 + static_cast<int>(i), backupFiles_[i] == backupName_);
        if (backupFiles_.empty()) ui_.label("Noch keine NEBULØX-Sicherungen.", 60, 127, 18, Muted, 397);
        if (backupPage_) command({59, 529, 191, 44}, "Vorherige", 8, 0, BackupAction::Previous);
        if (end < backupFiles_.size()) command({262, 529, 210, 44}, "Nächste", 8, 1, BackupAction::Next);

        if (backupConfirm_ && backupPreview_) {
            controlCount_ = 0;
            ui_.wrappedLabel("Ausgewählte Gruppen wiederherstellen? Vor dem Schreiben wird der aktuelle Stand gesichert.",
                             {532, 131, 657, 132}, 26, White);
            command({532, 356, 300, 52}, "Abbrechen", 4, 1, BackupAction::Cancel);
            command({847, 356, 348, 52}, "Wiederherstellen", 4, 2, BackupAction::Apply);
            return;
        }

        ui_.label(backupPreview_ ? "Wiederherstellung vorbereiten" : "Neue Sicherung", 532, 111, 26, White, 660);
        if (backupPreview_) {
            ui_.label("NBX/1 · " + playDate(backupPreview_->created) + " · SHA256 OK",
                      533, 154, 16, Cyan, 655, Graphics::Content::Verbatim);
        }
        constexpr const char* labels[]{"Einstellungen", "Themes und Hintergrundbilder", "Favoriten und Sammlungen",
                                       "Cheat-Daten", "Mod-Verwaltungsdaten", "Network Shield"};
        for (int i = 0; i < 6; ++i) {
            const auto mask = 1u << i;
            const SDL_Rect item{532, 188 + i * 61, 663, 49};
            if (backupPreview_ && !(backupPreview_->scopes & mask)) continue;
            if (backupPreview_ && !(mask & Restorable)) {
                ui_.label("Mod-Daten gesichert · nur Archiv", item.x + 12, item.y + 12, 18, Muted, item.w - 24);
                continue;
            }
            const auto shieldOff = backupPreview_ && mask == Network &&
                std::ranges::any_of(backupPreview_->files, [](const auto& file) { return file.scope == Network && file.absent; });
            command(item, shieldOff ? "Network Shield · Online-Sperre aus" : labels[i],
                    i + 1, 1, BackupAction::Toggle, mask, (backupScopes_ & mask) != 0);
        }
        if (backupPreview_) {
            command({532, 569, 190, 48}, "Zurück", 8, 2, BackupAction::Cancel);
            command({732, 569, 145, 48}, "Alle", 8, 3, BackupAction::All);
            if (backupScopes_)
                command({888, 569, 307, 48}, "Wiederherstellen", 8, 4, BackupAction::Confirm);
        } else {
            command({532, 569, 210, 48}, "Alle", 8, 2, BackupAction::All);
            if (backupScopes_)
                command({754, 569, 441, 48}, "Backup erstellen", 8, 3, BackupAction::Create);
        }
    }

    enum class HealthAction { Refresh, Logs, Scroll, Export };
    std::optional<expansion::health::Report> healthReport_;
    bool healthShowLogs_ = false;
    size_t healthPage_ = 0;
    std::string healthExport_;

    void openHealthCenter() {
        if (expansionTask_.busy()) { notice("Anfrage läuft …"); return; }
        expansionPage_ = ExpansionPage::Health;
        healthShowLogs_ = false;
        healthExport_.clear();
        show(Page::Expansion);
        refreshHealth();
    }

    void refreshHealth() {
        if (expansionTask_.busy()) return;
        healthReport_.reset();
        healthPage_ = 0;
        unsigned controllers = 0;
        for (auto id = 0; id < 8; ++id)
            controllers += hidGetNpadStyleSet(static_cast<HidNpadIdType>(id)) != 0;
        controllers += hidGetNpadStyleSet(HidNpadIdType_Handheld) != 0;
        const bool docked = appletGetOperationMode() == AppletOperationMode_Console;
        const auto card = observedGameCard_.state;
        const auto cardResult = observedGameCard_.result ? observedGameCard_.result : gameCardMountError_;
        if (!expansionTask_.start([this, controllers, docked, card, cardResult] {
            auto data = expansion::health::collect(controllers, docked, static_cast<unsigned>(card), cardResult);
            return [this, data = std::move(data)]() mutable { healthReport_ = std::move(data); };
        })) notice("Prüfung konnte nicht gestartet werden.");
    }

    void healthCommand(HealthAction action) {
        if (expansionTask_.busy()) return;
        switch (action) {
            case HealthAction::Refresh: refreshHealth(); break;
            case HealthAction::Logs: healthShowLogs_ = !healthShowLogs_; healthPage_ = 0; break;
            case HealthAction::Scroll:
                if (healthReport_)
                    healthPage_ = (healthPage_ + 1) % std::max<size_t>(1, (healthReport_->errors.size() + 5) / 6);
                break;
            case HealthAction::Export:
                if (!healthReport_) return;
                if (!expansionTask_.start([this, data = *healthReport_] {
                    auto path = expansion::health::saveReport(data, std::time(nullptr));
                    return [this, path = std::move(path)]() mutable {
                        if (path) {
                            healthExport_ = std::move(*path);
                            notice("Diagnosebericht gespeichert.");
                        } else notice("Diagnosebericht konnte nicht gespeichert werden.");
                    };
                })) notice("Prüfung konnte nicht gestartet werden.");
                break;
        }
    }

    void expansionHealthView() {
        viewTitle("System Health");
        ui_.panel({42, 84, 1186, 565});
        const auto command = [&](SDL_Rect box, const char* label, int row, int column, HealthAction action) {
            refButton(box, label, Action::ExpansionHealthCommand, row, column, -1, static_cast<int>(action));
        };
        if (!healthReport_) {
            ui_.label(expansionTask_.busy() ? "Wird gelesen …" : "Nicht verfügbar", 67, 123, 26, White, 1126);
            if (!expansionTask_.busy()) command({68, 581, 271, 45}, "Neu einlesen", 1, 0, HealthAction::Refresh);
            return;
        }
        const auto& data = *healthReport_;
        constexpr const char* connections[]{"Nicht verfügbar", "Nicht verbunden", "WLAN verbunden", "LAN verbunden"};
        constexpr const char* cards[]{"Nicht verfügbar", "Keine Spielkarte eingelegt", "Spielkarte konnte nicht gelesen werden.",
                                       "Spielkarte eingelegt"};
        if (!healthShowLogs_) {
            const auto field = [&](const char* label, const std::string& value, int x, int y) {
                ui_.label(label, x, y, 18, Muted, 252);
                ui_.label(value, x + 258, y, 18, White, 292);
                ui_.line(x, y + 34, x + 543, y + 34, paletteDivider());
            };
            const auto available = [](const std::string& s) { return s.empty() ? std::string("Nicht verfügbar") : s; };
            const auto title = [&](const char* label, unsigned i, int y) {
                std::string clock = data.rates[i] ? std::to_string(data.rates[i] / 1000000) + " MHz" : "Nicht verfügbar";
                field(label, clock, 650, y);
            };
            field("Firmware", available(data.firmware), 69, 120);
            field("Atmosphère", available(data.atmosphere), 69, 184);
            field("Betriebsmodus", data.docked ? (*data.docked ? "TV-Modus" : "Handheld") : "Nicht verfügbar", 69, 248);
            field("microSD frei / gesamt", data.sd ? premium::storageSize((*data.sd)[1]) + " / " +
                  premium::storageSize((*data.sd)[0]) : "Nicht verfügbar", 69, 312);
            field("Spielkarte", cards[std::min(data.cardState, 3u)], 69, 376);
            field("Verbindung", connections[std::min(data.network, 3u)], 69, 440);
            field("Aktive Controller-Ports", data.controllers ? std::to_string(*data.controllers) : "Nicht verfügbar",
                  69, 504);
            title("CPU", 0, 120);
            title("GPU", 1, 184);
            title("RAM", 2, 248);
            constexpr const char* sensors[]{"SoC", "Platine", "Gehäuse (Tskin)"};
            for (unsigned i = 0; i < 3; ++i) {
                char temp[28]{};
                if (data.temperatures[i]) std::snprintf(temp, sizeof(temp), "%.1f °C", *data.temperatures[i]);
                field(sensors[i], data.temperatures[i] ? temp : "Nicht verfügbar", 650, 312 + i * 64);
            }
            field("Fehler im Logausschnitt", data.logAvailable ? std::to_string(data.errors.size()) : "Nicht verfügbar", 650, 504);
        } else {
            ui_.label("Fehler und Diagnoseprotokoll", 68, 123, 26, White, 1129);
            if (data.errors.empty())
                ui_.label(data.logAvailable ? "Keine Fehler im gelesenen Logausschnitt." : "Diagnoseprotokoll nicht verfügbar.",
                          68, 188, 22, Muted, 1100);
            const auto first = healthPage_ * 6;
            for (size_t i = first; i < std::min(first + 6, data.errors.size()); ++i) {
                const auto& error = data.errors[i];
                const int y = 171 + static_cast<int>(i - first) * 53;
                ui_.panel({66, y, 1129, 45});
                ui_.label(error.phase, 82, y + 10, 18, White, 751, Graphics::Content::Verbatim);
                char code[16]{};
                std::snprintf(code, sizeof(code), "0x%08X", error.result);
                ui_.label(code, 1014, y + 10, 18, Cyan, 164, Graphics::Content::Verbatim);
            }
            if (data.errors.size() > 6) command({926, 501, 271, 43}, "Nächste", 1, 3, HealthAction::Scroll);
        }
        if (!healthExport_.empty())
            ui_.label(healthExport_, 67, 545, 16, Muted, 853, Graphics::Content::Verbatim);
        command({67, 581, 271, 45}, "Neu einlesen", 2, 0, HealthAction::Refresh);
        command({357, 581, 394, 45}, healthShowLogs_ ? "Zur Übersicht" : "Fehler und Diagnoseprotokoll", 2, 1, HealthAction::Logs);
        command({771, 581, 425, 45}, "Diagnose exportieren", 2, 2, HealthAction::Export);
    }

    enum class RescueAction { Check, Theme, Backup };
    std::optional<expansion::rescue::Report> rescueReport_;
    bool rescueSaveSettings_ = false, rescueSaveTheme_ = false;

    void checkpointRescue() {
        if ((!rescueSaveSettings_ && !rescueSaveTheme_) || expansionTask_.busy()) return;
        const int theme = rescueSaveTheme_ ? static_cast<int>(themes_.active().id) : -1;
        const bool settings = rescueSaveSettings_;
        if (expansionTask_.start([theme, settings] {
            if (!expansion::backup::pending(nebulox::sd::Root))
                expansion::rescue::recordCheckpoint(theme, settings);
            return expansion::Task::Completion{};
        })) {
            rescueSaveSettings_ = false;
            rescueSaveTheme_ = false;
        }
    }

    void openRescueCenter() {
        if (expansionTask_.busy()) { notice("Anfrage läuft …"); return; }
        expansionPage_ = ExpansionPage::Rescue;
        show(Page::Expansion);
        rescueCommand(RescueAction::Check);
    }

    void rescueCommand(RescueAction action) {
        if (expansionTask_.busy()) return;
        switch (action) {
            case RescueAction::Check:
                rescueReport_.reset();
                if (!expansionTask_.start([this] {
                    auto report = expansion::rescue::inspect();
                    return [this, report] { rescueReport_ = report; };
                })) notice("Prüfung konnte nicht gestartet werden.");
                break;
            case RescueAction::Theme:
                if (rescueReport_ && !themes_.busy()) {
                    const int theme = rescueReport_->checkpoint.theme.value_or(0);
                    if (themes_.select(themes::Catalog[theme].id)) notice("Theme wird geladen …");
                }
                break;
            case RescueAction::Backup: openBackupCenter(); break;
        }
    }

    void expansionRescueView() {
        using FileState = expansion::rescue::FileState;
        viewTitle("Rescue Mode");
        ui_.panel({42, 84, 1186, 565});
        const auto command = [&](SDL_Rect box, const char* label, int row, int column, RescueAction action) {
            refButton(box, label, Action::ExpansionRescueCommand, row, column, -1, static_cast<int>(action));
        };
        ui_.wrappedLabel("Bei einem Startfehler kannst du NEBULØX am PC mit dem Offline-Rescue-Werkzeug prüfen und wiederherstellen.",
                         {68, 111, 1112, 65}, 22, White);
        if (!rescueReport_) {
            ui_.label(expansionTask_.busy() ? "Wird gelesen …" : "Nicht verfügbar", 68, 236, 26, White, 954);
            if (!expansionTask_.busy()) command({68, 585, 272, 45}, "Startdateien prüfen", 1, 0, RescueAction::Check);
            return;
        }
        constexpr const char* labels[]{"Native HOME", "HOME-Metadaten", "HOME-Assets", "uSystem"};
        for (size_t i = 0; i < rescueReport_->files.size(); ++i) {
            const auto state = rescueReport_->files[i];
            const char* value = "Abweichung erkannt";
            switch (state) {
                case FileState::Missing: value = "Fehlt"; break;
                case FileState::Invalid: break;
                case FileState::Recognized: value = "SHA256 stimmt überein"; break;
                case FileState::Structured: value = "Dateiformat erkannt · SHA256 am PC prüfen"; break;
            }
            infoLine(labels[i], value, 68, 185 + static_cast<int>(i) * 57, 1112);
        }
        ui_.label(rescueReport_->checkpoint.validSettings ? "Geprüfter Einstellungsstand vorhanden." :
                    "Kein geprüfter Einstellungsstand vorhanden.", 68, 443, 18, Muted, 1100);
        if (rescueReport_->interrupted)
            ui_.label(ui_.localized("Starts ohne ersten HOME-Frame") + " · " +
                      std::to_string(rescueReport_->interrupted), 68, 490, 18, Cyan, 1100);
        command({68, 585, 272, 45}, "Startdateien prüfen", 1, 0, RescueAction::Check);
        command({356, 585, 483, 45}, rescueReport_->checkpoint.theme ? "Letztes funktionierendes Theme" : "Blue Original",
                1, 1, RescueAction::Theme);
        command({857, 585, 338, 45}, "Backup Center", 1, 2, RescueAction::Backup);
    }

    expansion::Task expansionTask_;

    void expansionCollectionView() {
        viewTitle("Spielsammlungen");
        ui_.panel({42, 84, 390, 564});
        ui_.panel({448, 84, 780, 564});
        if (!collections_) {
            ui_.label("Sammlungen konnten nicht gelesen werden.", 482, 133, 26, White, 698);
            return;
        }
        const auto& lists = *collections_;
        const auto first = collectionPage_ * 6;
        const auto end = std::min(first + 6, lists.size());
        for (size_t i = first; i < end; ++i)
            expansionTextButton({56, 110 + static_cast<int>(i - first) * 60, 362, 50}, lists[i].name,
                Action::ExpansionCollectionSelect, 1 + static_cast<int>(i - first), 0, static_cast<int>(i), i == collection_);
        if (collectionPage_) refButton({56, 487, 171, 43}, "Vorherige", Action::ExpansionCollectionPage, 7, 0, -1, -1);
        if (end < lists.size()) refButton({246, 487, 172, 43}, "Nächste", Action::ExpansionCollectionPage, 7, 1, -1, 1);
        refButton({56, 580, 362, 50}, "Sammlung erstellen", Action::ExpansionCollectionCommand, 9, 0, -1,
                  static_cast<int>(CollectionAction::New));
        if (lists.empty()) {
            ui_.label("Noch keine Spielsammlungen.", 473, 128, 26, White, 705);
            return;
        }
        const auto& list = lists[collection_];
        const auto command = [&](SDL_Rect box, const char* label, int row, int col, CollectionAction action) {
            refButton(box, label, Action::ExpansionCollectionCommand, row, col, -1, static_cast<int>(action));
        };
        ui_.label(list.name, 471, 113, 34, White, 732, Graphics::Content::Verbatim);
        if (collectionDeleting_) {
            controlCount_ = 0;
            ui_.wrappedLabel("Diese Sammlung löschen? Die Spiele bleiben erhalten.", {471, 190, 733, 100}, 26, White);
            command({471, 310, 342, 50}, "Abbrechen", 3, 1, CollectionAction::Cancel);
            command({833, 310, 371, 50}, "Sammlung löschen", 3, 2, CollectionAction::Delete);
            return;
        }
        if (collectionTitle_) {
            const auto present = std::ranges::find(list.games, collectionTitle_) != list.games.end();
            command({471, 187, 718, 52}, present ? "Spiel aus Sammlung entfernen" : "Spiel zur Sammlung hinzufügen",
                    2, 1, CollectionAction::Add);
            return;
        }
        const auto start = collectionGamesPage_ * 5;
        const auto size = collectionPicker_ ? static_cast<size_t>(library_->count()) : list.games.size();
        const auto last = std::min(start + 5, size);
        if (!size) ui_.label(collectionPicker_ ? "Bibliothek nicht verfügbar" : "Diese Sammlung ist leer.",
                             471, 187, 22, Muted, 700);
        for (size_t i = start; i < last; ++i) {
            const int row = 2 + static_cast<int>(i - start);
            const auto id = collectionPicker_ ? library_->idAt(static_cast<int>(i)) : list.games[i];
            const auto index = library_->indexOf(id);
            const auto* title = index >= 0 ? library_->cached(index) : nullptr;
            const SDL_Rect card{471, 171 + static_cast<int>(i - start) * 55, 724, 50};
            const bool selected = i == collectionGame_;
            ui_.panel(card, focus(row, 1), selected);
            if (title && title->cover) ui_.roundedImage(title->cover, {card.x + 9, card.y + 5, 40, 40}, 6);
            ui_.label(title ? title->name : storage_center::hexId(id), card.x + 60, card.y + 10, 22, White,
                      card.w - 82, Graphics::Content::Verbatim);
            add(card, Action::ExpansionCollectionGame, row, 1, static_cast<int>(i));
        }
        if (collectionGamesPage_)
            refButton({471, 458, 171, 40}, "Vorherige", Action::ExpansionCollectionGamesPage, 7, 2, -1, -1);
        if (last < size)
            refButton({655, 458, 172, 40}, "Nächste", Action::ExpansionCollectionGamesPage, 7, 3, -1, 1);
        if (collectionPicker_) {
            command({471, 521, 342, 48}, "Abbrechen", 8, 1, CollectionAction::Cancel);
            if (size) command({833, 521, 362, 48}, "Spiel zur Sammlung hinzufügen", 8, 2, CollectionAction::Add);
            return;
        }
        command({471, 514, 219, 43}, "Spiel hinzufügen", 8, 1, CollectionAction::Pick);
        command({702, 514, 226, 43}, "Umbenennen", 8, 2, CollectionAction::Rename);
        command({940, 514, 255, 43}, "Sammlung löschen", 8, 3, CollectionAction::AskDelete);
        if (list.games.empty() || collectionGame_ >= list.games.size()) return;
        if (library_->indexOf(list.games[collectionGame_]) >= 0)
            command({471, 577, 135, 43}, "Öffnen", 9, 1, CollectionAction::Open);
        command({617, 577, 230, 43}, "Spiel entfernen", 9, 2, CollectionAction::Remove);
        command({862, 577, 50, 43}, "↑", 9, 3, CollectionAction::Up);
        command({922, 577, 50, 43}, "↓", 9, 4, CollectionAction::Down);
        command({985, 577, 210, 43}, "Nach Title-ID", 9, 5, CollectionAction::Sort);
    }

    void collectionCommand(CollectionAction action) {
        if (!collections_) return;
        if (action == CollectionAction::Cancel) {
            const bool deleting = collectionDeleting_;
            collectionPicker_ = collectionDeleting_ = false;
            controlCount_ = 0;
            row_ = 8;
            column_ = deleting ? 3 : 1;
            collectionGame_ = collectionGamesPage_ = 0;
            prepareCollectionCovers();
            return;
        }
        if (action != CollectionAction::New && collection_ >= collections_->size()) return;
        if (action == CollectionAction::Pick || action == CollectionAction::AskDelete) {
            collectionPicker_ = action == CollectionAction::Pick;
            collectionDeleting_ = !collectionPicker_;
            collectionGame_ = collectionGamesPage_ = 0;
            prepareCollectionCovers();
            if (collectionDeleting_) {
                navigation_.blockHeld();
                controlCount_ = 0;
            }
            row_ = collectionDeleting_ ? 3 : 2;
            column_ = 1;
            return;
        }
        auto next = *collections_;
        auto newIndex = collection_;
        if (action == CollectionAction::New || action == CollectionAction::Rename) {
            const auto label = action == CollectionAction::New ? "Sammlung erstellen" : "Umbenennen";
            auto name = expansionKeyboard(label, action == CollectionAction::New ? "" : next[collection_].name);
            if (!name) return;
            if (action == CollectionAction::New) {
                newIndex = next.size();
                next.push_back({std::move(*name), {}});
            } else next[collection_].name = std::move(*name);
        } else if (action == CollectionAction::Delete) {
            if (!collectionDeleting_) return;
            next.erase(next.begin() + collection_);
            newIndex = next.empty() ? 0 : std::min(collection_, next.size() - 1);
        } else {
            auto& games = next[collection_].games;
            if (action == CollectionAction::Add) {
                const auto id = collectionTitle_ ? collectionTitle_ :
                    collectionPicker_ ? library_->idAt(static_cast<int>(collectionGame_)) : 0;
                if (!id) return;
                const auto found = std::ranges::find(games, id);
                if (found == games.end()) games.push_back(id);
                else if (collectionTitle_) games.erase(found);
                else { notice("Spiel ist bereits in der Sammlung."); return; }
            } else {
                if (collectionGame_ >= games.size()) return;
                const auto position = games.begin() + collectionGame_;
                if (action == CollectionAction::Open) {
                    const int index = library_->indexOf(*position);
                    if (index < 0) return;
                    show(Page::Detail);
                    selected_ = index;
                    openManagement(Section::Overview);
                    return;
                }
                if (action == CollectionAction::Remove) games.erase(position);
                if (action == CollectionAction::Up && position != games.begin()) {
                    std::iter_swap(position, position - 1);
                    --collectionGame_;
                }
                if (action == CollectionAction::Down && position + 1 != games.end()) {
                    std::iter_swap(position, position + 1);
                    ++collectionGame_;
                }
                if (action == CollectionAction::Sort) std::ranges::sort(games);
            }
        }
        if (!nebulox::sd::ensureDirectory(nebulox::sd::Central.config) ||
            !expansion::saveCollections(nebulox::sd::Collections, next)) {
            notice("Sammlungen konnten nicht gespeichert werden.");
            return;
        }
        collections_ = std::move(next);
        collection_ = newIndex;
        collectionPage_ = newIndex / 6;
        if (collectionPicker_ || action == CollectionAction::Delete) collectionGame_ = 0;
        if (!collections_->empty()) {
            const auto& games = (*collections_)[collection_].games;
            collectionGame_ = games.empty() ? 0 : std::min(collectionGame_, games.size() - 1);
        }
        collectionGamesPage_ = collectionGame_ / 5;
        collectionPicker_ = collectionDeleting_ = false;
        prepareCollectionCovers();
    }
