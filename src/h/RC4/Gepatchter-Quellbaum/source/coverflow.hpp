#pragma once

#include "cover_shape.hpp"
#include "cover_case.hpp"
#include "polish_motion.hpp"
#include "detail_motion.hpp"
#include "library.hpp"
#include "theme_model.hpp"

#include <array>
#include <optional>

struct CoverHit {
    int index;
    flow::Quad face;
};

struct CoverHits {
    std::array<CoverHit, 2 * flow::VisibleRadius + 1> items{};
    size_t count = 0;
};

class Coverflow {
public:
    explicit Coverflow(SDL_Renderer* renderer);

    void setTheme(const themes::Spec& value) { theme_ = &value; }
    SDL_Rect stage() const;
    bool reduced() const { return budget_.reduced(); }
    void setStyle(bool reflections, int rounding, int shadows, int pace);
    void setHomeProfile(float scale, float reflections) { homeScale_ = scale; homeReflections_ = reflections; }
    float touchPosition() const { return homeSlide_.position(); }
    void placeFromTouch(float position, float velocity, int count);
    void update(Library& library, int selected, float seconds, std::optional<float> touch = std::nullopt);
    void background(const Title* selected, float seconds);
    CoverHits draw(const Library& library, bool focused, int selected, polish::Light sweep, float strength) const;
    void drawDetail(const Library& library, int selected, const flow::DetailPose& detail,
                    polish::Light sweep = {}, float strength = 0) const;

private:
    SDL_Renderer* renderer_;
    flow::FrameBudget budget_;
    float position_ = 0;
    home_case::Slide homeSlide_;
    bool reflections_ = true;
    int rounding_ = 12;
    float shadows_ = 1;
    float pace_ = 1;
    float homeScale_ = 1, homeReflections_ = 1;

    const themes::Spec* theme_ = &themes::Catalog.front();
    flow::CasePose pose(float offset, float lift = 0, float dock = 0, float slide = 0) const;
    std::array<float, 3> ambient_{24, 102, 137};

    flow::Quad drawCase(const flow::CasePose& pose, const Title* title, float sharpness,
                  float opacity, polish::Light sweep, float strength, float floor = 1) const;
    void shade(float x, float y, float width, float height, SDL_Color color) const;
};
