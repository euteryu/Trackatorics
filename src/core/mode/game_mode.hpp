#pragma once
//
// IGameMode: strategy interface that owns mode-divergent behaviour.
//
// Goal: keep Game core clean and avoid `if (gameMode == X)` sprawl as new modes
// are added. Each mode is a self-contained unit that hooks into well-defined
// decision points in the game loop. Future modes (e.g. Business) plug in by
// implementing this interface; no edits to game.cpp are required for behaviour
// that fits into the existing hooks.
//
#include <memory>
#include <string>

#include "core/direction.hpp"

namespace linie2 {

class Game;
struct Player;
enum class GameMode : std::uint8_t;

// Where the right-side info panel should host its mode-specific widget.
// Renderer dispatches on this; it is not behaviour-significant.
enum class SidebarKind : std::uint8_t {
    Shortcuts,      // default — controls cheatsheet
    EconomyMarket,  // Economy: tile market with prices + sell button
    ContractPool,   // First Class: open contract pool
};

class IGameMode {
public:
    virtual ~IGameMode() = default;

    // ── Identity ─────────────────────────────────────────────────────────────
    virtual GameMode id() const = 0;
    virtual const char* name() const = 0;

    // ── Static configuration ─────────────────────────────────────────────────
    virtual int  starting_coins() const { return 0; }
    virtual int  free_draws_per_turn() const { return 2; }
    virtual bool wants_market() const { return false; }      // populates Game::market_
    virtual bool coins_visible() const { return false; }     // HUD shows coins
    virtual bool uses_round_limit() const { return false; }
    virtual int  round_limit(int num_players) const { (void)num_players; return 0; }
    virtual SidebarKind sidebar_kind() const { return SidebarKind::Shortcuts; }
    virtual bool trades_enabled() const { return false; }

    // ── Lifecycle hooks ──────────────────────────────────────────────────────
    // Called once after Game::create finishes initial setup (deck, hands, etc.).
    virtual void on_game_start(Game& g) { (void)g; }

    // Called by Game::start_turn_ when active player begins a turn.
    virtual void on_turn_start(Game& g, int player_idx) { (void)g; (void)player_idx; }

    // Called by Game::end_turn before the turn-counter increments. Receives the
    // number of place/exchange actions actually committed this turn.
    virtual void on_turn_committed(Game& g, int player_idx, int actions_taken) {
        (void)g; (void)player_idx; (void)actions_taken;
    }

    // Called once per round (when active player wraps to the start of player list).
    virtual void on_round_end(Game& g, int round_just_finished) {
        (void)g; (void)round_just_finished;
    }

    // Called by try_place after a successful tile placement. If the placement
    // auto-registered a building stop sign, building_id is the building char,
    // otherwise 0.
    virtual void on_tile_placed(Game& g, int player_idx, Coord pos, char building_id) {
        (void)g; (void)player_idx; (void)pos; (void)building_id;
    }

    // Called by try_undo_last when a place/exchange is reverted. building_id
    // matches the building stop that was registered (and is now unregistered),
    // or 0 if no stop was involved.
    virtual void on_tile_undone(Game& g, int player_idx, char building_id) {
        (void)g; (void)player_idx; (void)building_id;
    }

    // Called by drive() for every stop-sign cell the streetcar lands on or
    // passes through this step. Building_id is the building the stop belongs
    // to (or 0 for terminals).
    virtual void on_driver_passed_stop(Game& g, int player_idx, Coord pos, char building_id) {
        (void)g; (void)player_idx; (void)pos; (void)building_id;
    }

    // Called by drive() when a player reaches their final terminal (Finished).
    // rank is the 1-based finish order.
    virtual void on_player_finished(Game& g, int player_idx, int rank) {
        (void)g; (void)player_idx; (void)rank;
    }

    // ── Periodic mid-game events (e.g. Economy auction every 5 turns) ────────
    // If true, Game::end_turn will call trigger_event() instead of advancing
    // the turn directly. The mode is responsible for setting Game phase
    // appropriately (Auction etc.) and Game will resume after
    // continue_after_auction().
    virtual bool wants_event_trigger(const Game& g) const { (void)g; return false; }
    virtual void trigger_event(Game& g) { (void)g; }

    // ── Game-over override ───────────────────────────────────────────────────
    // Default is "first to finish wins". Modes may override for round-limit
    // games.
    virtual bool game_should_end(const Game& g) const { (void)g; return false; }

    // Score for a player at game-end. Default 0 (modes that score on
    // first-finish use the existing winner_ field instead).
    virtual int score_player(const Game& g, int player_idx) const {
        (void)g; (void)player_idx; return 0;
    }

    // Compute the winner. Returns -1 to indicate "use Game default" (first
    // finisher).
    virtual int compute_winner(const Game& g) const { (void)g; return -1; }
};

// Factory — produces an owning pointer to a fresh mode strategy instance.
std::unique_ptr<IGameMode> make_game_mode(GameMode id);

}  // namespace linie2
