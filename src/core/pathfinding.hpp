#pragma once
#include <optional>
#include <vector>

#include "core/board.hpp"
#include "core/direction.hpp"

namespace linie2 {

struct RouteStep {
    Coord pos;
    std::optional<Dir> arrival_dir;  // nullopt at the very first node
    bool is_waypoint{false};         // true if this node is one of the goal sequence
};

// Find a continuous track path that visits `seq[0]`, `seq[1]`, ..., `seq.back()`
// in order, respecting forward-only motion (no U-turns) and the parallel-entry
// rule for stop tiles (entered along the axis parallel to the building edge).
//
// Returns the sequence of steps, or nullopt if no such path exists.
std::optional<std::vector<RouteStep>> find_sequential_route(
    const Board& board, const std::vector<Coord>& seq);

// Light-weight existence check (no path reconstruction) — useful during Phase 1
// to test whether the active player has completed their route.
bool route_exists(const Board& board, const std::vector<Coord>& seq);

// Returns true if a streetcar arriving at `stopCoord` from direction `arrivalDir`
// is on a parallel-axis track segment for the stop's building.
bool is_valid_stop_entry(const Board& board, Coord stopCoord, Dir arrivalDir);

}  // namespace linie2
