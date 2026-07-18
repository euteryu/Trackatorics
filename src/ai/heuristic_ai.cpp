#include "ai/heuristic_ai.hpp"

#include <algorithm>
#include <limits>
#include <unordered_map>
#include <vector>

#include "ai/opponent_inference.hpp"
#include "core/mode/game_mode.hpp"
#include "core/route_planner.hpp"
#include "core/rules.hpp"

namespace linie2 {

namespace {

int manhattan(Coord a, Coord b) {
    return std::abs(a.row - b.row) + std::abs(a.col - b.col);
}

struct LegalMove {
    int handIndex;
    int rotation;
    Coord coord;
    int   shape_idx;
    bool  is_exchange;
};

std::vector<LegalMove> enumerate_legal_moves(const Game& g, bool include_exchanges) {
    std::vector<LegalMove> out;
    const Player& p = g.active_player();
    out.reserve(192);
    for (int hi = 0; hi < (int)p.hand.size(); ++hi) {
        TileType t = p.hand[hi];
        for (int rot = 0; rot < 4; ++rot) {
            t.rotation = rot;
            for (int r = kPlayableMin; r <= kPlayableMax; ++r) {
                for (int c = kPlayableMin; c <= kPlayableMax; ++c) {
                    Coord coord{r, c};
                    if (check_placement(g.board(), t, coord).ok)
                        out.push_back({hi, rot, coord, (int)t.shape, false});
                    else if (include_exchanges &&
                             check_exchange(g.board(), t, coord).ok)
                        out.push_back({hi, rot, coord, (int)t.shape, true});
                }
            }
        }
    }
    return out;
}

// ── Easy AI ───────────────────────────────────────────────────────────────────
// Greedy: minimise Manhattan distance to the nearest unvisited target.
int score_normal(const Game& g, const Player& p, const LegalMove& mv) {
    int best = std::numeric_limits<int>::max();
    auto consider = [&](Coord t) { best = std::min(best, manhattan(mv.coord, t)); };

    auto [t1, t2] = g.board().line_entry_coords(p.line.line);
    consider(t1);
    consider(t2);
    for (char s : p.route.stops) {
        if (auto loc = g.board().stop_location(s)) consider(*loc);
        else if (auto bc = g.board().building_coord(s)) consider(*bc);
    }
    const ShapeInfo& info = shape_info(static_cast<Shape>(mv.shape_idx));
    if (!info.swappable) best += 2;
    if (mv.is_exchange) best += 4;
    return best;
}

constexpr int kNotConsidered = std::numeric_limits<int>::max();

// One opponent the scorer is route-modelling. Hard fills these from the true
// hidden cards (its long-standing peek); Expert from infer_opponent_line reads.
struct OppModel {
    int line{0};
    std::vector<char> stops;
    const std::vector<TileType>* hand{nullptr};  // urgency weighting only
    int baseline_len{-1};  // tiles_to_lay of this opponent's current best plan
};

std::vector<OppModel> true_card_models(const Game& g, const Player& p) {
    std::vector<OppModel> out;
    for (const Player& opp : g.players()) {
        if (&opp == &p || opp.state != PlayerState::LayingTrack) continue;
        out.push_back({opp.line.line,
                       {opp.route.stops.begin(), opp.route.stops.end()},
                       &opp.hand, -1});
    }
    return out;
}

std::vector<OppModel> inferred_models(const Game& g, const Player& p) {
    std::vector<OppModel> out;
    for (const Player& opp : g.players()) {
        if (&opp == &p || opp.state != PlayerState::LayingTrack) continue;
        auto read = infer_opponent_line(g, opp, p.line.line);
        if (!read || read->confidence < 0.12f) continue;
        out.push_back({read->line, std::move(read->stops), &opp.hand, -1});
    }
    return out;
}

// Blocking priority map: key → bonus points (higher = more urgent to block).
// Also fills each model's baseline_len for the Expert disruption pass.
std::unordered_map<int, int> build_blocking_map(const Game& g,
                                                std::vector<OppModel>& opps,
                                                int node_cap) {
    std::unordered_map<int, int> blocking;
    for (OppModel& om : opps) {
        auto opp_plan = plan_route(g.board(), om.line, om.stops,
                                   std::max(250, node_cap / 6));
        if (!opp_plan) continue;
        om.baseline_len = opp_plan->tiles_to_lay;

        for (const PlanCell& pc : opp_plan->path) {
            if (pc.already_placed) continue;
            int key = pc.cell.row * 100 + pc.cell.col;

            // Check if opponent can immediately fill this cell with their current hand.
            int bval = 15;
            bool urgent = false;
            if (om.hand) {
                for (const TileType& ht : *om.hand) {
                    for (int rot = 0; rot < 4 && !urgent; ++rot) {
                        TileType t{ht.shape, rot};
                        if (!check_placement(g.board(), t, pc.cell).ok) continue;
                        if (effective_conns(t).has_pair(pc.entry, pc.exit)) urgent = true;
                    }
                    if (urgent) break;
                }
            }
            if (urgent) bval += 20;

            blocking[key] = std::max(blocking[key], bval);
        }
    }
    return blocking;
}

// ── Normal / Hard scoring ─────────────────────────────────────────────────────
// A* → plan map → O(1) per-move scoring. Returns one score per move
// (kNotConsidered = the plan doesn't touch that move), or an empty vector when
// no route plan could be computed at all. blocking == nullptr gives Normal;
// with a blocking map it is the Hard (expert) scorer, which also considers
// off-plan moves that deny an urgent opponent cell.
std::vector<int> plan_scores(const Game& g, const Player& p,
                             const std::vector<LegalMove>& moves, int node_cap,
                             const std::unordered_map<int, int>* blocking) {
    std::vector<char> stops(p.route.stops.begin(), p.route.stops.end());
    auto opt = plan_route(g.board(), p.line.line, stops, node_cap);
    if (!opt) return {};

    const Plan& plan = *opt;

    struct Entry { int idx; PlanCell pc; };
    std::unordered_map<int, Entry> place_map;
    std::unordered_map<int, Entry> exch_map;
    place_map.reserve(plan.path.size());
    exch_map.reserve(plan.path.size());
    for (int i = 0; i < (int)plan.path.size(); ++i) {
        const PlanCell& pc = plan.path[i];
        int key = pc.cell.row * 100 + pc.cell.col;
        if (!pc.already_placed) place_map[key] = {i, pc};
        else                    exch_map[key]  = {i, pc};
    }

    std::vector<int> scores(moves.size(), kNotConsidered);
    for (int k = 0; k < (int)moves.size(); ++k) {
        const LegalMove& mv = moves[k];
        int key = mv.coord.row * 100 + mv.coord.col;
        auto& target_map = mv.is_exchange ? exch_map : place_map;
        auto it = target_map.find(key);

        int score;
        if (it != target_map.end()) {
            const Entry& e = it->second;
            TileType t = p.hand[mv.handIndex];
            t.rotation = mv.rotation;
            auto ec = effective_conns(t);

            score = e.idx * 10;
            if (ec.has_pair(e.pc.entry, e.pc.exit)) score -= 30;

            if (e.pc.needs_parallel_straight) {
                for (Dir d : kAllDirs) {
                    auto [dr, dc] = delta(d);
                    Coord nb{mv.coord.row + dr, mv.coord.col + dc};
                    char bid = g.board().building_at(nb);
                    if (!bid) continue;
                    if (g.board().building_has_stop(bid)) continue;
                    bool needed = std::find(stops.begin(), stops.end(), bid) != stops.end();
                    if (!needed) continue;
                    if (has_parallel_straight(t, d)) score -= 20;
                    score -= 8;
                    break;
                }
            }

            const ShapeInfo& info = shape_info(static_cast<Shape>(mv.shape_idx));
            if (!info.swappable) score += 8;
            if (mv.is_exchange)  score += 12;

            // Blocking bonus: reduce score (lower = better) when this move also
            // occupies a critical opponent plan cell.
            if (blocking) {
                auto bit = blocking->find(key);
                if (bit != blocking->end()) score -= bit->second;
            }
        } else {
            // Off self-plan: only consider very urgent blocking (opponent can
            // immediately fill: base 15 + urgent 20 = 35).
            if (!blocking) continue;
            auto bit = blocking->find(key);
            if (bit == blocking->end() || bit->second < 35) continue;
            score = 500 - bit->second;
            const ShapeInfo& info = shape_info(static_cast<Shape>(mv.shape_idx));
            if (!info.swappable) score += 8;
            if (mv.is_exchange)  score += 12;
        }
        scores[k] = score;
    }
    return scores;
}

// Argmin over a parallel scores vector (strict <, so ties keep the earliest
// move — same semantics as the original in-loop pickers).
AIDecision best_scored(const std::vector<LegalMove>& moves,
                       const std::vector<int>& scores) {
    const LegalMove* best = nullptr;
    int best_score = kNotConsidered;
    for (int k = 0; k < (int)scores.size(); ++k) {
        if (scores[k] < best_score) { best_score = scores[k]; best = &moves[k]; }
    }
    if (!best) return AIDecision{};
    return AIDecision{
        best->is_exchange ? AIDecision::Kind::Exchange : AIDecision::Kind::Place,
        best->handIndex, best->rotation, best->coord
    };
}

// Easy (and universal fallback): greedy goal-distance for every move.
std::vector<int> easy_scores(const Game& g, const Player& p,
                             const std::vector<LegalMove>& moves) {
    std::vector<int> scores(moves.size());
    for (int k = 0; k < (int)moves.size(); ++k)
        scores[k] = score_normal(g, p, moves[k]);
    return scores;
}

// ── Expert extras ─────────────────────────────────────────────────────────────

// Scarcity tiebreak: spending a rare or many-connection tile where a common
// one would do burns future optionality. Small (≤5) by design — it must stay
// below the 10-per-plan-step scale so it only breaks ties, never re-routes.
int scarcity_penalty(Shape s) {
    const ShapeInfo& info = shape_info(s);
    int rarity = info.defaultCount >= 20 ? 0
               : info.defaultCount >= 10 ? 1
               : info.defaultCount >= 6  ? 2 : 3;
    return rarity + std::min(info.connCount - 1, 2);
}

// Disruption pass: re-plan each modelled opponent's route as if the candidate
// tile were already on the board; every extra tile forced onto their route
// improves (lowers) the candidate's score. Non-swappable Tree tiles can never
// be exchanged away, so the detours they cause are permanent and weigh extra.
// Only the current top-K candidates are evaluated — a full sweep would
// multiply the A* cost by the whole move count.
void apply_disruption(const Game& g, const Player& p,
                      const std::vector<LegalMove>& moves,
                      std::vector<int>& scores,
                      const std::vector<OppModel>& opps, int node_cap) {
    if (opps.empty()) return;
    // Round-limited modes (First Class): the clock ends the game, not the
    // race, so tempo spent on sabotage is worth strictly less than own-route
    // progress — sim runs show mutual disruption just strands everyone in
    // the laying phase. Blocking (via the map) stays on; detour-hunting off.
    if (g.mode().uses_round_limit()) return;
    int laying = 0;
    for (const Player& pl : g.players())
        if (pl.state == PlayerState::LayingTrack) ++laying;
    // Heads-up sabotage is zero-sum; with more rivals it mostly donates tempo.
    const int weight = laying <= 2 ? 5 : 2;

    constexpr int kTopK = 10;
    constexpr int kMaxDetourCredit = 6;
    std::vector<int> order;
    for (int k = 0; k < (int)scores.size(); ++k)
        if (scores[k] != kNotConsidered) order.push_back(k);
    if (order.empty()) return;
    std::stable_sort(order.begin(), order.end(),
                     [&](int a, int b) { return scores[a] < scores[b]; });
    if ((int)order.size() > kTopK) order.resize(kTopK);

    const int replan_cap = std::max(250, node_cap / 6);
    for (int k : order) {
        const LegalMove& mv = moves[k];
        TileType t = p.hand[mv.handIndex];
        t.rotation = mv.rotation;

        Board sim = g.board();
        if (mv.is_exchange) exchange_tile(sim, t, mv.coord);
        else                place_tile(sim, t, mv.coord);

        int forced = 0;
        for (const OppModel& om : opps) {
            if (om.baseline_len < 0) continue;
            auto re = plan_route(sim, om.line, om.stops, replan_cap);
            // No route at all anymore = the max detour we credit.
            int delta = re ? std::max(0, re->tiles_to_lay - om.baseline_len)
                           : kMaxDetourCredit;
            forced += std::min(delta, kMaxDetourCredit);
        }
        if (forced == 0) continue;
        int bonus = forced * weight;
        if (!shape_info(t.shape).swappable) bonus += bonus / 2;  // permanent block
        scores[k] -= bonus;
    }
}

// Expert = Hard's plan+blocking scorer fed by fair-play inferred opponent
// routes, then the scarcity tiebreak and the disruption pass on top.
std::vector<int> expert_scores(const Game& g, const Player& p,
                               const std::vector<LegalMove>& moves,
                               int node_cap) {
    auto opps = inferred_models(g, p);
    auto blocking = build_blocking_map(g, opps, node_cap);
    auto s = plan_scores(g, p, moves, node_cap, &blocking);
    if (s.empty()) return s;
    for (int k = 0; k < (int)moves.size(); ++k)
        if (s[k] != kNotConsidered)
            s[k] += scarcity_penalty(static_cast<Shape>(moves[k].shape_idx));
    apply_disruption(g, p, moves, s, opps, node_cap);
    return s;
}

// The Expert→Hard→Normal→Easy fallback chain shared by pick_ai_move and
// explain_ai_moves: returns the scores of the first scorer that considered
// at least one move. Expert deliberately falls back to the plan-only scorer,
// not Hard — its whole point is never peeking at hidden cards.
std::vector<int> effective_scores(const Game& g, const Player& p,
                                  const std::vector<LegalMove>& moves,
                                  Difficulty diff, int node_cap) {
    auto any_considered = [](const std::vector<int>& s) {
        return std::any_of(s.begin(), s.end(),
                           [](int v) { return v != kNotConsidered; });
    };
    if (diff == Difficulty::Expert) {
        auto s = expert_scores(g, p, moves, node_cap);
        if (any_considered(s)) return s;
        s = plan_scores(g, p, moves, node_cap, nullptr);
        if (any_considered(s)) return s;
    } else if (diff == Difficulty::Hard) {
        auto opps = true_card_models(g, p);
        auto blocking = build_blocking_map(g, opps, node_cap);
        auto s = plan_scores(g, p, moves, node_cap, &blocking);
        if (any_considered(s)) return s;
        s = plan_scores(g, p, moves, node_cap, nullptr);
        if (any_considered(s)) return s;
    } else if (diff == Difficulty::Normal) {
        auto s = plan_scores(g, p, moves, node_cap, nullptr);
        if (any_considered(s)) return s;
    }
    return easy_scores(g, p, moves);
}

}  // namespace

AIDecision pick_ai_move(const Game& g, Difficulty diff, std::uint64_t /*seed*/, int node_cap) {
    auto moves = enumerate_legal_moves(g, /*include_exchanges=*/true);
    if (moves.empty()) return AIDecision{};
    return best_scored(moves, effective_scores(g, g.active_player(), moves,
                                               diff, node_cap));
}

std::vector<AIMoveInsight> explain_ai_moves(const Game& g, Difficulty diff,
                                            int node_cap) {
    auto moves = enumerate_legal_moves(g, /*include_exchanges=*/true);
    if (moves.empty()) return {};
    auto scores = effective_scores(g, g.active_player(), moves, diff, node_cap);

    // chosen = argmin in enumeration order, matching best_scored exactly.
    int chosen_k = -1, best_score = kNotConsidered;
    for (int k = 0; k < (int)scores.size(); ++k)
        if (scores[k] < best_score) { best_score = scores[k]; chosen_k = k; }

    std::vector<AIMoveInsight> out;
    out.reserve(moves.size());
    for (int k = 0; k < (int)scores.size(); ++k) {
        if (scores[k] == kNotConsidered) continue;
        out.push_back({moves[k].is_exchange, moves[k].handIndex,
                       moves[k].rotation, moves[k].coord, scores[k],
                       k == chosen_k});
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const AIMoveInsight& a, const AIMoveInsight& b) {
                         return a.score < b.score;
                     });
    return out;
}

}  // namespace linie2
