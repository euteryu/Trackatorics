// TRACKATORICS — Nintendo DS port.
//
// Screens: a main menu (game setup) → gameplay, with a START-button pause
// menu and a game-over overlay layered on top.
//
// Gameplay, bottom (touch) screen: zoomable board on the left, hand + tool
// buttons on the right. Top screen: text HUD + minimap.
//   - Tap a hand tile to select it (tap again or L/R to rotate).
//   - PLACE mode (default): tap a board cell to place/exchange.
//   - GRAB mode (tool button): drag the board to pan; taps never place.
//   - D-pad pans, SELECT toggles fit-all overview, B undoes.
//   - END/ROLL button (or A) ends the turn / rolls the die.
//   - START opens the pause menu.
#include <nds.h>

#include <cstdio>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "ai/heuristic_ai.hpp"
#include "core/game.hpp"
#include "ds_audio.h"
#include "ds_gfx.h"
#include "ds_menu.h"
#include "ds_views.h"

using namespace linie2;

static constexpr int kNodeCap = 1500;  // DS Lite ARM9 is 67 MHz
static constexpr int kAiBeat  = 26;    // frames between visible AI actions
static constexpr int kPan     = 4;     // D-pad pan speed (px/frame)

enum class Screen { MainMenu, Playing };

int main() {
    dsg::init_video();
    dsa::init();

    Screen screen = Screen::MainMenu;
    dsm::Setup setup;
    int menu_sel = 0;

    std::optional<Game> game;
    dsv::View view;
    Difficulty diff = Difficulty::Normal;
    std::mt19937_64 rng(0xC0FFEE);
    u64 seed = 0xC0FFEE;
    std::string status;

    bool paused = false;
    int pause_sel = 0, over_sel = 0;
    bool was_over = false;  // edge-detects GameOver for the fanfare

    bool dragging = false;
    int last_px = 0, last_py = 0;
    int ai_timer = 0, frame = 0;
    bool dirty = true;

    // Tumbling-die animation: tumbles for kRollTumble frames, then shows the
    // real result with a pulsing ring until kRollDone, then the drive applies.
    constexpr int kRollTumble = 36, kRollDone = 80;
    struct { bool active{false}; int t{0}; int shown{0}; DieFace result{}; } roll;
    static const DieFace kDieFaces[6] = {DieFace::N1, DieFace::N2, DieFace::N3,
                                         DieFace::N4, DieFace::Stop, DieFace::Stop};

    // AI-lens cache: explain_ai_moves is one full AI think, so recompute only
    // when the board state signature changes (turn/actions/staged/player).
    std::vector<AIMoveInsight> lens;
    u32 lens_sig = 0xFFFFFFFFu;

    auto reseed = [&]() { seed = seed * 6364136223846793005ULL + 0x9E3779B9 + frame; };

    auto start_game = [&]() {
        GameConfig cfg;
        dsm::build_config(setup, cfg);
        cfg.seed = seed;
        game.emplace(Game::create(cfg));
        diff = difficulty_from_int(cfg.aiDifficulty);
        dsv::init_views(*game);
        view = dsv::View{};
        dsv::scroll_to(view, Coord{7, 7});
        status = "welcome aboard";
        screen = Screen::Playing;
        paused = false;
        dragging = false;
        ai_timer = 0;
        roll.active = false;
        was_over = false;
        lens.clear();
        lens_sig = 0xFFFFFFFFu;
        dsa::sfx(dsa::Sfx::Start);
        dirty = true;
    };

    auto goto_menu = [&]() {
        screen = Screen::MainMenu;
        paused = false;
        dirty = true;
    };

    while (true) {
        swiWaitForVBlank();
        ++frame;
        dsa::update();
        scanKeys();
        u32 down = keysDown(), held = keysHeld(), kup = keysUp();
        touchPosition touch;
        touchRead(&touch);
        if (kup & KEY_TOUCH) dragging = false;

        // ═══════════════════════════ MAIN MENU ═══════════════════════════
        if (screen == Screen::MainMenu) {
            dsa::set_track(dsa::Track::Menu);
            if (down & KEY_X) dsa::toggle_mute();
            if (down & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT))
                dsa::sfx(dsa::Sfx::Click);
            if (down & KEY_UP)   { menu_sel = (menu_sel + dsm::ROW_COUNT - 1) % dsm::ROW_COUNT; dirty = true; }
            if (down & KEY_DOWN) { menu_sel = (menu_sel + 1) % dsm::ROW_COUNT; dirty = true; }
            if (down & KEY_LEFT)  { dsm::change_row(setup, menu_sel, -1); dirty = true; }
            if (down & KEY_RIGHT) { dsm::change_row(setup, menu_sel, +1); dirty = true; }

            bool launch = (down & KEY_A) || (down & KEY_START);
            if (down & KEY_TOUCH) {
                int dir = 0;
                int row = dsm::main_menu_touch(touch.px, touch.py, dir);
                if (row == dsm::ROW_START) { menu_sel = row; launch = true; }
                else if (row >= 0) {
                    menu_sel = row;
                    if (dir) dsm::change_row(setup, row, dir);
                    dsa::sfx(dsa::Sfx::Click);
                    dirty = true;
                }
            }
            // `continue` so the menu draw below can't consume the fresh
            // dirty flag — the Playing screen renders next frame.
            if (launch && dsm::mode_playable(setup.mode)) {
                reseed(); start_game(); continue;
            }

            // Redraw every other frame: the backdrop is animated (tram,
            // stars, signal); the top console only refreshes on input.
            if (dirty) dsm::draw_main_menu_top(setup);
            if (dirty || (frame & 1) == 0) {
                dsm::draw_main_menu(setup, menu_sel, (unsigned)frame);
                dsg::flush_main();
                dirty = false;
            }
            continue;
        }

        // ═══════════════════════════ PLAYING ═════════════════════════════
        Game& g = *game;
        const bool game_over = g.phase() == GamePhase::GameOver;

        // Music: one gameplay module per mode (Laying/Driving both resolve to
        // the Classic track; Economy gets its own once that mode ships).
        // Silence + fanfare at game over; the pause overlay holds the music.
        if (game_over) {
            dsa::set_track(dsa::Track::None);
            if (!was_over) dsa::sfx(dsa::Sfx::Win);
        } else {
            dsa::set_track(g.economy_mode() ? dsa::Track::Economy
                                            : dsa::Track::Laying);
        }
        was_over = game_over;
        dsa::set_music_paused(paused && !game_over);
        if (down & KEY_X) {
            status = dsa::toggle_mute() ? "sound off" : "sound on";
            dirty = true;
        }
        if (down & KEY_Y) {  // shortcut for the FAST dev tab
            view.fast_ai = !view.fast_ai;
            status = view.fast_ai ? "fast ai on" : "fast ai off";
            dsa::sfx(dsa::Sfx::Click);
            dirty = true;
        }

        if (game_over) {
            if ((down & KEY_UP) || (down & KEY_DOWN)) { over_sel ^= 1; dsa::sfx(dsa::Sfx::Click); dirty = true; }
            int hit = dsm::GO_NONE;
            if (down & KEY_TOUCH) hit = dsm::game_over_touch(touch.px, touch.py);
            if (down & KEY_A) hit = over_sel == 0 ? dsm::GO_REMATCH : dsm::GO_MENU;
            if (hit == dsm::GO_REMATCH) { reseed(); start_game(); }
            else if (hit == dsm::GO_MENU) { dsa::sfx(dsa::Sfx::Click); goto_menu(); }
        } else if (paused) {
            if ((down & KEY_UP) || (down & KEY_DOWN)) { pause_sel ^= 1; dsa::sfx(dsa::Sfx::Click); dirty = true; }
            int hit = dsm::PAUSE_NONE;
            if (down & KEY_TOUCH) hit = dsm::pause_touch(touch.px, touch.py);
            if (down & KEY_A) hit = pause_sel == 0 ? dsm::PAUSE_RESUME : dsm::PAUSE_QUIT;
            if ((down & KEY_START) || (down & KEY_B)) hit = dsm::PAUSE_RESUME;
            if (hit == dsm::PAUSE_RESUME) { paused = false; dsa::sfx(dsa::Sfx::Click); dirty = true; }
            else if (hit == dsm::PAUSE_QUIT) { dsa::sfx(dsa::Sfx::Click); goto_menu(); }
        } else if (down & KEY_START) {
            paused = true; pause_sel = 0; dsa::sfx(dsa::Sfx::Pause); dirty = true;
        } else if (roll.active) {
            // ── Die tumble in progress (human or AI roll) ────────────────
            ++roll.t;
            if (roll.t < kRollTumble) {
                int step = 2 + roll.t / 9;  // tumble slows as it settles
                if (roll.t % step == 0) {
                    roll.shown = (roll.shown + 1 + roll.t % 3) % 6;
                    dsa::sfx(dsa::Sfx::DieTick);
                }
                // Tap / A slams the die down early.
                if ((down & KEY_A) || (down & KEY_TOUCH)) roll.t = kRollTumble;
            } else if ((down & KEY_A) || (down & KEY_TOUCH)) {
                roll.t = kRollDone;  // skip the result pause
            }
            if (roll.t == kRollTumble) dsa::sfx(dsa::Sfx::DieLand);
            if (roll.t >= kRollDone) {
                roll.active = false;
                int steps = g.drive(roll.result);
                char buf[32];
                if (roll.result == DieFace::Stop) sprintf(buf, "rolled H: +%d", steps);
                else sprintf(buf, "rolled %d: +%d", (int)roll.result, steps);
                status = buf;
                if (g.phase() != GamePhase::GameOver) g.end_turn();
            }
            dirty = true;
        } else {
            // ── View controls ────────────────────────────────────────────
            if (down & KEY_SELECT) { view.overview = !view.overview; dirty = true; }
            if (!view.overview) {
                bool moved = false;
                if (held & KEY_LEFT)  { view.scroll_x -= kPan; moved = true; }
                if (held & KEY_RIGHT) { view.scroll_x += kPan; moved = true; }
                if (held & KEY_UP)    { view.scroll_y -= kPan; moved = true; }
                if (held & KEY_DOWN)  { view.scroll_y += kPan; moved = true; }
                if (moved) { dsv::clamp_scroll(view); dirty = true; }
                // Grab-tool drag panning.
                if (dragging && view.pan_mode && (held & KEY_TOUCH)) {
                    view.scroll_x += last_px - touch.px;
                    view.scroll_y += last_py - touch.py;
                    last_px = touch.px; last_py = touch.py;
                    dsv::clamp_scroll(view);
                    dirty = true;
                }
            }

            const Player& hp = g.active_player();
            const bool human_turn = !hp.is_ai;
            const bool laying = hp.state == PlayerState::LayingTrack &&
                                g.phase() == GamePhase::LayingTrack;
            const bool driving = hp.state == PlayerState::Driving;

            auto start_roll = [&]() {
                roll.active = true;
                roll.t = 0;
                roll.shown = (int)(rng() % 6);
                roll.result = g.roll_die();
                status = "rolling...";
                dirty = true;
            };

            auto do_primary = [&]() {
                if (driving) {
                    start_roll();
                } else if (laying) {
                    if (!g.all_staged_valid()) {
                        status = "staged tiles invalid - undo";
                        dsa::sfx(dsa::Sfx::Invalid);
                    } else if (g.actions_left() > 0 && g.has_any_legal_move()) {
                        status = "actions remain - place tiles";
                        dsa::sfx(dsa::Sfx::Invalid);
                    } else {
                        g.end_turn();
                        status = "turn ended";
                        dsa::sfx(dsa::Sfx::EndTurn);
                    }
                    dirty = true;
                }
            };

            auto toggle_dev_tab = [&](int tab) {
                if (tab == 0) {
                    view.fast_ai = !view.fast_ai;
                    status = view.fast_ai ? "fast ai on" : "fast ai off";
                } else {
                    view.ai_lens = !view.ai_lens;
                    status = view.ai_lens ? "ai lens: hints on" : "ai lens off";
                }
                dsa::sfx(dsa::Sfx::Click);
                dirty = true;
            };

            if (human_turn) {
                if (laying) {
                    if (down & (KEY_L | KEY_R)) dsa::sfx(dsa::Sfx::Click);
                    if (down & KEY_L) { view.rot = (view.rot + 3) & 3; dirty = true; }
                    if (down & KEY_R) { view.rot = (view.rot + 1) & 3; dirty = true; }
                    if (down & KEY_B) {
                        bool ok = g.try_undo_last();
                        status = ok ? "undone" : "nothing to undo";
                        dsa::sfx(ok ? dsa::Sfx::Undo : dsa::Sfx::Invalid);
                        dirty = true;
                    }
                }
                if (down & KEY_A) do_primary();

                if (down & KEY_TOUCH) {
                    dsv::SideButton sb =
                        dsv::touch_to_sidebar_button(touch.px, touch.py);
                    int slot = dsv::touch_to_hand_slot(touch.px, touch.py);
                    int dtab = dsv::touch_to_dev_tab(touch.px, touch.py);
                    Coord cell;
                    if (dtab >= 0) {
                        toggle_dev_tab(dtab);
                    } else if (sb == dsv::SideButton::Tool) {
                        view.pan_mode = !view.pan_mode;
                        status = view.pan_mode ? "grab: drag to pan" : "place mode";
                        dsa::sfx(dsa::Sfx::Click);
                        dirty = true;
                    } else if (sb == dsv::SideButton::Action) {
                        do_primary();
                    } else if (laying && slot >= 0 && slot < (int)hp.hand.size()) {
                        if (slot == view.sel_hand) view.rot = (view.rot + 1) & 3;
                        else { view.sel_hand = slot; view.rot = hp.hand[slot].rotation; }
                        dsa::sfx(dsa::Sfx::Click);
                        dirty = true;
                    } else if (dsv::touch_to_cell(view, touch.px, touch.py, cell)) {
                        if (view.pan_mode && !view.overview) {
                            dragging = true;
                            last_px = touch.px; last_py = touch.py;
                        } else if (laying) {
                            view.cursor = cell;
                            bool occ = g.board().at(cell).has_value();
                            RuleResult res = occ
                                ? g.try_exchange(view.sel_hand, view.rot, cell)
                                : g.try_place(view.sel_hand, view.rot, cell);
                            if (res.ok) {
                                status = occ ? "exchanged" : "placed";
                                if (!g.all_staged_valid()) status += " (incomplete)";
                                if (view.sel_hand >= (int)hp.hand.size()) view.sel_hand = 0;
                                dsa::sfx(occ ? dsa::Sfx::Exchange : dsa::Sfx::Place);
                            } else {
                                status = res.reason;
                                dsa::sfx(dsa::Sfx::Invalid);
                            }
                            dirty = true;
                        }
                    }
                }
                // A finished/eliminated human has nothing to do — pass along.
                if (!laying && !driving) { g.end_turn(); dirty = true; }
            } else {
                // ── AI turn, one action per beat ─────────────────────────
                // (Drag-panning is handled by the view-controls block above,
                // which runs regardless of whose turn it is.)
                if (down & KEY_TOUCH) {
                    // Let the human still pan / toggle tool / hit the dev tabs
                    // while the AI thinks.
                    dsv::SideButton sb =
                        dsv::touch_to_sidebar_button(touch.px, touch.py);
                    int dtab = dsv::touch_to_dev_tab(touch.px, touch.py);
                    Coord cell;
                    if (dtab >= 0) {
                        toggle_dev_tab(dtab);
                    } else if (sb == dsv::SideButton::Tool) {
                        view.pan_mode = !view.pan_mode;
                        dsa::sfx(dsa::Sfx::Click);
                        dirty = true;
                    } else if (view.pan_mode && !view.overview &&
                               dsv::touch_to_cell(view, touch.px, touch.py, cell)) {
                        dragging = true; last_px = touch.px; last_py = touch.py;
                    }
                }
                if (++ai_timer >= (view.fast_ai ? 4 : kAiBeat)) {
                    ai_timer = 0;
                    if (laying) {
                        if (g.actions_left() > 0) {
                            AIDecision d = pick_ai_move(g, diff, rng(), kNodeCap);
                            bool ok = false;
                            if (d.kind == AIDecision::Kind::Place)
                                ok = g.try_place(d.handIndex, d.rotation, d.coord).ok;
                            else if (d.kind == AIDecision::Kind::Exchange)
                                ok = g.try_exchange(d.handIndex, d.rotation, d.coord).ok;
                            if (ok) {
                                const auto& s = g.staged_actions().back();
                                dsa::sfx(d.kind == AIDecision::Kind::Place
                                             ? dsa::Sfx::Place : dsa::Sfx::Exchange);
                                if (!view.overview && !dragging) dsv::scroll_to(view, s.coord);
                            } else {
                                g.end_turn();
                            }
                        } else {
                            g.end_turn();
                        }
                    } else if (driving) {
                        if (view.fast_ai) {
                            // Fast-forward: skip the AI's die tumble.
                            g.drive(g.roll_die());
                            if (g.phase() != GamePhase::GameOver) g.end_turn();
                        } else {
                            // AI rolls through the same visible die tumble.
                            roll.active = true;
                            roll.t = 0;
                            roll.shown = (int)(rng() % 6);
                            roll.result = g.roll_die();
                        }
                    } else {
                        g.end_turn();
                    }
                    dirty = true;
                }
            }
        }

        // ── AI lens: recompute the hint heatmap when the state changed ────
        const bool lens_now = view.ai_lens && !game_over && !paused &&
                              !roll.active &&
                              g.phase() == GamePhase::LayingTrack &&
                              !g.active_player().is_ai &&
                              g.active_player().state == PlayerState::LayingTrack;
        if (lens_now) {
            u32 sig = u32(g.turn_count()) * 4096u + u32(g.actions_left()) * 512u +
                      u32(g.staged_actions().size()) * 16u +
                      u32(g.active_player_index());
            if (sig != lens_sig) {
                lens_sig = sig;
                lens = explain_ai_moves(g, diff, kNodeCap);  // one AI think
                dirty = true;
            }
        }

        // ── Render ────────────────────────────────────────────────────────
        if (dirty) {
            dsv::draw_bottom(g, view);
            if (lens_now)
                dsv::draw_ai_lens(view, lens.data(), (int)lens.size());
            if (roll.active) {
                bool settled = roll.t >= kRollTumble;
                dsv::draw_die_overlay(view,
                                      settled ? roll.result : kDieFaces[roll.shown],
                                      roll.t, settled);
            }
            if (game_over)   dsm::draw_game_over(g, over_sel);
            else if (paused) dsm::draw_pause(pause_sel);
            dsg::flush_main();
            dsv::draw_hud(g, view, status);  // full top screen, incl. minimap
            dirty = false;
        }
    }
}
