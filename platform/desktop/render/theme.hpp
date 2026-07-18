#pragma once
#include <algorithm>
#include <SDL3/SDL.h>

namespace linie2 {

struct Theme {
    const char* name{"Midnight"};

    // Board / tile
    SDL_Color bg            = {11, 15, 20, 255};
    SDL_Color board_bg      = {40, 52, 64, 255};
    SDL_Color grid_line     = {55, 68, 84, 255};
    SDL_Color tile_bg       = {220, 214, 198, 255};
    SDL_Color tile_edge     = {180, 174, 158, 255};
    SDL_Color track         = {44, 52, 62, 255};
    SDL_Color track_outline = {28, 32, 38, 255};
    SDL_Color stop_sign     = {220, 60, 60, 255};
    SDL_Color building_bg   = {40, 96, 64, 255};
    SDL_Color building_fg   = {200, 240, 200, 255};
    SDL_Color terminal_bg   = {120, 130, 150, 255};
    SDL_Color terminal_fg   = {240, 240, 240, 255};

    // Right panel system
    SDL_Color panel_bg      = {14, 19, 28, 255};
    SDL_Color panel_border  = {38, 52, 74, 255};
    SDL_Color panel_row_bg  = {18, 24, 36, 255};
    SDL_Color panel_row_alt = {15, 20, 32, 255};
    SDL_Color panel_sep     = {35, 48, 72, 255};

    // Selection / hover
    SDL_Color hand_selected = {245, 200, 80, 255};
    SDL_Color hover         = {245, 200, 80, 90};

    // Text
    SDL_Color hud_text      = {228, 232, 242, 255};   // primary
    SDL_Color hud_dim       = {108, 122, 148, 255};   // secondary
    SDL_Color text_accent   = {96, 178, 242, 255};    // accent / link

    // Legacy aliases (tile_renderer / button.cpp still reference these)
    SDL_Color hand_bg       = {14, 19, 28, 255};
    SDL_Color hand_border   = {38, 52, 74, 255};

    // Player colours
    SDL_Color player_colors[6] = {
        {220, 70,  70,  255},   // Red
        {70,  130, 230, 255},   // Blue
        {80,  200, 110, 255},   // Green
        {230, 200, 70,  255},   // Yellow
        {180, 90,  200, 255},   // Purple
        {70,  200, 200, 255},   // Cyan
    };
};

// ── Theme presets ─────────────────────────────────────────────────────────────

namespace detail {

inline Theme make_midnight() {
    Theme t{};
    t.name = "Midnight";
    // All default values are already "Midnight" — nothing to override.
    return t;
}

inline Theme make_steel() {
    Theme t      = make_midnight();
    t.name       = "Steel";
    t.bg         = {8, 10, 16, 255};
    t.board_bg   = {26, 32, 44, 255};
    t.grid_line  = {40, 50, 68, 255};
    t.panel_bg   = {10, 14, 22, 255};
    t.panel_border = {48, 68, 108, 255};
    t.panel_row_bg = {14, 20, 32, 255};
    t.panel_row_alt = {12, 17, 28, 255};
    t.panel_sep  = {42, 62, 100, 255};
    t.hand_bg    = t.panel_bg;
    t.hand_border = t.panel_border;
    t.text_accent = {64, 196, 255, 255};
    return t;
}

inline Theme make_amber() {
    Theme t{};
    t.name          = "Amber";
    t.bg            = {18, 13, 8, 255};
    t.board_bg      = {58, 48, 28, 255};
    t.grid_line     = {76, 62, 38, 255};
    t.tile_bg       = {242, 232, 202, 255};
    t.tile_edge     = {198, 186, 152, 255};
    t.track         = {50, 36, 18, 255};
    t.track_outline = {28, 20, 10, 255};
    t.stop_sign     = {200, 55, 36, 255};
    t.building_bg   = {44, 84, 36, 255};
    t.building_fg   = {208, 240, 188, 255};
    t.terminal_bg   = {126, 112, 82, 255};
    t.terminal_fg   = {252, 244, 218, 255};
    t.panel_bg      = {22, 16, 8, 255};
    t.panel_border  = {112, 86, 40, 255};
    t.panel_row_bg  = {30, 22, 10, 255};
    t.panel_row_alt = {26, 18, 8, 255};
    t.panel_sep     = {90, 66, 28, 255};
    t.hand_selected = {255, 196, 48, 255};
    t.hover         = {255, 196, 48, 90};
    t.hud_text      = {242, 226, 186, 255};
    t.hud_dim       = {158, 136, 90, 255};
    t.text_accent   = {222, 168, 48, 255};
    t.hand_bg       = t.panel_bg;
    t.hand_border   = t.panel_border;
    t.player_colors[0] = {218, 72, 52, 255};
    t.player_colors[1] = {72, 132, 220, 255};
    t.player_colors[2] = {88, 188, 96, 255};
    t.player_colors[3] = {228, 188, 52, 255};
    t.player_colors[4] = {178, 96, 208, 255};
    t.player_colors[5] = {64, 196, 188, 255};
    return t;
}

inline Theme make_contrast() {
    Theme t{};
    t.name          = "Contrast";
    t.bg            = {236, 240, 248, 255};
    t.board_bg      = {196, 208, 220, 255};
    t.grid_line     = {166, 180, 196, 255};
    t.tile_bg       = {255, 253, 246, 255};
    t.tile_edge     = {186, 180, 164, 255};
    t.track         = {26, 30, 42, 255};
    t.track_outline = {14, 16, 22, 255};
    t.stop_sign     = {196, 36, 36, 255};
    t.building_bg   = {28, 96, 46, 255};
    t.building_fg   = {188, 240, 174, 255};
    t.terminal_bg   = {96, 108, 136, 255};
    t.terminal_fg   = {218, 220, 238, 255};
    t.panel_bg      = {224, 230, 242, 255};
    t.panel_border  = {156, 170, 194, 255};
    t.panel_row_bg  = {214, 222, 236, 255};
    t.panel_row_alt = {206, 214, 228, 255};
    t.panel_sep     = {176, 188, 208, 255};
    t.hand_selected = {218, 156, 24, 255};
    t.hover         = {218, 156, 24, 90};
    t.hud_text      = {18, 22, 34, 255};
    t.hud_dim       = {84, 96, 116, 255};
    t.text_accent   = {26, 76, 190, 255};
    t.hand_bg       = t.panel_bg;
    t.hand_border   = t.panel_border;
    t.player_colors[0] = {196, 44, 44, 255};
    t.player_colors[1] = {44, 96, 218, 255};
    t.player_colors[2] = {44, 164, 72, 255};
    t.player_colors[3] = {196, 164, 32, 255};
    t.player_colors[4] = {156, 64, 188, 255};
    t.player_colors[5] = {36, 172, 172, 255};
    return t;
}

}  // namespace detail

static constexpr int kThemeCount = 4;
static constexpr const char* kThemeNames[kThemeCount] = {
    "Midnight", "Steel", "Amber", "Contrast"
};

inline int& _theme_idx_ref() {
    static int idx = 0;
    return idx;
}

inline const Theme& theme() {
    static const Theme kThemes[kThemeCount] = {
        detail::make_midnight(),
        detail::make_steel(),
        detail::make_amber(),
        detail::make_contrast(),
    };
    return kThemes[std::clamp(_theme_idx_ref(), 0, kThemeCount - 1)];
}

inline void set_theme(int idx) {
    _theme_idx_ref() = std::clamp(idx, 0, kThemeCount - 1);
}
inline int get_theme_idx() { return _theme_idx_ref(); }

}  // namespace linie2
