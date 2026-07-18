#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

#include "core/direction.hpp"
#include "core/game.hpp"

namespace linie2 {

enum class Difficulty : std::uint8_t { Easy = 0, Normal = 1, Hard = 2, Expert = 3 };

// The one sanctioned int→enum conversion for GameConfig::aiDifficulty.
inline Difficulty difficulty_from_int(int d) {
    return static_cast<Difficulty>(std::clamp(d, 0, 3));
}

struct AIDecision {
    enum class Kind { None, Place, Exchange };
    Kind kind{Kind::None};
    int handIndex{0};
    int rotation{0};
    Coord coord{};
};

// Pick an AI move for the active player at the given difficulty.
// Easy   = greedy goal-distance heuristic (fast, no lookahead).
// Normal = A* route planner — follows the shortest path to complete its route.
// Hard   = A* for self + lightweight A* per opponent to detect and block
//          urgent opponent moves (reads opponents' true line cards).
// Expert = fair-play Hard: opponent routes come from infer_opponent_line
//          (deduced from their placements, never their hidden cards), plus a
//          disruption pass that rates moves by how many extra tiles they force
//          onto inferred opponent routes (non-swappable Tree tiles are
//          permanent, so their detours score higher), plus a tile-scarcity
//          tiebreak that saves rare/junction tiles for cells that need them.
// node_cap controls A* search depth (higher = better but slower).
// Derive from think-time UI setting: cap = (int)(maxThinkSec * 6000), min 500.
AIDecision pick_ai_move(const Game& game, Difficulty diff = Difficulty::Normal,
                        std::uint64_t seed = 0, int node_cap = 8000);

// One candidate move the AI weighed, surfaced for the dev-mode AI lens.
struct AIMoveInsight {
    bool  is_exchange{false};
    int   handIndex{0};
    int   rotation{0};
    Coord coord{};
    int   score{0};       // lower = better, same scale the picker used
    bool  chosen{false};  // the move pick_ai_move would commit
};

// Score every legal move for the active player the way pick_ai_move at `diff`
// would (including its Hard→Normal→Easy fallback chain). Returns the moves
// the effective scorer actually considered, sorted best-first; exactly one
// entry has chosen=true (empty result = no legal move).
std::vector<AIMoveInsight> explain_ai_moves(const Game& game,
                                            Difficulty diff = Difficulty::Normal,
                                            int node_cap = 8000);

}  // namespace linie2
