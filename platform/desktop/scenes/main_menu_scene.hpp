#pragma once
#include <string>
#include <vector>

#include "scenes/scene.hpp"
#include "ui/button.hpp"

namespace linie2 {

class MainMenuScene : public Scene {
public:
    void enter(Application&) override;
    void handle_event(Application&, const SDL_Event&) override;
    void update(Application&, float dt) override;
    void render(Application&, Renderer&) override;

private:
    std::vector<Button> buttons_;
    std::vector<Button> left_buttons_;
    int player_count_{2};
    int ai_count_{1};
    int ai_difficulty_{1};   // 0 Easy, 1 Normal, 2 Hard, 3 Expert
    bool shuffled_layout_{false};
    int ai_min_think_{4};    // tenths of a second, 1..20
    int ai_max_think_{12};   // tenths of a second, must be >= min
    int color_preset_{0};    // 0..5 — color order permutation
    int theme_idx_{0};       // 0..kThemeCount-1
    int game_mode_{0};       // index into kModeNames: 0=Classic, 1=Economy, 2=First-Class
    float anim_t_{0.0f};
    float demo_t_{0.0f};
    float ticker_x_{0.0f};
    float ticker_w_{0.0f};  // lazily measured

    // Mode-description marquee: when the description is wider than the
    // settings panel it scrolls station-announcement style. t is the phase
    // clock (reset on mode change), w the lazily measured text width.
    float mode_desc_t_{0.0f};
    float mode_desc_w_{0.0f};

    // Layout coordinates shared between rebuild_buttons_ and render()
    float layout_lp_w_{0};  // left panel width
    float layout_px_{0};    // button panel left edge
    float layout_pw_{0};    // button panel width
    float layout_cy0_{0};   // y of first button
    float layout_mode_desc_y_{0};  // y of the mode-description strip

    // Section divider Y positions saved during rebuild
    struct SectionMark { float y; std::string label; };
    std::vector<SectionMark> section_marks_;

    void rebuild_buttons_(Application&);
};

}  // namespace linie2
