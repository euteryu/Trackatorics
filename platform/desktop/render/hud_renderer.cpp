#include "render/board_renderer_impl.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "core/mode/first_class_mode.hpp"
#include "core/mode/game_mode.hpp"
#include "core/rules.hpp"
#include "render/easings.hpp"
#include "render/theme.hpp"
#include "render/tile_renderer.hpp"

namespace linie2 {

// ── Progress bar ─────────────────────────────────────────────────────────────

void draw_progress_bar(Renderer& r, float x, float y, float w, float h,
                       int progress, int total, SDL_Color col) {
    if (total <= 0) return;
    r.fill_rect({x, y, w, h}, {16, 22, 30, 255});
    r.draw_rect({x, y, w, h}, {60, 78, 100, 255});
    if (total > 32) {
        float fill = std::clamp((float)progress/(float)total, 0.0f, 1.0f) * (w - 4);
        r.fill_rect({x+2, y+2, fill, h-4}, col);
    } else {
        float sw2 = (w - 4) / (float)total;
        for (int i = 0; i < total; ++i) {
            SDL_FRect seg{x+2+i*sw2+1, y+2, sw2-1, h-4};
            r.fill_rect(seg, (i < progress) ? col : SDL_Color{30,38,50,255});
        }
    }
    r.draw_line(x+2, y+2, x+w-2, y+2, {255,255,255,30}, 1.0f);
}

// ── Right panel — active player card ─────────────────────────────────────────

void draw_active_card(Renderer& r, const BoardLayout& L, const Game& g,
                      const DrawParams& p) {
    const auto& pl  = g.active_player();
    SDL_Color   pc  = theme().player_colors[pl.color_idx % 6];
    SDL_FRect   card = L.active_card_rect;

    // Background + border
    r.fill_rect(card, theme().panel_bg);
    r.draw_rect(card, theme().panel_border);

    // Colour header band
    SDL_Color band = pc;
    band.a = 230;
    r.fill_rect({card.x, card.y, card.w, 9.0f}, band);

    // ── Content ──────────────────────────────────────────────────────────────
    float x  = card.x + 14.0f;
    float y  = card.y + 9.0f + 10.0f;   // below band + top pad

    // Name row
    r.fill_circle(x + 7.0f, y + 11.0f, 7.0f, pc);
    r.fill_circle(x + 7.0f, y + 11.0f, 4.5f,
                  {(Uint8)(pc.r*0.4f),(Uint8)(pc.g*0.4f),(Uint8)(pc.b*0.4f),255});

    std::string name_str = pl.name;
    if (pl.is_ai) name_str += "  CPU";
    r.draw_text(name_str, x + 20.0f, y, theme().hud_text);

    // State badge (right-aligned)
    std::string state_str;
    SDL_Color   state_col;
    if (pl.eliminated) {
        state_str = "ELIM"; state_col = {220,80,80,255};
    } else if (pl.state == PlayerState::Driving) {
        state_str = "DRIVING"; state_col = {80,220,140,255};
    } else if (pl.state == PlayerState::Finished) {
        state_str = "FINISHED"; state_col = {220,200,80,255};
    } else {
        state_str = "YOUR TURN"; state_col = pc;
    }
    float bw2 = 0, bh2 = 0;
    r.measure_text(state_str, bw2, bh2);
    float badge_x = card.x + card.w - bw2 - 16.0f;
    r.fill_rect({badge_x-4, y-1, bw2+8, bh2+2},
                {state_col.r, state_col.g, state_col.b, 38});
    r.draw_text(state_str, badge_x, y, state_col);
    y += 28.0f;

    // Phase + action dots
    std::string phase_str;
    switch (g.phase()) {
        case GamePhase::LayingTrack: phase_str = "Phase 1  ·  Lay Track"; break;
        case GamePhase::Driving:     phase_str = "Phase 2  ·  Drive";     break;
        default:                     phase_str = "";                       break;
    }
    r.draw_text(phase_str, x + 20.0f, y, theme().hud_dim);
    float phase_w = 0, phase_h = 0;
    r.measure_text(phase_str, phase_w, phase_h);

    if (pl.state == PlayerState::LayingTrack) {
        // Action dots (filled = used), placed after the phase text so they
        // never overlap it. Button moved to shortcuts strip.
        int used = 2 - g.actions_left();
        float dot_x = x + 20.0f + phase_w + 18.0f;
        for (int di = 0; di < 2; ++di) {
            float dx = dot_x + di * 22.0f;
            float dy = y + 9.0f;
            if (di < used) {
                r.fill_circle(dx, dy, 7.0f, pc);
            } else {
                r.fill_circle(dx, dy, 7.0f, {pc.r, pc.g, pc.b, 60});
                r.fill_circle(dx, dy, 5.0f, theme().panel_bg);
            }
        }
    } else if (pl.state == PlayerState::Driving) {
        std::string hint = "T: reroll (" + std::to_string(pl.reroll_tokens) + ")";
        float hw2 = 0, hh2 = 0;
        r.measure_text(hint, hw2, hh2);
        r.draw_text(hint, card.x + card.w - hw2 - 14.0f, y, theme().hud_dim);
    }
    y += 26.0f;

    // Route / progress row
    bool reveal_active = p.dev_mode || !pl.is_ai;
    if (pl.state == PlayerState::LayingTrack && reveal_active) {
        std::string route = "L" + std::to_string(pl.line.line) + "  ";
        for (size_t i = 0; i < pl.route.stops.size(); ++i) {
            if (i > 0) route += " → ";
            route.push_back(pl.route.stops[i]);
        }
        r.draw_text(route, x + 20.0f, y, theme().text_accent);
    } else if (pl.state == PlayerState::LayingTrack && !reveal_active) {
        r.draw_text("Route: hidden", x + 20.0f, y, theme().hud_dim);
    } else if (pl.state == PlayerState::Driving) {
        int total = (int)pl.waypoints.size() - 1;
        if (total > 0) {
            float bar_w = card.w - 28.0f - 14.0f;
            draw_progress_bar(r, x + 14.0f, y + 2.0f, bar_w, 16.0f,
                              pl.next_required_index, total, pc);
            std::string prog = std::to_string(pl.next_required_index) + " / " +
                               std::to_string(total);
            r.draw_text_centered(prog, card.x + card.w * 0.5f, y + 4.0f, theme().hud_dim);
        }
    }
    y += 24.0f;

    // Deck / pile info — replaced with round counter in round-limited modes.
    std::string pile_str;
    if (g.mode().uses_round_limit()) {
        int rl = g.mode().round_limit((int)g.players().size());
        pile_str = "Round " + std::to_string(std::min(g.round_count() + 1, rl)) +
                   " / " + std::to_string(rl) +
                   "  ·  Deck " + std::to_string(g.deck().size());
    } else {
        pile_str = "Deck: " + std::to_string(g.deck().size()) + " tiles";
    }
    r.draw_text(pile_str, x + 20.0f, y, theme().hud_dim);

    // Right-aligned: coins (Economy) or VP (First Class).
    if (g.mode().coins_visible()) {
        std::string coin_str = std::to_string(pl.coins) + " coins";
        float cw = 0, ch = 0;
        r.measure_text(coin_str, cw, ch);
        r.fill_circle(card.x + card.w - cw - 24.0f, y + 8.0f, 6.0f, {230, 200, 50, 255});
        r.draw_text(coin_str, card.x + card.w - cw - 14.0f, y, {230, 200, 50, 255});
    } else if (g.first_class_mode()) {
        std::string vp_str = std::to_string(pl.vp) + " VP";
        float vw = 0, vh = 0;
        r.measure_text(vp_str, vw, vh);
        // small green diamond marker
        SDL_FPoint diamond[4] = {
            {card.x + card.w - vw - 24.0f, y + 4.0f},
            {card.x + card.w - vw - 18.0f, y + 10.0f},
            {card.x + card.w - vw - 24.0f, y + 16.0f},
            {card.x + card.w - vw - 30.0f, y + 10.0f}
        };
        r.fill_polygon(diamond, 4, {120, 200, 90, 255});
        r.draw_text(vp_str, card.x + card.w - vw - 14.0f, y, {180, 220, 110, 255});
    }
    y += 20.0f;

    // Separator with "YOUR HAND" / "EXCHANGE MODE" label
    bool exmode = p.exchange_mode;
    float sep_y = L.active_hand_rect.y - 32.0f;
    SDL_Color sep_col = exmode ? SDL_Color{245,160,60,200} : theme().panel_sep;
    r.draw_line(card.x + 10.0f, sep_y, card.x + card.w - 10.0f, sep_y, sep_col, 1.0f);
    std::string hand_lbl = exmode ? "EXCHANGE MODE  —  click board tile"
                                  : "YOUR HAND  ·  R rotate  ·  Z undo";
    SDL_Color lbl_col = exmode ? SDL_Color{245,160,60,255} : theme().hud_dim;
    r.draw_text_centered(hand_lbl, card.x + card.w * 0.5f, sep_y + 4.0f, lbl_col);

    // Exchange mode amber border
    if (exmode) {
        r.draw_rect(card, {245, 160, 60, 180});
        r.draw_rect({card.x+1, card.y+1, card.w-2, card.h-2}, {245,160,60,80});
    }

    // ── Hand tiles ────────────────────────────────────────────────────────────
    float hover_phase = p.anim ? p.anim->hover_phase : 0.0f;
    const auto& hand  = pl.hand;
    for (int i = 0; i < (int)hand.size(); ++i) {
        SDL_FRect rect = hand_slot_rect(L, i);

        // Hand-deal fly-in: slot i starts off-screen above, eases to home.
        float deal_t = p.anim ? p.anim->deal_progress(i) : 1.0f;
        float deal_offset_y = 0.0f;
        if (deal_t < 1.0f) {
            float eased = ease_out_back(deal_t, 1.6f);
            deal_offset_y = (1.0f - eased) * 90.0f;  // start 90px above home
            rect.y -= deal_offset_y;
        }

        // Slot frame
        SDL_Color slot_dark{12, 10, 8, 255};
        if (theme().bg.r > 100) slot_dark = {200, 196, 186, 255};
        // Fade the frame during fly-in so half-arrived tiles don't have a
        // jarring full-opacity slot under them.
        Uint8 frame_a = (Uint8)(255 * std::clamp(deal_t * 1.3f, 0.0f, 1.0f));
        SDL_Color frame_c{slot_dark.r, slot_dark.g, slot_dark.b, frame_a};
        r.fill_rect({rect.x-3, rect.y-3, rect.w+6, rect.h+6}, frame_c);

        TileType t = hand[i];
        if (i == p.selected_hand) t.rotation = ((p.selected_rotation % 4) + 4) & 3;
        TileDrawOpts opts;
        opts.selected       = (i == p.selected_hand);
        opts.thickness_hint = std::max(2.0f, rect.w * 0.18f);
        opts.seed           = (float)i * 13.0f;
        if (i == p.selected_hand) {
            float pulse = 1.0f + 0.04f * std::sin(hover_phase * 6.0f);
            float pad   = (rect.w * (pulse - 1.0f)) * 0.5f;
            rect.x -= pad; rect.y -= pad; rect.w += pad * 2; rect.h += pad * 2;
        }
        TileMap xf = make_topdown_map(rect.x, rect.y, rect.w);

        // Selected-tile rotation animation: spin from old rotation to new
        // by composing an additional rotation onto the local tile transform.
        if (i == p.selected_hand && p.selected_rotation_anim_t < 1.0f) {
            int from = ((p.selected_rotation_from % 4) + 4) & 3;
            int to   = ((p.selected_rotation     % 4) + 4) & 3;
            // Pick the shorter signed delta: -2..2 quarters.
            int diff = to - from;
            if (diff >  2) diff -= 4;
            if (diff < -2) diff += 4;
            float eased  = ease_out_cubic(p.selected_rotation_anim_t);
            float extra  = (1.0f - eased) * (-(float)diff) * 1.5707963f;  // -π/2 per quarter
            // Wrap xf in a rotation around (0.5, 0.5).
            TileMap base = xf;
            float c = std::cos(extra), sn = std::sin(extra);
            xf = [base, c, sn](float u, float v) -> SDL_FPoint {
                float du = u - 0.5f, dv = v - 0.5f;
                float ru = du * c - dv * sn + 0.5f;
                float rv = du * sn + dv * c + 0.5f;
                return base(ru, rv);
            };
        }
        draw_tile_geom(r, t, xf, opts);
        r.draw_text(std::to_string(i + 1), rect.x + 4.0f, rect.y + 2.0f, {180,160,130,160});
    }
}

// ── Right panel — other players strip ────────────────────────────────────────

void draw_other_players(Renderer& r, const BoardLayout& L, const Game& g,
                        bool dev_mode) {
    int active_idx = g.active_player_index();
    float rh  = L.other_player_row_h;
    float rx2  = L.right_panel.x;
    float rw  = L.right_panel.w;
    float ts  = L.small_tile_size;
    const float strip_w = 5.0f;
    const float h_pad   = 10.0f;
    const float tgap    = 6.0f;

    int row_idx = 0;
    float start_y = L.active_card_rect.y + L.active_card_rect.h + 8.0f;

    for (int qi = 0; qi < (int)g.players().size(); ++qi) {
        if (qi == active_idx) continue;
        const auto& q   = g.players()[qi];
        SDL_Color   qc  = theme().player_colors[q.color_idx % 6];

        float ry = start_y + row_idx * (rh + 2.0f);

        // Row background (alternating)
        SDL_Color row_bg = (row_idx % 2 == 0) ? theme().panel_row_bg
                                               : theme().panel_row_alt;
        r.fill_rect({rx2, ry, rw, rh}, row_bg);
        r.draw_line(rx2, ry + rh - 0.5f, rx2 + rw, ry + rh - 0.5f,
                    theme().panel_sep, 1.0f);

        // Left colour strip
        r.fill_rect({rx2, ry, strip_w, rh}, qc);

        // Name + state (top line)
        float name_y = ry + 6.0f;
        std::string name_str = q.name;
        if (q.is_ai) name_str += " CPU";
        r.draw_text(name_str, rx2 + strip_w + h_pad, name_y, theme().hud_text);

        // State badge right
        std::string state_str;
        SDL_Color state_col;
        if (q.eliminated) {
            state_str = "OUT"; state_col = {220,80,80,255};
        } else if (q.state == PlayerState::Driving) {
            int tot = (int)q.waypoints.size() - 1;
            int pr  = q.next_required_index;
            state_str = "DRIVING " + (tot>0 ? std::to_string(pr)+"/"+std::to_string(tot) : "");
            state_col = {80, 220, 140, 255};
        } else if (q.state == PlayerState::Finished && q.finish_rank > 0) {
            state_str = (q.finish_rank==1?"1ST":q.finish_rank==2?"2ND":
                         q.finish_rank==3?"3RD":std::to_string(q.finish_rank)+"TH");
            state_col = {220, 200, 80, 255};
        } else {
            bool reveal = dev_mode || q.state != PlayerState::LayingTrack || q.eliminated;
            state_str = reveal ? ("L" + std::to_string(q.line.line)) : "L?";
            state_col = theme().hud_dim;
        }
        float sw2 = 0, sh2 = 0;
        r.measure_text(state_str, sw2, sh2);
        float state_x = rx2 + rw - sw2 - 12.0f;
        // Show coins (Economy) or VP+portfolio (First Class) before state badge.
        if (g.mode().coins_visible()) {
            std::string cs = std::to_string(q.coins) + "c";
            float cw2 = 0, ch2 = 0;
            r.measure_text(cs, cw2, ch2);
            state_x -= cw2 + 18.0f;
            r.fill_circle(state_x - 8.0f, name_y + 8.0f, 5.0f, {230, 200, 50, 255});
            r.draw_text(cs, state_x, name_y, {230, 200, 50, 200});
            state_x += cw2 + 18.0f;
        } else if (g.first_class_mode()) {
            std::string vs = std::to_string(q.vp) + "VP";
            if (!q.claimed_contract_ids.empty())
                vs += " (" + std::to_string(q.claimed_contract_ids.size()) + ")";
            float vw2 = 0, vh2 = 0;
            r.measure_text(vs, vw2, vh2);
            state_x -= vw2 + 14.0f;
            r.draw_text(vs, state_x, name_y, {180, 220, 110, 220});
            state_x += vw2 + 14.0f;
        }
        r.draw_text(state_str, state_x, name_y, state_col);

        // Second info line — only when the row is tall enough to have space.
        // Shows route stop sequence (hidden in LayingTrack unless dev) or progress bar.
        if (rh >= 90.0f) {
            float info2_y = name_y + 22.0f;
            if (q.state == PlayerState::LayingTrack) {
                bool reveal = dev_mode;
                std::string route_str;
                if (reveal) {
                    route_str = "L" + std::to_string(q.line.line) + ": ";
                    for (size_t si = 0; si < q.route.stops.size(); ++si) {
                        if (si > 0) route_str += "→";
                        route_str.push_back(q.route.stops[si]);
                    }
                } else {
                    route_str = "Laying track...";
                }
                r.draw_text(route_str, rx2 + strip_w + h_pad, info2_y, theme().hud_dim);
            } else if (q.state == PlayerState::Driving) {
                int tot = (int)q.waypoints.size() - 1;
                if (tot > 0) {
                    float bar_w = rw - strip_w - h_pad * 2.0f - 20.0f;
                    draw_progress_bar(r, rx2 + strip_w + h_pad, info2_y + 2.0f, bar_w, 12.0f,
                                      q.next_required_index, tot, qc);
                }
            }
        }

        // Hand tiles (bottom section of row)
        float tiles_y = ry + rh - ts - 6.0f;
        float tiles_x = rx2 + strip_w + h_pad;
        for (int ti = 0; ti < (int)q.hand.size(); ++ti) {
            SDL_FRect trect{tiles_x + (float)ti * (ts + tgap), tiles_y, ts, ts};
            SDL_Color slot_dark{12, 10, 8, 255};
            if (theme().bg.r > 100) slot_dark = {200,196,186,255};
            r.fill_rect({trect.x-2, trect.y-2, trect.w+4, trect.h+4}, slot_dark);
            TileDrawOpts opts;
            opts.thickness_hint = std::max(1.5f, ts * 0.17f);
            opts.seed = (float)(qi * 17 + ti * 5);
            TileMap txf = make_topdown_map(trect.x, trect.y, trect.w);
            draw_tile_geom(r, q.hand[ti], txf, opts);
        }

        ++row_idx;
    }
}

// ── Right panel — game info bar ───────────────────────────────────────────────

void draw_info_bar(Renderer& r, const BoardLayout& L, const Game& g) {
    SDL_FRect bar = L.info_bar_rect;
    r.fill_rect(bar, theme().panel_bg);
    r.draw_rect(bar, theme().panel_border);

    float x  = bar.x + 14.0f;
    float y1 = bar.y + 8.0f;
    float y2 = bar.y + 28.0f;

    // Turn / phase
    std::string turn_str = "Turn " + std::to_string(g.turn_count() + 1);
    r.draw_text(turn_str, x, y1, theme().hud_dim);

    // Deck size
    std::string deck_str = "Deck  " + std::to_string(g.deck().size());
    float dw = 0, dh = 0;
    r.measure_text(deck_str, dw, dh);
    r.draw_text(deck_str, bar.x + bar.w - dw - 14.0f, y1, theme().hud_dim);

    // Players status summary (tiny dots)
    int n = (int)g.players().size();
    float dot_r = 5.0f;
    float dot_gap = dot_r * 2.5f;
    float dots_total = n * dot_gap;
    float dot_x0 = bar.x + (bar.w - dots_total) * 0.5f + dot_r;
    for (int i = 0; i < n; ++i) {
        const auto& q = g.players()[i];
        SDL_Color qc  = theme().player_colors[q.color_idx % 6];
        float dx = dot_x0 + i * dot_gap;
        float dy = y2 + dot_r;
        if (q.eliminated) {
            r.fill_circle(dx, dy, dot_r, {80, 80, 80, 255});
        } else if (q.state == PlayerState::Finished) {
            r.fill_circle(dx, dy, dot_r, qc);
            r.fill_circle(dx, dy, 3.0f, {255,255,255,160});
        } else if (q.state == PlayerState::Driving) {
            r.fill_circle(dx, dy, dot_r, qc);
        } else {
            r.fill_circle(dx, dy, dot_r, {qc.r, qc.g, qc.b, 80});
            r.fill_circle(dx, dy, dot_r - 2.0f, theme().panel_bg);
        }
        if (i == g.active_player_index()) {
            r.draw_circle(dx, dy, dot_r + 2.0f, {255,255,255,120}, 1.5f);
        }
    }
}

// ── Right panel — Economy market panel ───────────────────────────────────────

void draw_economy_market_panel(Renderer& r, const BoardLayout& L, const Game& g,
                               const DrawParams& dp) {
    int n_others = std::max(0, (int)g.players().size() - 1);
    float others_bottom = L.active_card_rect.y + L.active_card_rect.h + 8.0f
                        + (float)n_others * (L.other_player_row_h + 2.0f);
    float sy = others_bottom + 8.0f;
    float ey = L.sidebar_panel_bottom;
    if (ey - sy < 80.0f) return;

    float rx = L.right_panel.x;
    float rw = L.right_panel.w;

    // Header
    r.draw_line(rx + 10.0f, sy + 8.0f, rx + rw - 10.0f, sy + 8.0f, theme().panel_sep, 1.0f);
    r.draw_text_centered("TILE MARKET", rx + rw * 0.5f, sy - 1.0f,
                         dp.market_sell_mode ? SDL_Color{220, 100, 60, 255} : SDL_Color{230, 200, 50, 255});
    sy += 20.0f;

    // 3 market tile slots
    float ts = std::min(52.0f, (rw - 40.0f) / (float)Game::kMarketSize - 8.0f);
    float tgap = (rw - 20.0f - ts * Game::kMarketSize) / (Game::kMarketSize + 1);
    float ty = sy + 4.0f;

    for (int i = 0; i < Game::kMarketSize; ++i) {
        float tx = rx + 10.0f + tgap + i * (ts + tgap);
        SDL_FRect trect{tx, ty, ts, ts};

        bool selected = (dp.market_selected_slot == i);
        SDL_Color bg = selected ? SDL_Color{80, 70, 20, 255} : SDL_Color{18, 24, 36, 255};
        SDL_Color border = selected ? SDL_Color{230, 200, 50, 255} : theme().panel_border;

        r.fill_rect({trect.x - 3, trect.y - 3, trect.w + 6, trect.h + 6}, bg);
        r.draw_rect({trect.x - 3, trect.y - 3, trect.w + 6, trect.h + 6}, border);

        const auto& slot = g.market()[i];
        if (slot) {
            TileDrawOpts opts;
            opts.thickness_hint = std::max(1.5f, ts * 0.16f);
            opts.seed = (float)(i * 17);
            TileMap txf = make_topdown_map(trect.x, trect.y, trect.w);
            draw_tile_geom(r, *slot, txf, opts);

            int price = tile_market_price(*slot);
            std::string ps = std::to_string(price) + "c";
            float pw2 = 0, ph2 = 0;
            r.measure_text(ps, pw2, ph2);
            r.fill_rect({trect.x + trect.w * 0.5f - pw2 * 0.5f - 2, trect.y + trect.h - ph2 - 1,
                         pw2 + 4, ph2 + 1}, {0, 0, 0, 160});
            r.draw_text_centered(ps, trect.x + trect.w * 0.5f, trect.y + trect.h - ph2 - 1,
                                 {230, 200, 50, 255});
        } else {
            r.draw_text_centered("—", trect.x + trect.w * 0.5f, trect.y + trect.h * 0.4f,
                                 theme().hud_dim);
        }
    }

    // SELL toggle button
    float btn_y = ty + ts + 12.0f;
    if (btn_y + 24.0f <= ey) {
        float btn_x = rx + rw * 0.5f - 40.0f;
        SDL_Color btn_bg = dp.market_sell_mode ? SDL_Color{100, 40, 20, 255}
                                               : SDL_Color{28, 36, 52, 255};
        SDL_Color btn_bd = dp.market_sell_mode ? SDL_Color{220, 100, 60, 255}
                                               : theme().panel_border;
        r.fill_rect({btn_x, btn_y, 80.0f, 24.0f}, btn_bg);
        r.draw_rect({btn_x, btn_y, 80.0f, 24.0f}, btn_bd);
        r.draw_text_centered(dp.market_sell_mode ? "CANCEL SELL" : "SELL TILE",
                             rx + rw * 0.5f, btn_y + 4.0f,
                             dp.market_sell_mode ? SDL_Color{220, 100, 60, 255}
                                                 : theme().hud_dim);
    }
}

// ── Right panel — First Class contract pool panel ────────────────────────────

void draw_first_class_contract_panel(Renderer& r, const BoardLayout& L, const Game& g,
                                     const DrawParams& dp) {
    auto* fc = as_first_class(g.mode());
    if (!fc) return;

    int n_others = std::max(0, (int)g.players().size() - 1);
    float others_bottom = L.active_card_rect.y + L.active_card_rect.h + 8.0f
                        + (float)n_others * (L.other_player_row_h + 2.0f);
    float sy = others_bottom + 8.0f;
    float ey = L.sidebar_panel_bottom;
    if (ey - sy < 80.0f) return;

    float rx = L.right_panel.x;
    float rw = L.right_panel.w;

    // Header
    r.draw_line(rx + 10.0f, sy + 8.0f, rx + rw - 10.0f, sy + 8.0f, theme().panel_sep, 1.0f);
    r.draw_text_centered("BOOKING OFFICE", rx + rw * 0.5f, sy - 1.0f, {180, 220, 110, 255});
    sy += 22.0f;

    // Rush hour telegraph — current + the two upcoming rush buildings, so
    // players can plan claims and stop placements a few rounds out.
    char rush_now  = fc->rush_building_now(g);
    char rush_next = fc->rush_building_next(g);
    if (rush_now != 0) {
        std::string rs = "RUSH: " + std::string(1, rush_now) +
                         "   NEXT: " + std::string(1, rush_next) +
                         " > " + std::string(1, fc->rush_building_ahead(g, 2));
        r.draw_text_centered(rs, rx + rw * 0.5f, sy - 2.0f, {240, 180, 60, 255});
        sy += 16.0f;
    }

    const auto& pool = fc->contract_pool();
    const Player& pl = g.active_player();
    int slots = FirstClassMode::kPoolSize;

    // Available height for slots + portfolio summary at bottom
    float footer_h = 26.0f;
    float avail    = (ey - sy) - footer_h;
    float slot_h   = std::clamp(avail / std::max(1, slots) - 4.0f, 26.0f, 44.0f);

    bool can_claim = (pl.state == PlayerState::LayingTrack) &&
                     ((int)pl.claimed_contract_ids.size() < FirstClassMode::kPortfolioCap) &&
                     !pl.is_ai;

    for (int i = 0; i < slots; ++i) {
        float row_y = sy + i * (slot_h + 4.0f);
        if (row_y + slot_h > ey - footer_h) break;
        SDL_FRect slot{rx + 10.0f, row_y, rw - 20.0f, slot_h};
        bool hovered = (dp.contract_pool_hover == i);
        SDL_Color bg = hovered ? SDL_Color{40, 60, 30, 255} : SDL_Color{18, 24, 18, 255};
        SDL_Color border = hovered ? SDL_Color{160, 220, 100, 255} : theme().panel_border;
        r.fill_rect(slot, bg);
        r.draw_rect(slot, border);

        if (i < (int)pool.size()) {
            const Contract& c = pool[i];
            // Endpoints touching the current/next rush building glow amber —
            // a claim-now signal the player can read straight off the board.
            auto ep_color = [&](char b) -> SDL_Color {
                if (b == rush_now || b == rush_next) return {240, 180, 60, 255};
                return theme().hud_text;
            };
            float tx = slot.x + 12.0f;
            float ty2 = slot.y + slot.h * 0.5f - 9.0f;
            float cw, ch;
            std::string from_s(1, c.from_building);
            r.draw_text(from_s, tx, ty2, ep_color(c.from_building));
            r.measure_text(from_s, cw, ch);
            tx += cw;
            r.draw_text("  →  ", tx, ty2, theme().hud_text);
            r.measure_text("  →  ", cw, ch);
            tx += cw;
            r.draw_text(std::string(1, c.to_building), tx, ty2, ep_color(c.to_building));
            std::string vp_s = "+" + std::to_string(c.vp_value) + " VP";
            float vw, vh;
            r.measure_text(vp_s, vw, vh);
            r.draw_text(vp_s, slot.x + slot.w - vw - 12.0f, ty2, {180, 220, 110, 255});
            // Departure timer bar along the bottom edge: shrinks each round,
            // green → amber → red as the offer nears leaving the board.
            float frac = std::clamp((float)c.departs_in / (float)FirstClassMode::kDepartMax,
                                    0.0f, 1.0f);
            SDL_Color bar = (c.departs_in <= 1) ? SDL_Color{230, 80, 60, 255}
                          : (c.departs_in == 2) ? SDL_Color{240, 180, 60, 255}
                                                : SDL_Color{120, 200, 90, 255};
            r.fill_rect({slot.x + 1.0f, slot.y + slot.h - 4.0f,
                         (slot.w - 2.0f) * frac, 3.0f}, bar);
            // Claim hint when active player can take it
            if (can_claim && hovered) {
                r.draw_rect({slot.x - 1, slot.y - 1, slot.w + 2, slot.h + 2},
                            {200, 240, 140, 200});
            }
        } else {
            r.draw_text_centered("(deck empty)", slot.x + slot.w * 0.5f,
                                 slot.y + slot.h * 0.5f - 8.0f, theme().hud_dim);
        }
    }

    // Portfolio footer: "Portfolio  2/3   B→D  K→M"
    float fy = ey - footer_h + 2.0f;
    std::string head = "PORTFOLIO  " +
                       std::to_string(pl.claimed_contract_ids.size()) + "/" +
                       std::to_string(FirstClassMode::kPortfolioCap);
    r.draw_text(head, rx + 14.0f, fy, theme().hud_dim);
    float lx = rx + 110.0f;
    for (const auto& c : pl.contract_payloads) {
        // Rounds left in the express window — colors shift as the bonus slips.
        int left = c.deadline_round - g.round_count();
        std::string s = std::string(1, c.from_building) + "→" + std::string(1, c.to_building);
        if (left >= 0) s += "·" + std::to_string(left);
        SDL_Color col = (left < 0)  ? SDL_Color{140, 140, 140, 200}   // express missed
                      : (left <= 1) ? SDL_Color{230, 80, 60, 255}
                      : (left <= 3) ? SDL_Color{240, 180, 60, 255}
                                    : SDL_Color{180, 220, 110, 220};
        float sw, sh;
        r.measure_text(s, sw, sh);
        if (lx + sw + 10.0f > rx + rw - 14.0f) break;
        r.draw_text(s, lx, fy, col);
        lx += sw + 14.0f;
    }
}

// ── Right panel — shortcuts strip (empty space below other-player rows) ──────

void draw_shortcuts_strip(Renderer& r, const BoardLayout& L, const Game& g,
                          const DrawParams& p) {
    // Always anchored to the bottom of the right panel, above the info bar.
    // Conductor rows are sized to leave exactly this much space (see layout).
    float rx  = L.right_panel.x;
    float rw  = L.right_panel.w;
    float ey  = L.info_bar_rect.y - 4.0f;
    float sy  = ey - 154.0f;
    float x   = rx + 16.0f;
    float y   = sy;

    // Separator + section label
    r.draw_line(rx + 10.0f, y + 8.0f, rx + rw - 10.0f, y + 8.0f, theme().panel_sep, 1.0f);
    r.draw_text_centered("CONTROLS", rx + rw * 0.5f, y - 1.0f, theme().hud_dim);
    y += 22.0f;

    // ── Large END TURN / ROLL button ────────────────────────────────────────
    bool driving  = (g.active_player().state == PlayerState::Driving);
    bool laying   = (g.active_player().state == PlayerState::LayingTrack);
    bool is_human = !g.active_player().is_ai;

    if (is_human && (laying || driving) && g.phase() == GamePhase::LayingTrack) {
        float bh = 36.0f, bw = rw - 24.0f;
        float bx = rx + 12.0f;
        int n_staged = (int)g.staged_actions().size();
        bool valid   = g.all_staged_valid();
        const char* label;
        SDL_Color fg, bg, border;
        if (driving) {
            label  = "ROLL DIE  [Space]";
            fg     = {200, 240, 200, 255};
            bg     = {20, 60, 30, 255};
            border = {80, 200, 100, 255};
        } else if (n_staged == 0) {
            label  = "PASS  [Space]";
            fg     = {180, 180, 180, 255};
            bg     = {28, 30, 38, 255};
            border = theme().panel_border;
        } else if (valid) {
            label  = "END TURN  [Space]";
            fg     = {220, 255, 180, 255};
            bg     = {28, 68, 28, 255};
            border = {100, 220, 90, 255};
            // Pulse glow when ready
            float ph = p.anim ? p.anim->hover_phase : 0.0f;
            Uint8 a  = (Uint8)(35 + 25 * std::sin(ph * 5.0f));
            r.fill_rect({bx - 3, y - 3, bw + 6, bh + 6}, {90, 210, 80, a});
        } else {
            label  = "NEEDS PARTNER";
            fg     = {255, 200, 200, 255};
            bg     = {68, 26, 26, 255};
            border = {220, 100, 100, 255};
        }
        if (p.end_turn_button_hover) {
            bg.r = (Uint8)std::min(255, bg.r + 28);
            bg.g = (Uint8)std::min(255, bg.g + 28);
            bg.b = (Uint8)std::min(255, bg.b + 28);
        }
        r.fill_rect({bx, y, bw, bh}, bg);
        r.draw_rect({bx, y, bw, bh}, border);
        r.draw_text_centered(label, bx + bw * 0.5f, y + 10.0f, fg);
        y += bh + 10.0f;
    } else {
        y += 10.0f;  // keep spacing consistent when button hidden
    }

    // ── View mode indicator ─────────────────────────────────────────────────
    bool is_iso = (p.mode == ViewMode::Iso);
    const char* vmode = is_iso ? "ISO 3D" : "TOP-DOWN";
    SDL_Color vc = is_iso ? SDL_Color{80, 180, 255, 255} : SDL_Color{180, 220, 120, 255};
    r.draw_text("VIEW", x, y, theme().hud_dim);
    r.draw_text(vmode, x + 52.0f, y, vc);
    float kw = 0, kh = 0;
    r.measure_text("[V]", kw, kh);
    r.draw_text("[V]", rx + rw - kw - 14.0f, y, theme().hud_dim);
    y += 20.0f;

    r.draw_line(rx + 10.0f, y + 1.0f, rx + rw - 10.0f, y + 1.0f, theme().panel_sep, 1.0f);
    y += 10.0f;

    // ── Context-sensitive shortcut list ─────────────────────────────────────
    struct Row { const char* key; const char* desc; };
    const Row rows_lay[] = {
        {"[R]",    "Rotate tile"},
        {"[Z]",    "Undo last"},
        {"[H]",    "Help & rules"},
        {"[Esc]",  "Pause"},
        {"[F11]",  "Fullscreen"},
    };
    const Row rows_lay_eco[] = {
        {"[R]",     "Rotate tile"},
        {"[Z]",     "Undo last"},
        {"[Click]", "Market: buy / sell"},
        {"[H]",     "Help & rules"},
        {"[Esc]",   "Pause"},
    };
    const Row rows_drv[] = {
        {"[T]",    "Re-roll token"},
        {"[H]",    "Help & rules"},
        {"[Esc]",  "Pause"},
        {"[F11]",  "Fullscreen"},
    };
    bool eco = g.mode().wants_market();
    const Row* rows  = driving ? rows_drv : (eco ? rows_lay_eco : rows_lay);
    int        nrows = driving ? 4 : 5;

    SDL_Color key_c  = theme().hud_dim;
    SDL_Color desc_c = {key_c.r, key_c.g, key_c.b, static_cast<Uint8>(key_c.a * 170 / 255)};

    for (int i = 0; i < nrows; ++i) {
        if (y + 18.0f > ey) break;
        r.draw_text(rows[i].key,  x,         y, key_c);
        r.draw_text(rows[i].desc, x + 56.0f, y, desc_c);
        y += 18.0f;
    }
}

}  // namespace linie2
