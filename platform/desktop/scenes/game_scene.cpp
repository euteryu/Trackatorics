#include "scenes/game_scene.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <unordered_map>

#include "ai/economy_ai.hpp"
#include "ai/first_class_ai.hpp"
#include "ai/heuristic_ai.hpp"
#include "app/application.hpp"
#include "core/mode/first_class_mode.hpp"
#include "core/mode/game_mode.hpp"
#include "core/rules.hpp"
#include "render/theme.hpp"
#include "render/tile_renderer.hpp"
#include "scenes/main_menu_scene.hpp"

namespace linie2 {

GameScene::GameScene(GameConfig cfg) : cfg_(cfg), game_(Game::create(cfg)) {
    int n = (int)game_.players().size();
    traced_.assign(n, false);
    prev_state_.assign(n, (int)PlayerState::LayingTrack);
    prev_step_.assign(n, 0);
    prev_active_ = game_.active_player_index();
    prev_coins_.resize(n);
    prev_vp_.resize(n);
    for (int i = 0; i < n; ++i) {
        prev_coins_[i] = game_.players()[i].coins;
        prev_vp_[i]    = game_.players()[i].vp;
    }
}

GameScene::~GameScene() { sync_ai_future_(); }

void GameScene::sync_ai_future_() {
    if (ai_future_.valid()) ai_future_.wait();
    ai_future_launched_ = false;
}

void GameScene::enter(Application& app) {
    app_ = &app;
    recompute_layout_(app);
}

void GameScene::recompute_layout_(Application& app) {
    float mode_panel_reserve = 0.0f;
    switch (game_.mode().sidebar_kind()) {
        case SidebarKind::EconomyMarket: mode_panel_reserve = 128.0f; break;
        case SidebarKind::ContractPool:  mode_panel_reserve = 180.0f; break;
        default: break;
    }
    layout_ = compute_layout(app.renderer().width(), app.renderer().height(),
                             cfg_.numPlayers, mode_panel_reserve);
}

void GameScene::handle_event(Application& app, const SDL_Event& e) {
    // Help renders on top of everything (including the pause menu, which can
    // open it) — so it must consume input first. Closing it returns to
    // whatever was underneath.
    if (show_help_) {
        if (e.type == SDL_EVENT_KEY_DOWN) {
            switch (e.key.key) {
                case SDLK_ESCAPE:
                case SDLK_H:        show_help_ = false; return;
                case SDLK_UP:       help_scroll_ -= 44.0f; break;
                case SDLK_DOWN:     help_scroll_ += 44.0f; break;
                case SDLK_PAGEUP:   help_scroll_ -= 320.0f; break;
                case SDLK_PAGEDOWN: help_scroll_ += 320.0f; break;
                default: break;
            }
        }
        if (e.type == SDL_EVENT_MOUSE_WHEEL)
            help_scroll_ -= e.wheel.y * 52.0f;
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
            show_help_ = false;
        help_scroll_ = std::clamp(help_scroll_, 0.0f, help_scroll_max_);
        return;
    }
    if (paused_) {
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) { paused_ = false; return; }
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_H) {
            show_help_ = true;
            help_scroll_ = 0.0f;
            return;
        }
        for (auto& b : pause_buttons_) b.handle(e);
        return;
    }
    if (game_.phase() == GamePhase::GameOver) {
        for (auto& b : over_buttons_) b.handle(e);
    }
    // Slot machine captures input: only Space can interact with it.
    if (slot_active_) {
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_SPACE && !slot_locked_) {
            slot_locked_ = true;
            slot_lock_t_ = 0.0f;
            slot_result_ = slot_current_face_();
        }
        return;  // block all other input while slot is running
    }
    // Auction overlay captures input
    if (game_.phase() == GamePhase::Auction) {
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT)
            handle_auction_click_(e.button.x, e.button.y, app);
        if (e.type == SDL_EVENT_MOUSE_MOTION) {
            int sw = app.renderer().width(), sh = app.renderer().height();
            float pw = 580.0f, ph = 420.0f;
            float px = sw * 0.5f - pw * 0.5f;
            float py = sh * 0.5f - ph * 0.5f;
            float raise_x = pw * 0.5f - 90.0f + px;
            float btn_y = py + ph - 68.0f;
            float mx = e.motion.x, my = e.motion.y;
            auto in = [&](float x, float y, float w, float h) {
                return mx >= x && mx < x + w && my >= y && my < y + h;
            };
            if      (in(raise_x - 48.0f, btn_y + 6.0f, 28.0f, 24.0f))        auction_hover_btn_ = 0;
            else if (in(raise_x,          btn_y,         80.0f, 36.0f))        auction_hover_btn_ = 1;
            else if (in(raise_x + 100.0f, btn_y,         80.0f, 36.0f))        auction_hover_btn_ = 2;
            else if (in(raise_x + 182.0f, btn_y + 6.0f,  28.0f, 24.0f))       auction_hover_btn_ = 3;
            else                                                                auction_hover_btn_ = -1;
        }
        return;
    }
    // Trade overlay: intercept ACCEPT/REJECT button clicks for the recipient
    bool trade_visible_ = game_.economy_mode() && game_.pending_trade().pending &&
        game_.pending_trade().to_player == game_.active_player_index() &&
        !game_.active_player().is_ai;
    if (trade_visible_) {
        int sw = app.renderer().width();
        int sh = app.renderer().height();
        float pw = 600.0f, ph = 360.0f;
        float px = sw * 0.5f - pw * 0.5f;
        float py = sh * 0.5f - ph * 0.5f;
        float btn_y = py + ph - 56.0f;
        float accept_x = px + pw * 0.5f - 90.0f;
        float reject_x = px + pw * 0.5f + 10.0f;
        if (e.type == SDL_EVENT_MOUSE_MOTION) {
            float mx = e.motion.x, my = e.motion.y;
            if      (mx >= accept_x && mx < accept_x + 80.0f && my >= btn_y && my < btn_y + 36.0f) trade_hover_btn_ = 0;
            else if (mx >= reject_x && mx < reject_x + 80.0f && my >= btn_y && my < btn_y + 36.0f) trade_hover_btn_ = 1;
            else                                                                                     trade_hover_btn_ = -1;
        }
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
            float mx = e.button.x, my = e.button.y;
            if (mx >= accept_x && mx < accept_x + 80.0f && my >= btn_y && my < btn_y + 36.0f) {
                auto rr = game_.try_accept_trade();
                status_msg_ = rr.ok ? "Trade accepted!" : rr.reason;
                status_timer_ = 1.8f;
                return;
            }
            if (mx >= reject_x && mx < reject_x + 80.0f && my >= btn_y && my < btn_y + 36.0f) {
                game_.try_reject_trade();
                status_msg_ = "Trade rejected.";
                status_timer_ = 1.2f;
                return;
            }
        }
        return;
    }
    switch (e.type) {
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            app.renderer().update_size();
            recompute_layout_(app);
            over_buttons_.clear();  // re-laid-out on next game-over draw
            break;
        case SDL_EVENT_KEY_DOWN: {
            switch (e.key.key) {
                case SDLK_ESCAPE:
                    if (game_.phase() == GamePhase::GameOver) {
                        app.replace_scene(std::make_unique<MainMenuScene>());
                        return;
                    }
                    paused_ = !paused_;
                    if (paused_) rebuild_pause_buttons_(app);
                    return;
                case SDLK_H:
                    show_help_ = true;
                    help_scroll_ = 0.0f;
                    return;
                case SDLK_F11: app.renderer().toggle_fullscreen(); recompute_layout_(app); return;
                case SDLK_R:
                    sel_rot_from_     = sel_rot_;
                    sel_rot_          = (sel_rot_ + 1) & 3;
                    sel_rot_anim_t_   = 0.0f;
                    app.audio().rotate();
                    return;
                case SDLK_M:
                    app.audio().toggle_muted();
                    app.music().set_muted(app.audio().muted());
                    return;
                case SDLK_Z:
                    if (game_.try_undo_last()) {
                        if (app_) app_->audio().undo();
                        status_msg_ = "Unstaged most recent move.";
                        status_timer_ = 1.5f;
                        sel_hand_ = -1;
                    } else {
                        status_msg_ = "Nothing to undo.";
                        status_timer_ = 1.0f;
                    }
                    return;
                case SDLK_V:
                    view_target_ = (view_target_ == ViewMode::TopDown) ? ViewMode::Iso : ViewMode::TopDown;
                    return;
                case SDLK_GRAVE:
                    dev_mode_ = !dev_mode_;
                    status_msg_ = dev_mode_
                        ? "DEV MODE ON \xe2\x80\x94 info revealed; F or FAST button for AI speed"
                        : "DEV MODE OFF";
                    status_timer_ = 1.8f;
                    return;
                case SDLK_F:
                    fast_ai_ = !fast_ai_;
                    status_msg_ = fast_ai_ ? "AI FAST-FORWARD ON"
                                           : "AI FAST-FORWARD OFF";
                    status_timer_ = 1.5f;
                    return;
                case SDLK_L:
                    if (dev_mode_) {
                        ai_lens_ = !ai_lens_;
                        status_msg_ = ai_lens_
                            ? "AI LENS ON — heatmap of the moves the AI is weighing"
                            : "AI LENS OFF";
                        status_timer_ = 1.8f;
                    }
                    return;
                case SDLK_T:
                    if (game_.active_player().state == PlayerState::Driving) {
                        auto f = game_.spend_reroll();
                        if (f) {
                            int n = game_.drive(*f);
                            status_msg_ = "Re-roll → " + std::string(f == DieFace::Stop ? "H"
                                : std::to_string((int)*f)) + " · moved " + std::to_string(n);
                            status_timer_ = 1.6f;
                        } else {
                            status_msg_ = "No re-roll tokens left.";
                            status_timer_ = 1.2f;
                        }
                    }
                    return;
                case SDLK_RETURN:
                    if (game_.phase() == GamePhase::GameOver) {
                        sync_ai_future_();
                        cfg_.seed = (std::uint64_t)SDL_GetTicksNS();
                        game_ = Game::create(cfg_);
                        sel_hand_ = -1; sel_rot_ = 0;
                        anim_ = AnimState{};
                        confetti_.clear();
                        celebration_spawned_ = false;
                        int n = (int)game_.players().size();
                        traced_.assign(n, false);
                        prev_state_.assign(n, (int)PlayerState::LayingTrack);
                        prev_step_.assign(n, 0);
                        prev_active_ = game_.active_player_index();
                        prev_coins_.assign(n, 0);
                        prev_vp_.assign(n, 0);
                        for (int i = 0; i < n; ++i) {
                            prev_coins_[i] = game_.players()[i].coins;
                            prev_vp_[i]    = game_.players()[i].vp;
                        }
                        particles_.clear();
                        score_popups_.clear();
                        visual_drive_t_.assign(n, 0.0f);
                        prev_drive_idx_.assign(n, 0);
                        die_anim_t_      = 0.0f;
                        ai_place_glow_t_ = 0.0f;
                        ai_place_glow_coord_ = std::nullopt;
                        turn_banner_t_   = 0.0f;
                        route_trace_player_ = -1; route_trace_t_ = 1.0f;
                        stop_flash_coord_ = std::nullopt; stop_flash_t_ = 0.0f;
                    }
                    return;
                case SDLK_SPACE:
                    if (game_.active_player().state == PlayerState::Driving) {
                        if (game_.economy_mode())
                            start_slot_machine_();
                        else
                            roll_and_drive_();
                    } else if (game_.phase() == GamePhase::LayingTrack &&
                               game_.active_player().state == PlayerState::LayingTrack) {
                        if (!game_.all_staged_valid()) {
                            status_msg_ = "Cannot end turn — staged moves don't form a valid network. Press Z to undo.";
                            status_timer_ = 2.5f;
                            return;
                        }
                        if (game_.actions_left() > 0 && game_.has_any_legal_move()) {
                            status_msg_ = "You must play 2 tiles this turn — " +
                                std::to_string(game_.actions_left()) + " more to go.";
                            status_timer_ = 2.5f;
                            return;
                        }
                        game_.end_turn();
                        sel_hand_ = -1;
                    }
                    return;
                default: break;
            }
        } break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (e.wheel.y > 0) {
                sel_rot_from_   = sel_rot_;
                sel_rot_        = (sel_rot_ + 1) & 3;
                sel_rot_anim_t_ = 0.0f;
                app.audio().rotate();
            } else if (e.wheel.y < 0) {
                sel_rot_from_   = sel_rot_;
                sel_rot_        = (sel_rot_ + 3) & 3;
                sel_rot_anim_t_ = 0.0f;
                app.audio().rotate();
            }
            break;
        case SDL_EVENT_MOUSE_MOTION: {
            hover_ = screen_to_coord(layout_, view_target_, view_t_, e.motion.x, e.motion.y);
            dev_button_hover_ = -1;
            if (dev_mode_) {
                for (int i = 0; i < kDevButtonCount; ++i) {
                    SDL_FRect b = dev_button_rect_(i);
                    if (e.motion.x >= b.x && e.motion.x < b.x + b.w &&
                        e.motion.y >= b.y && e.motion.y < b.y + b.h) {
                        dev_button_hover_ = i;
                        break;
                    }
                }
            }
            if (game_.first_class_mode())
                contract_pool_hover_ = hit_test_contract_pool_(e.motion.x, e.motion.y);
            else
                contract_pool_hover_ = -1;
            SDL_FRect btn = end_turn_button_rect(layout_, game_);
            end_turn_hover_ = (btn.w > 0.0f &&
                e.motion.x >= btn.x && e.motion.x < btn.x + btn.w &&
                e.motion.y >= btn.y && e.motion.y < btn.y + btn.h);
        } break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.button == SDL_BUTTON_LEFT) {
                // Dev-mode mini buttons — clickable even during AI turns (the
                // whole point is watching the AI).
                if (dev_mode_) {
                    for (int i = 0; i < kDevButtonCount; ++i) {
                        SDL_FRect b = dev_button_rect_(i);
                        if (e.button.x < b.x || e.button.x >= b.x + b.w ||
                            e.button.y < b.y || e.button.y >= b.y + b.h) continue;
                        if (i == 0) {
                            ai_lens_ = !ai_lens_;
                            status_msg_ = ai_lens_
                                ? "AI LENS ON — heatmap of the moves the AI is weighing"
                                : "AI LENS OFF";
                        } else {
                            fast_ai_ = !fast_ai_;
                            status_msg_ = fast_ai_ ? "AI FAST-FORWARD ON"
                                                   : "AI FAST-FORWARD OFF";
                        }
                        status_timer_ = 1.8f;
                        if (app_) app_->audio().click();
                        return;
                    }
                }
                if (game_.active_player().is_ai) break;
                // End Turn / Roll Die button (in shortcuts strip — clickable equiv of Space).
                {
                    SDL_FRect btn = end_turn_button_rect(layout_, game_);
                    if (btn.w > 0.0f &&
                        e.button.x >= btn.x && e.button.x < btn.x + btn.w &&
                        e.button.y >= btn.y && e.button.y < btn.y + btn.h) {
                        if (game_.active_player().state == PlayerState::Driving) {
                            if (game_.economy_mode())
                                start_slot_machine_();
                            else
                                roll_and_drive_();
                            return;
                        }
                        if (!game_.all_staged_valid()) {
                            status_msg_ = "Cannot end turn — staged moves don't connect. Press Z to undo.";
                            status_timer_ = 2.5f;
                            return;
                        }
                        if (game_.actions_left() > 0 && game_.has_any_legal_move()) {
                            status_msg_ = "You must play 2 tiles this turn — " +
                                std::to_string(game_.actions_left()) + " more to go.";
                            status_timer_ = 2.5f;
                            return;
                        }
                        game_.end_turn();
                        sel_hand_ = -1;
                        return;
                    }
                }
                // First Class: click on contract pool slot to claim
                if (game_.first_class_mode()) {
                    int hit = hit_test_contract_pool_(e.button.x, e.button.y);
                    if (hit >= 0) {
                        if (auto* fc = as_first_class(game_.mode())) {
                            bool ok = fc->try_claim_contract(game_, game_.active_player_index(), hit);
                            status_msg_ = ok ? "Contract claimed."
                                             : "Cannot claim — portfolio full or invalid.";
                            status_timer_ = 1.6f;
                            if (ok && app_) app_->audio().click();
                        }
                        return;
                    }
                }
                // Economy market: sell button
                if (game_.economy_mode()) {
                    SDL_FRect sell_btn = market_sell_button_rect_();
                    if (e.button.x >= sell_btn.x && e.button.x < sell_btn.x + sell_btn.w &&
                        e.button.y >= sell_btn.y && e.button.y < sell_btn.y + sell_btn.h) {
                        market_sell_mode_ = !market_sell_mode_;
                        market_selected_slot_ = -1;
                        return;
                    }
                    // Economy market: market slot click
                    for (int i = 0; i < Game::kMarketSize; ++i) {
                        SDL_FRect sr = market_slot_screen_rect_(i);
                        if (e.button.x >= sr.x && e.button.x < sr.x + sr.w &&
                            e.button.y >= sr.y && e.button.y < sr.y + sr.h) {
                            if (!game_.market()[i]) return;  // empty slot
                            if (market_sell_mode_) return;   // sell mode uses hand tiles
                            if (market_selected_slot_ == i) {
                                // Deselect, or if hand isn't full buy immediately
                                if ((int)game_.active_player().hand.size() < Game::kHandLimit) {
                                    auto rr = game_.try_market_buy(i, -1);
                                    if (rr.ok) {
                                        status_msg_ = "Bought from market";
                                        status_timer_ = 1.5f;
                                        market_selected_slot_ = -1;
                                    } else {
                                        status_msg_ = rr.reason;
                                        status_timer_ = 1.5f;
                                    }
                                } else {
                                    market_selected_slot_ = -1;
                                }
                            } else {
                                market_selected_slot_ = i;
                                status_msg_ = "Click a hand tile to replace with this tile";
                                status_timer_ = 2.0f;
                            }
                            return;
                        }
                    }
                }
                int hi = screen_to_hand_index(layout_, game_, e.button.x, e.button.y);
                if (hi >= 0) {
                    if (game_.economy_mode() && market_sell_mode_) {
                        // Sell selected hand tile
                        int price_before = tile_market_price(game_.active_player().hand[hi]) / 2;
                        auto rr = game_.try_market_sell(hi);
                        if (rr.ok) {
                            status_msg_ = "Sold tile for " + std::to_string(price_before) + " coins";
                            status_timer_ = 1.5f;
                            sel_hand_ = -1;
                        } else {
                            status_msg_ = rr.reason;
                            status_timer_ = 1.5f;
                        }
                        market_sell_mode_ = false;
                        return;
                    }
                    if (game_.economy_mode() && market_selected_slot_ >= 0) {
                        // Buy from market, replacing this hand slot
                        auto rr = game_.try_market_buy(market_selected_slot_, hi);
                        if (rr.ok) {
                            status_msg_ = "Bought tile from market";
                            status_timer_ = 1.5f;
                            market_selected_slot_ = -1;
                            sel_hand_ = -1;
                        } else {
                            status_msg_ = rr.reason;
                            status_timer_ = 1.5f;
                        }
                        return;
                    }
                    if (sel_hand_ != hi) app.audio().click();
                    sel_hand_ = hi;
                    return;
                }
                auto c = screen_to_coord(layout_, view_target_, view_t_, e.button.x, e.button.y);
                if (c) try_place_or_exchange_(*c);
            }
            break;
        default: break;
    }
}

void GameScene::on_tile_landed_(Coord c, int color_idx, bool stop_placed) {
    anim_.on_place(c);
    SDL_Color pc = theme().player_colors[color_idx % 6];
    SDL_FPoint center = cell_center_screen(layout_,
        (view_t_ > 0.5f ? ViewMode::Iso : ViewMode::TopDown), view_t_, c);
    spawn_puff_(center.x, center.y, pc, 12);
    if (stop_placed) {
        SDL_Color gold{255, 215, 90, 235};
        spawn_sparkle_(center.x, center.y, gold, 10);
    }
}

void GameScene::try_place_or_exchange_(Coord c) {
    if (sel_hand_ < 0) {
        status_msg_ = "Select a tile from your hand first.";
        status_timer_ = 1.5f; return;
    }
    if (game_.active_player().state != PlayerState::LayingTrack) return;

    bool cell_occupied = game_.board().at(c).has_value();
    RuleResult rr = cell_occupied
        ? game_.try_exchange(sel_hand_, sel_rot_, c)
        : game_.try_place(sel_hand_, sel_rot_, c);
    if (!rr.ok) {
        status_msg_ = rr.reason;
        status_timer_ = 2.0f;
        return;
    }
    bool stop_placed = false;
    if (app_) {
        if (cell_occupied) app_->audio().exchange();
        else               app_->audio().place();
        const auto& slot = game_.board().at(c);
        if (slot && slot->has_stop_sign) {
            app_->audio().stop_sign();
            stop_placed = true;
        }
    }
    on_tile_landed_(c, game_.active_player().color_idx, stop_placed);
    sel_hand_ = -1;
    sel_rot_ = 0;
    // Note: we deliberately DO NOT auto-end the turn when actions_left==0.
    // With staging, the player may want to undo and try a different tile
    // arrangement, especially when assembling a two-tile combo. The turn
    // ends only on explicit Space (or AI ai_step_).
}

// ── AI two-tile commutative-pair search ──────────────────────────────────────
//
// Used as a fallback when single-action AI produces no move. Searches pairs of
// adjacent occupied cells (typically the layouts where the trick matters) and
// pairs of hand tiles, using the live Game's stage/undo machinery to evaluate
// in-place — so we get exact validity semantics without re-implementing them.
// State is fully restored before returning.
std::optional<GameScene::AIPair> GameScene::find_pair_move_() {
    if (game_.actions_left() < 2) return std::nullopt;
    const Player& pl = game_.active_player();
    int n_hand = (int)pl.hand.size();
    if (n_hand < 2) return std::nullopt;

    // Build candidate cell pairs: adjacent (E/S) occupied non-terminal cells.
    std::vector<std::pair<Coord, Coord>> cell_pairs;
    cell_pairs.reserve(64);
    for (int row = 1; row <= 12; ++row) {
        for (int col = 1; col <= 12; ++col) {
            const auto& s = game_.board().at(Coord{row, col});
            if (!s || s->is_terminal) continue;
            for (auto [dr, dc] : std::initializer_list<std::pair<int,int>>{{0, 1}, {1, 0}}) {
                Coord nb{row + dr, col + dc};
                if (nb.row > 12 || nb.col > 12) continue;
                const auto& sn = game_.board().at(nb);
                if (!sn || sn->is_terminal) continue;
                cell_pairs.push_back({Coord{row, col}, nb});
            }
        }
    }
    if (cell_pairs.empty()) return std::nullopt;

    // Bound search size — typical board late-game can have many candidates.
    if (cell_pairs.size() > 80) cell_pairs.resize(80);

    for (auto& [ca, cb] : cell_pairs) {
        for (int i = 0; i < n_hand; ++i) {
            for (int j = 0; j < n_hand; ++j) {
                if (i == j) continue;
                for (int r1 = 0; r1 < 4; ++r1) {
                    auto rr1 = game_.try_exchange(i, r1, ca);
                    if (!rr1.ok) continue;
                    // Index of tile-j after stage 1 mutated the hand.
                    int j_after = (j > i) ? j - 1 : j;
                    if (j_after >= (int)game_.active_player().hand.size()) {
                        game_.try_undo_last();
                        continue;
                    }
                    for (int r2 = 0; r2 < 4; ++r2) {
                        auto rr2 = game_.try_exchange(j_after, r2, cb);
                        if (!rr2.ok) continue;
                        bool ok = game_.all_staged_valid();
                        game_.try_undo_last();   // unstage second
                        if (ok) {
                            game_.try_undo_last();   // unstage first
                            AIPair p;
                            p.hand_a = i; p.rot_a = r1; p.coord_a = ca; p.exchange_a = true;
                            p.hand_b = j; p.rot_b = r2; p.coord_b = cb; p.exchange_b = true;
                            return p;
                        }
                    }
                    game_.try_undo_last();   // unstage first (no pair found at this i,r1)
                }
            }
        }
    }
    return std::nullopt;
}

// One AI sub-step. Returns after exactly one user-visible action (or after
// ending the turn). Each call is paced by the gap timer in update() so the AI
// places tiles one-by-one rather than committing both in a single frame.
void GameScene::ai_step_(std::optional<AIDecision> pre_decision) {
    if (game_.phase() == GamePhase::GameOver) return;
    if (!game_.active_player().is_ai) return;

    // Reset substep index when the active player changes.
    int active = game_.active_player_index();
    if (active != ai_last_active_) {
        ai_step_idx_   = 0;
        ai_last_active_ = active;
    }
    Player& p = game_.players()[active];

    // ── Trade response (Economy) — one substep at index 0 ────────────────
    if (game_.economy_mode() && game_.pending_trade().pending &&
        game_.pending_trade().to_player == active) {
        Difficulty tdiff = difficulty_from_int(cfg_.aiDifficulty);
        int node_cap = std::clamp((int)(cfg_.aiMaxThinkSec * 6000.0f), 500, 60000);
        if (ai_accept_trade(game_, game_.pending_trade(), tdiff, node_cap / 4))
            game_.try_accept_trade();
        else
            game_.try_reject_trade();
        ai_step_idx_++;
        return;
    }

    // ── Economy: market buy/sell + occasional trade proposal ─────────────
    // Runs once at the start of the AI turn, BEFORE any tile is staged
    // (try_market_sell clears staged actions). Consumes one pacing beat only
    // when something actually happened so the human can follow along.
    if (ai_step_idx_ == 0 && game_.economy_mode() &&
        p.state == PlayerState::LayingTrack) {
        ai_step_idx_++;
        Difficulty ediff = difficulty_from_int(cfg_.aiDifficulty);
        int node_cap = std::clamp((int)(cfg_.aiMaxThinkSec * 6000.0f), 500, 60000);
        bool acted = false;

        MarketDecision md = pick_market_action(game_, ediff, node_cap / 4);
        if (md.kind == MarketDecision::Kind::Buy) {
            if (game_.try_market_buy(md.market_index, md.hand_slot).ok) acted = true;
        } else if (md.kind == MarketDecision::Kind::Sell) {
            if (game_.try_market_sell(md.hand_slot).ok) acted = true;
        }

        if (acted) {
            if (app_) app_->audio().click();
            return;  // beat: the hand changed, so the pre-computed move is stale
        }
        // Nothing to do at the market — fall through to tile placement.
    }

    // ── First Class: claim contracts on the first substep of the turn ────
    if (ai_step_idx_ == 0 && game_.first_class_mode() &&
        p.state == PlayerState::LayingTrack) {
        if (auto* fc = as_first_class(game_.mode())) {
            Difficulty fdiff = difficulty_from_int(cfg_.aiDifficulty);
            int idx = pick_contract_claim(game_, active, fdiff);
            if (idx >= 0) fc->try_claim_contract(game_, active, idx);
        }
        ai_step_idx_++;
        return;  // give the player a beat to read the contract claim
    }

    // ── Laying-track: place ONE tile per substep, then end-turn ──────────
    if (p.state == PlayerState::LayingTrack) {
        if (game_.actions_left() == 0) {
            // Economy: propose a trade only now, AFTER placements — the tiles
            // snapshotted in the offer must survive until the recipient
            // responds at the start of their own turn.
            if (game_.economy_mode()) {
                Difficulty ediff =
                    difficulty_from_int(cfg_.aiDifficulty);
                int node_cap =
                    std::clamp((int)(cfg_.aiMaxThinkSec * 6000.0f), 500, 60000);
                if (auto offer = propose_ai_trade(game_, ediff,
                        (std::uint64_t)SDL_GetTicksNS() + (std::uint64_t)active,
                        node_cap / 4))
                    game_.try_initiate_trade(*offer);
            }
            pending_pair_ = std::nullopt;
            game_.end_turn();
            sel_hand_ = -1;
            return;
        }

        // If the previous substep planned a 2-tile pair, drain its second half here.
        if (pending_pair_) {
            AIPair pp = *pending_pair_;
            pending_pair_ = std::nullopt;
            int j_after = (pp.hand_b > pp.hand_a) ? pp.hand_b - 1 : pp.hand_b;
            auto rr = pp.exchange_b ? game_.try_exchange(j_after, pp.rot_b, pp.coord_b)
                                    : game_.try_place(j_after, pp.rot_b, pp.coord_b);
            if (rr.ok) {
                on_tile_landed_(pp.coord_b, p.color_idx, false);
                ai_place_glow_coord_     = pp.coord_b;
                ai_place_glow_t_         = 0.001f;
                ai_place_glow_color_idx_ = p.color_idx;
                if (app_) app_->audio().exchange();
                ai_step_idx_++;
            } else {
                game_.end_turn();
                sel_hand_ = -1;
            }
            return;
        }

        Difficulty diff = difficulty_from_int(cfg_.aiDifficulty);
        int node_cap = std::clamp((int)(cfg_.aiMaxThinkSec * 6000.0f), 500, 60000);
        // Use the background-computed decision when available; fall back to
        // synchronous only if the future didn't finish in time.
        AIDecision d = pre_decision ? *pre_decision
                                    : pick_ai_move(game_, diff,
                                          (std::uint64_t)SDL_GetTicksNS() + (std::uint64_t)active,
                                          node_cap);
        // Fallback: when single-action AI yields nothing AND we still have
        // both actions, search a 2-tile commutative pair. If found, stage the
        // first half now and queue the second for the next substep.
        if (d.kind == AIDecision::Kind::None && game_.actions_left() == 2) {
            auto pair = find_pair_move_();
            if (pair) {
                auto rr = pair->exchange_a
                    ? game_.try_exchange(pair->hand_a, pair->rot_a, pair->coord_a)
                    : game_.try_place(pair->hand_a, pair->rot_a, pair->coord_a);
                if (rr.ok) {
                    on_tile_landed_(pair->coord_a, p.color_idx, false);
                    ai_place_glow_coord_     = pair->coord_a;
                    ai_place_glow_t_         = 0.001f;
                    ai_place_glow_color_idx_ = p.color_idx;
                    if (app_) app_->audio().exchange();
                    pending_pair_ = pair;
                    ai_step_idx_++;
                    return;
                }
            }
        }
        if (d.kind == AIDecision::Kind::Place) {
            if (game_.try_place(d.handIndex, d.rotation, d.coord).ok) {
                const auto& slot = game_.board().at(d.coord);
                bool stop = slot && slot->has_stop_sign;
                on_tile_landed_(d.coord, p.color_idx, stop);
                ai_place_glow_coord_     = d.coord;
                ai_place_glow_t_         = 0.001f;
                ai_place_glow_color_idx_ = p.color_idx;
                if (app_) app_->audio().place();
                if (stop && app_) app_->audio().stop_sign();
                ai_step_idx_++;
            } else {
                // AI couldn't place — end the turn cleanly.
                game_.end_turn();
                sel_hand_ = -1;
            }
        } else if (d.kind == AIDecision::Kind::Exchange) {
            if (game_.try_exchange(d.handIndex, d.rotation, d.coord).ok) {
                on_tile_landed_(d.coord, p.color_idx, false);
                ai_place_glow_coord_     = d.coord;
                ai_place_glow_t_         = 0.001f;
                ai_place_glow_color_idx_ = p.color_idx;
                if (app_) app_->audio().exchange();
                ai_step_idx_++;
            } else {
                game_.end_turn();
                sel_hand_ = -1;
            }
        } else {
            // No legal move available — pass.
            game_.end_turn();
            sel_hand_ = -1;
        }
        return;
    }

    // ── Driving: roll + drive once, then end-turn ────────────────────────
    if (p.state == PlayerState::Driving) {
        roll_and_drive_();
        game_.end_turn();
        sel_hand_ = -1;
    }
}

void GameScene::run_ai_turn_() {
    // Legacy entrypoint kept for compatibility — drains the turn synchronously.
    // Unused now that update() drives ai_step_ per-tick, but left in case
    // something else calls it.
    if (game_.phase() == GamePhase::GameOver) return;
    const Player& p = game_.active_player();
    if (!p.is_ai) return;

    // Economy: AI responds to pending trade offers
    if (game_.economy_mode() && game_.pending_trade().pending &&
        game_.pending_trade().to_player == game_.active_player_index()) {
        const TradeOffer& offer = game_.pending_trade();
        // Simple AI: compute rough value of tiles offered vs requested
        int offered_val = 0, requested_val = 0;
        const Player& from = game_.players()[offer.from_player];
        for (int i : offer.offer_hand_indices)
            if (i < (int)from.hand.size()) offered_val += tile_market_price(from.hand[i]);
        for (int i : offer.request_hand_indices)
            if (i < (int)p.hand.size()) requested_val += tile_market_price(p.hand[i]);
        offered_val += offer.offer_coins;
        requested_val += offer.request_coins;
        int diff = std::clamp(cfg_.aiDifficulty, 0, 3);
        // Expert/Hard accept >= 100% value, Normal >= 80%, Easy >= 60%
        static constexpr float kThresh[] = {0.6f, 0.8f, 1.0f, 1.0f};
        if (offered_val >= (int)(requested_val * kThresh[diff])) {
            game_.try_accept_trade();
        } else {
            game_.try_reject_trade();
        }
    }

    // First Class: claims are free actions — shared heuristic picks the best
    // pool offer for this AI's route (see ai/first_class_ai.cpp).
    if (game_.first_class_mode() && p.state == PlayerState::LayingTrack) {
        if (auto* fc = as_first_class(game_.mode())) {
            Difficulty fdiff = difficulty_from_int(cfg_.aiDifficulty);
            int idx = pick_contract_claim(game_, game_.active_player_index(), fdiff);
            if (idx >= 0) fc->try_claim_contract(game_, game_.active_player_index(), idx);
        }
    }

    if (p.state == PlayerState::LayingTrack) {
        Difficulty diff = difficulty_from_int(cfg_.aiDifficulty);
        int node_cap = std::clamp((int)(cfg_.aiMaxThinkSec * 6000.0f), 500, 60000);
        while (game_.actions_left() > 0) {
            AIDecision d = pick_ai_move(game_, diff,
                (std::uint64_t)SDL_GetTicksNS() + (std::uint64_t)game_.active_player().id,
                node_cap);
            if (d.kind == AIDecision::Kind::Place) {
                if (game_.try_place(d.handIndex, d.rotation, d.coord).ok) {
                    const auto& slot = game_.board().at(d.coord);
                    bool stop = slot && slot->has_stop_sign;
                    on_tile_landed_(d.coord, p.color_idx, stop);
                    if (app_) app_->audio().place();
                    if (stop && app_) app_->audio().stop_sign();
                }
                else break;
            } else if (d.kind == AIDecision::Kind::Exchange) {
                if (game_.try_exchange(d.handIndex, d.rotation, d.coord).ok) {
                    on_tile_landed_(d.coord, p.color_idx, false);
                    if (app_) app_->audio().exchange();
                } else break;
            } else break;
        }
        game_.end_turn();
    } else if (p.state == PlayerState::Driving) {
        roll_and_drive_();
        game_.end_turn();
    }
}

void GameScene::roll_and_drive_() {
    if (app_) app_->audio().die_roll();
    DieFace f = game_.roll_die();
    die_anim_face_ = f;
    die_anim_t_    = 0.001f;
    int n = game_.drive(f);
    status_msg_ = "Rolled " + std::string(f == DieFace::Stop ? "H"
                  : std::to_string((int)f)) + " — moved " + std::to_string(n);
    status_timer_ = 1.6f;
    const Player& p = game_.active_player();
    if (p.streetcar) {
        const auto& slot = game_.board().at(*p.streetcar);
        if (slot && slot->has_stop_sign) {
            stop_flash_coord_ = *p.streetcar;
            stop_flash_t_ = 1.0f;
            if (app_) app_->audio().stop_sign();
        }
    }
    if (app_ && game_.phase() == GamePhase::GameOver) app_->audio().win();
}

void GameScene::check_for_state_changes_() {
    int n = (int)game_.players().size();
    if ((int)prev_state_.size() != n) {
        prev_state_.assign(n, (int)PlayerState::LayingTrack);
        prev_step_.assign(n, 0);
        traced_.assign(n, false);
    }
    for (int i = 0; i < n; ++i) {
        const Player& q = game_.players()[i];
        int s = (int)q.state;
        if (s != prev_state_[i]) {
            if (q.state == PlayerState::Driving && !traced_[i]) {
                if (q.waypoints.size() >= 2) {
                    route_trace_player_ = i;
                    route_trace_t_      = 0.0f;
                    traced_[i] = true;
                    if (app_) app_->audio().route_done();
                }
            }
            prev_state_[i] = s;
        }
        prev_step_[i] = q.next_required_index;
    }
    int active = game_.active_player_index();
    if (active != prev_active_ && game_.phase() != GamePhase::GameOver) {
        if (app_) app_->audio().turn_end();
        // Trigger transition banner — but skip the very first turn (no prior).
        if (prev_active_ >= 0) {
            turn_banner_t_       = 0.001f;
            turn_banner_player_  = active;
        }
        // Deal-in the new active player's hand from above.
        anim_.start_hand_deal();
        prev_active_ = active;
    }
}

void GameScene::update(Application& app, float dt) {
    // Background music follows game state: pause menu gets ambient, and once
    // ANY player reaches phase 2 the soundtrack shifts for the rest of the game.
    {
        MusicTrack want = MusicTrack::Laying;
        if (paused_) {
            want = MusicTrack::Pause;
        } else {
            bool phase2 = game_.phase() == GamePhase::Driving ||
                          game_.phase() == GamePhase::GameOver;
            for (const Player& q : game_.players())
                if (q.state == PlayerState::Driving ||
                    q.state == PlayerState::Finished) { phase2 = true; break; }
            if (phase2) want = MusicTrack::Driving;
        }
        app.music().set_track(want);
    }

    // Pause (and the modal manual) freeze the simulation completely — no AI
    // beats, auction timers, slot machine, particles or animations may
    // advance beneath the overlay. Any in-flight AI future simply finishes in
    // the background and is consumed on resume (restart paths sync_ai_future_
    // before touching game_, so pausing mid-AI-move is safe).
    if (paused_ || show_help_) return;

    if (status_timer_ > 0) status_timer_ -= dt;
    if (game_.phase() == GamePhase::GameOver && !celebration_spawned_) {
        spawn_confetti_();
        celebration_spawned_ = true;
    }
    if (game_.phase() != GamePhase::GameOver && celebration_spawned_) {
        celebration_spawned_ = false;
        confetti_.clear();
    }
    if (!confetti_.empty()) update_confetti_(dt);

    if (stop_flash_t_ > 0.0f) {
        stop_flash_t_ -= dt * 0.7f;
        if (stop_flash_t_ <= 0.0f) {
            stop_flash_t_ = 0.0f;
            stop_flash_coord_ = std::nullopt;
        }
    }

    if (route_trace_player_ >= 0 && route_trace_t_ < 1.0f) {
        route_trace_t_ += dt * 0.65f;
        if (route_trace_t_ >= 1.0f) {
            route_trace_t_ = 1.0f;
            route_trace_player_ = -1;
        }
    }

    float target = (view_target_ == ViewMode::Iso) ? 1.0f : 0.0f;
    float speed = 4.5f;
    if (view_t_ < target) view_t_ = std::min(target, view_t_ + dt * speed);
    else if (view_t_ > target) view_t_ = std::max(target, view_t_ - dt * speed);

    anim_.tick(dt);
    if (sel_rot_anim_t_ < 1.0f) sel_rot_anim_t_ = std::min(1.0f, sel_rot_anim_t_ + dt / 0.18f);
    if (die_anim_t_ > 0.0f) {
        die_anim_t_ += dt / 0.95f;
        if (die_anim_t_ >= 1.0f) die_anim_t_ = 0.0f;
    }
    if (ai_place_glow_t_ > 0.0f) {
        ai_place_glow_t_ += dt / 1.0f;
        if (ai_place_glow_t_ >= 1.0f) {
            ai_place_glow_t_     = 0.0f;
            ai_place_glow_coord_ = std::nullopt;
        }
    }
    // Overlay entrance animations.
    bool auction_active = (game_.phase() == GamePhase::Auction) && game_.auction().active;
    if (auction_active) {
        auction_overlay_t_ = std::min(1.0f, auction_overlay_t_ + dt / 0.35f);
    } else {
        auction_overlay_t_ = 0.0f;
    }
    bool trade_active = game_.economy_mode() && game_.pending_trade().pending &&
                        game_.pending_trade().to_player == game_.active_player_index() &&
                        !game_.active_player().is_ai;
    if (trade_active) {
        trade_overlay_t_ = std::min(1.0f, trade_overlay_t_ + dt / 0.35f);
    } else {
        trade_overlay_t_ = 0.0f;
    }
    if (slot_active_) update_slot_machine_(dt);
    update_streetcar_smoothing_(dt);
    update_particles_(dt);
    update_score_popups_(dt);
    detect_score_deltas_();
    check_for_state_changes_();
    update_ai_lens_();
    if (turn_banner_t_ > 0.0f && turn_banner_t_ < 1.0f) {
        // Total banner duration: ~1.6s. The transition curve is shaped in draw.
        turn_banner_t_ = std::min(1.0f, turn_banner_t_ + dt / 1.6f);
        if (turn_banner_t_ >= 1.0f) {
            turn_banner_t_       = 0.0f;
            turn_banner_player_  = -1;
        }
    }

    if (game_.phase() == GamePhase::GameOver) return;

    // Auction phase: handle AI bidding and resolution
    if (game_.phase() == GamePhase::Auction) {
        if (!game_.auction().active) {
            // Auction just resolved — advance the turn
            game_.continue_after_auction();
            sel_hand_ = -1;
            return;
        }
        int bidder_idx = game_.auction().next_bidder;
        if (bidder_idx >= 0 && bidder_idx < (int)game_.players().size()) {
            const Player& bidder = game_.players()[bidder_idx];
            if (bidder.is_ai) {
                float bid_beat = fast_ai_ ? 0.05f : 0.6f;
                auction_ai_timer_ += dt;
                if (auction_ai_timer_ >= bid_beat) {
                    auction_ai_timer_ = 0.0f;
                    int current = game_.auction().current_bid;
                    Difficulty adiff =
                        difficulty_from_int(cfg_.aiDifficulty);
                    int node_cap = std::clamp((int)(cfg_.aiMaxThinkSec * 6000.0f),
                                              500, 60000);
                    // Need-based ceiling: how useful is this tile to the
                    // bidder's own route, and can it afford to keep a reserve.
                    int max_bid = auction_max_bid(game_, bidder_idx, adiff,
                                                  node_cap / 6);
                    if (current + 1 <= max_bid)
                        game_.try_auction_bid(bidder_idx, current + 1);
                    else
                        game_.try_auction_pass(bidder_idx);
                }
            } else {
                auction_ai_timer_ = 0.0f;
            }
        }
        return;
    }

    if (game_.active_player().is_ai) {
        // Per-substep gap: one tile, then a beat, then the next tile, etc.
        // Only F / the FAST dev button collapses pacing — dev mode itself is
        // just the reveal + tooling gate and must not change game speed.
        float gap_min = fast_ai_ ? 0.0f  : cfg_.aiMinThinkSec;
        float gap_max = fast_ai_ ? 0.05f : cfg_.aiMaxThinkSec;
        if (ai_timer_ == 0.0f) {
            std::uniform_real_distribution<float> d(gap_min, gap_max);
            ai_think_target_ = d(ai_rng_);
            // Kick off background A* immediately so it runs during the countdown
            // instead of blocking the render thread when the timer fires.
            // Only needed for LayingTrack (Driving/Trade/Contract paths are fast).
            if (!ai_future_launched_ && !pending_pair_ &&
                game_.active_player().state == PlayerState::LayingTrack &&
                game_.actions_left() > 0) {
                Difficulty diff2 = difficulty_from_int(cfg_.aiDifficulty);
                int nc = std::clamp((int)(cfg_.aiMaxThinkSec * 6000.0f), 500, 60000);
                std::uint64_t seed2 = (std::uint64_t)SDL_GetTicksNS()
                                    + (std::uint64_t)game_.active_player_index();
                // pick_ai_move takes const Game& — safe to call from another thread
                // because game_ is not mutated during the countdown period.
                ai_future_ = std::async(std::launch::async, pick_ai_move,
                                        std::cref(game_), diff2, seed2, nc);
                ai_future_launched_ = true;
            }
        }
        ai_timer_ += dt;
        if (ai_timer_ >= ai_think_target_) {
            // Retrieve the pre-computed decision. If the background A* hasn't
            // finished, DO NOT fall back to a synchronous pick: ai_step_
            // mutates game_ while the worker thread is still reading it — a
            // data race that crashes almost immediately under dev/fast pacing
            // where the think gap is ~0. Hold the beat and poll next frame.
            std::optional<AIDecision> pre;
            if (ai_future_launched_ && ai_future_.valid()) {
                auto status = ai_future_.wait_for(std::chrono::milliseconds(0));
                if (status != std::future_status::ready) {
                    ai_timer_ = ai_think_target_;  // stay primed, no relaunch
                    return;
                }
                pre = ai_future_.get();
            }
            ai_future_launched_ = false;
            ai_timer_ = 0.0f;
            ai_step_(pre);
        }
    } else {
        ai_timer_ = 0.0f;
        if (ai_future_launched_) {
            // Player switched from AI to human mid-turn (shouldn't happen, but be safe).
            if (ai_future_.valid()) ai_future_.wait();
            ai_future_launched_ = false;
        }
    }
}

void GameScene::render(Application& app, Renderer& r) {
    r.clear(theme().bg);

    DrawParams dp;
    dp.mode = (view_t_ > 0.5f) ? ViewMode::Iso : ViewMode::TopDown;
    dp.view_lerp_t = view_t_;
    dp.selected_hand = sel_hand_;
    dp.selected_rotation = sel_rot_;
    dp.exchange_mode = sel_hand_ >= 0 && hover_ && game_.board().at(*hover_).has_value();
    dp.hover = hover_;
    dp.anim = &anim_;
    dp.stop_flash_coord = stop_flash_coord_;
    dp.stop_flash_t = stop_flash_t_;
    dp.route_trace_player = route_trace_player_;
    dp.route_trace_t = route_trace_t_;
    dp.dev_mode = dev_mode_;
    dp.market_selected_slot = market_selected_slot_;
    dp.market_sell_mode = market_sell_mode_;
    dp.contract_pool_hover = contract_pool_hover_;
    dp.selected_rotation_from   = sel_rot_from_;
    dp.selected_rotation_anim_t = sel_rot_anim_t_;
    dp.end_turn_button_hover    = end_turn_hover_;
    dp.visual_drive_t           = &visual_drive_t_;
    draw_board_and_hud(r, layout_, game_, dp);

    draw_ai_lens_(r);

    if (status_timer_ > 0 && !status_msg_.empty()) {
        SDL_FRect sb{layout_.board_rect.x + 10.0f, layout_.board_rect.y + 6.0f,
                     layout_.board_rect.w - 20.0f, 28.0f};
        r.fill_rect(sb, {0, 0, 0, 160});
        r.draw_text_centered(status_msg_, sb.x + sb.w * 0.5f, sb.y + 6.0f,
                             {255, 220, 120, 255});
    }
    if (dev_mode_) {
        SDL_FRect badge{layout_.board_rect.x + 6.0f, layout_.board_rect.y + 6.0f, 96.0f, 20.0f};
        r.fill_rect(badge, {80, 40, 0, 200});
        r.draw_rect(badge, {220, 140, 40, 255});
        r.draw_text_centered("[ DEV MODE ]", badge.x + badge.w * 0.5f, badge.y + 3.0f,
                             {220, 160, 60, 255});
    }
    // In dev mode the FAST AI state is shown on its clickable mini button
    // instead of the passive badge.
    if (fast_ai_ && !dev_mode_) {
        float bx = layout_.board_rect.x + 6.0f;
        float by = layout_.board_rect.y + 6.0f;
        SDL_FRect badge{bx, by, 96.0f, 20.0f};
        r.fill_rect(badge, {0, 50, 70, 200});
        r.draw_rect(badge, {60, 190, 230, 255});
        r.draw_text_centered("[ FAST AI ]", badge.x + badge.w * 0.5f, badge.y + 3.0f,
                             {110, 210, 240, 255});
    }
    draw_dev_buttons_(r);

    if (game_.phase() != GamePhase::GameOver) {
        int ai = game_.active_player_index();
        if (game_.active_player().state == PlayerState::Driving) {
            float frac = (route_trace_player_ == ai) ? route_trace_t_ : 1.0f;
            draw_player_route_(r, ai, 1.0f, frac);
        }
    } else {
        draw_winning_route_(r);
        draw_confetti_(r);
    }

    draw_ai_thinking_(r);
    draw_ai_place_glow_(r);
    draw_particles_(r);
    draw_score_popups_(r);
    draw_die_animation_(r);
    if (slot_active_) draw_slot_machine_(r);
    draw_turn_banner_(r, app);

    if (game_.phase() == GamePhase::GameOver) {
        draw_post_game_(app, r);
    }

    // Economy overlays
    if (game_.phase() == GamePhase::Auction) draw_auction_overlay_(app, r);
    if (game_.economy_mode() && game_.pending_trade().pending &&
        game_.pending_trade().to_player == game_.active_player_index() &&
        !game_.active_player().is_ai) {
        draw_trade_overlay_(app, r);
    }

    draw_overlay_(app, r);
}

// ── Economy market hit-test helpers ──────────────────────────────────────────

SDL_FRect GameScene::market_slot_screen_rect_(int slotIdx) const {
    int n_others = std::max(0, (int)game_.players().size() - 1);
    float others_bottom = layout_.active_card_rect.y + layout_.active_card_rect.h + 8.0f
                        + (float)n_others * (layout_.other_player_row_h + 2.0f);
    float sy = others_bottom + 8.0f + 20.0f;  // +20 for header
    float rx = layout_.right_panel.x;
    float rw = layout_.right_panel.w;
    float ts = std::min(52.0f, (rw - 40.0f) / (float)Game::kMarketSize - 8.0f);
    float tgap = (rw - 20.0f - ts * Game::kMarketSize) / (Game::kMarketSize + 1);
    float tx = rx + 10.0f + tgap + slotIdx * (ts + tgap);
    return {tx - 3, sy + 1, ts + 6, ts + 6};
}

// ── First Class: contract pool hit-test helpers ──────────────────────────────

SDL_FRect GameScene::contract_slot_screen_rect_(int slotIdx) const {
    int n_others = std::max(0, (int)game_.players().size() - 1);
    float others_bottom = layout_.active_card_rect.y + layout_.active_card_rect.h + 8.0f
                        + (float)n_others * (layout_.other_player_row_h + 2.0f);
    float sy = others_bottom + 8.0f + 22.0f + 16.0f;  // +22 header, +16 rush strip
    float ey = layout_.sidebar_panel_bottom;
    float footer_h = 26.0f;
    int slots = FirstClassMode::kPoolSize;
    float avail = (ey - sy) - footer_h;
    float slot_h = std::clamp(avail / std::max(1, slots) - 4.0f, 26.0f, 44.0f);
    float rx = layout_.right_panel.x;
    float rw = layout_.right_panel.w;
    return {rx + 10.0f, sy + slotIdx * (slot_h + 4.0f), rw - 20.0f, slot_h};
}

int GameScene::hit_test_contract_pool_(float mx, float my) const {
    for (int i = 0; i < FirstClassMode::kPoolSize; ++i) {
        SDL_FRect s = contract_slot_screen_rect_(i);
        if (mx >= s.x && mx < s.x + s.w && my >= s.y && my < s.y + s.h) return i;
    }
    return -1;
}

// ── Dev-mode AI lens ─────────────────────────────────────────────────────────

SDL_FRect GameScene::dev_button_rect_(int idx) const {
    // Stacked directly under the [ DEV MODE ] badge (which sits at +6,+6, 96×20).
    return {layout_.board_rect.x + 6.0f,
            layout_.board_rect.y + 6.0f + 24.0f * (float)(idx + 1),
            96.0f, 20.0f};
}

void GameScene::draw_dev_buttons_(Renderer& r) {
    if (!dev_mode_) return;
    for (int i = 0; i < kDevButtonCount; ++i) {
        SDL_FRect b = dev_button_rect_(i);
        bool on    = (i == 0) ? ai_lens_ : fast_ai_;
        bool hover = dev_button_hover_ == i;
        const char* label = (i == 0) ? "LENS" : "FAST";
        SDL_Color bg, bd, tx;
        if (i == 0) {  // amber family (dev)
            bg = on ? SDL_Color{90, 60, 0, 220}   : SDL_Color{35, 28, 12, 200};
            bd = on ? SDL_Color{240, 170, 50, 255} : SDL_Color{140, 110, 50, 180};
            tx = on ? SDL_Color{255, 200, 90, 255} : SDL_Color{170, 140, 80, 255};
        } else {       // cyan family (matches FAST badge)
            bg = on ? SDL_Color{0, 60, 85, 220}    : SDL_Color{12, 28, 36, 200};
            bd = on ? SDL_Color{70, 200, 240, 255} : SDL_Color{50, 110, 135, 180};
            tx = on ? SDL_Color{120, 215, 245, 255} : SDL_Color{80, 140, 165, 255};
        }
        if (hover) {
            bg.r = (Uint8)std::min(255, bg.r + 25);
            bg.g = (Uint8)std::min(255, bg.g + 25);
            bg.b = (Uint8)std::min(255, bg.b + 25);
            bd = {255, 255, 255, 255};
        }
        r.fill_rect(b, bg);
        r.draw_rect(b, bd);
        r.draw_text(label, b.x + 10.0f, b.y + 3.0f, tx);
        // Status lamp (drawn, not a font glyph — the UI font may lack dots).
        SDL_Color lamp = on ? ((i == 0) ? SDL_Color{255, 190, 60, 255}
                                        : SDL_Color{80, 210, 240, 255})
                            : SDL_Color{45, 50, 60, 255};
        r.fill_circle(b.x + b.w - 13.0f, b.y + b.h * 0.5f, 5.0f, {6, 8, 14, 255});
        r.fill_circle(b.x + b.w - 13.0f, b.y + b.h * 0.5f, 4.0f, lamp);
        if (on)
            r.fill_circle(b.x + b.w - 14.5f, b.y + b.h * 0.5f - 1.5f, 1.5f,
                          {255, 255, 255, 150});
    }
}

void GameScene::update_ai_lens_() {
    if (!dev_mode_ || !ai_lens_ ||
        game_.phase() != GamePhase::LayingTrack ||
        game_.active_player().state != PlayerState::LayingTrack ||
        game_.actions_left() <= 0) {
        lens_moves_.clear();
        lens_sig_ = 0;
        return;
    }
    // Recompute only when the decision-relevant state changes — hand contents
    // cover market buys/trades, staged count covers placements and undo.
    std::uint64_t sig = 1469598103934665603ull;
    auto mix = [&](std::uint64_t v) {
        sig ^= v + 0x9e3779b97f4a7c15ull + (sig << 6) + (sig >> 2);
    };
    mix((std::uint64_t)game_.active_player_index());
    mix((std::uint64_t)game_.turn_count());
    mix((std::uint64_t)game_.actions_left());
    mix((std::uint64_t)game_.staged_actions().size());
    for (const TileType& t : game_.active_player().hand)
        mix(((std::uint64_t)(int)t.shape << 2) | (std::uint64_t)(t.rotation & 3));
    if (sig == lens_sig_) return;
    lens_sig_ = sig;

    Difficulty diff = difficulty_from_int(cfg_.aiDifficulty);
    int node_cap = std::clamp((int)(cfg_.aiMaxThinkSec * 6000.0f), 500, 60000);
    // Same difficulty + cap the real AI uses, so the lens shows the truth.
    // Runs synchronously, but only once per action (sig-gated) — acceptable
    // for a dev tool.
    lens_moves_ = explain_ai_moves(game_, diff, node_cap);
}

void GameScene::draw_ai_lens_(Renderer& r) {
    if (!dev_mode_ || !ai_lens_ || lens_moves_.empty()) return;
    if (game_.phase() != GamePhase::LayingTrack) return;

    ViewMode vm = (view_t_ > 0.5f) ? ViewMode::Iso : ViewMode::TopDown;

    // Aggregate moves per cell: a cell's heat is its best (lowest) score.
    struct CellAgg { Coord c; int best; int count; bool chosen; };
    std::unordered_map<int, CellAgg> agg;
    for (const auto& m : lens_moves_) {
        int key = m.coord.row * 100 + m.coord.col;
        auto it = agg.find(key);
        if (it == agg.end()) agg[key] = {m.coord, m.score, 1, m.chosen};
        else {
            it->second.count++;
            it->second.chosen |= m.chosen;
            it->second.best = std::min(it->second.best, m.score);
        }
    }
    std::vector<CellAgg> cells;
    cells.reserve(agg.size());
    for (auto& [k, a] : agg) cells.push_back(a);
    std::sort(cells.begin(), cells.end(), [](const CellAgg& a, const CellAgg& b) {
        if (a.best != b.best) return a.best < b.best;
        return a.chosen > b.chosen;
    });

    int smin = cells.front().best, smax = cells.back().best;
    float denom = (float)std::max(1, smax - smin);

    // Cell quad via the affine cell transform: basis vectors from neighbor
    // centers work in top-down, iso and any lerp between them.
    auto cell_quad = [&](Coord c, float inset, SDL_FPoint out[4]) {
        SDL_FPoint p0 = cell_center_screen(layout_, vm, view_t_, c);
        SDL_FPoint pc = cell_center_screen(layout_, vm, view_t_, {c.row, c.col + 1});
        SDL_FPoint pr = cell_center_screen(layout_, vm, view_t_, {c.row + 1, c.col});
        float exx = (pc.x - p0.x) * 0.5f * inset, exy = (pc.y - p0.y) * 0.5f * inset;
        float eyx = (pr.x - p0.x) * 0.5f * inset, eyy = (pr.y - p0.y) * 0.5f * inset;
        out[0] = {p0.x - exx - eyx, p0.y - exy - eyy};
        out[1] = {p0.x + exx - eyx, p0.y + exy - eyy};
        out[2] = {p0.x + exx + eyx, p0.y + exy + eyy};
        out[3] = {p0.x - exx + eyx, p0.y - exy + eyy};
    };

    // Heat ramp, hot = better: cold blue → amber → signal red.
    auto heat_color = [](float w) -> SDL_Color {
        auto lerp = [](float a, float b, float t) {
            return (Uint8)(a + (b - a) * t);
        };
        if (w < 0.5f) {
            float t = w * 2.0f;
            return {lerp(45, 235, t), lerp(90, 185, t), lerp(180, 55, t), 255};
        }
        float t = (w - 0.5f) * 2.0f;
        return {lerp(235, 255, t), lerp(185, 95, t), lerp(55, 45, t), 255};
    };

    const CellAgg* chosen_cell = nullptr;
    for (int i = 0; i < (int)cells.size(); ++i) {
        const CellAgg& a = cells[i];
        float w = 1.0f - (float)(a.best - smin) / denom;
        SDL_Color col = heat_color(w);
        SDL_FPoint q[4];
        cell_quad(a.c, 0.88f, q);
        col.a = (Uint8)(55 + 75 * w);
        r.fill_polygon(q, 4, col);
        col.a = (Uint8)(120 + 100 * w);
        r.draw_polygon(q, 4, col, 1.2f);
        if (a.chosen) chosen_cell = &cells[i];
        // Rank numbers on the hottest cells only — beyond that the color
        // gradient carries the story without cluttering the board.
        if (i < 8) {
            SDL_FPoint ctr = cell_center_screen(layout_, vm, view_t_, a.c);
            std::string rank = std::to_string(i + 1);
            r.draw_text_centered(rank, ctr.x + 1.0f, ctr.y - 8.0f + 1.0f, {0, 0, 0, 200});
            r.draw_text_centered(rank, ctr.x, ctr.y - 8.0f, {255, 255, 255, 235});
        }
    }

    // The move the AI would commit: pulsing outline + hand-slot marker.
    const AIMoveInsight* pick = nullptr;
    for (const auto& m : lens_moves_)
        if (m.chosen) { pick = &m; break; }
    if (chosen_cell && pick) {
        float pulse = 0.5f + 0.5f * std::sin(anim_.hover_phase * 5.0f);
        SDL_FPoint q[4];
        cell_quad(chosen_cell->c, 0.98f, q);
        r.draw_polygon(q, 4, {120, 255, 140, (Uint8)(150 + 100 * pulse)}, 2.5f);
        SDL_FPoint ctr = cell_center_screen(layout_, vm, view_t_, chosen_cell->c);
        r.draw_text_centered("PICK", ctr.x, ctr.y + 4.0f, {140, 255, 160, 255});

        // Which hand tile it would use (placement AI only runs for the active
        // player, whose hand is the one on screen).
        if (pick->handIndex < 5) {
            SDL_FRect hs = hand_slot_rect(layout_, pick->handIndex);
            if (hs.w > 0.0f) {
                float pad = 3.0f;
                SDL_FRect hr{hs.x - pad, hs.y - pad, hs.w + 2 * pad, hs.h + 2 * pad};
                r.draw_rect(hr, {120, 255, 140, (Uint8)(140 + 110 * pulse)});
                r.draw_text_centered("AI", hr.x + hr.w * 0.5f, hr.y - 16.0f,
                                     {140, 255, 160, 255});
            }
        }
    }

    // Legend strip along the bottom edge of the board. Metrics derive from
    // the real font height (22 pt) so the two lines never overlap.
    {
        float mw = 0, line_h = 0;
        r.measure_text("Hg", mw, line_h);
        float pad = 6.0f;
        float lh = pad + line_h + 4.0f + std::max(11.0f, line_h) + pad;
        float lx = layout_.board_rect.x + 6.0f;
        float ly = layout_.board_rect.y + layout_.board_rect.h - lh - 6.0f;
        float lw = 430.0f;
        r.fill_rect({lx, ly, lw, lh}, {0, 0, 0, 175});
        r.draw_rect({lx, ly, lw, lh}, {240, 170, 50, 200});
        std::string hdr = "AI LENS  \xc2\xb7  " + std::to_string(lens_moves_.size()) +
                          " moves / " + std::to_string(cells.size()) + " cells";
        if (pick) hdr += pick->is_exchange ? "  \xc2\xb7  pick: exchange"
                                           : "  \xc2\xb7  pick: place";
        r.draw_text(hdr, lx + 8.0f, ly + pad, {255, 200, 90, 255});
        // Gradient bar: cold (considered) → hot (best).
        float gx = lx + 8.0f, gy = ly + pad + line_h + 6.0f, gw = 110.0f, gh = 9.0f;
        const int steps = 22;
        for (int s = 0; s < steps; ++s) {
            SDL_Color c = heat_color((float)s / (steps - 1));
            r.fill_rect({gx + gw * s / steps, gy, gw / steps + 1.0f, gh}, c);
        }
        r.draw_text("hot = better, green = pick", gx + gw + 10.0f,
                    gy + gh * 0.5f - line_h * 0.5f, {200, 200, 200, 255});
    }
}

SDL_FRect GameScene::market_sell_button_rect_() const {
    int n_others = std::max(0, (int)game_.players().size() - 1);
    float others_bottom = layout_.active_card_rect.y + layout_.active_card_rect.h + 8.0f
                        + (float)n_others * (layout_.other_player_row_h + 2.0f);
    float sy = others_bottom + 8.0f + 20.0f;
    float ts = std::min(52.0f, (layout_.right_panel.w - 40.0f) / (float)Game::kMarketSize - 8.0f);
    float btn_y = sy + 4.0f + ts + 12.0f;
    float rx = layout_.right_panel.x;
    float rw = layout_.right_panel.w;
    return {rx + rw * 0.5f - 40.0f, btn_y, 80.0f, 24.0f};
}


}  // namespace linie2
