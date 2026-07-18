#pragma once
#include <optional>
#include <unordered_map>

#include "core/game.hpp"
#include "render/renderer.hpp"

namespace linie2 {

enum class ViewMode { TopDown, Iso };

struct BoardLayout {
    // ── Board ────────────────────────────────────────────────────────────────
    SDL_FRect board_rect{};
    float cell_size{0};

    // ── Right panel (all player info) ────────────────────────────────────────
    SDL_FRect right_panel{};          // entire right strip

    // Active player card (top of right panel)
    SDL_FRect active_card_rect{};
    SDL_FRect active_hand_rect{};     // tile row within active card
    float     active_tile_size{0};

    // Other players (compact rows below active card)
    float     other_player_row_h{0};
    float     small_tile_size{0};

    // Game-info bar (bottom of right panel)
    SDL_FRect info_bar_rect{};

    // Mode-specific sidebar panels (market / contract pool) must end above
    // this y — the controls strip below it is drawn in every mode.
    float sidebar_panel_bottom{0};

    // ── Legacy aliases (kept so callers that haven't been updated still compile)
    SDL_FRect hand_rect{};            // = active_hand_rect
    SDL_FRect hud_rect{};             // = active_card_rect
    float     hand_tile_size{0};      // = active_tile_size
    int       hand_columns{5};
};

// num_players is used to distribute vertical space for other-player rows.
// mode_panel_reserve is extra vertical space reserved above the controls
// strip for a mode-specific panel (Economy market / First Class contracts).
BoardLayout compute_layout(int screen_w, int screen_h, int num_players = 6,
                           float mode_panel_reserve = 0.0f);

// View-mode-aware board hit-test.
std::optional<Coord> screen_to_coord(const BoardLayout& L, ViewMode mode,
                                     float lerp_t, float px, float py);

int      screen_to_hand_index(const BoardLayout& L, const Game& game, float px, float py);
SDL_FRect hand_slot_rect(const BoardLayout& L, int i);

// Hit-test rect for the End Turn button. Returns {0,0,0,0} if the button is
// not currently shown (e.g. driving phase, or no staging activity yet). The
// renderer and the input handler both consult this.
SDL_FRect end_turn_button_rect(const BoardLayout& L, const Game& g);

SDL_FPoint cell_center_screen(const BoardLayout& L, ViewMode mode, float lerp_t, Coord c);

// Per-cell placement / hover animation state.
struct AnimState {
    std::unordered_map<int, float> place_anim;
    float hover_phase{0.0f};
    // Hand-deal animation: raw timer 0..1 ticking up after start_hand_deal().
    // Per-slot stagger is computed in deal_progress(slot).
    float hand_deal_t{1.0f};
    void  tick(float dt);
    void  on_place(Coord c);
    float get_place(Coord c) const;
    void  start_hand_deal() { hand_deal_t = 0.0f; }
    float deal_progress(int slot_idx) const;  // returns 0..1 per-slot eased progress
};

struct DrawParams {
    ViewMode mode{ViewMode::TopDown};
    float view_lerp_t{0.0f};
    int   selected_hand{-1};
    int   selected_rotation{0};
    bool  exchange_mode{false};
    std::optional<Coord> hover;
    const AnimState* anim{nullptr};

    std::optional<Coord> stop_flash_coord;
    float stop_flash_t{0.0f};

    int   route_trace_player{-1};
    float route_trace_t{1.0f};

    bool dev_mode{false};

    // Economy mode market panel
    int  market_selected_slot{-1};   // highlighted market slot (-1 = none)
    bool market_sell_mode{false};     // sell mode: next hand click sells

    // First Class mode contract pool — index of currently hovered slot (-1 none)
    int  contract_pool_hover{-1};

    // Tile rotation animation (selected hand tile only): 0..1 progress, with
    // selected_rotation_from being the rotation we eased FROM. When t >= 1 no
    // animation is applied. Allows R / mousewheel to feel like a flick rather
    // than a snap.
    int   selected_rotation_from{0};
    float selected_rotation_anim_t{1.0f};

    // True if the mouse is currently over the End Turn button — renderer uses
    // this to lift / brighten it.
    bool  end_turn_button_hover{false};

    // Per-player fractional drive position (length = num players). Allows the
    // renderer to smoothly interpolate the streetcar between waypoints rather
    // than snapping to whole cells. nullptr means "use Player.streetcar coord".
    const std::vector<float>* visual_drive_t{nullptr};
};

void draw_board_and_hud(Renderer& r, const BoardLayout& L, const Game& game,
                        const DrawParams& p);

}  // namespace linie2
