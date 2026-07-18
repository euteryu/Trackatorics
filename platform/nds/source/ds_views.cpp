#include "ds_views.h"

#include <cmath>
#include <cstdio>

#include "ds_gfx.h"

using namespace linie2;

namespace dsv {

// Which line (1..6) owns each terminal cell; 0 = not a terminal cell.
static int term_line[kGridRows][kGridCols];

// Player colors (RGB15 components), shared bottom/top.
static const struct { int r, g, b; } kPlayerCols[6] = {
    {31, 8, 8}, {8, 12, 31}, {31, 28, 6}, {8, 26, 10}, {22, 10, 28}, {31, 18, 4},
};

// ── Sidebar geometry (shared by draw + hit-test) ────────────────────────
static constexpr int kSideX = 184;
static constexpr int kHandX = 188, kHandW = 64, kHandH = 24, kHandStep = 26;
static inline int hand_slot_y(int i) { return 2 + i * kHandStep; }
static constexpr int kToolY = 132, kToolH = 26;
static constexpr int kActY = 160, kActH = 28;

// Dev tabs (FAST / LENS) in the board viewport's bottom-left corner — the
// least valuable board real estate, and the board pans out from under them.
static constexpr int kDevTabX = 2, kDevTabW = 32, kDevTabH = 11;
static constexpr int kDevFastY = 166, kDevLensY = 179;

void init_views(const Game& g) {
    for (int r = 0; r < kGridRows; ++r)
        for (int c = 0; c < kGridCols; ++c) term_line[r][c] = 0;
    for (int line = 1; line <= 6; ++line) {
        const auto& t = g.board().terminals()[line];
        for (const TerminalPair* p : {&t.side1, &t.side2}) {
            term_line[p->a.row][p->a.col] = line;
            term_line[p->b.row][p->b.col] = line;
        }
    }
    for (int i = 0; i < 6; ++i)
        dsg::set_sub_palette(dsg::SP_CAR0 + i, kPlayerCols[i].r,
                             kPlayerCols[i].g, kPlayerCols[i].b);
}

int cell_px(const View& v) { return v.overview ? kCellOver : kCellZoom; }

void clamp_scroll(View& v) {
    const int board_px = kGridCols * kCellZoom;  // 280
    int max_x = board_px - kBoardViewW;          // 96
    int max_y = board_px - 192;                  // 88
    if (v.scroll_x < 0) v.scroll_x = 0;
    if (v.scroll_y < 0) v.scroll_y = 0;
    if (v.scroll_x > max_x) v.scroll_x = max_x;
    if (v.scroll_y > max_y) v.scroll_y = max_y;
}

void scroll_to(View& v, Coord c) {
    v.scroll_x = c.col * kCellZoom + kCellZoom / 2 - kBoardViewW / 2;
    v.scroll_y = c.row * kCellZoom + kCellZoom / 2 - 192 / 2;
    clamp_scroll(v);
}

bool touch_to_cell(const View& v, int px, int py, Coord& out) {
    if (px >= kBoardViewW) return false;
    int cs = cell_px(v);
    int bx = px + (v.overview ? 0 : v.scroll_x);
    int by = py + (v.overview ? 0 : v.scroll_y);
    Coord c{by / cs, bx / cs};
    if (c.row < 0 || c.row >= kGridRows || c.col < 0 || c.col >= kGridCols)
        return false;
    out = c;
    return true;
}

int touch_to_hand_slot(int px, int py) {
    if (px < kSideX + 2) return -1;
    if (py < hand_slot_y(0)) return -1;
    int slot = (py - hand_slot_y(0)) / kHandStep;
    if (slot < 0 || slot > 4) return -1;
    if ((py - hand_slot_y(0)) - slot * kHandStep > kHandH) return -1;  // gap
    return slot;
}

SideButton touch_to_sidebar_button(int px, int py) {
    if (px < kSideX + 2) return SideButton::None;
    if (py >= kToolY && py < kToolY + kToolH) return SideButton::Tool;
    if (py >= kActY  && py < kActY + kActH)   return SideButton::Action;
    return SideButton::None;
}

int touch_to_dev_tab(int px, int py) {
    if (px < kDevTabX || px >= kDevTabX + kDevTabW) return -1;
    if (py >= kDevFastY && py < kDevFastY + kDevTabH) return 0;
    if (py >= kDevLensY && py < kDevLensY + kDevTabH) return 1;
    return -1;
}

u16 player_color16(int color_idx) {
    const auto& c = kPlayerCols[color_idx % 6];
    return dsg::rgb(c.r, c.g, c.b);
}

static void thick_dot(int x, int y, int tw, u16 col) {
    dsg::fill_rect(x - tw / 2, y - tw / 2, tw, tw, col);
}

// Draw one connection: opposite ports = straight bar through the cell,
// adjacent ports = a true quarter-circle arc around their shared corner —
// so curves read as curves, not as crossroad-like right angles.
static void draw_conn(Conn cn, int x, int y, int cs, int tw, u16 col) {
    int cx = x + cs / 2, cy = y + cs / 2;
    if (cn.a == opposite(cn.b)) {
        if (cn.a == Dir::N || cn.a == Dir::S)
            dsg::fill_rect(cx - tw / 2, y, tw, cs, col);
        else
            dsg::fill_rect(x, cy - tw / 2, cs, tw, col);
        return;
    }
    auto has = [&](Dir d) { return cn.a == d || cn.b == d; };
    float ox, oy, a0;  // arc center (cell corner) + start angle, y-down coords
    if (has(Dir::N) && has(Dir::E))      { ox = float(x + cs); oy = float(y);      a0 = 90.f;  }
    else if (has(Dir::E) && has(Dir::S)) { ox = float(x + cs); oy = float(y + cs); a0 = 180.f; }
    else if (has(Dir::S) && has(Dir::W)) { ox = float(x);      oy = float(y + cs); a0 = 270.f; }
    else                                 { ox = float(x);      oy = float(y);      a0 = 0.f;   }
    const float r = cs * 0.5f;
    const int steps = cs;  // ~1 px per sample
    for (int i = 0; i <= steps; ++i) {
        float th = (a0 + 90.f * i / steps) * 3.14159265f / 180.f;
        thick_dot(int(ox + cosf(th) * r + 0.5f), int(oy + sinf(th) * r + 0.5f),
                  tw, col);
    }
}

// Two-tone rails: dark track bed + lighter steel centerline.
static void draw_tracks(TileType t, int x, int y, int cs, u16 col) {
    EffectiveConns ec = effective_conns(t);
    int tw = cs >= kCellZoom ? 5 : 3;
    for (int i = 0; i < ec.count; ++i) draw_conn(ec.conns[i], x, y, cs, tw, col);
    if (tw >= 4) {
        u16 rail = dsg::rgb(16, 16, 18);
        for (int i = 0; i < ec.count; ++i)
            draw_conn(ec.conns[i], x, y, cs, 1, rail);
    }
}

static inline void bevel(int x, int y, int w, int h, u16 base, u16 lt, u16 dk) {
    dsg::fill_bevel(x, y, w, h, base, lt, dk);
}

// Red octagon-ish stop marker with a white core.
static void stop_marker(int cx, int cy, int d) {
    u16 red = dsg::rgb(29, 5, 5);
    dsg::fill_rect(cx - d / 2 + 1, cy - d / 2, d - 2, d, red);
    dsg::fill_rect(cx - d / 2, cy - d / 2 + 1, d, d - 2, red);
    dsg::fill_rect(cx - 1, cy - 1, 2, 2, dsg::rgb(31, 31, 31));
}

static void draw_cell(const Game& g, const View& v, Coord c, int x, int y,
                      int cs, const Player* human) {
    const Board& b = g.board();
    const auto& slot = b.at(c);
    char bld = b.building_at(c);

    if (bld != 0) {
        // Brick building card with a shadowed letter.
        bevel(x, y, cs, cs, dsg::rgb(17, 10, 6), dsg::rgb(22, 14, 9),
              dsg::rgb(10, 5, 3));
        dsg::draw_glyph(x + cs / 2 - 2, y + cs / 2 - 4, bld, dsg::rgb(6, 3, 2), 2);
        dsg::draw_glyph(x + cs / 2 - 3, y + cs / 2 - 5, bld, dsg::rgb(30, 27, 20), 2);
        // Lime ring on the human's own route stops (their turn only — same
        // privacy rule as the desktop HUD).
        if (human && g.active_player().id == human->id) {
            for (char s : human->route.stops)
                if (s == bld) {
                    dsg::rect_outline(x, y, cs, cs, dsg::rgb(14, 31, 8));
                    dsg::rect_outline(x + 1, y + 1, cs - 2, cs - 2,
                                      dsg::rgb(10, 24, 6));
                }
        }
        // No stop marker here: the red dot belongs to the stop-sign TILE
        // (has_stop_sign below), not to the building it serves.
        return;
    }

    if (slot.has_value()) {
        if (slot->is_terminal) {
            // Slate terminal with a white number chip.
            bevel(x, y, cs, cs, dsg::rgb(8, 9, 13), dsg::rgb(12, 13, 18),
                  dsg::rgb(4, 5, 8));
            draw_tracks(slot->type, x, y, cs, dsg::rgb(22, 22, 25));
            int line = term_line[c.row][c.col];
            if (line != 0) {
                dsg::fill_rect(x + 1, y + 1, 5, 7, dsg::rgb(28, 28, 30));
                dsg::draw_glyph(x + 2, y + 2, char('0' + line),
                                dsg::rgb(3, 3, 6), 1);
            }
        } else {
            // Cream tile face.
            bevel(x, y, cs, cs, dsg::rgb(26, 24, 20), dsg::rgb(30, 29, 26),
                  dsg::rgb(16, 14, 11));
            draw_tracks(slot->type, x, y, cs, dsg::rgb(7, 6, 6));
            if (slot->has_stop_sign)
                stop_marker(x + cs - 5, y + 5, cs >= kCellZoom ? 6 : 5);
        }
    } else if (b.playable(c)) {
        // Two-tone felt checkerboard.
        u16 felt = ((c.row + c.col) & 1) ? dsg::rgb(6, 10, 7) : dsg::rgb(5, 9, 6);
        dsg::fill_rect(x, y, cs, cs, felt);
        dsg::rect_outline(x, y, cs, cs, dsg::rgb(4, 7, 5));
    } else {
        dsg::fill_rect(x, y, cs, cs, dsg::rgb(4, 4, 6));
    }
}

void draw_bottom(const Game& g, const View& v) {
    int cs = cell_px(v);
    int sx = v.overview ? 0 : v.scroll_x;
    int sy = v.overview ? 0 : v.scroll_y;

    // Find the human player (first non-AI) for route highlighting.
    const Player* human = nullptr;
    for (const Player& p : g.players())
        if (!p.is_ai) { human = &p; break; }

    dsg::set_clip(0, 0, kBoardViewW, 192);
    dsg::fill_rect(0, 0, kBoardViewW, 192, dsg::rgb(2, 2, 3));

    for (int r = 0; r < kGridRows; ++r) {
        for (int c = 0; c < kGridCols; ++c) {
            int x = c * cs - sx, y = r * cs - sy;
            if (x + cs <= 0 || y + cs <= 0 || x >= kBoardViewW || y >= 192)
                continue;
            draw_cell(g, v, Coord{r, c}, x, y, cs, human);
        }
    }

    // Staged actions: amber outline (valid) / red (invalid).
    for (const auto& s : g.staged_actions()) {
        int x = s.coord.col * cs - sx, y = s.coord.row * cs - sy;
        dsg::rect_outline(x, y, cs, cs,
                          s.is_valid ? dsg::rgb(31, 24, 4) : dsg::rgb(31, 4, 4));
    }

    // Streetcars of driving players — little side-view trams, not squares.
    for (const Player& p : g.players()) {
        if (!p.streetcar) continue;
        int cx = p.streetcar->col * cs - sx, cy = p.streetcar->row * cs - sy;
        bool big = cs >= kCellZoom;
        int w = big ? 12 : 9, h = big ? 9 : 7;
        int x = cx + (cs - w) / 2, y = cy + (cs - h) / 2;
        u16 col = player_color16(p.color_idx);
        dsg::fill_rect(x + 1, y + h, w - 2, 1, dsg::rgb(1, 1, 1));  // shadow
        // Chamfered body in the player color.
        dsg::fill_rect(x + 1, y, w - 2, h, col);
        dsg::fill_rect(x, y + 1, w, h - 2, col);
        // Window band + dark undercarriage.
        dsg::fill_rect(x + 2, y + 2, w - 4, big ? 3 : 2, dsg::rgb(27, 30, 31));
        dsg::fill_rect(x + 1, y + h - 2, w - 2, 1, dsg::rgb(3, 3, 4));
        // White outline (chamfered) so it pops on any tile.
        u16 wt = dsg::rgb(31, 31, 31);
        dsg::fill_rect(x + 1, y - 1, w - 2, 1, wt);
        dsg::fill_rect(x + 1, y + h, w - 2, 1, wt);
        dsg::fill_rect(x - 1, y + 1, 1, h - 2, wt);
        dsg::fill_rect(x + w, y + 1, 1, h - 2, wt);
    }

    // Cursor: corner brackets on the last tapped cell.
    if (v.cursor.row >= 0) {
        int x = v.cursor.col * cs - sx, y = v.cursor.row * cs - sy;
        int L = cs / 3;
        u16 wt = dsg::rgb(31, 31, 31);
        for (int k = 0; k < 2; ++k) {
            int xx = x - 1 + k, yy = y - 1 + k, s = cs + 2 - 2 * k;
            dsg::fill_rect(xx, yy, L, 1, wt);
            dsg::fill_rect(xx + s - L, yy, L, 1, wt);
            dsg::fill_rect(xx, yy + s - 1, L, 1, wt);
            dsg::fill_rect(xx + s - L, yy + s - 1, L, 1, wt);
            dsg::fill_rect(xx, yy, 1, L, wt);
            dsg::fill_rect(xx, yy + s - L, 1, L, wt);
            dsg::fill_rect(xx + s - 1, yy, 1, L, wt);
            dsg::fill_rect(xx + s - 1, yy + s - L, 1, L, wt);
        }
    }

    // ── Dev tabs (FAST / LENS), corner of the board viewport ────────────
    {
        auto tab = [](int y, const char* s, bool on, u16 hot) {
            dsg::fill_rect(kDevTabX + 1, y + kDevTabH, kDevTabW - 1, 1,
                           dsg::rgb(1, 1, 1));
            dsg::fill_rect(kDevTabX, y, kDevTabW, kDevTabH,
                           on ? hot : dsg::rgb(3, 4, 6));
            dsg::rect_outline(kDevTabX, y, kDevTabW, kDevTabH,
                              on ? dsg::rgb(31, 31, 31) : dsg::rgb(10, 12, 16));
            u16 tc = on ? dsg::rgb(2, 3, 4) : dsg::rgb(15, 17, 21);
            dsg::draw_text(kDevTabX + (kDevTabW - dsg::text_width(s, 1)) / 2,
                           y + 3, s, tc, 1);
        };
        tab(kDevFastY, "FAST", v.fast_ai, dsg::rgb(12, 27, 31));
        tab(kDevLensY, "LENS", v.ai_lens, dsg::rgb(31, 24, 4));
    }

    // ── Hand sidebar (wood-plank panel with inset tile cards) ───────────
    dsg::set_clip(0, 0, 256, 192);
    for (int py = 0; py < 192; py += 24) {
        // Each plank: subtle top-lit gradient + a dark seam between planks.
        dsg::fill_vgrad(kSideX, py, 256 - kSideX, 23, 10, 7, 5, 8, 5, 3);
        dsg::fill_rect(kSideX, py + 23, 256 - kSideX, 1, dsg::rgb(5, 3, 2));
    }
    dsg::fill_rect(kSideX, 0, 2, 192, dsg::rgb(4, 2, 2));       // divider
    dsg::fill_rect(kSideX + 2, 0, 1, 192, dsg::rgb(13, 9, 6));  // lit edge

    // The sidebar always shows the human's hand (it's their console); it is
    // interactive only on their turn.
    if (human) {
        const Player& ap = *human;
        for (int i = 0; i < (int)ap.hand.size() && i < 5; ++i) {
            int yy = hand_slot_y(i);
            bool sel = (i == v.sel_hand);
            // Inset slot: dark top/left, lit bottom/right.
            dsg::fill_bevel(kHandX, yy, kHandW, kHandH, dsg::rgb(5, 3, 2),
                            dsg::rgb(3, 2, 1), dsg::rgb(12, 8, 5));
            TileType t = ap.hand[i];
            if (sel) t.rotation = v.rot;
            int tile = kHandH - 2;
            int tx = kHandX + kHandW - tile - 3;
            bevel(tx, yy + 1, tile, tile, dsg::rgb(26, 24, 20),
                  dsg::rgb(30, 29, 26), dsg::rgb(16, 14, 11));
            draw_tracks(t, tx, yy + 1, tile, dsg::rgb(7, 6, 6));
            // Slot number so the player can reference tiles.
            dsg::draw_glyph(kHandX + 4, yy + kHandH / 2 - 3,
                            char('1' + i), dsg::rgb(20, 16, 10), 2);
            if (sel) {
                dsg::rect_outline(kHandX, yy, kHandW, kHandH, dsg::rgb(31, 24, 6));
                dsg::rect_outline(kHandX + 1, yy + 1, kHandW - 2, kHandH - 2,
                                  dsg::rgb(24, 16, 3));
            }
        }
    }

    // ── Tool toggle (GRAB / PLACE) ──────────────────────────────────────
    dsg::draw_button(kHandX, kToolY, kHandW, kToolH,
                     v.pan_mode ? "GRAB" : "PLACE", v.pan_mode, true);

    // ── Context action button (END / ROLL) ──────────────────────────────
    const Player& ap = g.active_player();
    bool human_now = human && ap.id == human->id;
    bool laying = human_now && ap.state == PlayerState::LayingTrack &&
                  g.phase() == GamePhase::LayingTrack;
    bool driving = human_now && ap.state == PlayerState::Driving;
    const char* act = laying ? "END" : driving ? "ROLL" : "WAIT";
    dsg::draw_button(kHandX, kActY, kHandW, kActH, act, laying || driving,
                     laying || driving);
    // Remaining-action pips along the END button's base.
    if (laying)
        for (int i = 0; i < g.actions_left(); ++i) {
            dsg::fill_rect(kHandX + 6 + i * 11, kActY + kActH - 7, 7, 4,
                           dsg::rgb(12, 30, 14));
            dsg::rect_outline(kHandX + 6 + i * 11, kActY + kActH - 7, 7, 4,
                              dsg::rgb(5, 14, 6));
        }
}

void draw_ai_lens(const View& v, const AIMoveInsight* ins, int n) {
    if (!ins || n <= 0) return;
    int cs = cell_px(v);
    int sx = v.overview ? 0 : v.scroll_x;
    int sy = v.overview ? 0 : v.scroll_y;
    dsg::set_clip(0, 0, kBoardViewW, 192);
    int shown = n < 12 ? n : 12;
    for (int i = shown - 1; i >= 0; --i) {  // draw best last so it's on top
        const AIMoveInsight& m = ins[i];
        int x = m.coord.col * cs - sx, y = m.coord.row * cs - sy;
        if (x + cs <= 0 || y + cs <= 0 || x >= kBoardViewW || y >= 192) continue;
        // Amber stipple, hotter for better-ranked moves.
        int heat = shown - i;
        int r = 16 + heat, gr = 5 + heat;
        u16 c = dsg::rgb(r > 31 ? 31 : r, gr > 31 ? 31 : gr, 2);
        for (int yy = y + 1; yy < y + cs - 1; ++yy)
            for (int xx = x + 1 + ((yy ^ x) & 1); xx < x + cs - 1; xx += 2)
                dsg::fill_rect(xx, yy, 1, 1, c);
        if (m.chosen) {
            dsg::rect_outline(x, y, cs, cs, dsg::rgb(14, 31, 8));
            dsg::rect_outline(x + 1, y + 1, cs - 2, cs - 2, dsg::rgb(8, 22, 5));
        } else if (i < 5) {
            dsg::draw_glyph(x + 3, y + 3, char('1' + i), dsg::rgb(1, 1, 1), 1);
            dsg::draw_glyph(x + 2, y + 2, char('1' + i), dsg::rgb(31, 31, 31), 1);
        }
    }
    dsg::set_clip(0, 0, 256, 192);
}

void draw_die_overlay(const View&, DieFace face, int t, bool settled) {
    const int d = 40;
    int x = kBoardViewW / 2 - d / 2, y = 96 - d / 2;
    static const int kBounce[8] = {0, -3, -5, -6, -5, -3, 0, 1};
    if (!settled) y += kBounce[(t / 2) % 8];

    // Ground shadow (fixed while the die bounces above it).
    dsg::fill_rect(x + 4, 96 + d / 2 + 2, d - 8, 3, dsg::rgb(1, 1, 1));

    // Ivory body, rounded corners, lit top edge + shaded bottom.
    dsg::fill_rect(x + 3, y, d - 6, d, dsg::rgb(29, 29, 26));
    dsg::fill_rect(x, y + 3, d, d - 6, dsg::rgb(29, 29, 26));
    dsg::fill_rect(x + 1, y + 1, d - 2, d - 2, dsg::rgb(29, 29, 26));
    dsg::fill_rect(x + 3, y, d - 6, 2, dsg::rgb(31, 31, 30));
    dsg::fill_rect(x + 3, y + d - 3, d - 6, 3, dsg::rgb(23, 23, 20));
    // Chamfered outline.
    u16 ol = dsg::rgb(7, 7, 9);
    dsg::fill_rect(x + 3, y - 1, d - 6, 1, ol);
    dsg::fill_rect(x + 3, y + d, d - 6, 1, ol);
    dsg::fill_rect(x - 1, y + 3, 1, d - 6, ol);
    dsg::fill_rect(x + d, y + 3, 1, d - 6, ol);

    if (face == DieFace::Stop) {
        // The halt face: big red H.
        dsg::draw_glyph(x + (d - 15) / 2, y + (d - 25) / 2, 'H',
                        dsg::rgb(25, 4, 4), 5);
    } else {
        int n = (int)face;
        u16 pip = dsg::rgb(4, 5, 8);
        auto dot = [&](int px, int py) {
            dsg::fill_rect(x + px - 3, y + py - 3, 7, 7, pip);
            dsg::fill_rect(x + px - 2, y + py - 3, 5, 1, dsg::rgb(9, 10, 13));
        };
        if (n == 1 || n == 3) dot(d / 2, d / 2);
        if (n >= 2) { dot(11, 11); dot(d - 11, d - 11); }
        if (n >= 4) { dot(d - 11, 11); dot(11, d - 11); }
    }

    // Settled: pulsing gold ring announcing the result.
    if (settled && ((t >> 2) & 1) == 0) {
        u16 au = dsg::rgb(31, 24, 4);
        dsg::rect_outline(x - 3, y - 3, d + 6, d + 6, au);
        dsg::rect_outline(x - 4, y - 4, d + 8, d + 8, dsg::rgb(20, 15, 3));
    }
}

void draw_minimap(const Game& g, const View& v) {
    const int MX = 196, MY = 4, MC = 4;  // top-right of the top screen
    const Board& b = g.board();
    // Framed map card: thin light outline around a dark border pad.
    dsg::sub_outline(MX - 3, MY - 3, kGridCols * MC + 6, kGridRows * MC + 6,
                     dsg::SP_FRAME);
    dsg::sub_fill(MX - 2, MY - 2, kGridCols * MC + 4, kGridRows * MC + 4,
                  dsg::SP_MAP_BORDER);
    for (int r = 0; r < kGridRows; ++r) {
        for (int c = 0; c < kGridCols; ++c) {
            Coord co{r, c};
            u8 pi;
            char bld = b.building_at(co);
            const auto& slot = b.at(co);
            if (bld != 0)              pi = dsg::SP_MAP_BUILDING;
            else if (slot.has_value())
                pi = slot->has_stop_sign ? dsg::SP_MAP_STOP
                   : slot->is_terminal   ? dsg::SP_MAP_TERMINAL
                                         : dsg::SP_MAP_TILE;
            else if (b.playable(co))   pi = dsg::SP_MAP_EMPTY;
            else                       pi = dsg::SP_MAP_BORDER;
            dsg::sub_fill(MX + c * MC, MY + r * MC, MC, MC, pi);
        }
    }
    for (const Player& p : g.players())
        if (p.streetcar)
            dsg::sub_fill(MX + p.streetcar->col * MC, MY + p.streetcar->row * MC,
                          MC, MC, dsg::SP_CAR0 + p.color_idx % 6);
    // Viewport rectangle (zoomed mode only).
    if (!v.overview) {
        int x = MX + v.scroll_x * MC / kCellZoom;
        int y = MY + v.scroll_y * MC / kCellZoom;
        int w = kBoardViewW * MC / kCellZoom;
        int h = 192 * MC / kCellZoom;
        dsg::sub_outline(x, y, w, h, dsg::SP_VIEW);
    }
    dsg::flush_sub();
}

static const char* phase_name(GamePhase ph) {
    switch (ph) {
        case GamePhase::Setup:       return "SETUP";
        case GamePhase::LayingTrack: return "LAYING";
        case GamePhase::Driving:     return "DRIVING";
        case GamePhase::Auction:     return "AUCTION";
        case GamePhase::GameOver:    return "GAME OVER";
    }
    return "?";
}

// Night-sky backdrop shared by the HUD (and matching the bottom screen's
// menu art): banded gradient with dithered seams + a sparse star field.
static void sub_backdrop() {
    dsg::sub_fill(0, 0, 256, 72, dsg::SP_BG);
    dsg::sub_fill(0, 72, 256, 60, dsg::SP_BG2);
    dsg::sub_fill(0, 132, 256, 60, dsg::SP_BG3);
    for (int x = 0; x < 256; x += 2) {           // dithered band seams
        dsg::sub_px(x + 1, 71, dsg::SP_BG2);
        dsg::sub_px(x, 72, dsg::SP_BG);
        dsg::sub_px(x + 1, 131, dsg::SP_BG3);
        dsg::sub_px(x, 132, dsg::SP_BG2);
    }
    for (int i = 0; i < 24; ++i)
        dsg::sub_px((i * 89 + 31) & 255, (i * 61 + 11) % 188,
                    i % 5 == 0 ? dsg::SP_DIM : dsg::SP_FRAME);
}

// Card panel: shadow + body + lit top edge.
static void sub_card(int x, int y, int w, int h) {
    dsg::sub_fill(x + 2, y + h, w, 2, dsg::SP_SHADOW);
    dsg::sub_fill(x, y, w, h, dsg::SP_PANEL);
    dsg::sub_fill(x, y, w, 1, dsg::SP_PANEL_LT);
    dsg::sub_fill(x, y + h - 1, w, 1, dsg::SP_PANEL_DK);
    dsg::sub_outline(x, y, w, h, dsg::SP_PANEL_LT);
    dsg::sub_fill(x + 1, y + 1, w - 2, h - 2, dsg::SP_PANEL);
    dsg::sub_fill(x + 1, y + 1, w - 2, 1, dsg::SP_PANEL_LT);
}

// Small colored chip with dark text, e.g. phase / player-state badges.
static void sub_chip(int x, int y, const char* s, u8 col) {
    int w = dsg::text_width(s, 1) + 6;
    dsg::sub_fill(x + 1, y, w - 2, 9, col);
    dsg::sub_fill(x, y + 1, w, 7, col);
    dsg::sub_text(x + 3, y + 2, s, dsg::SP_PANEL_DK, 1);
}

void draw_hud(const Game& g, const View& v, const std::string& status) {
    char buf[48];
    sub_backdrop();

    // ── Header bar ──────────────────────────────────────────────────────
    dsg::sub_fill(0, 0, 190, 18, dsg::SP_PANEL_DK);
    dsg::sub_fill(0, 18, 190, 1, dsg::SP_GOLD_DK);
    dsg::sub_text_sh(6, 4, "TRACKATORICS", dsg::SP_GOLD, dsg::SP_SHADOW, 2);
    const char* mode = g.economy_mode() ? "ECONOMY" : "CLASSIC";
    dsg::sub_text(186 - dsg::text_width(mode, 1), 6, mode, dsg::SP_DIM, 1);

    // ── Phase / turn strip ──────────────────────────────────────────────
    u8 pc = dsg::SP_AMBER;
    if (g.phase() == GamePhase::Driving)  pc = dsg::SP_GREEN;
    if (g.phase() == GamePhase::Auction)  pc = dsg::SP_CYAN;
    if (g.phase() == GamePhase::GameOver) pc = dsg::SP_RED;
    sub_chip(6, 24, phase_name(g.phase()), pc);
    sprintf(buf, "TURN %d - ROUND %d", g.turn_count(), g.round_count());
    dsg::sub_text(64, 26, buf, dsg::SP_DIM, 1);
    if (g.phase() == GamePhase::LayingTrack)
        for (int i = 0; i < g.actions_left(); ++i)
            dsg::sub_fill(160 + i * 8, 26, 5, 5, dsg::SP_GREEN);

    // ── Conductors card ─────────────────────────────────────────────────
    int n = (int)g.players().size();
    int cy = 40, ch = 18 + n * 13 + 4;
    sub_card(4, cy, 184, ch);
    dsg::sub_text(10, cy + 5, "CONDUCTORS", dsg::SP_GOLD_DK, 1);
    dsg::sub_fill(10, cy + 13, 172, 1, dsg::SP_PANEL_LT);
    for (int i = 0; i < n; ++i) {
        const Player& p = g.players()[i];
        int y = cy + 18 + i * 13;
        bool act = (i == g.active_player_index());
        if (act) {
            dsg::sub_fill(7, y - 2, 178, 11, dsg::SP_PANEL_DK);
            dsg::sub_fill(7, y - 2, 2, 11, dsg::SP_GOLD);
        }
        dsg::sub_fill(14, y, 7, 7, dsg::SP_CAR0 + p.color_idx % 6);
        dsg::sub_outline(14, y, 7, 7, dsg::SP_SHADOW);
        dsg::sub_text(26, y + 1, p.name.c_str(),
                      act ? dsg::SP_TEXT : dsg::SP_DIM, 1);
        // Privacy: AI line numbers stay hidden while they are still laying.
        char lb[4] = "L?";
        if (!p.is_ai || p.state != PlayerState::LayingTrack)
            { lb[1] = char('0' + p.line.line); lb[2] = 0; }
        dsg::sub_text(106, y + 1, lb, dsg::SP_TEXT, 1);
        const char* st = "LAY"; u8 sc = dsg::SP_AMBER;
        if (p.state == PlayerState::Driving)  { st = "DRV"; sc = dsg::SP_GREEN; }
        if (p.state == PlayerState::Finished) {
            if (p.eliminated) { st = "OUT"; sc = dsg::SP_RED; }
            else              { st = "FIN"; sc = dsg::SP_CYAN; }
        }
        dsg::sub_text(130, y + 1, st, sc, 1);
        sprintf(buf, "H%d", (int)p.hand.size());
        dsg::sub_text(162, y + 1, buf, dsg::SP_DIM, 1);
    }

    // ── Your route card ─────────────────────────────────────────────────
    const Player* human = nullptr;
    for (const Player& p : g.players())
        if (!p.is_ai) { human = &p; break; }
    int ry = cy + ch + 8;
    if (human && ry + 30 < 164) {
        sub_card(4, ry, 184, 30);
        dsg::sub_text(10, ry + 5, "YOUR ROUTE", dsg::SP_GOLD_DK, 1);
        char stops[24]; int sn = 0;
        for (char s : human->route.stops) {
            if (sn) stops[sn++] = '-';
            stops[sn++] = s;
        }
        stops[sn] = 0;
        sprintf(buf, "LINE %d VIA %s", human->line.line, stops);
        dsg::sub_text(10, ry + 17, buf, dsg::SP_TEXT, 1);
    }

    // ── Decorative rail running down the spare right column ─────────────
    for (int y = 70; y < 158; y += 8)
        dsg::sub_fill(214, y, 18, 2, dsg::SP_PANEL_LT);
    dsg::sub_fill(217, 66, 2, 94, dsg::SP_FRAME);
    dsg::sub_fill(227, 66, 2, 94, dsg::SP_FRAME);

    // ── Status strip + key hints ────────────────────────────────────────
    sub_card(4, 164, 248, 16);
    dsg::sub_fill(10, 168, 6, 6, pc);                 // phase-colored lamp
    dsg::sub_text(22, 169, status.c_str(), dsg::SP_TEXT, 1);
    const char* keys = g.phase() == GamePhase::GameOver
        ? "SEE THE TOUCH SCREEN"
        : "START:PAUSE B:UNDO L/R:ROT X:MUTE";
    dsg::sub_text((256 - dsg::text_width(keys, 1)) / 2, 185, keys,
                  dsg::SP_DIM, 1);

    // Minimap last (draws its frame over the backdrop) — flushes for us.
    draw_minimap(g, v);
}

}  // namespace dsv
