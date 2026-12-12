#pragma once

#include <SDL.h>
#include <array>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <switch.h>

inline constexpr int CoverCacheSize = 12;

struct Title {
    u64 id = 0;
    std::string name;
    std::string publisher;
    std::string version;
    SDL_Texture* cover = nullptr;
    bool localProfileSelection = false;
    SDL_Color ambient{24, 102, 137, 255};
};

enum class GameCardState { Unknown, Absent, Unreadable, Ready };

struct GameCardSnapshot {
    GameCardState state = GameCardState::Unknown;
    Result result = 0;
    std::vector<u64> titles;

    bool operator==(const GameCardSnapshot&) const = default;
};

GameCardSnapshot readGameCard();

class Library {
public:
    explicit Library(SDL_Renderer* renderer, std::optional<GameCardSnapshot> card = {});
    ~Library();

    Library(const Library&) = delete;
    Library& operator=(const Library&) = delete;

    int count() const;
    Result error() const;
    void updateVisible(int center, int selected);
    void updateVisible(std::span<const int> selection);
    const Title* cached(int index) const;
    u64 idAt(int index) const;
    int indexOf(u64 id) const;
    bool sameTitles(const Library& other) const { return ids_ == other.ids_ && cardOnly_ == other.cardOnly_; }
    bool requiresGameCard(u64 title) const;
    void rememberGameCard(const GameCardSnapshot& card);
    const GameCardSnapshot& gameCard() const { return gameCard_; }

private:
    struct Slot {
        int index = -1;
        unsigned used = 0;
        Title title;
    };

    SDL_Renderer* renderer_;
    Result result_;
    bool serviceOpen_;
    std::vector<u64> ids_;
    std::vector<u64> knownCards_;
    std::vector<u64> cardOnly_;
    GameCardSnapshot gameCard_;
    std::array<Slot, CoverCacheSize> slots_;
    unsigned frame_ = 0;
    NsApplicationControlData buffer_{};

    void load(Slot& slot, int index);
};
