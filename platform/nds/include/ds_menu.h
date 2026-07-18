#pragma once
// Front-end screens for the DS port: main-menu game setup, pause overlay,
// and game-over overlay. All draw to the bottom (touch) screen except the
// menu's branding, which uses the top-screen console.
#include "core/game.hpp"

namespace dsm {

struct Setup {
    int players{2};     // 2..4
    int ai{1};          // 0..players (the first `ai` seats are AI)
    int difficulty{1};  // 0..3  Easy/Normal/Hard/Expert
    int mode{0};        // 0 Classic, 1 Economy (placeholder — not launchable)
};

const char* diff_name(int d);
const char* mode_name(int m);
bool mode_playable(int m);                       // Economy is not yet on DS
void build_config(const Setup& s, linie2::GameConfig& cfg);

// ── Main menu ───────────────────────────────────────────────────────────
enum { ROW_PLAYERS = 0, ROW_AI, ROW_DIFF, ROW_MODE, ROW_START, ROW_COUNT };
void change_row(Setup& s, int row, int dir);     // adjust a value row
// Bottom screen; `anim` is a frame counter driving the ambient backdrop
// animation (tram, stars, signal) — pass any fixed value for a still frame.
void draw_main_menu(const Setup& s, int sel, unsigned anim);
void draw_main_menu_top(const Setup& s);         // top console branding
// Touch → row. For value rows sets *dir (-1/+1 arrow, 0 = select only);
// returns ROW_START for the launch button, or -1 for empty space.
int main_menu_touch(int px, int py, int& dir);

// ── Pause overlay ───────────────────────────────────────────────────────
enum { PAUSE_NONE = 0, PAUSE_RESUME, PAUSE_QUIT };
void draw_pause(int sel);
int pause_touch(int px, int py);

// ── Game-over overlay ───────────────────────────────────────────────────
enum { GO_NONE = 0, GO_REMATCH, GO_MENU };
void draw_game_over(const linie2::Game& g, int sel);
int game_over_touch(int px, int py);

}  // namespace dsm
