#pragma once
#include <SDL3/SDL.h>

#include <functional>

#include "core/tile.hpp"
#include "render/renderer.hpp"

namespace linie2 {

// Map tile-local unit coordinates (0..1, 0..1, where (0,0) is top-left of the
// tile in top-down space) to screen pixels. Top-down and isometric projections
// implement this with closures so the same drawing code renders both views.
using TileMap = std::function<SDL_FPoint(float u, float v)>;

TileMap make_topdown_map(float x, float y, float size);
TileMap make_iso_map(float cx, float cy, float half_w, float half_h);
TileMap make_lerp_map(TileMap a, TileMap b, float t);

struct TileDrawOpts {
    bool selected{false};
    bool ghost{false};
    bool show_stop{false};
    bool is_terminal{false};
    int  player_color_idx{-1};
    float thickness_hint{32.0f};   // pixel-space approximation for line width
    float seed{0.0f};              // varies tree placement on tree tiles
    float anim_t{1.0f};            // 0..1 for placement-bounce; 1 = settled
};

// Background polygon (tile shape), edge, then tracks, then decorations.
void draw_tile_geom(Renderer& r, TileType t, const TileMap& xf, const TileDrawOpts& o);

// Draws an empty cell shape at the given map (tile background only).
void draw_empty_cell_geom(Renderer& r, const TileMap& xf, bool playable);

// Tree decoration on Tree_* shapes — drawn in tile-local coords with seed.
// Public so iso renderer can layer trees in correct draw order if it wants.
void draw_tree_decoration(Renderer& r, TileType t, const TileMap& xf,
                          float thickness_hint, float seed);

}  // namespace linie2
