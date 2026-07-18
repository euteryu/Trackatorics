#include "render/tile_renderer.hpp"

#define _USE_MATH_DEFINES
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#include "render/theme.hpp"

namespace linie2 {

TileMap make_topdown_map(float x, float y, float size) {
    return [x, y, size](float u, float v) -> SDL_FPoint {
        return {x + u * size, y + v * size};
    };
}

TileMap make_iso_map(float cx, float cy, float hw, float hh) {
    return [cx, cy, hw, hh](float u, float v) -> SDL_FPoint {
        return {cx + (u - v) * hw, cy + (u + v - 1.0f) * hh};
    };
}

TileMap make_lerp_map(TileMap a, TileMap b, float t) {
    return [a = std::move(a), b = std::move(b), t](float u, float v) -> SDL_FPoint {
        SDL_FPoint pa = a(u, v);
        SDL_FPoint pb = b(u, v);
        return {pa.x + (pb.x - pa.x) * t, pa.y + (pb.y - pa.y) * t};
    };
}

namespace {

// Tile-local positions of edge midpoints and corners.
inline std::pair<float, float> edge_local(Dir d) {
    switch (d) {
        case Dir::N: return {0.5f, 0.0f};
        case Dir::E: return {1.0f, 0.5f};
        case Dir::S: return {0.5f, 1.0f};
        case Dir::W: return {0.0f, 0.5f};
    }
    return {0.5f, 0.5f};
}

// Get the inside-corner pivot for a curve between two perpendicular ports.
// Returns (cu, cv) of the corner shared by the two edges.
std::pair<float, float> curve_pivot(Dir a, Dir b) {
    bool n = (a == Dir::N || b == Dir::N);
    bool e = (a == Dir::E || b == Dir::E);
    bool s = (a == Dir::S || b == Dir::S);
    bool w = (a == Dir::W || b == Dir::W);
    if (n && e) return {1, 0};
    if (e && s) return {1, 1};
    if (s && w) return {0, 1};
    if (w && n) return {0, 0};
    return {0.5f, 0.5f};
}

// Sample a connection in tile-local (u,v) at parameter t in [0,1].
// For straights this is a linear interp; for curves a quarter arc.
std::pair<float, float> sample_conn(Conn c, float t) {
    auto [au, av] = edge_local(c.a);
    auto [bu, bv] = edge_local(c.b);
    if (opposite(c.a) == c.b) {
        return {au + (bu - au) * t, av + (bv - av) * t};
    }
    auto [cu, cv] = curve_pivot(c.a, c.b);
    // Determine arc start/end angles (radians) from pivot to start/end points.
    float ax = au - cu, ay = av - cv;
    float bx = bu - cu, by = bv - cv;
    float th0 = std::atan2(ay, ax);
    float th1 = std::atan2(by, bx);
    // Choose the short way around (we always want a quarter-turn).
    float diff = th1 - th0;
    if (diff > M_PI) diff -= 2 * M_PI;
    if (diff < -M_PI) diff += 2 * M_PI;
    float th = th0 + diff * t;
    constexpr float r = 0.5f;
    return {cu + std::cos(th) * r, cv + std::sin(th) * r};
}

void draw_conn_segments(Renderer& r, Conn c, const TileMap& xf, SDL_Color color, float thickness) {
    constexpr int N = 18;
    auto [pu, pv] = sample_conn(c, 0.0f);
    SDL_FPoint prev = xf(pu, pv);
    for (int i = 1; i <= N; ++i) {
        float t = (float)i / N;
        auto [nu, nv] = sample_conn(c, t);
        SDL_FPoint cur = xf(nu, nv);
        r.draw_line(prev.x, prev.y, cur.x, cur.y, color, thickness);
        prev = cur;
    }
}

// Two parallel rails offset perpendicular to the connection direction.
void draw_rails(Renderer& r, Conn c, const TileMap& xf, SDL_Color color, float track_thickness) {
    // We approximate the rails as offset polylines in tile-local space.
    constexpr int N = 18;
    float rail_offset = 0.10f;  // half-distance between rails in unit space
    auto offset_at = [&](float t, float side) -> std::pair<float, float> {
        auto [u0, v0] = sample_conn(c, std::max(0.0f, t - 0.01f));
        auto [u1, v1] = sample_conn(c, std::min(1.0f, t + 0.01f));
        float du = u1 - u0, dv = v1 - v0;
        float len = std::sqrt(du * du + dv * dv);
        if (len < 1e-5f) { du = 1; dv = 0; len = 1; }
        float nu = -dv / len, nv = du / len;
        auto [bu, bv] = sample_conn(c, t);
        return {bu + nu * rail_offset * side, bv + nv * rail_offset * side};
    };
    for (int side = -1; side <= 1; side += 2) {
        SDL_FPoint prev{};
        bool first = true;
        for (int i = 0; i <= N; ++i) {
            float t = (float)i / N;
            auto [u, v] = offset_at(t, (float)side);
            SDL_FPoint cur = xf(u, v);
            if (!first) r.draw_line(prev.x, prev.y, cur.x, cur.y, color, track_thickness);
            prev = cur;
            first = false;
        }
    }
}

// Sleepers (ties): short perpendicular rectangles spaced along the connection.
void draw_sleepers(Renderer& r, Conn c, const TileMap& xf, SDL_Color color, float thickness) {
    constexpr int N = 6;
    float half_width = 0.20f;
    for (int i = 0; i < N; ++i) {
        float t = (i + 0.5f) / N;
        auto [u0, v0] = sample_conn(c, std::max(0.0f, t - 0.01f));
        auto [u1, v1] = sample_conn(c, std::min(1.0f, t + 0.01f));
        float du = u1 - u0, dv = v1 - v0;
        float len = std::sqrt(du * du + dv * dv);
        if (len < 1e-5f) continue;
        float nu = -dv / len, nv = du / len;
        auto [bu, bv] = sample_conn(c, t);
        SDL_FPoint a = xf(bu - nu * half_width, bv - nv * half_width);
        SDL_FPoint b = xf(bu + nu * half_width, bv + nv * half_width);
        r.draw_line(a.x, a.y, b.x, b.y, color, thickness);
    }
}

// A pseudo-deterministic float in [0,1) from a seed.
float frand(float seed, int salt) {
    float x = std::sin(seed * 12.9898f + salt * 78.233f) * 43758.5453f;
    return x - std::floor(x);
}

bool is_tree(Shape s) {
    return s == Shape::Tree_JunctionTop || s == Shape::Tree_JunctionRight ||
           s == Shape::Tree_Roundabout  || s == Shape::Tree_Crossroad ||
           s == Shape::Tree_StraightDiagonal1 || s == Shape::Tree_StraightDiagonal2;
}

// Returns true if any conn touches the small unit-disk around (u,v).
bool track_near(TileType t, float u, float v, float radius) {
    auto ec = effective_conns(t);
    for (int i = 0; i < ec.count; ++i) {
        for (int k = 0; k <= 12; ++k) {
            float p = (float)k / 12.0f;
            auto [su, sv] = sample_conn(ec.conns[i], p);
            float du = su - u, dv = sv - v;
            if (du * du + dv * dv < radius * radius) return true;
        }
    }
    return false;
}

void draw_one_tree(Renderer& r, const TileMap& xf, float u, float v, float scale, float seed) {
    // Trunk
    SDL_Color trunk{86, 56, 30, 255};
    SDL_Color foliage_dark{38, 84, 46, 255};
    SDL_Color foliage{60, 124, 64, 255};
    SDL_Color foliage_hi{120, 178, 96, 255};

    SDL_FPoint base = xf(u, v + scale * 0.05f);
    SDL_FPoint top  = xf(u, v - scale * 0.55f);
    float trunk_th = std::max(2.5f, std::abs(top.y - base.y) * 0.18f);
    r.draw_line(base.x, base.y, top.x, top.y, trunk, trunk_th);

    // Pine: stack of three triangles.
    int kind = (int)(frand(seed, 1) * 2);
    if (kind == 0) {
        for (int layer = 0; layer < 3; ++layer) {
            float ly0 = -0.05f - layer * 0.18f * scale;
            float ly1 = -0.30f - layer * 0.18f * scale;
            float lw  = 0.32f * scale * (1.0f - layer * 0.20f);
            SDL_FPoint pts[3] = {
                xf(u - lw, v + ly0),
                xf(u + lw, v + ly0),
                xf(u, v + ly1),
            };
            r.fill_polygon(pts, 3, foliage_dark);
            SDL_FPoint pts2[3] = {
                xf(u - lw * 0.85f, v + ly0 - 0.02f),
                xf(u + lw * 0.85f, v + ly0 - 0.02f),
                xf(u, v + ly1 + 0.02f),
            };
            r.fill_polygon(pts2, 3, foliage);
        }
    } else {
        // Round/oak: a couple of overlapping circles.
        SDL_FPoint c1 = xf(u, v - 0.30f * scale);
        SDL_FPoint c2 = xf(u - 0.18f * scale, v - 0.20f * scale);
        SDL_FPoint c3 = xf(u + 0.16f * scale, v - 0.22f * scale);
        float pixel_r = 0.22f * scale * std::abs(c1.x - xf(u + 1.0f, v - 0.30f * scale).x);
        if (pixel_r < 6) pixel_r = 6;
        r.fill_circle(c1.x, c1.y, pixel_r, foliage_dark);
        r.fill_circle(c2.x, c2.y, pixel_r * 0.85f, foliage);
        r.fill_circle(c3.x, c3.y, pixel_r * 0.85f, foliage_hi);
    }
}

}  // namespace

void draw_tree_decoration(Renderer& r, TileType t, const TileMap& xf,
                          float /*thickness_hint*/, float seed) {
    if (!is_tree(t.shape)) return;
    // Try several candidate spots; keep the ones that don't clip the track.
    const float candidates[][2] = {
        {0.20f, 0.20f}, {0.78f, 0.22f}, {0.18f, 0.78f}, {0.80f, 0.80f},
        {0.50f, 0.18f}, {0.50f, 0.82f}, {0.20f, 0.50f}, {0.80f, 0.50f},
    };
    int placed = 0;
    int max_trees = 3;
    int offset = (int)(frand(seed, 9) * 8);
    for (int k = 0; k < 8 && placed < max_trees; ++k) {
        int idx = (k + offset) % 8;
        float cu = candidates[idx][0];
        float cv = candidates[idx][1];
        // Jitter
        cu += (frand(seed, idx * 3 + 1) - 0.5f) * 0.05f;
        cv += (frand(seed, idx * 3 + 2) - 0.5f) * 0.05f;
        if (track_near(t, cu, cv, 0.18f)) continue;
        float scale = 0.7f + frand(seed, idx * 7 + 4) * 0.5f;
        draw_one_tree(r, xf, cu, cv, scale, seed + idx);
        ++placed;
    }
}

void draw_empty_cell_geom(Renderer& r, const TileMap& xf, bool playable) {
    SDL_FPoint quad[4] = {xf(0, 0), xf(1, 0), xf(1, 1), xf(0, 1)};
    SDL_Color bg = playable ? SDL_Color{40, 50, 62, 255} : SDL_Color{24, 28, 36, 255};
    r.fill_polygon(quad, 4, bg);
    r.draw_polygon(quad, 4, theme().grid_line, 1.0f);
}

void draw_tile_geom(Renderer& r, TileType t, const TileMap& xf, const TileDrawOpts& o) {
    SDL_Color bg = theme().tile_bg;
    if (o.is_terminal) bg = theme().terminal_bg;
    if (o.ghost) bg.a = 140;

    // Anim: scale around (0.5, 0.5) using ease-out-back for a satisfying
    // "stamp": tile lands slightly oversized, then settles to 1.0.
    auto eased = [&](float u, float v) -> SDL_FPoint {
        if (o.anim_t >= 1.0f) return xf(u, v);
        float t = o.anim_t;
        // Custom ease_out_back inlined to avoid include here.
        const float k_back = 2.20f;
        float um1   = t - 1.0f;
        float bk    = 1.0f + (k_back + 1.0f) * um1 * um1 * um1 + k_back * um1 * um1;
        float scale = 0.55f + 0.45f * bk;   // 0.55 -> ~1.10 -> 1.0
        float uu = 0.5f + (u - 0.5f) * scale;
        float vv = 0.5f + (v - 0.5f) * scale;
        return xf(uu, vv);
    };

    SDL_FPoint quad[4] = {eased(0, 0), eased(1, 0), eased(1, 1), eased(0, 1)};
    r.fill_polygon(quad, 4, bg);
    r.draw_polygon(quad, 4, theme().tile_edge, 1.0f);

    // Ballast (lighter strip under tracks): draw faint inflated quads under each conn.
    SDL_Color ballast = {198, 192, 176, 255};
    if (o.is_terminal) ballast = {148, 158, 178, 255};
    if (o.ghost) ballast.a = 150;

    auto ec = effective_conns(t);
    auto track_xf = [&](float u, float v) { return eased(u, v); };

    SDL_Color outlineC = theme().track_outline;
    SDL_Color railC = {172, 172, 178, 255};
    SDL_Color sleeperC = {72, 50, 30, 255};
    if (o.ghost) {
        outlineC.a = 160; railC.a = 160; sleeperC.a = 160;
        ballast.a = 130;
    }

    float th = o.thickness_hint;
    for (int i = 0; i < ec.count; ++i) {
        // Ballast sole (slightly wider than track)
        draw_conn_segments(r, ec.conns[i], track_xf, ballast, th * 1.55f);
    }
    for (int i = 0; i < ec.count; ++i) {
        // Track outline
        draw_conn_segments(r, ec.conns[i], track_xf, outlineC, th * 1.05f);
    }
    for (int i = 0; i < ec.count; ++i) {
        // Sleepers under
        draw_sleepers(r, ec.conns[i], track_xf, sleeperC, th * 0.55f);
    }
    for (int i = 0; i < ec.count; ++i) {
        // Rails
        draw_rails(r, ec.conns[i], track_xf, railC, th * 0.18f);
    }

    // Stop sign — small red octagon on a pole with a white "STOP" notch.
    if (o.show_stop) {
        SDL_FPoint base = track_xf(0.5f, 0.55f);
        SDL_FPoint head = track_xf(0.5f, 0.32f);
        // Pole
        r.draw_line(base.x, base.y, head.x, head.y,
                    {60, 40, 28, 255}, std::max(2.0f, th * 0.12f));
        // Soft drop shadow (offset toward the south-east).
        float oct_r = std::max(6.0f, th * 0.42f);
        SDL_FPoint sh_pts[8];
        for (int i = 0; i < 8; ++i) {
            float a = (3.14159265f / 8.0f) + i * (3.14159265f / 4.0f);
            sh_pts[i].x = head.x + 2.0f + std::cos(a) * oct_r;
            sh_pts[i].y = head.y + 2.5f + std::sin(a) * oct_r;
        }
        r.fill_polygon(sh_pts, 8, {0, 0, 0, 110});
        // Body — proper red octagon.
        SDL_FPoint pts[8];
        for (int i = 0; i < 8; ++i) {
            float a = (3.14159265f / 8.0f) + i * (3.14159265f / 4.0f);
            pts[i].x = head.x + std::cos(a) * oct_r;
            pts[i].y = head.y + std::sin(a) * oct_r;
        }
        r.fill_polygon(pts, 8, theme().stop_sign);
        // Inner white ring for legibility (approximated by 8 short segments).
        for (int i = 0; i < 8; ++i) {
            int j = (i + 1) % 8;
            float ix = head.x + (pts[i].x - head.x) * 0.78f;
            float iy = head.y + (pts[i].y - head.y) * 0.78f;
            float jx = head.x + (pts[j].x - head.x) * 0.78f;
            float jy = head.y + (pts[j].y - head.y) * 0.78f;
            r.draw_line(ix, iy, jx, jy, {255, 245, 245, 220},
                        std::max(1.0f, th * 0.05f));
        }
        r.draw_polygon(pts, 8, {120, 20, 20, 230}, std::max(1.0f, th * 0.05f));
    }

    if (o.is_terminal && o.player_color_idx >= 0) {
        SDL_FPoint cp = track_xf(0.5f, 0.5f);
        r.fill_circle(cp.x, cp.y, std::max(6.0f, th * 0.40f),
                      theme().player_colors[o.player_color_idx % 6]);
    }
    if (o.selected) {
        SDL_Color hi = theme().hand_selected;
        r.draw_polygon(quad, 4, hi, 3.0f);
    }
}

}  // namespace linie2
