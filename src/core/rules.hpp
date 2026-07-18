#pragma once
#include <string>

#include "core/board.hpp"
#include "core/tile.hpp"

namespace linie2 {

struct RuleResult {
    bool ok{false};
    std::string reason{};
    static RuleResult yes() { return {true, ""}; }
    static RuleResult no(std::string why) { return {false, std::move(why)}; }
    explicit operator bool() const noexcept { return ok; }
};

// Validate placing `t` at coord `c` on `board`. Does not mutate.
RuleResult check_placement(const Board& board, TileType t, Coord c);

// Validate exchanging the tile at `c` on `board` for `t`. Does not mutate.
RuleResult check_exchange(const Board& board, TileType existing_in_hand_marker_unused,
                          TileType new_tile, Coord c);
// Convenience overload — no marker.
inline RuleResult check_exchange(const Board& board, TileType new_tile, Coord c) {
    return check_exchange(board, TileType{}, new_tile, c);
}

// Place a new tile on board (no validation; call check_placement first).
// Also performs automatic stop-sign placement for an adjacent unmarked building.
PlacedTile& place_tile(Board& board, TileType t, Coord c);

// Exchange a tile on board (no validation). Returns the tile that was removed.
PlacedTile exchange_tile(Board& board, TileType t, Coord c);

// Economy mode tile pricing: 1-exit→1, 2-exit→3, 3-exit→5, 4-exit→7 (8 for roundabout).
int tile_market_price(TileType t);

}  // namespace linie2
