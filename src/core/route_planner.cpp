#include "core/route_planner.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <queue>
#include <unordered_map>

#include "core/pathfinding.hpp"
#include "core/tile.hpp"

namespace linie2 {

namespace {

// Internal A* state: (cell, arrival-port, sequence-index).
//   - arrival = -1 means the start node (no arrival direction yet).
struct State {
    Coord pos;
    int   arrival{-1};   // Dir or -1
    int   seq_idx{0};    // index into the goal sequence
    bool operator==(const State& o) const noexcept {
        return pos == o.pos && arrival == o.arrival && seq_idx == o.seq_idx;
    }
};

struct StateHash {
    std::size_t operator()(const State& s) const noexcept {
        std::size_t h = std::hash<Coord>{}(s.pos);
        h = h * 131u + static_cast<std::size_t>(s.arrival + 1);
        h = h * 131u + static_cast<std::size_t>(s.seq_idx);
        return h;
    }
};

inline int manhattan(Coord a, Coord b) {
    return std::abs(a.row - b.row) + std::abs(a.col - b.col);
}

int sequential_h(Coord pos, int idx, const std::vector<Coord>& seq) {
    int h = 0;
    if (idx < (int)seq.size()) h += manhattan(pos, seq[idx]);
    for (int i = idx; i + 1 < (int)seq.size(); ++i)
        h += manhattan(seq[i], seq[i + 1]);
    return h;
}

// Returns the (entry, exit) pair of a planned move at cell `pos`, given the
// arrival port. Entry port = opposite(arrival_dir). Exit port = direction
// we leave through.
//
// For ALREADY-PLACED tiles we must respect the tile's existing connections.
struct StepInfo {
    Dir exit_dir;
    int cost_added;       // 1 if cell `pos` is empty (needs a tile), else 0
};

// Enumerate successors. For empty cells we may exit through any of the
// remaining 3 directions (no U-turn). For occupied cells we must follow the
// tile's connection.
template <class F>
void for_each_successor(const Board& b, const State& cur,
                        const std::vector<Coord>& seq, F&& yield) {
    // The tile we're leaving from determines our exit options.
    const auto& slot = b.at(cur.pos);

    auto try_move = [&](Dir exit_dir, int leaving_cost) {
        if (cur.arrival >= 0 && opposite(static_cast<Dir>(cur.arrival)) == exit_dir) {
            // Going back the way we came is a U-turn at the *exit* port — but
            // we model a U-turn as leaving through opposite-of-arrival. Since
            // arrival_port = opposite(arrival_dir), exit = arrival_dir means
            // continuing forward; exit = opposite(arrival_dir) means U-turn
            // and is forbidden.
        }
        if (cur.arrival >= 0 && exit_dir == static_cast<Dir>(cur.arrival)) {
            // exit == arrival_dir means continuing forward in same direction:
            // this is allowed only if the tile actually supports straight-through
            // (handled below for occupied tiles). For empty tiles, allowed.
        }
        // No-U-turn check: forbid exit == opposite(entry_port) == arrival_dir's opposite
        // Actually: arrival_dir is the direction of motion when entering. Entry port
        // = opposite(arrival_dir). U-turn = exit through entry_port == opposite(arrival_dir).
        if (cur.arrival >= 0) {
            Dir uturn = static_cast<Dir>(cur.arrival);
            uturn = opposite(uturn);   // entry_port = opposite(arrival_dir)
            if (exit_dir == uturn) return;
        }

        auto [dr, dc] = delta(exit_dir);
        Coord np{cur.pos.row + dr, cur.pos.col + dc};
        if (!b.in_bounds(np)) return;
        // Must not exit into a building square.
        if (b.building_at(np) != 0) return;
        // Must remain in playable area OR land on a pre-placed terminal cell
        // (terminals live on the outer ring).
        if (!b.playable(np) && !(b.at(np) && b.at(np)->is_terminal)) return;

        const auto& nslot = b.at(np);
        int next_cost = leaving_cost;

        if (nslot) {
            // Neighbor already has a tile: it must connect back through opposite(exit_dir).
            auto nec = effective_conns(nslot->type);
            if (!nec.has(opposite(exit_dir))) return;
            // Don't add lay-cost for occupied cells.
        } else {
            // Empty neighbor: we'd lay a tile to reach it -> cost +1.
            next_cost += 1;
        }

        int next_idx = cur.seq_idx;
        if (next_idx < (int)seq.size() && np == seq[next_idx]) {
            next_idx += 1;
        }
        State next{np, static_cast<int>(exit_dir), next_idx};
        yield(next, next_cost);
    };

    if (slot && cur.arrival >= 0) {
        // Already-placed tile we are *currently inside* — exit must follow track.
        Dir entry_port = opposite(static_cast<Dir>(cur.arrival));
        auto ec = effective_conns(slot->type);
        for (Dir ex : kAllDirs) {
            // Find conn (entry_port -- ex)
            bool ok = false;
            for (int i = 0; i < ec.count; ++i) {
                if ((ec.conns[i].a == entry_port && ec.conns[i].b == ex) ||
                    (ec.conns[i].b == entry_port && ec.conns[i].a == ex)) {
                    ok = true; break;
                }
            }
            if (!ok) continue;
            try_move(ex, 0);
        }
    } else if (slot && cur.arrival < 0) {
        // Starting node already-placed (a terminal). Choose any port that the
        // tile exposes outwards.
        auto ec = effective_conns(slot->type);
        for (Dir ex : kAllDirs) {
            if (!ec.has(ex)) continue;
            try_move(ex, 0);
        }
    } else {
        // Empty starting/intermediate cell — try all directions except U-turn.
        for (Dir ex : kAllDirs) try_move(ex, 0);
    }
}

// A* shortest empty-cell-cost path threading the goal sequence.
struct AStarResult {
    int cost{std::numeric_limits<int>::max()};
    std::vector<State> states;  // start -> end
};

AStarResult astar(const Board& b, const std::vector<Coord>& seq, int max_expansions) {
    AStarResult fail;
    if (seq.size() < 2) return fail;
    if (!b.at(seq.front())) return fail;  // start must be a tile (terminal)

    State start{seq.front(), -1, 1};
    using PQItem = std::tuple<int, std::size_t, State>;  // (f, tiebreak, state)
    auto cmp = [](const PQItem& a, const PQItem& b) { return std::get<0>(a) > std::get<0>(b); };
    std::priority_queue<PQItem, std::vector<PQItem>, decltype(cmp)> open(cmp);

    std::unordered_map<State, int, StateHash> g;
    std::unordered_map<State, State, StateHash> parent;
    g[start] = 0;
    parent[start] = start;
    std::size_t tb = 0;
    open.emplace(sequential_h(start.pos, 1, seq), tb++, start);

    int expansions = 0;
    while (!open.empty()) {
        if (++expansions > max_expansions) return fail;
        auto [f, _, cur] = open.top();
        open.pop();
        int gcur = g[cur];
        if (cur.seq_idx == (int)seq.size()) {
            // Reconstruct
            std::vector<State> chain;
            State at = cur;
            while (true) {
                chain.push_back(at);
                auto it = parent.find(at);
                if (it == parent.end() || it->second == at) break;
                at = it->second;
            }
            std::reverse(chain.begin(), chain.end());
            return AStarResult{gcur, std::move(chain)};
        }
        for_each_successor(b, cur, seq, [&](const State& n, int dcost) {
            int ng = gcur + dcost;
            auto it = g.find(n);
            if (it != g.end() && it->second <= ng) return;
            g[n] = ng;
            parent[n] = cur;
            int nh = sequential_h(n.pos, n.seq_idx, seq);
            open.emplace(ng + nh, tb++, n);
        });
    }
    return fail;
}

// Convert an A* state chain into a plan, computing each cell's exit port.
Plan build_plan(const Board& b, const AStarResult& res, const std::vector<Coord>& seq) {
    Plan p;
    p.tiles_to_lay = res.cost;
    p.waypoints.reserve(seq.size());
    for (Coord c : seq) p.waypoints.push_back(c);
    if (res.states.size() < 2) return p;

    // For each state in the chain, the entry comes from "how we arrived"
    // and the exit comes from how we leave (i.e., next state's arrival_dir).
    for (std::size_t i = 0; i < res.states.size(); ++i) {
        const State& s = res.states[i];
        PlanCell pc{};
        pc.cell = s.pos;
        pc.already_placed = b.at(s.pos).has_value();
        if (s.arrival < 0) {
            // Starting node: entry = exit direction's opposite (we just leave via next)
            if (i + 1 < res.states.size())
                pc.exit = static_cast<Dir>(res.states[i + 1].arrival);
            pc.entry = opposite(pc.exit);  // synthetic
        } else {
            pc.entry = opposite(static_cast<Dir>(s.arrival));
            if (i + 1 < res.states.size())
                pc.exit = static_cast<Dir>(res.states[i + 1].arrival);
            else
                pc.exit = static_cast<Dir>(s.arrival);  // exit = arrival = end
        }
        p.path.push_back(pc);
    }
    return p;
}

// Mark stop-required cells: a cell is a stop cell iff it lies adjacent to a
// building whose stop will be planted by laying a tile here. We mark all path
// cells that are adjacent to a building in the player's route AND not already
// a stop sign.
void mark_stop_requirements(const Board& b, const std::vector<char>& stops, Plan& plan) {
    for (auto& pc : plan.path) {
        if (pc.already_placed) continue;
        // For each direction, check if there's a needed-but-unmarked building.
        for (Dir d : kAllDirs) {
            auto [dr, dc] = delta(d);
            Coord nb{pc.cell.row + dr, pc.cell.col + dc};
            if (!b.in_bounds(nb)) continue;
            char id = b.building_at(nb);
            if (!id) continue;
            if (b.building_has_stop(id)) continue;
            // Is this a building we still need a stop on?
            bool wanted = std::find(stops.begin(), stops.end(), id) != stops.end();
            if (!wanted) continue;
            pc.needs_parallel_straight = true;
            break;
        }
    }
}

}  // namespace

std::optional<Plan> plan_route(const Board& b, int line,
                               const std::vector<char>& stops,
                               int max_expansions) {
    auto [t1, t2] = b.line_entry_coords(line);

    // Build the goal sequence. For unplaced stops, we'll enumerate possible
    // stop-cell candidates (4 sides of the building). Cap the search at
    // roughly 4^stops branches — well within budget for 2-3 stops.
    std::vector<std::vector<Coord>> stop_candidates;
    stop_candidates.reserve(stops.size());
    for (char id : stops) {
        std::vector<Coord> cs;
        if (auto loc = b.stop_location(id)) {
            cs.push_back(*loc);
        } else {
            auto bc = b.building_coord(id);
            if (!bc) return std::nullopt;
            for (Dir d : kAllDirs) {
                auto [dr, dc] = delta(d);
                Coord c{bc->row + dr, bc->col + dc};
                if (!b.in_bounds(c)) continue;
                if (b.building_at(c) != 0) continue;
                if (!b.playable(c)) continue;
                cs.push_back(c);
            }
        }
        if (cs.empty()) return std::nullopt;
        stop_candidates.push_back(std::move(cs));
    }

    Plan best{};
    int  best_cost = std::numeric_limits<int>::max();
    bool found = false;

    // Iterate over all combinations of stop candidates AND the 2 directions
    // (term1->term2 vs reverse).
    std::vector<std::size_t> idx(stop_candidates.size(), 0);
    auto step = [&]() -> bool {
        for (std::size_t i = 0; i < idx.size(); ++i) {
            if (++idx[i] < stop_candidates[i].size()) return true;
            idx[i] = 0;
        }
        return false;
    };

    do {
        std::vector<Coord> seq_fwd;
        seq_fwd.push_back(t1);
        for (std::size_t i = 0; i < idx.size(); ++i)
            seq_fwd.push_back(stop_candidates[i][idx[i]]);
        seq_fwd.push_back(t2);

        for (int rev = 0; rev < 2; ++rev) {
            std::vector<Coord> seq = seq_fwd;
            if (rev) std::reverse(seq.begin(), seq.end());
            auto r = astar(b, seq, max_expansions);
            if (r.cost < best_cost) {
                best_cost = r.cost;
                best = build_plan(b, r, seq);
                mark_stop_requirements(b, stops, best);
                found = true;
            }
        }
    } while (step());

    if (!found) return std::nullopt;
    return best;
}

}  // namespace linie2
