#pragma once
#include <cstdint>
#include <optional>

#include "ai/heuristic_ai.hpp"
#include "core/game.hpp"

namespace linie2 {

// One market action for an AI turn (Economy mode).
struct MarketDecision {
    enum class Kind { None, Buy, Sell };
    Kind kind{Kind::None};
    int market_index{-1};
    int hand_slot{-1};   // Buy: hand slot to replace (-1 = add to hand). Sell: slot to sell.
};

// How well tile t serves player_idx's remaining planned route: weighted count
// of plan cells the tile could fill in some rotation (empty cells count more
// than exchange cells). 0 = not on the plan. When the board is too blocked to
// plan, falls back to a flexibility proxy based on exit count.
int tile_route_usefulness(const Game& g, int player_idx, TileType t, int node_cap);

// Decide one market buy/sell for the active AI player, or None. Call once per
// turn BEFORE placing tiles — try_market_sell clears staged actions.
MarketDecision pick_market_action(const Game& g, Difficulty diff, int node_cap);

// Highest total the AI at bidder_idx should be willing to pay in the current
// auction, considering how useful the tile is to its route and keeping a coin
// reserve. 0 = pass immediately.
int auction_max_bid(const Game& g, int bidder_idx, Difficulty diff, int node_cap);

// Should the recipient (offer.to_player) accept this trade? Values tiles by
// market price plus how useful they are to the recipient's own route.
bool ai_accept_trade(const Game& g, const TradeOffer& offer, Difficulty diff,
                     int node_cap);

// Occasionally propose a tile trade from the active AI player to another
// player: give away a route-useless tile plus coins for a tile the AI needs.
// Returns nullopt most turns (throttled by seed).
std::optional<TradeOffer> propose_ai_trade(const Game& g, Difficulty diff,
                                           std::uint64_t seed, int node_cap);

}  // namespace linie2
