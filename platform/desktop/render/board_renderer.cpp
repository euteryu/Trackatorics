#include "render/board_renderer.hpp"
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

// ── AnimState ────────────────────────────────────────────────────────────────

void AnimState::tick(float dt) {
    hover_phase += dt;
    for (auto it = place_anim.begin(); it != place_anim.end();) {
        it->second += dt * 3.0f;
        if (it->second >= 1.0f) it = place_anim.erase(it);
        else ++it;
    }
    if (hand_deal_t < 1.0f) hand_deal_t = std::min(1.0f, hand_deal_t + dt * 1.4f);
}
void AnimState::on_place(Coord c) { place_anim[c.row * 1000 + c.col] = 0.0f; }
float AnimState::get_place(Coord c) const {
    auto it = place_anim.find(c.row * 1000 + c.col);
    return it == place_anim.end() ? 1.0f : std::min(1.0f, it->second);
}
float AnimState::deal_progress(int slot_idx) const {
    if (hand_deal_t >= 1.0f) return 1.0f;
    // Per-slot stagger: slot i starts when raw_t >= i * 0.08, all finish at raw_t=1.
    float local = (hand_deal_t - slot_idx * 0.08f) / std::max(0.01f, 1.0f - 4 * 0.08f);
    return std::clamp(local, 0.0f, 1.0f);
}

// ── Layout ───────────────────────────────────────────────────────────────────

BoardLayout compute_layout(int screen_w, int screen_h, int num_players,
                           float mode_panel_reserve) {
    BoardLayout L{};
    const float mg       = 12.0f;
    // Use an estimate for right_w to size the board, then fill the actual remainder.
    const float approx_rw = std::max(500.0f, (float)screen_w * 0.325f);

    float avail_w   = (float)screen_w - approx_rw - mg * 3.0f;
    float avail_h   = (float)screen_h - mg * 2.0f;
    float board_sz  = std::min(avail_w, avail_h);
    L.cell_size     = std::floor(board_sz / kGridCols);
    float side      = L.cell_size * kGridCols;
    float board_y   = mg + (avail_h - side) * 0.5f;
    L.board_rect    = {mg, board_y, side, side};

    float rx        = mg + side + mg;
    float right_w   = (float)screen_w - rx;  // fill all remaining screen width
    float panel_h   = (float)screen_h - 2.0f * mg;
    L.right_panel   = {rx, mg, right_w, panel_h};

    // Active player card — tall enough to avoid label/tile overlap
    const float card_h  = 264.0f;
    L.active_card_rect  = {rx, mg, right_w, card_h};

    const float h_pad   = 10.0f;
    const float tgap    = 8.0f;
    float max_ts        = (right_w - 2.0f * h_pad - 4.0f * tgap) / 5.0f;
    L.active_tile_size  = std::min(88.0f, std::max(52.0f, max_ts));
    float hand_y        = mg + card_h - h_pad - L.active_tile_size;
    L.active_hand_rect  = {rx + h_pad, hand_y, right_w - 2.0f * h_pad, L.active_tile_size};

    // Info bar at bottom
    const float info_h  = 54.0f;
    float info_y        = mg + panel_h - info_h;
    L.info_bar_rect     = {rx, info_y, right_w, info_h};

    // Other player rows — leave a fixed strip at the bottom for the shortcuts
    // panel so it's always visible regardless of player count, plus optional
    // extra space for a mode-specific panel (market / contract pool) above it.
    const float shortcuts_reserve = 158.0f;
    float others_start  = mg + card_h + 8.0f;
    float others_end    = info_y - 8.0f - shortcuts_reserve - mode_panel_reserve;
    L.sidebar_panel_bottom = info_y - 4.0f - 154.0f - 8.0f;
    int n_others        = std::max(1, num_players - 1);
    // Generous rows when there's space; 52px min keeps name+tiles readable.
    L.other_player_row_h = std::min(180.0f, std::max(52.0f,
        (others_end - others_start) / (float)n_others));
    L.small_tile_size   = std::min(100.0f, std::max(30.0f, L.other_player_row_h * 0.60f));

    // Legacy
    L.hand_rect      = L.active_hand_rect;
    L.hud_rect       = L.active_card_rect;
    L.hand_tile_size = L.active_tile_size;
    L.hand_columns   = 5;
    return L;
}

// ── Public interface ──────────────────────────────────────────────────────────

SDL_FRect end_turn_button_rect(const BoardLayout& L, const Game& g) {
    if (g.phase() != GamePhase::LayingTrack) return {0, 0, 0, 0};
    if (g.active_player().state != PlayerState::LayingTrack &&
        g.active_player().state != PlayerState::Driving) return {0, 0, 0, 0};
    if (g.active_player().is_ai) return {0, 0, 0, 0};
    // Button now lives in the shortcuts strip, anchored from the info bar up.
    float ey   = L.info_bar_rect.y - 4.0f;
    float sy   = ey - 154.0f + 22.0f;  // matches draw_shortcuts_strip y after header
    float bw   = L.right_panel.w - 24.0f;
    float bx   = L.right_panel.x + 12.0f;
    return {bx, sy, bw, 36.0f};
}

SDL_FRect hand_slot_rect(const BoardLayout& L, int i) {
    const float pad = 8.0f;
    float ts  = L.active_tile_size;
    float total = 5.0f * ts + 4.0f * pad;
    float x0 = L.active_hand_rect.x + (L.active_hand_rect.w - total) * 0.5f;
    return {x0 + (float)i * (ts + pad), L.active_hand_rect.y, ts, ts};
}

int screen_to_hand_index(const BoardLayout& L, const Game& game, float px, float py) {
    int n = (int)game.active_player().hand.size();
    for (int i = 0; i < n; ++i) {
        SDL_FRect rect = hand_slot_rect(L, i);
        if (px >= rect.x && py >= rect.y && px < rect.x+rect.w && py < rect.y+rect.h)
            return i;
    }
    return -1;
}

std::optional<Coord> screen_to_coord(const BoardLayout& L, ViewMode mode,
                                     float lerp_t, float px, float py) {
    if (px < L.board_rect.x || py < L.board_rect.y ||
        px >= L.board_rect.x + L.board_rect.w ||
        py >= L.board_rect.y + L.board_rect.h)
        return std::nullopt;
    if (mode == ViewMode::TopDown && lerp_t <= 0.5f) {
        int col = (int)((px - L.board_rect.x) / L.cell_size);
        int row = (int)((py - L.board_rect.y) / L.cell_size);
        if (row < 0 || row >= kGridRows || col < 0 || col >= kGridCols) return std::nullopt;
        return Coord{row, col};
    }
    IsoParams I = compute_iso(L);
    float dx = px - I.cx;
    float dy = py - I.cy + I.hh;
    float a = dx / I.hw, b = dy / I.hh;
    int col = (int)std::round((a + b) * 0.5f);
    int row = (int)std::round((b - a) * 0.5f);
    if (row < 0 || row >= kGridRows || col < 0 || col >= kGridCols) return std::nullopt;
    return Coord{row, col};
}

SDL_FPoint cell_center_screen(const BoardLayout& L, ViewMode mode, float lerp_t, Coord c) {
    IsoParams I = compute_iso(L);
    TileMap xf  = make_cell_map(L, I, mode, lerp_t, c);
    return xf(0.5f, 0.5f);
}

void draw_board_and_hud(Renderer& r, const BoardLayout& L, const Game& g,
                        const DrawParams& p) {
    // ── Board ─────────────────────────────────────────────────────────────────
    r.fill_rect(L.board_rect, theme().board_bg);
    r.draw_rect(L.board_rect, theme().tile_edge);

    IsoParams I   = compute_iso(L);
    float th_hint = thickness_hint_for(L, p.mode, p.view_lerp_t);

    std::vector<Coord> order;
    order.reserve(kGridRows * kGridCols);
    for (int row = 0; row < kGridRows; ++row)
        for (int col = 0; col < kGridCols; ++col)
            order.push_back({row, col});
    if (p.mode == ViewMode::Iso || p.view_lerp_t > 0.001f) {
        std::sort(order.begin(), order.end(), [](Coord a, Coord b) {
            return (a.row + a.col) < (b.row + b.col);
        });
    }

    for (Coord c : order) {
        TileMap xf = make_cell_map(L, I, p.mode, p.view_lerp_t, c);
        const auto& slot = g.board().at(c);
        if (slot) {
            int pcolor = -1;
            if (slot->is_terminal) {
                for (int line = 1; line <= 6; ++line) {
                    auto [aa, bb] = g.board().line_entry_coords(line);
                    if (c == aa || c == bb) {
                        for (auto& pl : g.players()) {
                            if (pl.line.line != line) continue;
                            bool revealed = p.dev_mode ||
                                            pl.state == PlayerState::Driving ||
                                            pl.state == PlayerState::Finished ||
                                            pl.eliminated;
                            if (revealed) pcolor = pl.id;
                        }
                    }
                }
            }
            TileDrawOpts opts;
            opts.show_stop        = slot->has_stop_sign;
            opts.is_terminal      = slot->is_terminal;
            opts.player_color_idx = pcolor;
            opts.thickness_hint   = th_hint;
            opts.seed             = (float)(c.row * 31 + c.col * 7);
            opts.anim_t           = p.anim ? p.anim->get_place(c) : 1.0f;
            draw_tile_geom(r, slot->type, xf, opts);
        } else {
            draw_empty_cell_geom(r, xf, g.board().playable(c));
        }
    }

    draw_buildings(r, L, I, g, p.mode, p.view_lerp_t, p.dev_mode,
                   p.anim ? p.anim->hover_phase : 0.0f);
    draw_terminals_overlay(r, L, I, g, p.mode, p.view_lerp_t);

    // Streetcars back-to-front
    std::vector<const Player*> ps;
    for (const auto& pl : g.players())
        if (pl.streetcar) ps.push_back(&pl);
    std::sort(ps.begin(), ps.end(), [](const Player* a, const Player* b) {
        if (!a->streetcar || !b->streetcar) return false;
        return (a->streetcar->row + a->streetcar->col) <
               (b->streetcar->row + b->streetcar->col);
    });
    for (const Player* pl : ps)
        draw_streetcar(r, L, I, g, *pl, p.mode, p.view_lerp_t, &p);

    // Ghost preview — gently pulses so it reads as "preview, not committed".
    if (g.phase() == GamePhase::LayingTrack && p.hover && p.selected_hand >= 0 &&
        p.selected_hand < (int)g.active_player().hand.size()) {
        TileType t = g.active_player().hand[p.selected_hand];
        t.rotation = ((p.selected_rotation % 4) + 4) & 3;
        float ph     = p.anim ? p.anim->hover_phase : 0.0f;
        float pulse  = 0.85f + 0.15f * std::sin(ph * 4.5f);
        TileMap xf_base = make_cell_map(L, I, p.mode, p.view_lerp_t, *p.hover);
        // Apply a tiny breathing scale around (0.5, 0.5) for the ghost only.
        TileMap xf = [xf_base, pulse](float u, float v) -> SDL_FPoint {
            float du = u - 0.5f, dv = v - 0.5f;
            return xf_base(0.5f + du * pulse, 0.5f + dv * pulse);
        };
        bool valid = p.exchange_mode
            ? check_exchange(g.board(), t, *p.hover).ok
            : check_placement(g.board(), t, *p.hover).ok;
        TileDrawOpts opts;
        opts.ghost = true; opts.selected = valid; opts.thickness_hint = th_hint;
        opts.seed = (float)(p.hover->row * 31 + p.hover->col * 7);
        if (g.board().at(*p.hover) && !p.exchange_mode) {
            SDL_FPoint q[4] = {xf(0,0), xf(1,0), xf(1,1), xf(0,1)};
            r.fill_polygon(q, 4, {200,60,60,90});
        } else {
            draw_tile_geom(r, t, xf, opts);
            if (!valid) {
                SDL_FPoint q[4] = {xf(0,0), xf(1,0), xf(1,1), xf(0,1)};
                r.fill_polygon(q, 4, {200,60,60,70});
            }
        }
    }

    // ── Staged-tile overlays ─────────────────────────────────────────────
    // Tiles that were placed/exchanged this turn are still pending until the
    // player ends the turn. Outline them in the player's colour; for invalid
    // stages, highlight the SPECIFIC edges that don't yet connect — so the
    // player can see exactly where a partner tile needs to go.
    for (const auto& s : g.staged_actions()) {
        TileMap xf2 = make_cell_map(L, I, p.mode, p.view_lerp_t, s.coord);
        SDL_FPoint q[4] = {xf2(0.05f, 0.05f), xf2(0.95f, 0.05f),
                           xf2(0.95f, 0.95f), xf2(0.05f, 0.95f)};
        SDL_Color pcol = theme().player_colors[g.active_player().color_idx % 6];
        float ph = p.anim ? p.anim->hover_phase : 0.0f;
        Uint8 outline_a = (Uint8)(160 + 60 * std::sin(ph * 4.0f));
        SDL_Color outline{pcol.r, pcol.g, pcol.b, outline_a};
        r.draw_polygon(q, 4, outline, 2.5f);
        if (!s.is_valid) {
            // Light red wash so the stage is visibly "wrong" at a glance.
            r.fill_polygon(q, 4, {220, 60, 60, 50});
            // Compute which edges are unsatisfied and pulse them red.
            TileType t = s.handTile;
            t.rotation = s.applied_rotation;
            auto ec = effective_conns(t);
            Uint8 edge_a = (Uint8)(190 + 50 * std::sin(ph * 5.0f));
            SDL_Color edge_col{255, 90, 90, edge_a};
            for (Dir d : kAllDirs) {
                bool out = ec.has(d);
                auto [dr, dc] = delta(d);
                Coord nb{s.coord.row + dr, s.coord.col + dc};
                bool edge_ok;
                if (!g.board().in_bounds(nb)) {
                    edge_ok = !out;
                } else if (g.board().at(nb).has_value()) {
                    bool back = effective_conns(g.board().at(nb)->type).has(opposite(d));
                    edge_ok = (out == back);
                } else {
                    edge_ok = !out ||
                              (g.board().playable(nb) && g.board().building_at(nb) == 0);
                }
                if (edge_ok) continue;
                // Draw a thick red bar along the offending edge.
                SDL_FPoint a{0, 0}, b{0, 0};
                switch (d) {
                    case Dir::N: a = xf2(0.05f, 0.05f); b = xf2(0.95f, 0.05f); break;
                    case Dir::E: a = xf2(0.95f, 0.05f); b = xf2(0.95f, 0.95f); break;
                    case Dir::S: a = xf2(0.95f, 0.95f); b = xf2(0.05f, 0.95f); break;
                    case Dir::W: a = xf2(0.05f, 0.95f); b = xf2(0.05f, 0.05f); break;
                }
                // Soft outer glow underneath.
                r.draw_line(a.x, a.y, b.x, b.y, {255, 90, 90, 90}, 9.0f);
                r.draw_line(a.x, a.y, b.x, b.y, edge_col, 4.5f);
                // Small triangular "needs partner" arrow pointing outward.
                float mx = (a.x + b.x) * 0.5f;
                float my = (a.y + b.y) * 0.5f;
                auto [dr2, dc2] = delta(d);
                float nx = (float)dc2, ny = (float)dr2;
                float spikes = 7.0f;
                SDL_FPoint tri[3] = {
                    {mx + nx * spikes,            my + ny * spikes},
                    {mx - ny * spikes * 0.6f,     my + nx * spikes * 0.6f},
                    {mx + ny * spikes * 0.6f,     my - nx * spikes * 0.6f},
                };
                r.fill_polygon(tri, 3, edge_col);
            }
        }
    }

    // Stop sign flash
    if (p.stop_flash_coord && p.stop_flash_t > 0.0f) {
        TileMap xf = make_cell_map(L, I, p.mode, p.view_lerp_t, *p.stop_flash_coord);
        SDL_FPoint center = xf(0.5f, 0.5f);
        float t2 = std::clamp(p.stop_flash_t, 0.0f, 1.0f);
        for (int k = 0; k < 2; ++k) {
            float phase = std::fmod(t2 + k * 0.5f, 1.0f);
            if (phase < 0.05f) continue;
            float radius = L.cell_size * (0.30f + (1.0f - phase) * 0.55f);
            float thick  = std::max(2.0f, L.cell_size * 0.06f);
            int seg = 32;
            for (int i = 0; i < seg; ++i) {
                float a0 = (float)i / seg * 6.28318f;
                float a1 = (float)(i+1) / seg * 6.28318f;
                r.draw_line(center.x + std::cos(a0)*radius, center.y + std::sin(a0)*radius,
                            center.x + std::cos(a1)*radius, center.y + std::sin(a1)*radius,
                            SDL_Color{220,80,80,(Uint8)(220*phase*0.85f)}, thick);
            }
        }
    }

    // ── Right panel ───────────────────────────────────────────────────────────
    // Panel background fill
    r.fill_rect(L.right_panel, theme().panel_bg);
    r.draw_rect(L.right_panel, theme().panel_border);

    draw_active_card(r, L, g, p);
    draw_other_players(r, L, g, p.dev_mode);
    // Mode-specific panel (if any) sits above the always-visible controls
    // strip — Economy/First Class players still need END TURN + key hints.
    switch (g.mode().sidebar_kind()) {
        case SidebarKind::EconomyMarket:
            draw_economy_market_panel(r, L, g, p);
            break;
        case SidebarKind::ContractPool:
            draw_first_class_contract_panel(r, L, g, p);
            break;
        case SidebarKind::Shortcuts:
        default:
            break;
    }
    draw_shortcuts_strip(r, L, g, p);
    draw_info_bar(r, L, g);
}

}  // namespace linie2
