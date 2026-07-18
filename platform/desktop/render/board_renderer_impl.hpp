#pragma once
// Internal declarations for board_draw.cpp and hud_renderer.cpp.
// Not part of the public API — do not include from headers outside render/.
#include "render/board_renderer.hpp"
#include "render/tile_renderer.hpp"

namespace linie2 {

struct IsoParams { float cx, cy, hw, hh; };
IsoParams  compute_iso(const BoardLayout& L);
SDL_FPoint iso_cell_center(const IsoParams& I, Coord c);
TileMap    make_cell_map(const BoardLayout& L, const IsoParams& I,
                         ViewMode mode, float lerp_t, Coord c);
float      thickness_hint_for(const BoardLayout& L, ViewMode mode, float lerp_t);

void draw_building_glyph(Renderer& r, char id, SDL_FPoint center, float size);
void draw_buildings(Renderer& r, const BoardLayout& L, const IsoParams& I,
                    const Game& g, ViewMode mode, float lerp_t, bool dev_mode,
                    float pulse_phase);
void draw_streetcar(Renderer& r, const BoardLayout& L, const IsoParams& I,
                    const Game& g, const Player& p, ViewMode mode, float lerp_t,
                    const DrawParams* dp);
void draw_terminals_overlay(Renderer& r, const BoardLayout& L, const IsoParams& I,
                            const Game& g, ViewMode mode, float lerp_t);

void draw_progress_bar(Renderer& r, float x, float y, float w, float h,
                       int progress, int total, SDL_Color color);
void draw_active_card(Renderer& r, const BoardLayout& L, const Game& g, const DrawParams& p);
void draw_other_players(Renderer& r, const BoardLayout& L, const Game& g, bool dev_mode);
void draw_info_bar(Renderer& r, const BoardLayout& L, const Game& g);
void draw_economy_market_panel(Renderer& r, const BoardLayout& L, const Game& g, const DrawParams& p);
void draw_first_class_contract_panel(Renderer& r, const BoardLayout& L, const Game& g, const DrawParams& p);
void draw_shortcuts_strip(Renderer& r, const BoardLayout& L, const Game& g, const DrawParams& p);

}  // namespace linie2
