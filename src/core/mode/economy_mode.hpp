#pragma once
#include "core/mode/game_mode.hpp"

namespace linie2 {

// Economy = coin-based tile economy. Buy/sell from market, trade tiles, win
// auctions. First to finish still wins (coins are tactical, not the score).
class EconomyMode final : public IGameMode {
public:
    GameMode id() const override;
    const char* name() const override { return "Economy"; }

    int  starting_coins() const override { return 15; }
    int  free_draws_per_turn() const override { return 1; }
    bool wants_market() const override { return true; }
    bool coins_visible() const override { return true; }
    bool trades_enabled() const override { return true; }
    SidebarKind sidebar_kind() const override { return SidebarKind::EconomyMarket; }

    void on_tile_placed(Game& g, int player_idx, Coord pos, char building_id) override;
    void on_tile_undone(Game& g, int player_idx, char building_id) override;
    void on_turn_committed(Game& g, int player_idx, int actions_taken) override;
    void on_driver_passed_stop(Game& g, int player_idx, Coord pos, char building_id) override;
    void on_player_finished(Game& g, int player_idx, int rank) override;

    bool wants_event_trigger(const Game& g) const override;
    void trigger_event(Game& g) override;
};

}  // namespace linie2
