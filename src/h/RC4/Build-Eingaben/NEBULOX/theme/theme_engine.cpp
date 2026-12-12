#include "sd_paths.hpp"
#include "theme_engine.hpp"
#include "graphics.hpp"
#include "theme_asset_checks.hpp"
#include "character_asset_checks.hpp"
#include "pyro_asset_checks.hpp"
#include "theme_store.hpp"

#include <SDL_image.h>
#include <cstdio>
#include <sys/stat.h>
#include <vector>
#include <zlib.h>

namespace themes {
namespace {
constexpr char PreviewPath[] = "romfs:/themes/previews.jpg";
constexpr int BackgroundWidth = 960;
constexpr int BackgroundHeight = 540;

SDL_Surface* loadImage(const char* path, std::uint32_t checksum, int width, int height) {
    std::unique_ptr<FILE, decltype(&std::fclose)> file(std::fopen(path, "rb"), std::fclose);
    if (!file || std::fseek(file.get(), 0, SEEK_END) != 0) return nullptr;
    const long length = std::ftell(file.get());
    if (length <= 0 || length > 384 * 1024 || std::fseek(file.get(), 0, SEEK_SET) != 0) return nullptr;
    std::vector<Uint8> jpg(static_cast<size_t>(length));
    if (std::fread(jpg.data(), 1, jpg.size(), file.get()) != jpg.size() ||
        crc32(0, jpg.data(), static_cast<unsigned>(jpg.size())) != checksum) return nullptr;
    auto* stream = SDL_RWFromConstMem(jpg.data(), static_cast<int>(jpg.size()));
    if (!stream) return nullptr;
    auto* image = IMG_Load_RW(stream, 1);
    if (image && (image->w != width || image->h != height)) {
        SDL_FreeSurface(image);
        image = nullptr;
    }
    return image;
}

std::uint32_t checksum(Id id) {
    switch (id) {
        case Id::Eclipse: return art::eclipse;
        case Id::Aurora: return art::aurora;
        case Id::Crimson: return art::crimson;
        case Id::Galaxy: return art::galaxy;
        case Id::NoxiPixel: return art::noxi_pixel;
        case Id::Noxi3D: return art::noxi_3d;
        case Id::Vyra: return art::vyra_magic;
        case Id::Kobalt: return art::kobalt_cyber;
        case Id::Lumi: return art::lumi_fantasy;
        case Id::Pyro: return pyro_assets::wallpaperCrc;
        default: return 0;
    }
}
} // namespace

Engine::~Engine() { join(); }

bool Engine::start(Job job, Id id) {
    if (job_ != Job::Idle) return false;
    done_.store(false, std::memory_order_relaxed);
    requested_ = id;
    success_ = false;
    job_ = job;
    const auto created = threadCreate(&thread_, execute, this, nullptr, 0x20000, 0x2C, -2);
    if (R_SUCCEEDED(created)) {
        if (R_SUCCEEDED(threadStart(&thread_))) return true;
        threadClose(&thread_);
    }
    job_ = Job::Idle;
    return false;
}

void Engine::join() {
    if (job_ == Job::Idle) return;
    threadWaitForExit(&thread_);
    threadClose(&thread_);
    job_ = Job::Idle;
}

void Engine::restore() { start(Job::Restore, Id::Blue); }

bool Engine::select(Id id) { return start(Job::Switch, id); }

void Engine::preparePreviews() {
    if (!previewAttempted_ && job_ == Job::Idle)
        previewAttempted_ = start(Job::Previews, Id::Blue);
}

void Engine::prepareCharacterPreviews() {
    characterPreviewsWanted_ = true;
    if (!characterPreviewAttempted_ && job_ == Job::Idle)
        characterPreviewAttempted_ = start(Job::CharacterPreviews, Id::Blue);
}

void Engine::releaseCharacterPreviews() {
    characterPreviewsWanted_ = false;
    characterPreviewAttempted_ = false;
    characterPreviews_.reset();
    pyroPreview_.reset();
}

void Engine::execute(void* context) {
    auto& engine = *static_cast<Engine*>(context);
    if (engine.job_ == Job::Save) {
        const auto& paths = nebulox::sd::layout();
        engine.success_ = nebulox::sd::ensureDirectory(paths.config) && writeChoice(paths.theme, engine.requested_);
    } else if (engine.job_ == Job::Previews) {
        engine.staging_.reset(loadImage(PreviewPath, art::previews, 144 * Catalog.size(), 81));
    } else if (engine.job_ == Job::CharacterPreviews) {
        // The five legacy thumbnails and their atlas remain byte-identical.
        constexpr int rows = 2;
        engine.staging_.reset(loadImage("romfs:/themes/character_previews.jpg", art::character_previews,
            CharacterAtlasColumns * CharacterThumbWidth, rows * CharacterThumbHeight));
        engine.stagingPyroPreview_.reset(loadImage(pyro_assets::Preview, pyro_assets::previewCrc,
            CharacterThumbWidth, CharacterThumbHeight));
    } else {
        bool invalid = false;
        if (engine.job_ == Job::Restore) {
            const auto saved = readChoice(nebulox::sd::layout().theme);
            engine.requested_ = saved.id;
            invalid = saved.invalid;
        }
        const auto& theme = get(engine.requested_);
        if (!theme.original()) {
            engine.staging_.reset(loadImage(theme.background, checksum(theme.id),
                                            theme.character() ? 1280 : BackgroundWidth,
                                            theme.character() ? 720 : BackgroundHeight));
            if (engine.staging_) engine.stagingBlur_.reset(makeGlassBackdrop(engine.staging_.get()));
        }
        engine.success_ = !invalid && (theme.original() || (engine.staging_ && engine.stagingBlur_));
    }
    engine.done_.store(true, std::memory_order_release);
}

Engine::Result Engine::poll(Graphics& graphics) {
    if (job_ == Job::Idle || !done_.load(std::memory_order_acquire)) return Result::None;
    const auto completed = job_;
    join();
    if (completed == Job::Save) return success_ ? Result::None : Result::SaveFailed;
    if (completed == Job::Previews) {
        if (staging_) previews_.reset(SDL_CreateTextureFromSurface(renderer_, staging_.get()));
        staging_.reset();
        return Result::None;
    }

    if (completed == Job::CharacterPreviews) {
        if (characterPreviewsWanted_) {
            if (staging_) characterPreviews_.reset(SDL_CreateTextureFromSurface(renderer_, staging_.get()));
            if (stagingPyroPreview_) pyroPreview_.reset(SDL_CreateTextureFromSurface(renderer_, stagingPyroPreview_.get()));
            characterPreviewAttempted_ = true;
        }
        staging_.reset();
        stagingPyroPreview_.reset();
        return Result::None;
    }

    Texture image(nullptr, SDL_DestroyTexture);
    Texture blur(nullptr, SDL_DestroyTexture);
    if (staging_ && stagingBlur_) {
        image.reset(SDL_CreateTextureFromSurface(renderer_, staging_.get()));
        blur.reset(SDL_CreateTextureFromSurface(renderer_, stagingBlur_.get()));
        if (blur) SDL_SetTextureBlendMode(blur.get(), SDL_BLENDMODE_BLEND);
    }
    staging_.reset();
    stagingBlur_.reset();
    const auto& target = get(requested_);
    const bool ready = success_ && (target.original() || (image && blur)) && graphics.setTheme(target);
    if (!ready) graphics.setTheme(get(Id::Blue));
    active_ = ready ? target.id : Id::Blue;
    image_ = ready ? std::move(image) : Texture(nullptr, SDL_DestroyTexture);
    backdrop_ = ready ? std::move(blur) : Texture(nullptr, SDL_DestroyTexture);
    if ((completed == Job::Switch || !ready) && !start(Job::Save, active_) && ready)
        return Result::SaveFailed;
    return ready ? Result::Applied : Result::Fallback;
}

} // namespace themes
