#include "core/mode/first_class_mode.hpp"

#include <algorithm>
#include <cstdlib>
#include <random>
#include <utility>

#include "core/board.hpp"
#include "core/game.hpp"
#include "core/player.hpp"

namespace linie2 {

GameMode FirstClassMode::id() const { return GameMode::FirstClass; }

int FirstClassMode::round_limit(int num_players) const {
    // Each round is a full circuit of all players. Balance-sim data (economy_sim
    // firstclass): route completion + driving takes ~26 rounds for 3 players at
    // Hard — the previous limits (20/17/14/12) ended every game with ZERO
    // contract deliveries. Limits must leave several driving rounds after the
    // fastest player finishes laying.
    if (num_players <= 2) return 30;
    if (num_players == 3) return 26;
    if (num_players == 4) return 23;
    return 20;  // 5–6 players
}

const FirstClassMode* as_first_class(const IGameMode& m) {
    if (m.id() != GameMode::FirstClass) return nullptr;
    return static_cast<const FirstClassMode*>(&m);
}
FirstClassMode* as_first_class(IGameMode& m) {
    if (m.id() != GameMode::FirstClass) return nullptr;
    return static_cast<FirstClassMode*>(&m);
}

int FirstClassMode::concession_owner(char b) const {
    auto it = concession_owner_.find(b);
    return (it == concession_owner_.end()) ? -1 : it->second;
}

int FirstClassMode::next_finish_bonus_remaining() const {
    // 0 if exhausted; otherwise the rank value of the next slot
    // (informational for renderer — actual award happens in on_player_finished).
    return 0;
}

void FirstClassMode::on_game_start(Game& g) {
    round_limit_cached_ = round_limit((int)g.players().size());
    seed_contract_deck_(g);
    refill_pool_(g);

    // Rush hour rotation — seeded shuffle of all building ids. Deterministic
    // from the game seed so the whole schedule is knowable (perfect info).
    rush_schedule_.clear();
    for (const auto& [id, pos] : g.board().buildings()) rush_schedule_.push_back(id);
    std::sort(rush_schedule_.begin(), rush_schedule_.end());
    std::mt19937_64 rng(g.config().seed ^ 0x0D5C4EDULL);
    std::shuffle(rush_schedule_.begin(), rush_schedule_.end(), rng);
}

char FirstClassMode::rush_building_ahead(const Game& g, int steps) const {
    if (rush_schedule_.empty()) return 0;
    size_t idx = (size_t)(g.round_count() / kRushPeriod + steps) % rush_schedule_.size();
    return rush_schedule_[idx];
}

const FirstClassMode::VPBreakdown& FirstClassMode::vp_breakdown(int player_idx) const {
    static const VPBreakdown kEmpty{};
    auto it = vp_breakdown_.find(player_idx);
    return (it == vp_breakdown_.end()) ? kEmpty : it->second;
}

void FirstClassMode::on_round_end(Game& g, int round_just_finished) {
    (void)round_just_finished;
    // Departure board: tick every unclaimed offer; expired ones leave.
    for (auto it = contract_pool_.begin(); it != contract_pool_.end();) {
        if (--it->departs_in <= 0) {
            g.append_log("Contract " + std::string(1, it->from_building) + "→" +
                         std::string(1, it->to_building) + " departs unclaimed");
            it = contract_pool_.erase(it);
        } else {
            ++it;
        }
    }
    refill_pool_(g);
}

void FirstClassMode::seed_contract_deck_(Game& g) {
    // Build all distinct unordered building pairs, score by Manhattan distance.
    const auto& bs = g.board().buildings();
    std::vector<std::pair<char, Coord>> list(bs.begin(), bs.end());
    std::sort(list.begin(), list.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    std::vector<Contract> all;
    all.reserve(list.size() * (list.size() - 1) / 2);
    for (size_t i = 0; i < list.size(); ++i) {
        for (size_t j = i + 1; j < list.size(); ++j) {
            int dr = std::abs(list[i].second.row - list[j].second.row);
            int dc = std::abs(list[i].second.col - list[j].second.col);
            int dist = dr + dc;
            // VP scaling: Manhattan dist maps to 3..9 VP roughly.
            // Min board distance ~3, max ~22 on a 12x12 playable area.
            int vp = std::clamp(2 + dist / 3, 3, 9);
            Contract c{};
            c.id = next_contract_id_++;
            c.from_building = list[i].first;
            c.to_building   = list[j].first;
            c.vp_value      = vp;
            all.push_back(c);
        }
    }
    // Deterministic shuffle from game seed so the same seed produces the same
    // sequence — important for AI reproducibility.
    std::mt19937_64 rng(g.config().seed ^ 0xF11C7A55ULL);
    std::shuffle(all.begin(), all.end(), rng);
    contract_deck_.assign(all.begin(), all.end());
}

void FirstClassMode::refill_pool_(Game& g) {
    (void)g;
    while ((int)contract_pool_.size() < kPoolSize && !contract_deck_.empty()) {
        Contract c = contract_deck_.front();
        contract_deck_.pop_front();
        // Stagger departure timers so the board never flushes all at once.
        c.departs_in = kDepartMin + (pool_draw_counter_++ % (kDepartMax - kDepartMin + 1));
        contract_pool_.push_back(c);
    }
}

void FirstClassMode::on_tile_placed(Game& g, int player_idx, Coord pos, char building_id) {
    (void)pos;
    if (building_id == 0) return;
    if (concession_owner_.count(building_id)) return;  // already claimed
    concession_owner_[building_id] = player_idx;
    Player& p = g.players()[player_idx];
    // Rush hour timing play: opening the stop AT the rush building pays an
    // immediate bonus — the telegraphed schedule rewards holding a placement.
    if (building_id == rush_building_now(g)) {
        p.vp += kRushClaimBonus;
        vp_breakdown_[player_idx].rush += kRushClaimBonus;
        rush_claim_paid_[building_id] = player_idx;
        g.append_log(p.name + " opens RUSH concession at " +
                     std::string(1, building_id) + " (+" +
                     std::to_string(kRushClaimBonus) + " VP)");
    } else {
        g.append_log(p.name + " claims concession at " + std::string(1, building_id));
    }
}

void FirstClassMode::on_tile_undone(Game& g, int player_idx, char building_id) {
    if (building_id == 0) return;
    auto it = concession_owner_.find(building_id);
    if (it != concession_owner_.end() && it->second == player_idx) {
        concession_owner_.erase(it);
        auto rit = rush_claim_paid_.find(building_id);
        if (rit != rush_claim_paid_.end() && rit->second == player_idx) {
            g.players()[player_idx].vp -= kRushClaimBonus;
            vp_breakdown_[player_idx].rush -= kRushClaimBonus;
            rush_claim_paid_.erase(rit);
        }
    }
}

void FirstClassMode::resolve_player_contracts_(Game& g, int player_idx) {
    Player& p = g.players()[player_idx];
    // For each claimed contract, if both endpoints in visited list, resolve.
    auto visited = [&](char b) {
        return std::find(p.visited_buildings.begin(),
                         p.visited_buildings.end(), b) != p.visited_buildings.end();
    };
    for (auto it = p.claimed_contract_ids.begin(); it != p.claimed_contract_ids.end();) {
        int cid = *it;
        // Find the contract — claimed contracts are removed from pool, so we
        // store them in p.claimed_contract_payload (vector of Contract). To
        // avoid duplicating storage, search the resolved/claimed cache.
        const Contract* found = nullptr;
        for (const auto& c : p.contract_payloads)
            if (c.id == cid) { found = &c; break; }
        if (!found) { it = p.claimed_contract_ids.erase(it); continue; }
        if (visited(found->from_building) && visited(found->to_building)) {
            const char from = found->from_building;
            const char to   = found->to_building;
            VPBreakdown& bd = vp_breakdown_[player_idx];
            int total = found->vp_value;
            bd.contracts += found->vp_value;
            bd.deliveries++;
            std::string detail;
            // Express: delivered within the window stamped at claim time.
            if (found->deadline_round >= 0 && g.round_count() <= found->deadline_round) {
                total += kExpressBonus;
                bd.express += kExpressBonus;
                detail += " express+" + std::to_string(kExpressBonus);
            }
            // Interchange: endpoints shared with contracts already delivered.
            auto& hubs = delivered_endpoints_[player_idx];
            auto hub = [&](char b) {
                return std::find(hubs.begin(), hubs.end(), b) != hubs.end();
            };
            int inter = (hub(from) ? kInterchangeBonus : 0) +
                        (hub(to)   ? kInterchangeBonus : 0);
            if (inter > 0) {
                total += inter;
                bd.interchange += inter;
                detail += " interchange+" + std::to_string(inter);
            }
            // Rush hour: an endpoint is the current rush building.
            char rush = rush_building_now(g);
            if (rush != 0 && (from == rush || to == rush)) {
                total += kRushDeliveryBonus;
                bd.rush += kRushDeliveryBonus;
                detail += " rush+" + std::to_string(kRushDeliveryBonus);
            }
            hubs.push_back(from);
            hubs.push_back(to);
            p.vp += total;
            g.append_log(p.name + " delivers contract " +
                         std::string(1, from) + "→" + std::string(1, to) +
                         " (+" + std::to_string(total) + " VP" + detail + ")");
            // Remove payload too
            for (auto pit = p.contract_payloads.begin(); pit != p.contract_payloads.end(); ++pit)
                if (pit->id == cid) { p.contract_payloads.erase(pit); break; }
            it = p.claimed_contract_ids.erase(it);
        } else {
            ++it;
        }
    }
}

void FirstClassMode::on_driver_passed_stop(Game& g, int player_idx, Coord pos, char building_id) {
    (void)pos;
    Player& p = g.players()[player_idx];
    // Track visit so contracts can resolve.
    if (building_id != 0) {
        if (std::find(p.visited_buildings.begin(),
                      p.visited_buildings.end(), building_id) == p.visited_buildings.end()) {
            p.visited_buildings.push_back(building_id);
        }
        // Concession VP — owner of this building's concession scores from any
        // tram passing through. Not the driver themselves (they already drove
        // by; the Monopoly-style flavour is "rent paid by the visitor's line").
        // Fee doubles while the building is in rush hour.
        int owner = concession_owner(building_id);
        if (owner >= 0 && owner != player_idx) {
            bool rush = (building_id == rush_building_now(g));
            int fee = rush ? kRushConcessionVP : kPassStopOwnerVP;
            Player& op = g.players()[owner];
            op.vp += fee;
            vp_breakdown_[owner].concession += fee;
            g.append_log(op.name + std::string(rush ? " earns RUSH concession fee at "
                                                    : " earns concession fee at ") +
                         std::string(1, building_id) + " (+" +
                         std::to_string(fee) + " VP)");
        }
    }
    resolve_player_contracts_(g, player_idx);
}

void FirstClassMode::on_player_finished(Game& g, int player_idx, int rank) {
    if (rank >= 1 && rank <= 5) {
        Player& p = g.players()[player_idx];
        p.vp += kFinishBonus[rank - 1];
        vp_breakdown_[player_idx].finish += kFinishBonus[rank - 1];
        if (kFinishBonus[rank - 1] > 0)
            g.append_log(p.name + " finish-rank bonus +" +
                         std::to_string(kFinishBonus[rank - 1]) + " VP");
    }
}

bool FirstClassMode::game_should_end(const Game& g) const {
    // End when round limit is hit (round_count is 0-based, so ending after
    // round_count == round_limit_ means N rounds have completed).
    if (g.round_count() >= round_limit_cached_) return true;
    return false;
}

int FirstClassMode::score_player(const Game& g, int player_idx) const {
    (void)g;
    return g.players()[player_idx].vp;
}

int FirstClassMode::compute_winner(const Game& g) const {
    // Unlike Classic, elimination (stuck with no moves) does NOT forfeit the
    // game here — this is a scoring mode and earned VP stays on the board.
    // Eliminated players simply stop taking turns.
    int best = -1;
    int best_vp = -1;
    int best_finish = 99;
    for (int i = 0; i < (int)g.players().size(); ++i) {
        const Player& p = g.players()[i];
        int vp = p.vp;
        int fr = (p.finish_rank > 0 ? p.finish_rank : 99);
        if (vp > best_vp || (vp == best_vp && fr < best_finish)) {
            best = i;
            best_vp = vp;
            best_finish = fr;
        }
    }
    return best;
}

bool FirstClassMode::try_claim_contract(Game& g, int player_idx, int pool_index) {
    if (pool_index < 0 || pool_index >= (int)contract_pool_.size()) return false;
    if (player_idx != g.active_player_index()) return false;
    Player& p = g.players()[player_idx];
    if (p.state != PlayerState::LayingTrack) return false;
    if ((int)p.claimed_contract_ids.size() >= kPortfolioCap) return false;
    Contract c = contract_pool_[pool_index];
    contract_pool_.erase(contract_pool_.begin() + pool_index);
    // Stamp the express window: longer (higher-VP) hauls get more time.
    c.deadline_round = g.round_count() + kExpressWindowBase + c.vp_value;
    p.claimed_contract_ids.push_back(c.id);
    p.contract_payloads.push_back(c);
    g.append_log(p.name + " claims contract " +
                 std::string(1, c.from_building) + "→" +
                 std::string(1, c.to_building) +
                 " (+" + std::to_string(c.vp_value) + " VP, express by round " +
                 std::to_string(c.deadline_round + 1) + ")");
    refill_pool_(g);
    return true;
}

}  // namespace linie2
