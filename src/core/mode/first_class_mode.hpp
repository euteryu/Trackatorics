#pragma once
#include <deque>
#include <unordered_map>
#include <vector>

#include "core/mode/first_class_types.hpp"
#include "core/mode/game_mode.hpp"

namespace linie2 {

// First Class = round-limited service game. Build a route, deliver passenger
// contracts, claim building concessions. Highest VP wins after a fixed number
// of rounds — finishing first is no longer the goal.
//
// Fairness model: contracts come from a SHARED open pool (not random per
// player). All players see the same offerings; whoever claims first gets it.
// Concessions go to whichever player FIRST connects each building's stop.
//
// Design pillar (Into-the-Breach style): perfect information + telegraphing.
// Every pending threat/opportunity is visible before it resolves:
//  * Departure timers — each pool contract shows how many rounds until it
//    leaves unclaimed. Claim early (burn a portfolio slot) or gamble on it
//    still being there.
//  * Express windows — claiming stamps a visible delivery deadline; on-time
//    delivery earns +kExpressBonus VP, late earns base VP only.
//  * Interchange bonus — each delivered contract endpoint that matches an
//    endpoint you already delivered earns +kInterchangeBonus VP (hub play).
//  * Rush hour — a seeded schedule marks one building per kRushPeriod rounds;
//    the NEXT rush building is always shown. Concession fees there double and
//    deliveries touching it score +kRushDeliveryBonus.
class FirstClassMode final : public IGameMode {
public:
    GameMode id() const override;
    const char* name() const override { return "First Class"; }

    int  starting_coins() const override { return 0; }
    int  free_draws_per_turn() const override { return 2; }
    bool wants_market() const override { return false; }
    bool coins_visible() const override { return false; }
    bool uses_round_limit() const override { return true; }
    int  round_limit(int num_players) const override;
    SidebarKind sidebar_kind() const override { return SidebarKind::ContractPool; }

    // Lifecycle hooks
    void on_game_start(Game& g) override;
    void on_round_end(Game& g, int round_just_finished) override;
    void on_tile_placed(Game& g, int player_idx, Coord pos, char building_id) override;
    void on_tile_undone(Game& g, int player_idx, char building_id) override;
    void on_driver_passed_stop(Game& g, int player_idx, Coord pos, char building_id) override;
    void on_player_finished(Game& g, int player_idx, int rank) override;

    bool game_should_end(const Game& g) const override;
    int  score_player(const Game& g, int player_idx) const override;
    int  compute_winner(const Game& g) const override;

    // ── First-Class-specific accessors (renderer / scene / AI consume these) ─
    static constexpr int kPoolSize = 4;
    static constexpr int kPortfolioCap = 3;

    const std::vector<Contract>& contract_pool() const { return contract_pool_; }
    int concession_owner(char building_id) const;  // -1 if unclaimed
    int round_limit_value() const { return round_limit_cached_; }
    int next_finish_bonus_remaining() const;

    // Rush hour schedule — deterministic from the game seed, so the whole
    // upcoming schedule is knowable (telegraph). steps = rush periods ahead
    // (0 = current). Returns 0 if the board has no buildings.
    char rush_building_ahead(const Game& g, int steps) const;
    char rush_building_now(const Game& g) const  { return rush_building_ahead(g, 0); }
    char rush_building_next(const Game& g) const { return rush_building_ahead(g, 1); }

    // Where each player's VP came from — game-over screen + balance sim.
    // Invariant: sum of fields == Player::vp.
    struct VPBreakdown {
        int contracts{0};    // base contract VP
        int express{0};      // on-time delivery bonuses
        int interchange{0};  // shared-endpoint bonuses
        int rush{0};         // rush delivery + rush concession-claim bonuses
        int concession{0};   // pass fees earned (incl. doubled rush fees)
        int finish{0};       // finish-rank bonus
        int deliveries{0};   // count of contracts delivered (not VP)
    };
    const VPBreakdown& vp_breakdown(int player_idx) const;

    // Try to claim contract at pool_index for player. Free action (no actions_taken
    // increment). Fails if portfolio is at cap, pool empty, contract already gone,
    // or player not in LayingTrack.
    bool try_claim_contract(Game& g, int player_idx, int pool_index);

    // Tunables — per-stop pass VP, per-loop bonus, etc.
    static constexpr int kPassStopOwnerVP = 1;     // owner of concession scores this
    static constexpr int kFinishBonus[6] = {8, 5, 3, 2, 1, 0};  // by rank 1..6
    static constexpr int kExpressBonus       = 2;  // delivered within window
    // Window = base + vp_value rounds from claim. Balance-sim note: driving
    // realistically starts around round 13-20, so base 3 made express nearly
    // unhittable; 6 keeps "don't claim on round 1 and coast" tension while
    // rewarding a well-timed mid-game claim.
    static constexpr int kExpressWindowBase  = 6;
    static constexpr int kInterchangeBonus   = 1;  // per shared delivered endpoint
    static constexpr int kRushConcessionVP   = 2;  // replaces kPassStopOwnerVP at rush stop
    static constexpr int kRushDeliveryBonus  = 2;  // delivery touching rush building
    static constexpr int kRushClaimBonus     = 2;  // claiming concession AT the rush building
    static constexpr int kRushPeriod         = 2;  // rounds each rush building lasts
    static constexpr int kDepartMin          = 2;  // pool timer range (staggered)
    static constexpr int kDepartMax          = 4;

private:
    int round_limit_cached_{12};
    std::vector<Contract> contract_pool_;        // up to kPoolSize live offers
    std::deque<Contract>  contract_deck_;        // pre-shuffled queue
    std::unordered_map<char, int> concession_owner_;  // building -> player_idx
    int next_contract_id_{1};
    int pool_draw_counter_{0};                   // staggers departure timers
    std::vector<char> rush_schedule_;            // seeded building rotation
    // Buildings whose concession claim earned the rush bonus — so undo can
    // take the VP back. building -> player who was paid.
    std::unordered_map<char, int> rush_claim_paid_;
    // Endpoints of contracts each player has already delivered (interchange).
    std::unordered_map<int, std::vector<char>> delivered_endpoints_;
    std::unordered_map<int, VPBreakdown> vp_breakdown_;

    void seed_contract_deck_(Game& g);
    void refill_pool_(Game& g);
    void resolve_player_contracts_(Game& g, int player_idx);
};

// Convenience to fetch the FirstClassMode strategy off a Game when you know
// you're in First Class. Returns nullptr if not in First Class.
class IGameMode;
const FirstClassMode* as_first_class(const IGameMode& m);
FirstClassMode* as_first_class(IGameMode& m);

}  // namespace linie2
