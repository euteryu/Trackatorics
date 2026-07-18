#pragma once
// Game-state views for the DS port: zoomable board + touchable hand sidebar
// on the bottom screen, minimap + text HUD on the top screen.
#include <nds.h>

#include <string>

#include "ai/heuristic_ai.hpp"
#include "core/game.hpp"

namespace dsv {

// Bottom-screen layout: board viewport on the left, hand sidebar on the right.
inline constexpr int kBoardViewW = 184;   // pixels; sidebar starts here
inline constexpr int kCellZoom   = 20;    // zoomed-in cell size
inline constexpr int kCellOver   = 13;    // fit-all overview cell size

struct View {
    bool overview{false};
    bool pan_mode{false};              // grab tool: touch-drag pans, taps don't place
    int scroll_x{0}, scroll_y{0};      // zoomed-mode scroll, pixels
    int sel_hand{0};                   // selected hand slot
    int rot{0};                        // rotation applied on placement, 0..3
    linie2::Coord cursor{-1, -1};      // last tapped board cell
    // Dev tools (FAST/LENS corner tabs; toggled by touch or Y for FAST).
    bool fast_ai{false};               // collapse AI pacing + skip AI die tumble
    bool ai_lens{false};               // AI heatmap hint on human laying turns
};

// Sidebar buttons stacked under the hand.
enum class SideButton { None, Tool, Action };

int cell_px(const View& v);
void clamp_scroll(View& v);
// Center the zoomed viewport on a board cell.
void scroll_to(View& v, linie2::Coord c);

// Screen pixel → board cell; returns false if outside the board viewport.
bool touch_to_cell(const View& v, int px, int py, linie2::Coord& out);
// Screen pixel → hand slot index (0..4), or -1.
int touch_to_hand_slot(int px, int py);
// Screen pixel → sidebar button (Tool = grab/place toggle, Action = end/roll).
SideButton touch_to_sidebar_button(int px, int py);
// Screen pixel → dev tab: 0 = FAST, 1 = LENS, -1 = none. Tabs sit in the
// board viewport's bottom-left corner; test this BEFORE touch_to_cell.
int touch_to_dev_tab(int px, int py);

// Full bottom-screen redraw (board + sidebar) from game state.
void draw_bottom(const linie2::Game& g, const View& v);

// Tumbling-die overlay, drawn over the board after draw_bottom. `t` is the
// animation frame: while tumbling it bounces; once settled (caller shows the
// real result) it gets a pulsing gold ring.
void draw_die_overlay(const View& v, linie2::DieFace face, int t, bool settled);

// AI-lens heatmap over the board (call between draw_bottom and overlays):
// amber stipple per candidate cell (denser rank = hotter), rank digits on the
// top 5, green outline on the chosen move. `ins` is explain_ai_moves output
// (best-first); caller owns caching/recompute.
void draw_ai_lens(const View& v, const linie2::AIMoveInsight* ins, int n);

// Top-screen minimap (8bpp canvas; flushes itself) + console HUD text.
void draw_minimap(const linie2::Game& g, const View& v);
void draw_hud(const linie2::Game& g, const View& v, const std::string& status);

// One-time: init sub palette and the terminal line-number lookup.
void init_views(const linie2::Game& g);

// Shared player color (16bpp, for the bottom screen) — also used by the
// menu overlays (game-over standings).
u16 player_color16(int color_idx);

}  // namespace dsv
