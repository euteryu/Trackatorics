#include "core/pathfinding.hpp"

#include <algorithm>
#include <queue>
#include <unordered_map>

#include "core/tile.hpp"

namespace linie2 {

namespace {

struct State {
    Coord pos;
    int arrival{-1};   // Dir index, or -1 (start)
    int seq_idx{0};
    bool operator==(const State&) const = default;
};

struct StateHash {
    std::size_t operator()(const State& s) const noexcept {
        std::size_t h = std::hash<Coord>{}(s.pos);
        h = h * 131u + static_cast<std::size_t>(s.arrival + 1);
        h = h * 131u + static_cast<std::size_t>(s.seq_idx);
        return h;
    }
};

// Find the building this stop tile belongs to (returns 0 if not a stop).
char building_for_stop(const Board& board, Coord stopCoord) {
    for (auto& [b, c] : board.buildings()) {
        auto loc = board.stop_location(b);
        if (loc && *loc == stopCoord) return b;
    }
    return 0;
}

}  // namespace

bool is_valid_stop_entry(const Board& board, Coord stopCoord, Dir arrivalDir) {
    const auto& slot = board.at(stopCoord);
    if (!slot || !slot->has_stop_sign) return false;
    char b = building_for_stop(board, stopCoord);
    if (b == 0) return false;
    auto bcoord = board.building_coord(b);
    if (!bcoord) return false;
    // If building shares a column with the stop, building is N/S => track must be E-W.
    bool building_ns = (bcoord->col == stopCoord.col);
    auto ec = effective_conns(slot->type);
    if (building_ns) {
        return ec.has_pair(Dir::E, Dir::W) &&
               (arrivalDir == Dir::E || arrivalDir == Dir::W);
    }
    return ec.has_pair(Dir::N, Dir::S) &&
           (arrivalDir == Dir::N || arrivalDir == Dir::S);
}

namespace {

// Generate successor states from `cur`, given the goal sequence.
template <class F>
void for_each_successor(const Board& board, const State& cur,
                        const std::vector<Coord>& seq, F&& yield) {
    const auto& slot = board.at(cur.pos);
    if (!slot) return;
    auto ec = effective_conns(slot->type);

    // If we just arrived at a goal-stop tile (seq_idx-1 was a stop), force exit
    // along the same axis we entered (parallel rule).
    bool forceForward = false;
    if (cur.seq_idx > 0 && cur.arrival >= 0) {
        Coord prev_goal = seq[cur.seq_idx - 1];
        if (cur.pos == prev_goal) {
            const auto& pt = *slot;
            if (pt.has_stop_sign &&
                is_valid_stop_entry(board, cur.pos, static_cast<Dir>(cur.arrival))) {
                forceForward = true;
            }
        }
    }

    auto try_exit = [&](Dir exit) {
        // exit must be reachable from the entry port (or any port, if no arrival).
        if (cur.arrival < 0) {
            // From a starting node, allow any port that the tile actually exposes.
            if (!ec.has(exit)) return;
        } else {
            Dir entry_port = opposite(static_cast<Dir>(cur.arrival));
            // Find a conn (entry_port -- exit).
            bool ok = false;
            for (int i = 0; i < ec.count; ++i) {
                if ((ec.conns[i].a == entry_port && ec.conns[i].b == exit) ||
                    (ec.conns[i].b == entry_port && ec.conns[i].a == exit)) {
                    ok = true; break;
                }
            }
            if (!ok) return;
        }
        auto [dr, dc] = delta(exit);
        Coord np{cur.pos.row + dr, cur.pos.col + dc};
        if (!board.in_bounds(np)) return;
        const auto& nslot = board.at(np);
        if (!nslot) return;
        // Neighbor must connect back.
        auto nec = effective_conns(nslot->type);
        if (!nec.has(opposite(exit))) return;

        int nidx = cur.seq_idx;
        if (nidx < (int)seq.size() && np == seq[nidx]) {
            // Validate stop-entry direction if this goal node is a stop.
            if (!nslot->has_stop_sign || is_valid_stop_entry(board, np, exit)) {
                ++nidx;
            }
        }
        yield(State{np, static_cast<int>(exit), nidx});
    };

    if (forceForward) {
        try_exit(static_cast<Dir>(cur.arrival));
    } else {
        for (Dir d : kAllDirs) try_exit(d);
    }
}

}  // namespace

bool route_exists(const Board& board, const std::vector<Coord>& seq) {
    if (seq.size() < 2) return false;
    if (!board.at(seq.front())) return false;

    State start{seq.front(), -1, 1};
    std::queue<State> q;
    std::unordered_map<State, char, StateHash> seen;
    q.push(start);
    seen[start] = 1;

    while (!q.empty()) {
        State s = q.front(); q.pop();
        if (s.seq_idx == (int)seq.size()) return true;
        for_each_successor(board, s, seq, [&](State n) {
            if (seen.emplace(n, 1).second) q.push(n);
        });
    }
    return false;
}

std::optional<std::vector<RouteStep>> find_sequential_route(
    const Board& board, const std::vector<Coord>& seq) {
    if (seq.size() < 2) return std::nullopt;
    if (!board.at(seq.front())) return std::nullopt;

    State start{seq.front(), -1, 1};
    std::queue<State> q;
    std::unordered_map<State, State, StateHash> parent;
    parent.emplace(start, start);
    q.push(start);

    auto goal_set = [&](Coord c) {
        for (auto& g : seq) if (g == c) return true;
        return false;
    };

    while (!q.empty()) {
        State s = q.front(); q.pop();
        if (s.seq_idx == (int)seq.size()) {
            std::vector<RouteStep> path;
            State cur = s;
            while (true) {
                RouteStep step;
                step.pos = cur.pos;
                step.arrival_dir = (cur.arrival < 0)
                    ? std::optional<Dir>{}
                    : std::optional<Dir>{static_cast<Dir>(cur.arrival)};
                step.is_waypoint = goal_set(cur.pos);
                path.push_back(step);
                auto it = parent.find(cur);
                if (it == parent.end() || it->second == cur) break;
                cur = it->second;
            }
            std::reverse(path.begin(), path.end());
            return path;
        }
        for_each_successor(board, s, seq, [&](State n) {
            if (parent.emplace(n, s).second) q.push(n);
        });
    }
    return std::nullopt;
}

}  // namespace linie2
