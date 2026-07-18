// Headless AI-vs-AI simulator for balance-testing game modes (no SDL).
//
//   economy_sim [games=20] [players=3] [difficulty=2] [mode=economy|classic|firstclass]
//   difficulty: 0=Easy 1=Normal 2=Hard 3=Expert
//
// Drives full games with the same AI logic the GameScene uses (market,
// auctions, trades in Economy; contract claims in First Class) and prints
// aggregate balance stats.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "ai/economy_ai.hpp"
#include "ai/first_class_ai.hpp"
#include "ai/heuristic_ai.hpp"
#include "core/game.hpp"
#include "core/mode/first_class_mode.hpp"
#include "core/rules.hpp"

using namespace linie2;

struct SimStats {
    int games{0}, finished_games{0};
    long long total_turns{0};
    int market_buys{0}, market_sells{0};
    int trades_proposed{0}, trades_accepted{0}, trades_fell_through{0};
    int auctions{0}, auctions_won{0};
    long long auction_paid{0}, auction_list_value{0};
    long long end_coins{0};
    int end_coin_samples{0};
    int min_end_coins{1 << 30}, max_end_coins{0};
    int eliminations{0};
    // First Class
    int end_laying{0}, end_driving{0}, end_finished{0};
    long long end_deck{0};
    int contracts_claimed{0};
    long long vp_total{0}, vp_winner{0};
    int vp_min{1 << 30}, vp_max{0};
    FirstClassMode::VPBreakdown bd_total{};
};

int main(int argc, char** argv) {
    int games      = argc > 1 ? std::atoi(argv[1]) : 20;
    int players    = argc > 2 ? std::atoi(argv[2]) : 3;
    int difficulty = argc > 3 ? std::atoi(argv[3]) : 2;
    GameMode mode  = GameMode::Economy;
    if (argc > 4) {
        if (std::strcmp(argv[4], "classic") == 0)    mode = GameMode::Classic;
        if (std::strcmp(argv[4], "firstclass") == 0) mode = GameMode::FirstClass;
    }
    bool economy     = (mode == GameMode::Economy);
    bool first_class = (mode == GameMode::FirstClass);

    Difficulty diff = difficulty_from_int(difficulty);
    // Matches the live default: aiMaxThinkSec 1.2 * 6000 (see GameScene).
    const int node_cap = 7200;
    SimStats st;
    std::mt19937_64 rng(0xBADC0FFEEULL);

    for (int gi = 0; gi < games; ++gi) {
        GameConfig cfg;
        cfg.numPlayers = players;
        cfg.numAI      = players;
        cfg.aiDifficulty = difficulty;
        cfg.gameMode   = mode;
        cfg.seed       = rng();
        Game g = Game::create(cfg);
        st.games++;

        int guard = 0;
        const int kGuard = 4000;
        while (g.phase() != GamePhase::GameOver && ++guard < kGuard) {
            // ── Auction ────────────────────────────────────────────────────
            if (g.phase() == GamePhase::Auction) {
                if (!g.auction().active) {
                    g.continue_after_auction();
                    continue;
                }
                int b = g.auction().next_bidder;
                if (b < 0 || b >= (int)g.players().size()) break;
                int max_bid = auction_max_bid(g, b, diff, node_cap / 6);
                int next = g.auction().current_bid + 1;
                bool was_active = g.auction().active;
                int list_value = tile_market_price(g.auction().tile);
                if (next <= max_bid) g.try_auction_bid(b, next);
                else                 g.try_auction_pass(b);
                if (was_active && !g.auction().active) {
                    st.auctions++;
                    if (g.auction().highest_bidder >= 0) {
                        st.auctions_won++;
                        st.auction_paid += g.auction().current_bid;
                        st.auction_list_value += list_value;
                    }
                }
                continue;
            }

            const Player& p = g.active_player();

            // ── Trade response ─────────────────────────────────────────────
            if (g.economy_mode() && g.pending_trade().pending &&
                g.pending_trade().to_player == g.active_player_index()) {
                if (ai_accept_trade(g, g.pending_trade(), diff, node_cap / 4)) {
                    if (g.try_accept_trade().ok) st.trades_accepted++;
                    else                         st.trades_fell_through++;
                } else {
                    g.try_reject_trade();
                }
            }

            if (p.state == PlayerState::LayingTrack) {
                // ── First Class: contract claim (mirrors GameScene AI) ─────
                if (first_class) {
                    if (auto* fc = as_first_class(g.mode())) {
                        int ci = pick_contract_claim(g, g.active_player_index(), diff);
                        if (ci >= 0 &&
                            fc->try_claim_contract(g, g.active_player_index(), ci))
                            st.contracts_claimed++;
                    }
                }
                // ── Market + trade proposal (mirrors GameScene AI) ─────────
                if (g.economy_mode()) {
                    MarketDecision md = pick_market_action(g, diff, node_cap / 4);
                    if (md.kind == MarketDecision::Kind::Buy) {
                        if (g.try_market_buy(md.market_index, md.hand_slot).ok)
                            st.market_buys++;
                    } else if (md.kind == MarketDecision::Kind::Sell) {
                        if (g.try_market_sell(md.hand_slot).ok)
                            st.market_sells++;
                    }
                }
                // ── Tile placement ─────────────────────────────────────────
                while (g.actions_left() > 0) {
                    AIDecision d = pick_ai_move(g, diff, rng(), node_cap);
                    bool ok = false;
                    if (d.kind == AIDecision::Kind::Place)
                        ok = g.try_place(d.handIndex, d.rotation, d.coord).ok;
                    else if (d.kind == AIDecision::Kind::Exchange)
                        ok = g.try_exchange(d.handIndex, d.rotation, d.coord).ok;
                    if (!ok) break;
                }
                // Trade proposals go out AFTER placements so the snapshotted
                // tiles survive until the recipient responds.
                if (g.economy_mode()) {
                    if (auto offer = propose_ai_trade(g, diff, rng(), node_cap / 4)) {
                        if (g.try_initiate_trade(*offer).ok) st.trades_proposed++;
                    }
                }
                g.end_turn();
            } else if (p.state == PlayerState::Driving) {
                g.drive(g.roll_die());
                if (g.phase() != GamePhase::GameOver) g.end_turn();
            } else {
                g.end_turn();
            }
        }

        st.total_turns += g.turn_count();
        if (g.phase() == GamePhase::GameOver) st.finished_games++;
        for (const Player& p : g.players()) {
            if (p.eliminated) st.eliminations++;
            st.end_coins += p.coins;
            st.end_coin_samples++;
            st.min_end_coins = std::min(st.min_end_coins, p.coins);
            st.max_end_coins = std::max(st.max_end_coins, p.coins);
        }
        if (first_class) {
            auto* fc = as_first_class(g.mode());
            int winner_vp = 0;
            st.end_deck += (long long)g.deck().size();
            for (int i = 0; i < (int)g.players().size(); ++i) {
                // Elimination sets state=Finished too — don't count it as a
                // real route completion.
                if (!g.players()[i].eliminated) {
                    switch (g.players()[i].state) {
                        case PlayerState::LayingTrack: st.end_laying++; break;
                        case PlayerState::Driving:     st.end_driving++; break;
                        case PlayerState::Finished:    st.end_finished++; break;
                        default: break;
                    }
                }
                int vp = g.players()[i].vp;
                st.vp_total += vp;
                st.vp_min = std::min(st.vp_min, vp);
                st.vp_max = std::max(st.vp_max, vp);
                winner_vp = std::max(winner_vp, vp);
                const auto& bd = fc->vp_breakdown(i);
                st.bd_total.contracts   += bd.contracts;
                st.bd_total.express     += bd.express;
                st.bd_total.interchange += bd.interchange;
                st.bd_total.rush        += bd.rush;
                st.bd_total.concession  += bd.concession;
                st.bd_total.finish      += bd.finish;
                st.bd_total.deliveries  += bd.deliveries;
            }
            st.vp_winner += winner_vp;
        }
        std::printf("game %2d: %s in %3d turns\n", gi + 1,
                    g.phase() == GamePhase::GameOver ? "finished" : "GUARD HIT",
                    g.turn_count());
    }

    std::printf("\n=== %s | %d games | %d players | difficulty %d ===\n",
                first_class ? "FIRST CLASS" : (economy ? "ECONOMY" : "CLASSIC"),
                games, players, difficulty);
    std::printf("finished:        %d / %d\n", st.finished_games, st.games);
    std::printf("avg turns/game:  %.1f\n", (double)st.total_turns / st.games);
    std::printf("eliminations:    %d\n", st.eliminations);
    if (first_class) {
        int samples = st.games * players;
        std::printf("end states:      laying %d  driving %d  finished %d  eliminated %d  (of %d)\n",
                    st.end_laying, st.end_driving, st.end_finished,
                    st.eliminations, samples);
        std::printf("end deck avg:    %.1f tiles\n", (double)st.end_deck / st.games);
        std::printf("VP/player avg:   %.1f  (min %d, max %d)   winner avg: %.1f\n",
                    (double)st.vp_total / samples, st.vp_min, st.vp_max,
                    (double)st.vp_winner / st.games);
        std::printf("contracts:       claimed %.1f/game, delivered %.1f/game "
                    "(%.0f%% of claims)\n",
                    (double)st.contracts_claimed / st.games,
                    (double)st.bd_total.deliveries / st.games,
                    st.contracts_claimed
                        ? 100.0 * st.bd_total.deliveries / st.contracts_claimed : 0.0);
        std::printf("express hits:    %d of %d deliveries (%.0f%%)\n",
                    st.bd_total.express / FirstClassMode::kExpressBonus,
                    st.bd_total.deliveries,
                    st.bd_total.deliveries
                        ? 100.0 * (st.bd_total.express / FirstClassMode::kExpressBonus)
                              / st.bd_total.deliveries : 0.0);
        std::printf("VP sources/game: contracts %.1f  express %.1f  interchange %.1f"
                    "  rush %.1f  concession %.1f  finish %.1f\n",
                    (double)st.bd_total.contracts / st.games,
                    (double)st.bd_total.express / st.games,
                    (double)st.bd_total.interchange / st.games,
                    (double)st.bd_total.rush / st.games,
                    (double)st.bd_total.concession / st.games,
                    (double)st.bd_total.finish / st.games);
        return 0;
    }
    if (st.end_coin_samples) {
        std::printf("end coins avg:   %.1f  (min %d, max %d)\n",
                    (double)st.end_coins / st.end_coin_samples,
                    st.min_end_coins, st.max_end_coins);
    }
    std::printf("market buys:     %d   sells: %d\n", st.market_buys, st.market_sells);
    std::printf("trades:          proposed %d, accepted %d, fell through %d\n",
                st.trades_proposed, st.trades_accepted, st.trades_fell_through);
    std::printf("auctions:        %d resolved, %d won by a bidder\n",
                st.auctions, st.auctions_won);
    if (st.auctions_won) {
        std::printf("auction paid:    avg %.1f vs list value avg %.1f\n",
                    (double)st.auction_paid / st.auctions_won,
                    (double)st.auction_list_value / st.auctions_won);
    }
    return 0;
}
