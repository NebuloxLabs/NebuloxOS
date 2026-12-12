#pragma once

#include "theme_model.hpp"

#include <SDL.h>
#include <atomic>
#include <memory>
#include <switch.h>

class Graphics;

namespace themes {

class Engine {
public:
    enum class Result { None, Applied, Fallback, SaveFailed };

    explicit Engine(SDL_Renderer* renderer) : renderer_(renderer) {}
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    void restore();
    bool select(Id id);
    void preparePreviews();
    void prepareCharacterPreviews();
    void releaseCharacterPreviews();
    Result poll(Graphics& graphics);
    bool readyToSelect() const { return job_ == Job::Idle; }
    bool busy() const { return job_ == Job::Restore || job_ == Job::Switch || job_ == Job::Save; }
    const Spec& active() const { return get(active_); }
    SDL_Texture* image() const { return image_.get(); }
    SDL_Texture* backdrop() const { return backdrop_.get(); }
    SDL_Texture* previews() const { return previews_.get(); }
    SDL_Texture* characterPreviews() const { return characterPreviews_.get(); }
    SDL_Texture* pyroPreview() const { return pyroPreview_.get(); }

private:
    enum class Job { Idle, Restore, Switch, Save, Previews, CharacterPreviews };
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;
    using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;

    bool start(Job job, Id id);
    void join();
    static void execute(void* context);
    SDL_Renderer* renderer_;
    Thread thread_{};
    std::atomic<bool> done_{false};
    Job job_ = Job::Idle;
    Id active_ = Id::Blue;
    Id requested_ = Id::Blue;
    bool success_ = false;
    bool previewAttempted_ = false;
    bool characterPreviewsWanted_ = false;
    bool characterPreviewAttempted_ = false;
    Surface staging_{nullptr, SDL_FreeSurface};
    Surface stagingBlur_{nullptr, SDL_FreeSurface};
    Surface stagingPyroPreview_{nullptr, SDL_FreeSurface};
    Texture image_{nullptr, SDL_DestroyTexture};
    Texture backdrop_{nullptr, SDL_DestroyTexture};
    Texture previews_{nullptr, SDL_DestroyTexture};
    Texture characterPreviews_{nullptr, SDL_DestroyTexture};
    Texture pyroPreview_{nullptr, SDL_DestroyTexture};
};

} // namespace themes
