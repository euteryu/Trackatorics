#include "render/board_renderer_impl.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "core/mode/first_class_mode.hpp"
#include "core/mode/game_mode.hpp"
#include "core/rules.hpp"
#include "render/easings.hpp"
#include "render/theme.hpp"
#include "render/tile_renderer.hpp"

namespace linie2 {

// ── Coordinate utilities ─────────────────────────────────────────────────────

namespace {

SDL_FPoint topdown_origin(const BoardLayout& L, Coord c) {
    return {L.board_rect.x + c.col * L.cell_size,
            L.board_rect.y + c.row * L.cell_size};
}

SDL_FPoint iso_cell_center_local(const IsoParams& I, Coord c) {
    return {I.cx + (float)(c.col - c.row) * I.hw,
            I.cy + (float)(c.col + c.row) * I.hh};
}

}  // namespace

IsoParams compute_iso(const BoardLayout& L) {
    float side = L.cell_size;
    float hw = side * 0.55f, hh = side * 0.30f;
    float tw = (kGridRows + kGridCols) * hw;
    float th = (kGridRows + kGridCols) * hh;
    while (tw > L.board_rect.w * 0.95f || th > L.board_rect.h * 0.92f) {
        hw *= 0.95f; hh *= 0.95f;
        tw = (kGridRows + kGridCols) * hw;
        th = (kGridRows + kGridCols) * hh;
    }
    IsoParams p{};
    p.hw = hw; p.hh = hh;
    p.cx = L.board_rect.x + L.board_rect.w * 0.5f;
    float ftop = -kGridCols * hh;
    float fbot =  kGridRows * hh;
    p.cy = L.board_rect.y + (L.board_rect.h - (fbot - ftop)) * 0.5f - ftop;
    return p;
}

SDL_FPoint iso_cell_center(const IsoParams& I, Coord c) {
    return {I.cx + (float)(c.col - c.row) * I.hw,
            I.cy + (float)(c.col + c.row) * I.hh};
}

TileMap make_cell_map(const BoardLayout& L, const IsoParams& I, ViewMode mode,
                      float lerp_t, Coord c) {
    TileMap td  = make_topdown_map(topdown_origin(L,c).x, topdown_origin(L,c).y, L.cell_size);
    SDL_FPoint icc = iso_cell_center_local(I, c);
    TileMap iso = make_iso_map(icc.x, icc.y, I.hw, I.hh);
    if (mode == ViewMode::TopDown && lerp_t <= 0.001f) return td;
    if (mode == ViewMode::Iso     && lerp_t >= 0.999f) return iso;
    return make_lerp_map(td, iso, lerp_t);
}

float thickness_hint_for(const BoardLayout& L, ViewMode mode, float lerp_t) {
    float td  = std::max(2.0f, L.cell_size * 0.18f);
    float iso = std::max(2.0f, L.cell_size * 0.14f);
    return td + (iso - td) * lerp_t;
    (void)mode;
}

// ── Board element drawing ─────────────────────────────────────────────────────

// Draw a small thematic glyph to identify a building's "kind". Twelve buildings
// (A..M minus J) map to six archetypes. Each glyph is composed of 1-3 simple
// primitives that read clearly even at ~12px.
void draw_building_glyph(Renderer& r, char id, SDL_FPoint center, float size) {
    const float h = size * 0.5f;
    switch (id) {
        case 'A': case 'H': {  // Hospital — red cross
            SDL_Color c{215, 70, 70, 235};
            r.fill_rect({center.x - h*0.22f, center.y - h*0.95f, h*0.44f, size*0.95f}, c);
            r.fill_rect({center.x - h*0.95f, center.y - h*0.22f, size*0.95f, h*0.44f}, c);
            r.draw_rect({center.x - h*0.22f, center.y - h*0.95f, h*0.44f, size*0.95f},
                        {255, 255, 255, 200});
            r.draw_rect({center.x - h*0.95f, center.y - h*0.22f, size*0.95f, h*0.44f},
                        {255, 255, 255, 200});
            break;
        }
        case 'B': case 'M': {  // Park — tree (triangle + trunk)
            SDL_FPoint tri[3] = {
                {center.x,           center.y - h*0.95f},
                {center.x - h*0.78f, center.y + h*0.30f},
                {center.x + h*0.78f, center.y + h*0.30f},
            };
            r.fill_polygon(tri, 3, {80, 175, 70, 240});
            r.draw_polygon(tri, 3, {30, 80, 30, 200}, 1.0f);
            r.fill_rect({center.x - h*0.18f, center.y + h*0.30f, h*0.36f, h*0.55f},
                        {115, 80, 35, 240});
            break;
        }
        case 'C': case 'L': {  // Townhall — 3 columns + pediment
            SDL_Color col{220, 215, 200, 240};
            float col_w = h * 0.22f;
            r.fill_rect({center.x - h*0.85f, center.y - h*0.40f, col_w, h*1.30f}, col);
            r.fill_rect({center.x - col_w*0.5f, center.y - h*0.40f, col_w, h*1.30f}, col);
            r.fill_rect({center.x + h*0.85f - col_w, center.y - h*0.40f, col_w, h*1.30f}, col);
            // Pediment triangle
            SDL_FPoint pe[3] = {
                {center.x - h*0.95f, center.y - h*0.40f},
                {center.x + h*0.95f, center.y - h*0.40f},
                {center.x,           center.y - h*0.95f},
            };
            r.fill_polygon(pe, 3, col);
            r.draw_polygon(pe, 3, {130, 120, 100, 220}, 1.0f);
            break;
        }
        case 'D': case 'K': {  // School — golden bell
            SDL_Color gold{235, 200, 70, 240};
            SDL_FPoint b[6] = {
                {center.x - h*0.55f, center.y + h*0.40f},
                {center.x - h*0.55f, center.y - h*0.10f},
                {center.x - h*0.30f, center.y - h*0.85f},
                {center.x + h*0.30f, center.y - h*0.85f},
                {center.x + h*0.55f, center.y - h*0.10f},
                {center.x + h*0.55f, center.y + h*0.40f},
            };
            r.fill_polygon(b, 6, gold);
            r.draw_polygon(b, 6, {120, 90, 30, 220}, 1.0f);
            // Clapper
            r.fill_circle(center.x, center.y + h*0.55f, std::max(1.5f, h*0.14f),
                          {110, 75, 30, 235});
            break;
        }
        case 'E': case 'F': {  // Industry — smokestack + 2 puffs
            SDL_Color brick{170, 95, 75, 240};
            r.fill_rect({center.x - h*0.22f, center.y - h*0.95f, h*0.44f, size*0.85f}, brick);
            r.draw_rect({center.x - h*0.22f, center.y - h*0.95f, h*0.44f, size*0.85f},
                        {90, 50, 35, 230});
            // Brick band
            r.fill_rect({center.x - h*0.30f, center.y - h*0.10f, h*0.60f, h*0.16f},
                        {130, 75, 55, 240});
            // Steam puffs (drift up-right)
            r.fill_circle(center.x + h*0.40f, center.y - h*0.70f, h*0.28f, {235, 235, 235, 215});
            r.fill_circle(center.x + h*0.65f, center.y - h*0.30f, h*0.20f, {220, 220, 220, 175});
            break;
        }
        case 'G': case 'I': default: {  // Stadium — pill (rounded oval bar)
            SDL_Color body{120, 180, 220, 235};
            float pw = size * 0.95f, ph = h * 0.55f;
            float left = center.x - pw * 0.5f;
            float top  = center.y - ph * 0.5f;
            // Capsule = rect + two semicircles approximated by full circles at the caps.
            r.fill_circle(left + ph * 0.5f,         center.y, ph * 0.5f, body);
            r.fill_circle(left + pw - ph * 0.5f,    center.y, ph * 0.5f, body);
            r.fill_rect({left + ph * 0.5f, top, pw - ph, ph}, body);
            // Single white stripe down the middle
            r.fill_rect({center.x - pw * 0.04f, top + ph * 0.18f,
                         pw * 0.08f, ph * 0.64f}, {255, 255, 255, 180});
            break;
        }
    }
}

void draw_buildings(Renderer& r, const BoardLayout& L, const IsoParams& I,
                    const Game& g, ViewMode mode, float lerp_t, bool dev_mode,
                    float pulse_phase) {
    const Player& active = g.active_player();
    bool should_highlight = dev_mode || !active.is_ai;
    std::array<bool, 128> needed{};
    if (should_highlight)
        for (char s : active.route.stops) needed[(int)(unsigned char)s] = true;

    // First Class: query concession ownership per building.
    const FirstClassMode* fc = as_first_class(g.mode());
    char rush_now = fc ? fc->rush_building_now(g) : 0;

    for (auto& [id, c] : g.board().buildings()) {
        TileMap xf = make_cell_map(L, I, mode, lerp_t, c);
        SDL_FPoint base[4] = {xf(0.05f,0.05f), xf(0.95f,0.05f),
                              xf(0.95f,0.95f), xf(0.05f,0.95f)};
        float lift = (mode == ViewMode::Iso || lerp_t > 0.0f) ? L.cell_size * 0.55f * lerp_t : 0.0f;
        SDL_FPoint top[4] = {{base[0].x, base[0].y-lift}, {base[1].x, base[1].y-lift},
                             {base[2].x, base[2].y-lift}, {base[3].x, base[3].y-lift}};

        bool on_route = needed[(int)(unsigned char)id];
        SDL_Color shade_dark = on_route ? SDL_Color{30,110,40,255} : SDL_Color{20,56,36,255};
        SDL_Color shade_mid  = on_route ? SDL_Color{60,170,60,255} : SDL_Color{32,80,50,255};
        SDL_Color shade_top  = on_route ? SDL_Color{130,240,110,255}: SDL_Color{56,120,78,255};

        if (lift > 0.5f) {
            SDL_FPoint rf[4] = {base[1],base[2],top[2],top[1]};
            SDL_FPoint ff[4] = {base[2],base[3],top[3],top[2]};
            r.fill_polygon(rf, 4, shade_mid);
            r.fill_polygon(ff, 4, shade_dark);
        }
        r.fill_polygon(top, 4, shade_top);
        SDL_Color outline = on_route ? SDL_Color{40,180,60,255} : SDL_Color{18,40,24,255};
        r.draw_polygon(top, 4, outline, on_route ? 2.0f : 1.0f);

        // First Class: rush hour — pulsing amber outline + badge over the
        // building whose concession fees / deliveries pay double right now.
        if (fc && id == rush_now) {
            float pulse = 0.5f + 0.5f * std::sin(pulse_phase * 4.0f);
            SDL_Color amber{240, 180, 60, (Uint8)(150 + (int)(105.0f * pulse))};
            r.draw_polygon(top, 4, amber, 2.0f + 1.5f * pulse);
            float bx = (top[0].x + top[1].x) * 0.5f;
            float by = std::min(top[0].y, top[1].y) - 14.0f;
            float bw2, bh2;
            r.measure_text("RUSH", bw2, bh2);
            r.fill_rect({bx - bw2 * 0.5f - 3.0f, by - 1.0f, bw2 + 6.0f, bh2 + 2.0f},
                        {40, 28, 8, 220});
            r.draw_text_centered("RUSH", bx, by, amber);
        }

        // First Class: concession ownership marker.
        if (fc) {
            int owner = fc->concession_owner(id);
            if (owner >= 0 && owner < (int)g.players().size()) {
                SDL_Color oc = theme().player_colors[g.players()[owner].color_idx % 6];
                r.draw_polygon(top, 4, oc, 3.0f);
                // small flag-like badge at upper-right corner
                SDL_FPoint flag[4] = {
                    {top[1].x - 8.0f, top[1].y + 1.0f},
                    {top[1].x + 0.0f, top[1].y + 1.0f},
                    {top[1].x + 0.0f, top[1].y + 8.0f},
                    {top[1].x - 8.0f, top[1].y + 8.0f},
                };
                r.fill_polygon(flag, 4, oc);
                r.draw_polygon(flag, 4, {255, 255, 255, 200}, 1.0f);
            }
        }

        SDL_FPoint cp{(top[0].x+top[2].x)*0.5f, (top[0].y+top[2].y)*0.5f};
        // Thematic glyph + letter stacked vertically on the top face.
        float glyph_size = std::min(L.cell_size * 0.32f, 20.0f);
        draw_building_glyph(r, id, {cp.x, cp.y - glyph_size * 0.55f - 1.0f}, glyph_size);
        std::string s(1, id);
        SDL_Color lc = on_route ? SDL_Color{20,50,20,255} : theme().building_fg;
        r.draw_text_centered(s, cp.x, cp.y + 4.0f, lc);
    }
}

void draw_streetcar(Renderer& r, const BoardLayout& L, const IsoParams& I,
                    const Game& g, const Player& p, ViewMode mode, float lerp_t,
                    const DrawParams* dp) {
    (void)g;
    if (!p.streetcar) return;
    Coord c = *p.streetcar;
    Dir   dir_override_set = Dir::E;
    bool  has_dir_override = false;
    TileMap xf;

    // Smooth-interp path: if the scene supplied a fractional drive position,
    // build a transform centered at the lerped position between two waypoints
    // rather than snapping to the cell.
    bool used_override = false;
    if (dp && dp->visual_drive_t && p.id < (int)dp->visual_drive_t->size() &&
        p.state == PlayerState::Driving && p.waypoints.size() >= 2) {
        float ft = (*dp->visual_drive_t)[p.id];
        int max_idx = (int)p.waypoints.size() - 1;
        ft = std::clamp(ft, 0.0f, (float)max_idx);
        int lo = std::min((int)std::floor(ft), max_idx);
        int hi = std::min(lo + 1, max_idx);
        float frac = std::clamp(ft - lo, 0.0f, 1.0f);
        SDL_FPoint pa = cell_center_screen(L, mode, lerp_t, p.waypoints[lo]);
        SDL_FPoint pb = cell_center_screen(L, mode, lerp_t, p.waypoints[hi]);
        SDL_FPoint pos{pa.x + (pb.x - pa.x) * frac, pa.y + (pb.y - pa.y) * frac};
        if (lo != hi) {
            int dr = p.waypoints[hi].row - p.waypoints[lo].row;
            int dc = p.waypoints[hi].col - p.waypoints[lo].col;
            if (dr < 0)      dir_override_set = Dir::N;
            else if (dr > 0) dir_override_set = Dir::S;
            else if (dc > 0) dir_override_set = Dir::E;
            else if (dc < 0) dir_override_set = Dir::W;
            has_dir_override = true;
        }
        // Build a transform centered on the lerped pixel position. Use both
        // top-down and iso variants and lerp by the same view_t the rest of the
        // board uses, so the streetcar follows the same camera.
        TileMap td  = make_topdown_map(pos.x - L.cell_size * 0.5f,
                                       pos.y - L.cell_size * 0.5f, L.cell_size);
        TileMap iso = make_iso_map(pos.x, pos.y, I.hw, I.hh);
        if (mode == ViewMode::TopDown && lerp_t <= 0.001f)      xf = td;
        else if (mode == ViewMode::Iso && lerp_t >= 0.999f)     xf = iso;
        else                                                    xf = make_lerp_map(td, iso, lerp_t);
        used_override = true;
    }
    if (!used_override) {
        xf = make_cell_map(L, I, mode, lerp_t, c);
    }

    // ── Palette derived from player colour ────────────────────────────────
    SDL_Color body  = theme().player_colors[p.color_idx % 6];
    SDL_Color body_dark{(Uint8)(body.r * 0.55f), (Uint8)(body.g * 0.55f),
                        (Uint8)(body.b * 0.55f), 255};
    SDL_Color body_lite{(Uint8)std::min(255.0f, body.r * 1.20f + 30.0f),
                        (Uint8)std::min(255.0f, body.g * 1.20f + 30.0f),
                        (Uint8)std::min(255.0f, body.b * 1.20f + 30.0f), 255};
    SDL_Color cab_col{(Uint8)(body.r * 0.72f), (Uint8)(body.g * 0.72f),
                      (Uint8)(body.b * 0.72f), 255};
    SDL_Color trim{20, 22, 28, 255};
    SDL_Color win_dark{38, 48, 70, 230};
    SDL_Color win_lit {180, 220, 240, 220};
    SDL_Color shadow {0, 0, 0, 95};
    SDL_Color metal  {130, 138, 152, 255};
    SDL_Color headlt {255, 240, 180, 230};
    SDL_Color taillt {220, 70, 50, 220};
    SDL_Color bogie  {26, 28, 34, 235};

    // ── Orientation transform ─────────────────────────────────────────────
    Dir dir = has_dir_override ? dir_override_set : p.arrival_dir.value_or(Dir::E);
    auto rot = [&](float a, float b) -> std::pair<float,float> {
        switch (dir) {
            case Dir::N: return { b, -a};
            case Dir::E: return { a,  b};
            case Dir::S: return {-b,  a};
            case Dir::W: return {-a, -b};
        }
        return {a, b};
    };
    auto P = [&](float along, float across) {
        auto [a, b] = rot(along, across);
        return xf(0.5f + a * 0.5f, 0.5f + b * 0.5f);
    };

    // Body extents in tile-fraction (-1..1) space.
    const float bx_along  = 0.74f;
    const float bx_across = 0.30f;
    const bool  isoish    = (mode == ViewMode::Iso || lerp_t > 0.3f);

    // ── 1. Soft drop shadow ───────────────────────────────────────────────
    {
        const float ox = isoish ? 4.0f : 2.0f;
        const float oy = isoish ? 5.0f : 3.5f;
        SDL_FPoint sh[8] = {
            P(-bx_along*1.02f, -bx_across*0.55f),
            P(-bx_along*0.85f, -bx_across*1.05f),
            P( bx_along*0.85f, -bx_across*1.05f),
            P( bx_along*1.02f, -bx_across*0.55f),
            P( bx_along*1.02f,  bx_across*0.55f),
            P( bx_along*0.85f,  bx_across*1.05f),
            P(-bx_along*0.85f,  bx_across*1.05f),
            P(-bx_along*1.02f,  bx_across*0.55f),
        };
        for (auto& q : sh) { q.x += ox; q.y += oy; }
        r.fill_polygon(sh, 8, shadow);
    }

    // ── 2. Bogies (wheel trucks) — drawn under body so body covers their tops
    auto draw_bogie = [&](float along) {
        SDL_FPoint q[4] = {
            P(along - bx_along*0.13f, -bx_across*1.00f),
            P(along + bx_along*0.13f, -bx_across*1.00f),
            P(along + bx_along*0.13f, -bx_across*0.78f),
            P(along - bx_along*0.13f, -bx_across*0.78f),
        };
        SDL_FPoint q2[4] = {
            P(along - bx_along*0.13f,  bx_across*0.78f),
            P(along + bx_along*0.13f,  bx_across*0.78f),
            P(along + bx_along*0.13f,  bx_across*1.00f),
            P(along - bx_along*0.13f,  bx_across*1.00f),
        };
        r.fill_polygon(q,  4, bogie);
        r.fill_polygon(q2, 4, bogie);
        // Wheel hub dots
        SDL_FPoint h1 = P(along - bx_along*0.06f, -bx_across*0.89f);
        SDL_FPoint h2 = P(along + bx_along*0.06f, -bx_across*0.89f);
        SDL_FPoint h3 = P(along - bx_along*0.06f,  bx_across*0.89f);
        SDL_FPoint h4 = P(along + bx_along*0.06f,  bx_across*0.89f);
        float wr = std::max(1.2f, L.cell_size * 0.025f);
        r.fill_circle(h1.x, h1.y, wr, metal);
        r.fill_circle(h2.x, h2.y, wr, metal);
        r.fill_circle(h3.x, h3.y, wr, metal);
        r.fill_circle(h4.x, h4.y, wr, metal);
    };
    draw_bogie( bx_along * 0.50f);
    draw_bogie(-bx_along * 0.50f);

    // ── 3. Main body — chamfered octagon (rounded ends) ───────────────────
    const float chf = 0.18f;  // chamfer fraction of length
    SDL_FPoint body_oct[8] = {
        P(-bx_along,                     -bx_across*0.55f),
        P(-bx_along + bx_along*chf*0.7f, -bx_across),
        P( bx_along - bx_along*chf*0.7f, -bx_across),
        P( bx_along,                     -bx_across*0.55f),
        P( bx_along,                      bx_across*0.55f),
        P( bx_along - bx_along*chf*0.7f,  bx_across),
        P(-bx_along + bx_along*chf*0.7f,  bx_across),
        P(-bx_along,                      bx_across*0.55f),
    };
    r.fill_polygon(body_oct, 8, body);

    // Subtle highlight strip along upper edge — sells "polished metal/paint".
    SDL_FPoint hl[4] = {
        P(-bx_along + bx_along*chf*0.5f, -bx_across*0.92f),
        P( bx_along - bx_along*chf*0.5f, -bx_across*0.92f),
        P( bx_along - bx_along*chf*0.5f, -bx_across*0.55f),
        P(-bx_along + bx_along*chf*0.5f, -bx_across*0.55f),
    };
    r.fill_polygon(hl, 4, body_lite);

    // Lower-edge dark trim line for visual weight.
    SDL_FPoint dl[4] = {
        P(-bx_along + bx_along*chf*0.5f,  bx_across*0.92f),
        P( bx_along - bx_along*chf*0.5f,  bx_across*0.92f),
        P( bx_along - bx_along*chf*0.5f,  bx_across*0.55f),
        P(-bx_along + bx_along*chf*0.5f,  bx_across*0.55f),
    };
    r.fill_polygon(dl, 4, body_dark);

    r.draw_polygon(body_oct, 8, trim, 1.5f);

    // ── 4. Window strip — five windows running the body length ────────────
    {
        const int    n_win = 5;
        const float  w_full = bx_along * 1.40f;
        const float  w0     = -w_full * 0.5f;
        const float  step   = w_full / (float)n_win;
        const float  win_lo = -bx_across * 0.30f;
        const float  win_hi =  bx_across * 0.30f;
        for (int i = 0; i < n_win; ++i) {
            float a0 = w0 + i * step + step * 0.12f;
            float a1 = w0 + (i + 1) * step - step * 0.12f;
            SDL_FPoint w[4] = {
                P(a0, win_lo), P(a1, win_lo),
                P(a1, win_hi), P(a0, win_hi),
            };
            // Alternate cool / warm for "lit interior" charm.
            r.fill_polygon(w, 4, (i & 1) ? win_dark : win_lit);
            // Tiny mullion highlight on top edge of each window.
            SDL_FPoint top_edge[2] = { w[0], w[1] };
            r.draw_line(top_edge[0].x, top_edge[0].y, top_edge[1].x, top_edge[1].y,
                        {255, 255, 255, 60}, 1.0f);
        }
    }

    // ── 5. Front cab — angled nose with destination roller blind ──────────
    {
        const float fx = bx_along;
        SDL_FPoint cab_front[4] = {
            P(fx - bx_along*0.18f, -bx_across*0.55f),
            P(fx,                  -bx_across*0.30f),
            P(fx,                   bx_across*0.30f),
            P(fx - bx_along*0.18f,  bx_across*0.55f),
        };
        r.fill_polygon(cab_front, 4, cab_col);
        r.draw_polygon(cab_front, 4, trim, 1.0f);

        // Headlights (twin lamps + soft glow).
        SDL_FPoint hL = P(fx - bx_along*0.02f, -bx_across*0.18f);
        SDL_FPoint hR = P(fx - bx_along*0.02f,  bx_across*0.18f);
        float hr = std::max(2.0f, L.cell_size * 0.045f);
        r.fill_circle(hL.x, hL.y, hr * 1.7f, {255, 240, 180, 55});
        r.fill_circle(hR.x, hR.y, hr * 1.7f, {255, 240, 180, 55});
        r.fill_circle(hL.x, hL.y, hr,        headlt);
        r.fill_circle(hR.x, hR.y, hr,        headlt);
    }

    // ── 6. Rear cab — smaller, with red tail-lamps ────────────────────────
    {
        const float rx = -bx_along;
        SDL_FPoint cab_rear[4] = {
            P(rx + bx_along*0.16f, -bx_across*0.55f),
            P(rx,                  -bx_across*0.25f),
            P(rx,                   bx_across*0.25f),
            P(rx + bx_along*0.16f,  bx_across*0.55f),
        };
        r.fill_polygon(cab_rear, 4, cab_col);
        r.draw_polygon(cab_rear, 4, trim, 1.0f);
        SDL_FPoint tL = P(rx + bx_along*0.04f, -bx_across*0.18f);
        SDL_FPoint tR = P(rx + bx_along*0.04f,  bx_across*0.18f);
        float tr = std::max(1.5f, L.cell_size * 0.030f);
        r.fill_circle(tL.x, tL.y, tr, taillt);
        r.fill_circle(tR.x, tR.y, tr, taillt);
    }

    // ── 7. Pantograph — visible when in iso/3D view ───────────────────────
    if (isoish && lerp_t > 0.05f) {
        const float lift_a = L.cell_size * 0.18f * lerp_t;
        const float lift_b = lift_a + 3.0f;
        SDL_FPoint base_l = P(-bx_along*0.10f, -bx_across*0.18f);
        SDL_FPoint base_r = P( bx_along*0.10f, -bx_across*0.18f);
        SDL_FPoint base_l2= P(-bx_along*0.10f,  bx_across*0.18f);
        SDL_FPoint base_r2= P( bx_along*0.10f,  bx_across*0.18f);
        SDL_FPoint top_l  = base_l;  top_l.y  -= lift_a;
        SDL_FPoint top_r  = base_r;  top_r.y  -= lift_a;
        SDL_FPoint top_l2 = base_l2; top_l2.y -= lift_a;
        SDL_FPoint top_r2 = base_r2; top_r2.y -= lift_a;
        // Diamond-frame: two crossing struts on each side rail.
        r.draw_line(base_l.x,  base_l.y,  top_r.x,  top_r.y,  metal, 1.3f);
        r.draw_line(base_r.x,  base_r.y,  top_l.x,  top_l.y,  metal, 1.3f);
        r.draw_line(base_l2.x, base_l2.y, top_r2.x, top_r2.y, metal, 1.3f);
        r.draw_line(base_r2.x, base_r2.y, top_l2.x, top_l2.y, metal, 1.3f);
        // Top contact bar (the slider that touches the catenary wire).
        SDL_FPoint bar_l = P(-bx_along*0.18f, 0.0f);
        SDL_FPoint bar_r = P( bx_along*0.18f, 0.0f);
        bar_l.y -= lift_b; bar_r.y -= lift_b;
        r.draw_line(bar_l.x, bar_l.y, bar_r.x, bar_r.y, metal, 2.0f);
    }

    // ── 8. Line-number roller blind on the side of the body ───────────────
    {
        SDL_FPoint frame[4] = {
            P(bx_along*0.02f - 0.11f, -0.09f),
            P(bx_along*0.02f + 0.11f, -0.09f),
            P(bx_along*0.02f + 0.11f,  0.09f),
            P(bx_along*0.02f - 0.11f,  0.09f),
        };
        r.fill_polygon(frame, 4, {245, 230, 175, 255});
        r.draw_polygon(frame, 4, trim, 1.0f);
        SDL_FPoint badge_c = P(bx_along*0.02f, 0.0f);
        r.draw_text_centered(std::to_string(p.line.line),
                             badge_c.x, badge_c.y - 10.0f, {30, 22, 8, 255});
    }
}

void draw_terminals_overlay(Renderer& r, const BoardLayout& L, const IsoParams& I,
                            const Game& g, ViewMode mode, float lerp_t) {
    for (int line = 1; line <= 6; ++line) {
        auto [a, b] = g.board().line_entry_coords(line);
        for (Coord c : {a, b}) {
            TileMap xf = make_cell_map(L, I, mode, lerp_t, c);
            SDL_FPoint label = xf(0.5f, 0.5f);
            r.draw_text_centered(std::to_string(line), label.x, label.y - 24.0f,
                                 theme().terminal_fg);
        }
    }
}

}  // namespace linie2
