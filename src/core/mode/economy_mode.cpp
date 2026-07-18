#include "core/mode/economy_mode.hpp"

#include "core/game.hpp"
#include "core/player.hpp"

namespace linie2 {

GameMode EconomyMode::id() const { return GameMode::Economy; }

void EconomyMode::on_tile_placed(Game& g, int player_idx, Coord pos, char building_id) {
    (void)pos;
    if (building_id == 0) return;
    Player& p = g.players()[player_idx];
    p.coins += 3;
    g.append_log(p.name + " connects building stop (+3 coins)");
}

void EconomyMode::on_tile_undone(Game& g, int player_idx, char building_id) {
    if (building_id == 0) return;
    Player& p = g.players()[player_idx];
    p.coins -= 3;
}

void EconomyMode::on_turn_committed(Game& g, int player_idx, int actions_taken) {
    if (actions_taken <= 0) return;
    Player& p = g.players()[player_idx];
    p.coins += 1;
}

void EconomyMode::on_driver_passed_stop(Game& g, int player_idx, Coord pos, char building_id) {
    (void)pos; (void)building_id;
    Player& p = g.players()[player_idx];
    p.coins += 2;
    g.append_log(p.name + " passes stop (+2 coins)");
}

void EconomyMode::on_player_finished(Game& g, int player_idx, int rank) {
    static constexpr int kBonus[] = {0, 8, 5, 3, 0, 0, 0};
    if (rank >= 1 && rank <= 6) {
        Player& p = g.players()[player_idx];
        p.coins += kBonus[rank];
        if (kBonus[rank] > 0)
            g.append_log(p.name + " finish bonus +" + std::to_string(kBonus[rank]) + " coins");
    }
}

bool EconomyMode::wants_event_trigger(const Game& g) const {
    return g.turn_count() % 5 == 0;  // every 5 turns
}

void EconomyMode::trigger_event(Game& g) {
    g.start_auction();
}

}  // namespace linie2
