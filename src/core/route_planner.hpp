#pragma once
#include <optional>
#include <vector>

#include "core/board.hpp"
#include "core/cards.hpp"
#include "core/direction.hpp"

namespace linie2 {

// Per-cell requirement on the planned abstract path. For cells that already
// have a tile, `already_placed` is true and the (entry,exit) pair just records
// the connection used by the path. For empty cells, the AI must lay a tile
// satisfying that connection (and, if `needs_parallel_straight`, a tile with
// E-W or N-S straight to plant the stop sign).
struct PlanCell {
    Coord cell;
    Dir   entry;
    Dir   exit;
    bool  already_placed{false};
    bool  needs_parallel_straight{false};
};

struct Plan {
    // Number of empty cells the AI must fill to realise this route.
    int   tiles_to_lay{0};
    // Path in order from chosen starting terminal entry to ending terminal entry.
    std::vector<PlanCell> path;
    // The two waypoint cells used (terminal/stop coordinates), in path order.
    std::vector<Coord> waypoints;
};

// Plan the cheapest route — minimum number of empty cells to fill — that
// realises the player's secret line + ordered stops on the current board.
//
// For each not-yet-placed stop, the planner enumerates the 4 cells adjacent
// to that building and picks the combination with minimum tiles_to_lay.
//
// Returns nullopt if no realisable route exists at all.
// max_expansions caps A* node expansions — higher = better quality but slower.
// Tune via the think-time UI setting; ~6000 nodes ≈ 1 s of UI-perceived depth.
std::optional<Plan> plan_route(const Board& board, int line,
                               const std::vector<char>& stops,
                               int max_expansions = 8000);

}  // namespace linie2
