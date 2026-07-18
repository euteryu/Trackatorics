#pragma once
#include <future>
#include <optional>
#include <random>
#include <vector>

#include "ai/heuristic_ai.hpp"
#include "core/game.hpp"
#include "render/board_renderer.hpp"
#include "scenes/scene.hpp"
#include "ui/button.hpp"

namespace linie2 {

class GameScene : public Scene {
public:
    explicit GameScene(GameConfig cfg);
    // Waits for any in-flight background AI computation: the worker reads
    // game_, which dies with the scene.
    ~GameScene() override;

    void enter(Application&) override;
    void handle_event(Application&, const SDL_Event&) override;
    void update(Application&, float dt) override;
    void render(Application&, Renderer&) override;

private:
    void recompute_layout_(Application&);
    void try_place_or_exchange_(Coord c);
    // One AI sub-step (claims contract, places one tile, rolls die, or
    // ends turn). Called by update() once per think-gap so the AI's actions
    // appear paced rather than blitzed.
    // pre_decision: A* result pre-computed on a background thread; used instead
    // of calling pick_ai_move() synchronously to avoid render-thread stutter.
    void ai_step_(std::optional<AIDecision> pre_decision = std::nullopt);
    void run_ai_turn_();
    int  ai_step_idx_{0};       // increments per substep within current AI turn
    int  ai_last_active_{-1};   // detects active-player change to reset step index

    // Async AI computation: pick_ai_move runs on a background thread while the
    // think timer counts down, so A* never blocks the render thread.
    std::future<AIDecision> ai_future_;
    bool ai_future_launched_{false};
    // Block until any in-flight AI future finishes. MUST be called before
    // anything that destroys or reassigns game_ (restart, scene teardown) —
    // the worker holds a reference to it.
    void sync_ai_future_();

    // Two-tile commutative-pair search for AI. When pick_ai_move returns no
    // single legal placement, try pairs of (handIdx_a, coord_a) ×
    // (handIdx_b, coord_b) where each is individually invalid but together
    // valid (e.g. swap two adjacent tiles whose curves connect each other).
    // Returns a planned 2-decision sequence for the current turn, or empty.
    struct AIPair {
        int hand_a; int rot_a; Coord coord_a; bool exchange_a;
        int hand_b; int rot_b; Coord coord_b; bool exchange_b;
    };
    std::optional<AIPair> find_pair_move_();
    // Pending second half of a planned pair (consumed on the next AI substep).
    std::optional<AIPair> pending_pair_;
    // Bundles anim + particle puff (+ sparkle if stop placed) on a successful
    // tile placement. Call after game_.try_place / try_exchange returns ok.
    void on_tile_landed_(Coord c, int color_idx, bool stop_placed);
    void roll_and_drive_();
    void check_for_state_changes_();
    void draw_post_game_(Application& app, Renderer& r);
    void draw_ai_thinking_(Renderer& r);

    GameConfig cfg_;
    Game game_;
    Application* app_{nullptr};
    BoardLayout layout_{};
    int sel_hand_{-1};
    int sel_rot_{0};
    // Rotation animation: when R / mousewheel changes sel_rot_, sel_rot_from_
    // is the previous rotation and sel_rot_anim_t_ ticks 0→1 over ~0.18s.
    int   sel_rot_from_{0};
    float sel_rot_anim_t_{1.0f};
    bool  end_turn_hover_{false};
    std::optional<Coord> hover_;
    float ai_timer_{0.0f};
    float ai_think_target_{0.4f};  // seconds to wait before this AI move
    std::mt19937 ai_rng_{42};
    std::string status_msg_;
    float status_timer_{0.0f};

    // View / animation state
    ViewMode view_target_{ViewMode::TopDown};
    float view_t_{0.0f};   // current lerp 0..1 toward Iso
    AnimState anim_;

    // Overlays
    bool paused_{false};
    bool show_help_{false};
    // Conductor's Manual vertical scroll (mouse wheel / arrows). max is
    // computed during draw from the measured content height.
    float help_scroll_{0.0f};
    float help_scroll_max_{1e9f};
    // Keep in sync with the add() calls in rebuild_pause_buttons_ — panel
    // height in both rebuild_pause_buttons_ and draw_overlay_ derives from it.
    static constexpr int kPauseButtonCount = 6;
    std::vector<Button> pause_buttons_;
    void rebuild_pause_buttons_(Application& app);
    void draw_overlay_(Application&, Renderer& r);

    // Win celebration
    struct Confetti {
        float x, y, vx, vy;
        float spin, rot;
        SDL_Color color;
        float life;
    };
    std::vector<Confetti> confetti_;
    bool celebration_spawned_{false};
    void spawn_confetti_();
    void update_confetti_(float dt);
    void draw_confetti_(Renderer& r);

    // ── General-purpose particle puff / sparkle system ────────────────────
    struct Particle {
        enum class Kind : std::uint8_t { Puff, Sparkle };
        Kind kind{Kind::Puff};
        float x{0}, y{0};
        float vx{0}, vy{0};
        float life{0}, life_max{1.0f};
        float size{4.0f};
        float spin{0}, rot{0};
        SDL_Color color{255,255,255,255};
    };
    std::vector<Particle> particles_;
    void spawn_puff_(float x, float y, SDL_Color c, int count = 10);
    void spawn_sparkle_(float x, float y, SDL_Color c, int count = 8);
    void update_particles_(float dt);
    void draw_particles_(Renderer& r);

    // ── Floating score popups (e.g. "+3 coins", "+5 VP") ───────────────────
    struct ScorePopup {
        float x{0}, y{0};
        float vy{-40.0f};
        float life{0}, life_max{1.4f};
        SDL_Color color{255,255,255,255};
        std::string text;
    };
    std::vector<ScorePopup> score_popups_;
    void spawn_score_popup_(float x, float y, std::string text, SDL_Color c);
    void update_score_popups_(float dt);
    void draw_score_popups_(Renderer& r);

    // For score-popup delta detection: snapshot per-player resources each frame.
    std::vector<int> prev_coins_;
    std::vector<int> prev_vp_;
    void detect_score_deltas_();
    void draw_player_route_(Renderer& r, int playerIdx, float alpha_scale = 1.0f,
                            float reveal_frac = 1.0f);
    void draw_winning_route_(Renderer& r);

    // Stop-sign flash state
    std::optional<Coord> stop_flash_coord_;
    float stop_flash_t_{0.0f};

    // Route trace animation when a player enters driving
    int   route_trace_player_{-1};
    float route_trace_t_{1.0f};   // 0..1
    std::vector<bool> traced_;    // per-player flag (true = trace already played)

    // Per-player previous state (for state-change detection)
    std::vector<int> prev_state_;  // PlayerState as int
    std::vector<int> prev_step_;   // next_required_index

    // Dev mode (backtick): reveals all hidden info
    bool dev_mode_{false};

    // Fast-forward (F): collapses AI presentation pacing (think-gap beats,
    // auction bid delays) for quick AI-vs-AI runthroughs. Does NOT reveal
    // hidden info and does NOT reduce AI search depth — only the theatre.
    bool fast_ai_{false};

    // ── Dev-mode AI lens ──────────────────────────────────────────────────
    // Heatmap of every candidate move the placement AI is weighing for the
    // active player (on a human turn it doubles as a hint). Toggled by the
    // AI LENS dev button or L while dev mode is on. lens_moves_ is cached and
    // recomputed only when lens_sig_ (a hash of the decision-relevant game
    // state) changes — explain_ai_moves runs A* and is not per-frame cheap.
    bool ai_lens_{false};
    std::vector<AIMoveInsight> lens_moves_;
    std::uint64_t lens_sig_{0};
    int dev_button_hover_{-1};
    void update_ai_lens_();
    void draw_ai_lens_(Renderer& r);
    // Mini buttons stacked under the [ DEV MODE ] badge (0 = AI LENS, 1 = FAST AI).
    static constexpr int kDevButtonCount = 2;
    SDL_FRect dev_button_rect_(int idx) const;
    void draw_dev_buttons_(Renderer& r);

    // Track active player to fire turn-end sound on change
    int prev_active_{-1};

    // Turn-transition banner (slides in from right when active player changes).
    float turn_banner_t_{0.0f};      // 0..1 lifecycle; 0 = inactive
    int   turn_banner_player_{-1};   // player index whose turn just started
    void  draw_turn_banner_(Renderer& r, Application& app);

    // Die roll animation (driving phase). die_anim_t_ ticks 0..1 over ~0.85s;
    // 0 = inactive. Spinning phase shows random faces; settle phase shows the
    // rolled face with a scale bounce; then fades out.
    float    die_anim_t_{0.0f};
    DieFace  die_anim_face_{DieFace::N1};
    void     draw_die_animation_(Renderer& r);

    // AI just-placed glow: brief colored ring on the cell where the AI most
    // recently placed a tile, so the human can see what happened.
    std::optional<Coord> ai_place_glow_coord_;
    float                ai_place_glow_t_{0.0f};   // 0..1; 0 = inactive
    int                  ai_place_glow_color_idx_{0};
    void                 draw_ai_place_glow_(Renderer& r);

    // Smooth streetcar: per-player fractional waypoint position. Game state
    // teleports; this lerps to catch up at ~6 cells/sec for visual smoothness.
    // drive_delay_ holds the visual back so the die roll plays first.
    std::vector<float> visual_drive_t_;        // size = num players
    std::vector<int>   prev_drive_idx_;        // last seen game index per player
    std::vector<float> drive_delay_;           // seconds remaining before resuming smoothing
    void               update_streetcar_smoothing_(float dt);

    // Post-game UI buttons
    std::vector<Button> over_buttons_;
    void rebuild_over_buttons_(Application& app);

    // ── Economy mode UI ───────────────────────────────────────────────────────
    int  market_selected_slot_{-1};  // market tile selected for buy (-1 = none)
    bool market_sell_mode_{false};   // sell mode: next hand click sells tile

    // Auction overlay state
    int  auction_raise_amount_{0};   // amount above current bid the human wants to raise by
    float auction_ai_timer_{0.0f};   // timer before AI bids in auction
    float auction_overlay_t_{0.0f};  // 0..1 entrance animation
    float trade_overlay_t_{0.0f};    // 0..1 entrance animation
    int   auction_hover_btn_{-1};    // 0=minus,1=raise,2=pass,3=plus,-1=none
    int   trade_hover_btn_{-1};      // 0=accept,1=reject,-1=none

    // Trade panel state
    bool trade_panel_open_{false};          // initiator UI open
    int  trade_target_player_{-1};          // target player index
    std::vector<int> trade_offer_slots_;    // hand indices being offered
    std::vector<int> trade_request_slots_;  // hand indices being requested from target
    int  trade_offer_coins_{0};
    int  trade_request_coins_{0};

    void draw_auction_overlay_(Application& app, Renderer& r);
    void draw_trade_overlay_(Application& app, Renderer& r);
    void handle_auction_click_(float mx, float my, Application& app);
    SDL_FRect market_slot_screen_rect_(int slotIdx) const;
    SDL_FRect market_sell_button_rect_() const;

    // ── Economy mode slot machine (replaces instant die roll for humans) ─────
    // A horizontal gauge with a bouncing needle. Player presses Space to lock.
    bool  slot_active_{false};
    float slot_t_{0.0f};         // total time elapsed while spinning
    bool  slot_locked_{false};   // has the player pressed Space?
    float slot_lock_t_{0.0f};    // time since locked (0..1 lock anim)
    DieFace slot_result_{DieFace::N1};
    void  start_slot_machine_();
    void  update_slot_machine_(float dt);
    void  draw_slot_machine_(Renderer& r);
    void  finish_slot_machine_();  // apply the locked result to the game
    // Compute which DieFace the needle currently points at given slot_t_.
    DieFace slot_current_face_() const;

    // ── First Class mode UI ───────────────────────────────────────────────────
    int contract_pool_hover_{-1};
    SDL_FRect contract_slot_screen_rect_(int slotIdx) const;
    int  hit_test_contract_pool_(float mx, float my) const;
};

}  // namespace linie2
