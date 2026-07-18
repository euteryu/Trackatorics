#pragma once
#include <optional>
#include <random>
#include <vector>

#include "core/tile.hpp"

namespace linie2 {

// A reusable shuffled draw pile of TileTypes (rotation 0). The discard pile is
// not part of Linie 1 — exchanged tiles return to the player's hand directly.
class Deck {
public:
    Deck() = default;

    // Build the standard pile sized for `numPlayers` and `seed`.
    // Already removes each player's starting hand (3 Straight + 2 Curve).
    static Deck standard(int numPlayers, std::uint64_t seed);

    bool empty() const noexcept { return tiles_.empty(); }
    std::size_t size() const noexcept { return tiles_.size(); }

    // Draw one tile from the pile (LIFO from internal vector). Returns nullopt if empty.
    std::optional<TileType> draw();

    // Read-only access for UI feedback.
    const std::vector<TileType>& tiles() const noexcept { return tiles_; }

private:
    std::vector<TileType> tiles_;
};

// Build a starting hand of 3 Straights + 2 Curves.
std::vector<TileType> make_starting_hand();

}  // namespace linie2
