#include "ai/economy_ai.hpp"

#include <algorithm>
#include <limits>
#include <random>
#include <vector>

#include "core/route_planner.hpp"
#include "core/rules.hpp"

namespace linie2 {

namespace {

// Coins the AI tries to keep on hand for future auctions/purchases.
int coin_reserve(Difficulty diff) {
    switch (diff) {
        case Difficulty::Easy:   return 10;
        case Difficulty::Normal: return 7;
        default:                 return 4;   // Hard spends aggressively
    }
}

// Weighted count of plan cells the tile could fill in some rotation.
int usefulness_against_plan(const Plan& plan, TileType t) {
    int score = 0;
    for (const PlanCell& pc : plan.path) {
        for (int rot = 0; rot < 4; ++rot) {
            TileType rt{t.shape, rot};
            if (!effective_conns(rt).has_pair(pc.entry, pc.exit)) continue;
            score += pc.already_placed ? 1 : 2;   // empty cells matter more
            break;
        }
    }
    return score;
}

bool tile_covers(TileType t, const PlanCell& pc) {
    for (int rot = 0; rot < 4; ++rot) {
        TileType rt{t.shape, rot};
        if (effective_conns(rt).has_pair(pc.entry, pc.exit)) return true;
    }
    return false;
}

// Empty plan cells that NO tile in the hand can fill — the cells the player
// genuinely needs new tiles for. This is what makes coins worth spending;
// almost every tile "matches something", but gap-filling wins games.
std::vector<PlanCell> uncovered_empty_cells(const Plan& plan,
                                            const std::vector<TileType>& hand) {
    std::vector<PlanCell> out;
    for (const PlanCell& pc : plan.path) {
        if (pc.already_placed) continue;
        bool covered = false;
        for (const TileType& t : hand)
            if (tile_covers(t, pc)) { covered = true; break; }
        if (!covered) out.push_back(pc);
    }
    return out;
}

int gaps_covered(const std::vector<PlanCell>& gaps, TileType t) {
    int n = 0;
    for (const PlanCell& pc : gaps)
        if (tile_covers(t, pc)) ++n;
    return n;
}

std::optional<Plan> player_plan(const Game& g, int player_idx, int node_cap) {
    const Player& p = g.players()[player_idx];
    if (p.state != PlayerState::LayingTrack) return std::nullopt;
    std::vector<char> stops(p.route.stops.begin(), p.route.stops.end());
    return plan_route(g.board(), p.line.line, stops, node_cap);
}

}  // namespace

int tile_route_usefulness(const Game& g, int player_idx, TileType t, int node_cap) {
    const Player& p = g.players()[player_idx];
    if (p.state != PlayerState::LayingTrack) return 0;
    auto plan = player_plan(g, player_idx, node_cap);
    if (!plan) {
        // Blocked board — value raw flexibility instead.
        return std::max(0, (int)effective_ports(t).count() - 2);
    }
    return usefulness_against_plan(*plan, t);
}

MarketDecision pick_market_action(const Game& g, Difficulty diff, int node_cap) {
    if (!g.economy_mode()) return {};
    const Player& p = g.active_player();
    if (p.state != PlayerState::LayingTrack) return {};
    // While our own trade offer is out, don't touch the market — a buy/sell
    // could remove the very tile (or coins) we promised, voiding the trade.
    if (g.pending_trade().pending &&
        g.pending_trade().from_player == g.active_player_index()) return {};

    auto plan = player_plan(g, g.active_player_index(), node_cap);
    if (!plan) return {};

    // Least-useful hand tile — candidate to replace or sell.
    int worst_slot = -1, worst_use = std::numeric_limits<int>::max();
    for (int i = 0; i < (int)p.hand.size(); ++i) {
        int use = usefulness_against_plan(*plan, p.hand[i]);
        // Prefer tossing the cheapest of equally useless tiles.
        if (use < worst_use ||
            (use == worst_use && worst_slot >= 0 &&
             tile_market_price(p.hand[i]) < tile_market_price(p.hand[worst_slot]))) {
            worst_use = use;
            worst_slot = i;
        }
    }

    int reserve = coin_reserve(diff);
    auto gaps = uncovered_empty_cells(*plan, p.hand);

    // Buy only to fill gaps — plan cells no hand tile can cover. Easy waits
    // for a tile that plugs two holes at once; Normal/Hard buy for any gap.
    if (!gaps.empty()) {
        int min_gaps = (diff == Difficulty::Easy) ? 2 : 1;
        int best_slot = -1, best_gaps = min_gaps - 1, best_price = 0;
        for (int i = 0; i < Game::kMarketSize; ++i) {
            const auto& slot = g.market()[i];
            if (!slot) continue;
            int ng = gaps_covered(gaps, *slot);
            int price = tile_market_price(*slot);
            if (p.coins < price + reserve) continue;
            if (ng > best_gaps || (ng == best_gaps && best_slot >= 0 &&
                                   price < best_price)) {
                best_slot = i; best_gaps = ng; best_price = price;
            }
        }
        if (best_slot >= 0 && best_gaps >= min_gaps) {
            bool hand_full = (int)p.hand.size() >= Game::kHandLimit;
            if (!hand_full)
                return {MarketDecision::Kind::Buy, best_slot, -1};
            // Buying with a full hand forfeits the replaced tile — only worth
            // it when the replaced tile does nothing for the plan.
            if (worst_slot >= 0 && worst_use == 0)
                return {MarketDecision::Kind::Buy, best_slot, worst_slot};
        }
    }

    // Sell a route-useless tile when coins are running low (Easy hoards).
    if (diff != Difficulty::Easy && p.coins < reserve &&
        (int)p.hand.size() >= 4 && worst_slot >= 0 && worst_use == 0) {
        return {MarketDecision::Kind::Sell, -1, worst_slot};
    }
    return {};
}

int auction_max_bid(const Game& g, int bidder_idx, Difficulty diff, int node_cap) {
    const AuctionState& au = g.auction();
    if (!au.active) return 0;
    const Player& p = g.players()[bidder_idx];
    int price = tile_market_price(au.tile);

    auto plan = player_plan(g, bidder_idx, node_cap);
    int gaps = 0, use = 0;
    if (plan) {
        gaps = gaps_covered(uncovered_empty_cells(*plan, p.hand), au.tile);
        use  = usefulness_against_plan(*plan, au.tile);
    }

    float mult;
    if (gaps > 0) {
        // Tile fills a hole the hand can't — worth paying for.
        static constexpr float kBase[] = {0.7f, 1.0f, 1.2f};
        mult = kBase[(int)diff] + 0.2f * (float)std::min(gaps, 3);
    } else if (use > 0) {
        // Redundant coverage — only worth a bargain.
        static constexpr float kMid[] = {0.3f, 0.5f, 0.6f};
        mult = kMid[(int)diff];
    } else {
        // Useless to this route: Easy passes, Normal snipes cheap, Hard adds
        // a little denial pressure.
        static constexpr float kJunk[] = {0.0f, 0.2f, 0.34f};
        mult = kJunk[(int)diff];
    }
    int max_bid = (int)(price * mult);
    // Keep a reserve unless the tile is genuinely valuable to us, and never
    // bid away coins already promised in our pending trade offer.
    int avail = p.coins;
    if (g.pending_trade().pending && g.pending_trade().from_player == bidder_idx)
        avail -= g.pending_trade().offer_coins;
    int keep = (gaps > 0) ? coin_reserve(diff) / 2 : coin_reserve(diff);
    return std::clamp(max_bid, 0, std::max(0, avail - keep));
}

bool ai_accept_trade(const Game& g, const TradeOffer& offer, Difficulty diff,
                     int node_cap) {
    if (!offer.pending) return false;

    auto plan = player_plan(g, offer.to_player, node_cap);
    auto premium = [&](TileType t) {
        return plan ? 2 * usefulness_against_plan(*plan, t) : 0;
    };

    // Value both sides from the recipient's perspective: market price plus a
    // premium for tiles that serve the recipient's own route. Uses the tile
    // snapshots — the offer's hand indices may be stale by response time.
    int offered_val = offer.offer_coins, requested_val = offer.request_coins;
    for (TileType t : offer.offer_tiles)
        offered_val += tile_market_price(t) + premium(t);
    for (TileType t : offer.request_tiles)
        requested_val += tile_market_price(t) + premium(t);

    static constexpr float kThresh[] = {0.6f, 0.8f, 1.0f};
    return offered_val >= (int)(requested_val * kThresh[(int)diff]);
}

std::optional<TradeOffer> propose_ai_trade(const Game& g, Difficulty diff,
                                           std::uint64_t seed, int node_cap) {
    if (!g.economy_mode() || g.pending_trade().pending) return std::nullopt;
    if (diff == Difficulty::Easy) return std::nullopt;  // Easy doesn't wheel & deal
    const Player& p = g.active_player();
    if (p.state != PlayerState::LayingTrack) return std::nullopt;

    // Throttle so the AI doesn't pester every turn.
    std::mt19937_64 rng(seed);
    if (rng() % 3 != 0) return std::nullopt;

    int self = g.active_player_index();
    auto plan = player_plan(g, self, node_cap);
    if (!plan) return std::nullopt;

    // Only worth trading when the hand can't cover the plan by itself.
    auto gaps = uncovered_empty_cells(*plan, p.hand);
    if (gaps.empty()) return std::nullopt;

    // Give away the least useful tile (cheapest among ties).
    int junk_slot = -1, junk_use = std::numeric_limits<int>::max();
    for (int i = 0; i < (int)p.hand.size(); ++i) {
        int use = usefulness_against_plan(*plan, p.hand[i]);
        if (use < junk_use ||
            (use == junk_use && junk_slot >= 0 &&
             tile_market_price(p.hand[i]) < tile_market_price(p.hand[junk_slot])))
            { junk_use = use; junk_slot = i; }
    }
    if (junk_slot < 0) return std::nullopt;

    // Ask for the tile that plugs the most of our gaps.
    int best_player = -1, best_slot = -1, best_gaps = 0;
    for (int pi = 0; pi < (int)g.players().size(); ++pi) {
        if (pi == self) continue;
        const Player& other = g.players()[pi];
        if (other.state != PlayerState::LayingTrack) continue;
        for (int hi = 0; hi < (int)other.hand.size(); ++hi) {
            int ng = gaps_covered(gaps, other.hand[hi]);
            if (ng > best_gaps) { best_player = pi; best_slot = hi; best_gaps = ng; }
        }
    }
    if (best_player < 0) return std::nullopt;

    // Sweeten with coins so the offer is fair-or-better by market value.
    int junk_price   = tile_market_price(p.hand[junk_slot]);
    int target_price = tile_market_price(g.players()[best_player].hand[best_slot]);
    int sweetener = std::max(0, target_price - junk_price) +
                    (diff == Difficulty::Normal ? 1 : 0);
    if (p.coins - sweetener < coin_reserve(diff) / 2) return std::nullopt;

    TradeOffer offer;
    offer.from_player = self;
    offer.to_player   = best_player;
    offer.offer_hand_indices   = {junk_slot};
    offer.offer_coins          = sweetener;
    offer.request_hand_indices = {best_slot};
    offer.request_coins        = 0;
    return offer;
}

}  // namespace linie2
