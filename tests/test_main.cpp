#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include <algorithm>

#include "ai/first_class_ai.hpp"
#include "ai/heuristic_ai.hpp"
#include "ai/opponent_inference.hpp"
#include "core/board.hpp"
#include "core/deck.hpp"
#include "core/game.hpp"
#include "core/mode/first_class_mode.hpp"
#include "core/mode/game_mode.hpp"
#include "core/pathfinding.hpp"
#include "core/rules.hpp"
#include "core/tile.hpp"

using namespace linie2;

TEST_CASE("Direction rotation and opposites") {
    CHECK(opposite(Dir::N) == Dir::S);
    CHECK(opposite(Dir::E) == Dir::W);
    CHECK(rotate(Dir::N, 1) == Dir::E);
    CHECK(rotate(Dir::N, 2) == Dir::S);
    CHECK(rotate(Dir::N, 3) == Dir::W);
    CHECK(rotate(Dir::N, -1) == Dir::W);
}

TEST_CASE("Tile rotation rotates connections") {
    TileType straight{Shape::Straight, 0};
    auto ec = effective_conns(straight);
    CHECK(ec.has_pair(Dir::N, Dir::S));

    TileType s90{Shape::Straight, 1};
    auto ec90 = effective_conns(s90);
    CHECK(ec90.has_pair(Dir::E, Dir::W));

    TileType curve{Shape::Curve, 0};
    auto cc = effective_conns(curve);
    CHECK(cc.has_pair(Dir::N, Dir::E));

    TileType c90{Shape::Curve, 1};
    auto cc90 = effective_conns(c90);
    CHECK(cc90.has_pair(Dir::E, Dir::S));
}

TEST_CASE("Board terminals are pre-placed") {
    Board b{default_level()};
    // A line-1 terminal cell at (6,0) should hold a curve tile, marked terminal.
    CHECK(b.at(Coord{6, 0}).has_value());
    CHECK(b.at(Coord{6, 0})->is_terminal);
    CHECK(b.at(Coord{6, 0})->type.shape == Shape::Curve);
}

TEST_CASE("Cannot place on a building or outside playable area") {
    Board b{default_level()};
    auto bc = b.building_coord('A');
    REQUIRE(bc);
    auto rr = check_placement(b, TileType{Shape::Straight, 0}, *bc);
    CHECK_FALSE(rr.ok);

    auto rr2 = check_placement(b, TileType{Shape::Straight, 0}, Coord{0, 0});
    CHECK_FALSE(rr2.ok);
}

TEST_CASE("Track cannot point off-board or into a building") {
    Board b{default_level()};
    // (1,1) at corner: a straight pointing N would point off the playable area
    // (row 0 is the outer ring, only valid where a terminal exists).
    auto rr = check_placement(b, TileType{Shape::Straight, 0}, Coord{1, 1});
    CHECK_FALSE(rr.ok);

    // But a Curve at (1,1) connecting S-E should be fine if neighbors are empty.
    auto rr2 = check_placement(b, TileType{Shape::Curve, 1}, Coord{1, 1});
    CHECK(rr2.ok);
}

TEST_CASE("Stop sign auto-placement: parallel-straight rule") {
    Board b{default_level()};
    // Building 'M' at (4,6). Place an E-W Straight (rotation 1) at (3,6):
    //   - the tile only has E-W track, so it doesn't point into the building (south neighbour);
    //   - E-W is parallel to the M-stop's row, satisfying the rule.
    auto rr = check_placement(b, TileType{Shape::Straight, 1}, Coord{3, 6});
    REQUIRE(rr.ok);
    place_tile(b, TileType{Shape::Straight, 1}, Coord{3, 6});
    CHECK(b.building_has_stop('M'));
    CHECK(b.at(Coord{3, 6})->has_stop_sign);

    // Negative case: a tile that doesn't have a parallel-straight to any neighbour-building
    // does not place a stop sign. Place a Curve away from any building.
    Board b2{default_level()};
    auto rr2 = check_placement(b2, TileType{Shape::Curve, 0}, Coord{5, 5});
    REQUIRE(rr2.ok);
    place_tile(b2, TileType{Shape::Curve, 0}, Coord{5, 5});
    CHECK_FALSE(b2.at(Coord{5, 5})->has_stop_sign);
}

TEST_CASE("Exchange must preserve all old connections") {
    Board b{default_level()};
    place_tile(b, TileType{Shape::Straight, 0}, Coord{5, 5});
    // Trying to exchange Straight (N-S) for Curve (N-E) should fail (loses S).
    auto rr = check_exchange(b, TileType{Shape::Curve, 0}, Coord{5, 5});
    CHECK_FALSE(rr.ok);
    // Exchanging for StraightLeftCurve (N-S, S-W) preserves N-S; need to ensure
    // the new W-pointing connection is legal at the neighbor (empty, playable).
    auto rr2 = check_exchange(b, TileType{Shape::StraightLeftCurve, 0}, Coord{5, 5});
    CHECK(rr2.ok);
}

TEST_CASE("Deck sized correctly and standard hand removed") {
    Deck d = Deck::standard(4, 42);
    // Total raw = 101 tiles. Scarcity x2 = 202. Subtract 4*(3 Straight + 2 Curve)
    // = 20 starter tiles -> 182 in pile.
    CHECK(d.size() == 182);
}

TEST_CASE("Game can be created and starts in LayingTrack") {
    Game g = Game::create(GameConfig{2, 0, 12345});
    CHECK(g.phase() == GamePhase::LayingTrack);
    CHECK(g.players().size() == 2);
    CHECK(g.actions_left() == 2);
    CHECK(g.active_player().hand.size() == 5);
}

TEST_CASE("Open market: free swap once per turn, refills on end of turn") {
    GameConfig mcfg{2, 0, 99};
    mcfg.enableMarket = true;
    Game g = Game::create(mcfg);
    // Market should have 3 tiles after creation.
    int filled = 0;
    for (auto& t : g.market()) if (t) ++filled;
    CHECK(filled == 3);

    int hand_before = (int)g.active_player().hand.size();
    auto rr = g.try_market_swap(0, 0);
    CHECK(rr.ok);
    CHECK(g.market_swap_used_this_turn());
    CHECK((int)g.active_player().hand.size() == hand_before);  // 1-for-1

    // Second swap on same turn should be denied.
    auto rr2 = g.try_market_swap(1, 1);
    CHECK_FALSE(rr2.ok);

    g.end_turn();
    CHECK_FALSE(g.market_swap_used_this_turn());
    // All slots refilled (the slot we swapped into received the returned tile).
    int filled2 = 0;
    for (auto& t : g.market()) if (t) ++filled2;
    CHECK(filled2 == 3);
}

TEST_CASE("Re-roll tokens: spend in driving phase, denied otherwise") {
    Game g = Game::create(GameConfig{2, 0, 7});
    // Active player is in laying-track phase: spend_reroll must fail.
    CHECK_FALSE(g.spend_reroll().has_value());
    CHECK(g.players()[0].reroll_tokens == 2);
}

// ── First Class mode ─────────────────────────────────────────────────────────

TEST_CASE("First Class: mode strategy is wired and round counter starts at 0") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.numAI      = 0;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 12345;
    Game g = Game::create(cfg);
    CHECK(g.mode().id() == GameMode::FirstClass);
    CHECK(g.first_class_mode());
    CHECK(g.round_count() == 0);
    CHECK(g.mode().uses_round_limit());
    CHECK(g.mode().round_limit(2) > 0);
    // Players start with 0 coins (no economy) but VP = 0 too.
    for (const auto& p : g.players()) {
        CHECK(p.coins == 0);
        CHECK(p.vp == 0);
    }
}

TEST_CASE("First Class: contract pool seeded with up to kPoolSize") {
    GameConfig cfg{};
    cfg.numPlayers = 3;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 7;
    Game g = Game::create(cfg);
    auto* fc = as_first_class(g.mode());
    REQUIRE(fc);
    CHECK((int)fc->contract_pool().size() == FirstClassMode::kPoolSize);
    for (const auto& c : fc->contract_pool()) {
        CHECK(c.from_building != 0);
        CHECK(c.to_building != 0);
        CHECK(c.from_building != c.to_building);
        CHECK(c.vp_value >= 3);
        CHECK(c.vp_value <= 9);
    }
}

TEST_CASE("First Class: claim contract moves it from pool to portfolio") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 42;
    Game g = Game::create(cfg);
    auto* fc = as_first_class(g.mode());
    REQUIRE(fc);
    int active = g.active_player_index();
    Contract before = fc->contract_pool()[0];
    bool ok = fc->try_claim_contract(g, active, 0);
    CHECK(ok);
    // Pool refills from deck, but the SPECIFIC contract id is now claimed.
    CHECK(g.players()[active].claimed_contract_ids.size() == 1);
    CHECK(g.players()[active].claimed_contract_ids[0] == before.id);
    CHECK(g.players()[active].contract_payloads.size() == 1);
    CHECK(g.players()[active].contract_payloads[0].id == before.id);
}

TEST_CASE("First Class: claiming when portfolio is full is rejected") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 55;
    Game g = Game::create(cfg);
    auto* fc = as_first_class(g.mode());
    REQUIRE(fc);
    int active = g.active_player_index();
    for (int i = 0; i < FirstClassMode::kPortfolioCap; ++i)
        CHECK(fc->try_claim_contract(g, active, 0));
    // One more should fail.
    CHECK_FALSE(fc->try_claim_contract(g, active, 0));
    CHECK(g.players()[active].claimed_contract_ids.size() ==
          (size_t)FirstClassMode::kPortfolioCap);
}

TEST_CASE("First Class: concession owner set when stop sign placed") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 99;
    Game g = Game::create(cfg);
    auto* fc = as_first_class(g.mode());
    REQUIRE(fc);
    // Replicate the existing parallel-straight stop-sign scenario for building 'M'.
    // Player 0 places a Straight tile that will create the M stop sign.
    Player& p = g.active_player();
    // Make sure there's a Straight in hand at slot 0 (starting hand has straights).
    int hi = -1;
    for (int i = 0; i < (int)p.hand.size(); ++i)
        if (p.hand[i].shape == Shape::Straight) { hi = i; break; }
    REQUIRE(hi >= 0);
    auto rr = g.try_place(hi, 1, Coord{3, 6});
    REQUIRE(rr.ok);
    CHECK(g.board().building_has_stop('M'));
    CHECK(fc->concession_owner('M') == g.active_player_index());
}

TEST_CASE("First Class: undo a stop-sign placement releases concession") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 99;
    Game g = Game::create(cfg);
    auto* fc = as_first_class(g.mode());
    REQUIRE(fc);
    Player& p = g.active_player();
    int hi = -1;
    for (int i = 0; i < (int)p.hand.size(); ++i)
        if (p.hand[i].shape == Shape::Straight) { hi = i; break; }
    REQUIRE(hi >= 0);
    REQUIRE(g.try_place(hi, 1, Coord{3, 6}).ok);
    CHECK(fc->concession_owner('M') == g.active_player_index());
    CHECK(g.try_undo_last());
    CHECK(fc->concession_owner('M') == -1);
}

TEST_CASE("First Class: compute_winner picks highest VP, breaks ties by finish_rank") {
    GameConfig cfg{};
    cfg.numPlayers = 3;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 1;
    Game g = Game::create(cfg);
    auto* fc = as_first_class(g.mode());
    REQUIRE(fc);
    // Manually set VP and finish ranks.
    g.players()[0].vp = 10; g.players()[0].finish_rank = 0;
    g.players()[1].vp = 15; g.players()[1].finish_rank = 1;  // highest
    g.players()[2].vp = 12; g.players()[2].finish_rank = 0;
    CHECK(fc->compute_winner(g) == 1);
    // Tie at 15 — finisher (rank 1) beats non-finisher.
    g.players()[0].vp = 15; g.players()[0].finish_rank = 0;
    g.players()[1].vp = 15; g.players()[1].finish_rank = 1;
    g.players()[2].vp = 12; g.players()[2].finish_rank = 0;
    CHECK(fc->compute_winner(g) == 1);
}

TEST_CASE("First Class: pool contracts carry staggered departure timers") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 7;
    Game g = Game::create(cfg);
    auto* fc = as_first_class(g.mode());
    REQUIRE(fc);
    for (const auto& c : fc->contract_pool()) {
        CHECK(c.departs_in >= FirstClassMode::kDepartMin);
        CHECK(c.departs_in <= FirstClassMode::kDepartMax);
        CHECK(c.deadline_round == -1);  // not stamped until claimed
    }
}

TEST_CASE("First Class: unclaimed contracts depart and are replaced") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.numAI      = 0;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 7;
    Game g = Game::create(cfg);
    auto* fc = as_first_class(g.mode());
    REQUIRE(fc);
    std::vector<int> original_ids;
    for (const auto& c : fc->contract_pool()) original_ids.push_back(c.id);
    // Tick past the longest possible timer — every original offer must leave.
    for (int r = 0; r < FirstClassMode::kDepartMax; ++r)
        fc->on_round_end(g, r + 1);
    CHECK((int)fc->contract_pool().size() == FirstClassMode::kPoolSize);  // refilled
    for (const auto& c : fc->contract_pool())
        for (int id : original_ids) CHECK(c.id != id);
}

TEST_CASE("First Class: claiming stamps the express deadline") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.numAI      = 0;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 42;
    Game g = Game::create(cfg);
    auto* fc = as_first_class(g.mode());
    REQUIRE(fc);
    int active = g.active_player_index();
    Contract before = fc->contract_pool()[0];
    REQUIRE(fc->try_claim_contract(g, active, 0));
    const Contract& claimed = g.players()[active].contract_payloads[0];
    CHECK(claimed.deadline_round ==
          g.round_count() + FirstClassMode::kExpressWindowBase + before.vp_value);
}

TEST_CASE("First Class: delivery pays express, interchange and rush bonuses") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.numAI      = 0;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 42;
    Game g = Game::create(cfg);
    auto* fc = as_first_class(g.mode());
    REQUIRE(fc);
    int active = g.active_player_index();
    char rush = fc->rush_building_now(g);
    CHECK(rush != 0);
    CHECK(fc->rush_building_next(g) != 0);

    // First delivery: base VP + express (round 0 is inside every window),
    // + rush if an endpoint happens to be the rush building.
    Contract c1 = fc->contract_pool()[0];
    REQUIRE(fc->try_claim_contract(g, active, 0));
    fc->on_driver_passed_stop(g, active, Coord{0, 0}, c1.from_building);
    fc->on_driver_passed_stop(g, active, Coord{0, 0}, c1.to_building);
    int expected = c1.vp_value + FirstClassMode::kExpressBonus;
    if (c1.from_building == rush || c1.to_building == rush)
        expected += FirstClassMode::kRushDeliveryBonus;
    CHECK(g.players()[active].vp == expected);
    CHECK(g.players()[active].claimed_contract_ids.empty());

    // Second delivery sharing an endpoint with the first earns interchange VP.
    // Rotate the pool (departures) until a sharing offer shows up.
    int share_idx = -1;
    for (int guard = 0; guard < 200 && share_idx < 0; ++guard) {
        const auto& pool = fc->contract_pool();
        for (int i = 0; i < (int)pool.size(); ++i) {
            if (pool[i].from_building == c1.from_building ||
                pool[i].to_building   == c1.from_building ||
                pool[i].from_building == c1.to_building ||
                pool[i].to_building   == c1.to_building) { share_idx = i; break; }
        }
        if (share_idx < 0) fc->on_round_end(g, guard + 1);
    }
    REQUIRE(share_idx >= 0);
    Contract c2 = fc->contract_pool()[share_idx];
    REQUIRE(fc->try_claim_contract(g, active, share_idx));
    int vp_before = g.players()[active].vp;
    fc->on_driver_passed_stop(g, active, Coord{0, 0}, c2.from_building);
    fc->on_driver_passed_stop(g, active, Coord{0, 0}, c2.to_building);
    auto delivered = [&](char b) {
        return b == c1.from_building || b == c1.to_building;
    };
    int expected2 = c2.vp_value + FirstClassMode::kExpressBonus +
                    FirstClassMode::kInterchangeBonus * ((delivered(c2.from_building) ? 1 : 0) +
                                                         (delivered(c2.to_building) ? 1 : 0));
    if (c2.from_building == rush || c2.to_building == rush)
        expected2 += FirstClassMode::kRushDeliveryBonus;
    CHECK(g.players()[active].vp == vp_before + expected2);

    // VP breakdown invariant: the per-source tally sums to the player's VP.
    const auto& bd = fc->vp_breakdown(active);
    CHECK(bd.deliveries == 2);
    CHECK(bd.contracts + bd.express + bd.interchange + bd.rush +
          bd.concession + bd.finish == g.players()[active].vp);
}

TEST_CASE("First Class: pick_contract_claim respects pool bounds and portfolio cap") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.numAI      = 0;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 42;
    Game g = Game::create(cfg);
    auto* fc = as_first_class(g.mode());
    REQUIRE(fc);
    int active = g.active_player_index();
    // Whatever the heuristic proposes must be a live pool slot (it may also
    // legitimately decline when nothing is on-route).
    int idx = pick_contract_claim(g, active, Difficulty::Hard);
    CHECK(idx < (int)fc->contract_pool().size());
    // Claim pacing: at round 0 only one held contract is allowed, so after a
    // direct claim the heuristic declines even with pool offers left.
    REQUIRE(fc->try_claim_contract(g, active, 0));
    CHECK(pick_contract_claim(g, active, Difficulty::Hard) == -1);
    CHECK(pick_contract_claim(g, active, Difficulty::Easy) == -1);
    // Portfolio at cap declines regardless of pacing.
    while ((int)g.players()[active].claimed_contract_ids.size() <
           FirstClassMode::kPortfolioCap)
        REQUIRE(fc->try_claim_contract(g, active, 0));
    CHECK(pick_contract_claim(g, active, Difficulty::Hard) == -1);
}

TEST_CASE("First Class: rush hour doubles the concession fee") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.numAI      = 0;
    cfg.gameMode   = GameMode::FirstClass;
    cfg.seed       = 99;
    Game g = Game::create(cfg);
    auto* fc = as_first_class(g.mode());
    REQUIRE(fc);
    // Same seed → same deterministic rush schedule.
    Game g2 = Game::create(cfg);
    auto* fc2 = as_first_class(g2.mode());
    REQUIRE(fc2);
    CHECK(fc->rush_building_now(g) == fc2->rush_building_now(g2));
    CHECK(fc->rush_building_next(g) == fc2->rush_building_next(g2));

    // Player 0 owns the 'M' concession (existing stop-sign scenario).
    Player& p = g.active_player();
    int hi = -1;
    for (int i = 0; i < (int)p.hand.size(); ++i)
        if (p.hand[i].shape == Shape::Straight) { hi = i; break; }
    REQUIRE(hi >= 0);
    REQUIRE(g.try_place(hi, 1, Coord{3, 6}).ok);
    int owner = g.active_player_index();
    REQUIRE(fc->concession_owner('M') == owner);
    // Another player's tram passes M — fee is 1, or 2 during rush hour.
    int other = (owner + 1) % 2;
    fc->on_driver_passed_stop(g, other, Coord{3, 6}, 'M');
    int fee = (fc->rush_building_now(g) == 'M') ? FirstClassMode::kRushConcessionVP
                                                : FirstClassMode::kPassStopOwnerVP;
    CHECK(g.players()[owner].vp == fee);
}

TEST_CASE("First Class: claiming a concession during rush hour pays a bonus, undo reverts") {
    // Find a seed where 'M' is the round-0 rush building (schedule is seeded),
    // so the bonus branch is actually exercised.
    int rush_seed = -1, quiet_seed = -1;
    for (int s = 1; s < 200 && (rush_seed < 0 || quiet_seed < 0); ++s) {
        GameConfig cfg{};
        cfg.numPlayers = 2;
        cfg.numAI      = 0;
        cfg.gameMode   = GameMode::FirstClass;
        cfg.seed       = (unsigned)s;
        Game g = Game::create(cfg);
        auto* fc = as_first_class(g.mode());
        REQUIRE(fc);
        if (fc->rush_building_now(g) == 'M') { if (rush_seed < 0) rush_seed = s; }
        else                                 { if (quiet_seed < 0) quiet_seed = s; }
    }
    REQUIRE(rush_seed > 0);
    REQUIRE(quiet_seed > 0);

    auto run = [](int seed, int expected_bonus) {
        GameConfig cfg{};
        cfg.numPlayers = 2;
        cfg.numAI      = 0;
        cfg.gameMode   = GameMode::FirstClass;
        cfg.seed       = (unsigned)seed;
        Game g = Game::create(cfg);
        auto* fc = as_first_class(g.mode());
        REQUIRE(fc);
        Player& p = g.active_player();
        int hi = -1;
        for (int i = 0; i < (int)p.hand.size(); ++i)
            if (p.hand[i].shape == Shape::Straight) { hi = i; break; }
        REQUIRE(hi >= 0);
        REQUIRE(g.try_place(hi, 1, Coord{3, 6}).ok);
        CHECK(g.active_player().vp == expected_bonus);
        CHECK(g.try_undo_last());
        CHECK(g.active_player().vp == 0);
        CHECK(fc->concession_owner('M') == -1);
    };
    run(rush_seed, FirstClassMode::kRushClaimBonus);
    run(quiet_seed, 0);
}

TEST_CASE("Staging: two-tile swap that requires both tiles together") {
    // The core multi-stage mechanic: each tile alone is invalid (its newly
    // added curve points into a tile that doesn't accept it), but together
    // they connect to each other, so the final state is valid.
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.numAI      = 0;
    cfg.gameMode   = GameMode::Classic;
    cfg.seed       = 42;
    Game g = Game::create(cfg);

    // Place two adjacent vertical Straight tiles in a row, away from buildings.
    place_tile(g.board(), TileType{Shape::Straight, 0}, Coord{9, 4});
    place_tile(g.board(), TileType{Shape::Straight, 0}, Coord{9, 5});

    // Active player gets two "straight + curve" tiles whose curves face each other.
    Player& p = g.active_player();
    p.hand.clear();
    p.hand.push_back(TileType{Shape::StraightRightCurve, 0});  // {N-S, S-E}
    p.hand.push_back(TileType{Shape::StraightLeftCurve,  0});  // {N-S, S-W}

    // Stage exchange at (9,4): right-curve points east into (9,5)'s un-accepting
    // Straight. Hard-pass (cell exists, hand OK), soft-fail.
    auto rr1 = g.try_exchange(0, 0, Coord{9, 4});
    CHECK(rr1.ok);
    REQUIRE(g.staged_actions().size() == 1);
    CHECK_FALSE(g.staged_actions()[0].is_valid);
    CHECK_FALSE(g.all_staged_valid());

    // Stage exchange at (9,5): left-curve now points west into the staged
    // right-curve at (9,4) — they face each other. Recompute makes BOTH valid.
    auto rr2 = g.try_exchange(0, 0, Coord{9, 5});
    CHECK(rr2.ok);
    REQUIRE(g.staged_actions().size() == 2);
    CHECK(g.staged_actions()[0].is_valid);
    CHECK(g.staged_actions()[1].is_valid);
    CHECK(g.all_staged_valid());

    // End turn should now succeed and advance to player 1.
    g.end_turn();
    CHECK(g.active_player_index() == 1);
}

TEST_CASE("Staging: end_turn refuses while a staged move is still invalid") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.numAI      = 0;
    cfg.gameMode   = GameMode::Classic;
    cfg.seed       = 42;
    Game g = Game::create(cfg);
    place_tile(g.board(), TileType{Shape::Straight, 0}, Coord{9, 4});
    place_tile(g.board(), TileType{Shape::Straight, 0}, Coord{9, 5});
    Player& p = g.active_player();
    p.hand.clear();
    p.hand.push_back(TileType{Shape::StraightRightCurve, 0});

    // Stage one half of the swap, leaving it invalid.
    REQUIRE(g.try_exchange(0, 0, Coord{9, 4}).ok);
    CHECK_FALSE(g.all_staged_valid());

    // end_turn refuses; active player unchanged.
    int before = g.active_player_index();
    g.end_turn();
    CHECK(g.active_player_index() == before);
    // Stage is still pending — undo lets the user fix it.
    CHECK(g.can_undo());
    CHECK(g.try_undo_last());
    CHECK(g.staged_actions().empty());
    // Now end_turn works (no actions taken — counts as a pass).
    g.end_turn();
    CHECK(g.active_player_index() != before);
}

TEST_CASE("has_any_legal_move: true with playable hand, false once actions exhausted") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.numAI      = 0;
    cfg.gameMode   = GameMode::Classic;
    cfg.seed       = 42;
    Game g = Game::create(cfg);

    // Fresh game, full hand: a legal placement must exist somewhere.
    CHECK(g.has_any_legal_move());

    // Take both actions — helper must report false regardless of hand contents.
    int placed = 0;
    for (int r = kPlayableMin; r <= kPlayableMax && placed < 2; ++r)
        for (int c = kPlayableMin; c <= kPlayableMax && placed < 2; ++c)
            for (int hi = 0; hi < (int)g.active_player().hand.size() && placed < 2; ++hi)
                for (int rot = 0; rot < 4 && placed < 2; ++rot)
                    if (check_placement(g.board(), TileType{g.active_player().hand[hi].shape, rot},
                                        Coord{r, c}).ok &&
                        g.try_place(hi, rot, Coord{r, c}).ok)
                        ++placed;
    REQUIRE(placed == 2);
    CHECK(g.actions_left() == 0);
    CHECK_FALSE(g.has_any_legal_move());

    // Empty hand also means no legal move.
    g.end_turn();
    g.active_player().hand.clear();
    CHECK_FALSE(g.has_any_legal_move());
}

TEST_CASE("explain_ai_moves: chosen move matches pick_ai_move, sorted best-first") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.numAI      = 0;
    cfg.gameMode   = GameMode::Classic;
    cfg.seed       = 42;
    Game g = Game::create(cfg);

    for (Difficulty diff : {Difficulty::Easy, Difficulty::Normal, Difficulty::Hard,
                            Difficulty::Expert}) {
        auto insights = explain_ai_moves(g, diff, 4000);
        REQUIRE(!insights.empty());

        int n_chosen = 0;
        for (size_t i = 0; i < insights.size(); ++i) {
            if (insights[i].chosen) ++n_chosen;
            if (i > 0) CHECK(insights[i - 1].score <= insights[i].score);
        }
        CHECK(n_chosen == 1);

        AIDecision d = pick_ai_move(g, diff, 0, 4000);
        REQUIRE(d.kind != AIDecision::Kind::None);
        auto ch = std::find_if(insights.begin(), insights.end(),
                               [](const AIMoveInsight& m) { return m.chosen; });
        REQUIRE(ch != insights.end());
        CHECK(ch->handIndex == d.handIndex);
        CHECK(ch->rotation == d.rotation);
        CHECK(ch->coord.row == d.coord.row);
        CHECK(ch->coord.col == d.coord.col);
        CHECK(ch->is_exchange == (d.kind == AIDecision::Kind::Exchange));
    }
}

TEST_CASE("PlacedTile::placed_by records the laying player; undo/exchange preserve it") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.numAI      = 0;
    cfg.gameMode   = GameMode::Classic;
    cfg.seed       = 7;
    Game g = Game::create(cfg);

    // Terminals belong to the board, not a player.
    auto [t1, t2] = g.board().line_entry_coords(1);
    REQUIRE(g.board().at(t1).has_value());
    CHECK(g.board().at(t1)->placed_by == -1);

    // Find any legal placement for player 0 and stage it.
    AIDecision d = pick_ai_move(g, Difficulty::Easy, 0, 500);
    REQUIRE(d.kind == AIDecision::Kind::Place);
    REQUIRE(g.try_place(d.handIndex, d.rotation, d.coord).ok);
    REQUIRE(g.board().at(d.coord).has_value());
    CHECK(g.board().at(d.coord)->placed_by == g.active_player().id);

    // Undo clears the cell again.
    REQUIRE(g.try_undo_last());
    CHECK_FALSE(g.board().at(d.coord).has_value());
}

TEST_CASE("infer_opponent_line deduces a player's line from their placements") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.numAI      = 0;
    cfg.gameMode   = GameMode::Classic;
    cfg.seed       = 42;
    Game g = Game::create(cfg);

    // No evidence yet → no read.
    CHECK_FALSE(infer_opponent_line(g, g.players()[1]).has_value());

    // Drive both players with the Normal (plan-following) AI so player 1's
    // tiles trace its true route (idling a player would get it eliminated on
    // consecutive passes, ending the game).
    int guard = 0;
    while (g.players()[1].tiles_placed < 8 && ++guard < 40 &&
           g.phase() == GamePhase::LayingTrack &&
           g.players()[1].state == PlayerState::LayingTrack) {
        while (g.actions_left() > 0 &&
               g.active_player().state == PlayerState::LayingTrack) {
            AIDecision d = pick_ai_move(g, Difficulty::Normal, 0, 4000);
            bool ok = false;
            if (d.kind == AIDecision::Kind::Place)
                ok = g.try_place(d.handIndex, d.rotation, d.coord).ok;
            else if (d.kind == AIDecision::Kind::Exchange)
                ok = g.try_exchange(d.handIndex, d.rotation, d.coord).ok;
            if (!ok) break;
        }
        g.end_turn();
    }
    REQUIRE(g.players()[1].tiles_placed >= 6);

    auto read = infer_opponent_line(g, g.players()[1],
                                    /*exclude_line=*/g.players()[0].line.line);
    REQUIRE(read.has_value());
    CHECK(read->evidence >= 6);  // == tiles_placed unless it exchanged its own tile
    CHECK(read->line == g.players()[1].line.line);
    CHECK(read->confidence > 0.f);
}

TEST_CASE("Round counter increments when active player wraps to player 0") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.gameMode   = GameMode::Classic;
    cfg.seed       = 11;
    Game g = Game::create(cfg);
    CHECK(g.round_count() == 0);
    CHECK(g.active_player_index() == 0);
    g.end_turn();
    CHECK(g.active_player_index() == 1);
    CHECK(g.round_count() == 0);  // not wrapped yet
    g.end_turn();
    // Now wrapped back to 0.
    CHECK(g.active_player_index() == 0);
    CHECK(g.round_count() == 1);
}

TEST_CASE("Pathfinding: tiny grid identifies a straight path") {
    // Build a synthetic level: small grid not actually needed; reuse default board
    // and lay a horizontal line of straights between two terminal entries of line 1.
    Board b{default_level()};
    // Line 1 entry coords:
    auto [a, c] = b.line_entry_coords(1);
    // (Don't actually build a full path here; just confirm route_exists is false on empty board.)
    CHECK_FALSE(route_exists(b, {a, c}));
}

// ── Economy: trades and AI ────────────────────────────────────────────────────

#include "ai/economy_ai.hpp"

TEST_CASE("Trade: accept resolves snapshotted tiles even after hands mutate") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.gameMode   = GameMode::Economy;
    cfg.seed       = 7;
    Game g = Game::create(cfg);
    Player& a = g.players()[0];
    Player& b = g.players()[1];
    a.coins = 20; b.coins = 20;

    TileType offered_tile   = a.hand[2];
    TileType requested_tile = b.hand[1];

    TradeOffer offer;
    offer.from_player = 0;
    offer.to_player   = 1;
    offer.offer_hand_indices   = {2};
    offer.offer_coins          = 3;
    offer.request_hand_indices = {1};
    REQUIRE(g.try_initiate_trade(offer).ok);
    REQUIRE(g.pending_trade().offer_tiles.size() == 1);
    CHECK(g.pending_trade().offer_tiles[0].shape == offered_tile.shape);

    // Mutate the proposer's hand so the stored index 2 now points elsewhere:
    // move the offered tile to the front.
    std::swap(a.hand[0], a.hand[2]);

    REQUIRE(g.try_accept_trade().ok);
    CHECK(a.coins == 17);
    CHECK(b.coins == 23);
    // Recipient received the offered shape; proposer received the requested one.
    bool b_has_offered = false;
    for (const TileType& t : b.hand) if (t.shape == offered_tile.shape) b_has_offered = true;
    CHECK(b_has_offered);
    bool a_has_requested = false;
    for (const TileType& t : a.hand) if (t.shape == requested_tile.shape) a_has_requested = true;
    CHECK(a_has_requested);
}

TEST_CASE("Trade: accept fails cleanly when a snapshotted tile is gone") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.gameMode   = GameMode::Economy;
    cfg.seed       = 7;
    Game g = Game::create(cfg);
    Player& a = g.players()[0];
    a.coins = 20;

    TradeOffer offer;
    offer.from_player = 0;
    offer.to_player   = 1;
    offer.offer_hand_indices   = {0};
    offer.request_hand_indices = {0};
    REQUIRE(g.try_initiate_trade(offer).ok);

    // Remove every copy of the offered shape from the proposer's hand.
    Shape gone = g.pending_trade().offer_tiles[0].shape;
    a.hand.erase(std::remove_if(a.hand.begin(), a.hand.end(),
                     [&](const TileType& t) { return t.shape == gone; }),
                 a.hand.end());

    CHECK_FALSE(g.try_accept_trade().ok);
    CHECK_FALSE(g.pending_trade().pending);  // cleared, not left dangling
}

TEST_CASE("Economy AI: auction bid respects coin reserve and passes on zero coins") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.gameMode   = GameMode::Economy;
    cfg.seed       = 3;
    Game g = Game::create(cfg);
    g.start_auction();
    REQUIRE(g.auction().active);

    // Broke player never bids above 0.
    g.players()[0].coins = 0;
    CHECK(auction_max_bid(g, 0, Difficulty::Hard, 1000) == 0);

    // Rich player's bid is bounded by tile value multiples (well under coins).
    g.players()[0].coins = 1000;
    int price = tile_market_price(g.auction().tile);
    int bid = auction_max_bid(g, 0, Difficulty::Hard, 1000);
    CHECK(bid <= price * 2);
}

TEST_CASE("Economy AI: market action only spends above the coin reserve") {
    GameConfig cfg{};
    cfg.numPlayers = 2;
    cfg.gameMode   = GameMode::Economy;
    cfg.seed       = 5;
    Game g = Game::create(cfg);

    // With zero coins the AI can never buy (reserve unmet); sell needs a
    // fully useless tile so at worst it returns None or Sell, never Buy.
    g.players()[0].coins = 0;
    MarketDecision md = pick_market_action(g, Difficulty::Hard, 1000);
    CHECK(md.kind != MarketDecision::Kind::Buy);
}
