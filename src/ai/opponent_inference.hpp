#pragma once
#include <optional>
#include <vector>

#include "core/game.hpp"

namespace linie2 {

// The Expert AI's fair-play read of one opponent's hidden line card.
struct OpponentRead {
    int   player_id{-1};
    int   line{0};             // best-guess line 1..6
    std::vector<char> stops;   // route stops implied by the best (variant, line)
    float confidence{0.f};     // 0..1 — margin of best hypothesis over runner-up line
    int   evidence{0};         // tiles this opponent has laid so far
};

// Deduce an opponent's hidden line the way a sharp human does: every tile a
// player lays is public evidence, so score each (line, route-variant)
// hypothesis by how tightly the opponent's own placements hug the corridor
// between that line's terminals and route stops, and keep the best.
//
// Uses ONLY public information — board tiles (PlacedTile::placed_by), terminal
// geometry, and the printed route-variant table. Never touches opp.line /
// opp.route. `exclude_line` removes a line the caller knows is taken (its own).
// Returns nullopt when the opponent has laid fewer than `min_evidence` tiles.
std::optional<OpponentRead> infer_opponent_line(const Game& g, const Player& opp,
                                                int exclude_line = 0,
                                                int min_evidence = 2);

}  // namespace linie2
