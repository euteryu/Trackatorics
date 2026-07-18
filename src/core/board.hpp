#pragma once
#include <array>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/direction.hpp"
#include "core/tile.hpp"

namespace linie2 {

// 14x14 grid: rows 1..12 / cols 1..12 are playable, the outer ring (row/col 0
// and 13) holds terminals and is otherwise off-limits.
inline constexpr int kGridRows = 14;
inline constexpr int kGridCols = 14;
inline constexpr int kPlayableMin = 1;
inline constexpr int kPlayableMax = 12;

struct TerminalPair {
    Coord a;        // outer cell, where the curve sits
    int rotA{0};    // quarter-turns CW
    Coord b;
    int rotB{0};
};

// One line (1..6) has two terminal pairs (start side, end side); each pair
// holds two adjacent outer cells whose curves point inward.
struct LineTerminals {
    TerminalPair side1;  // first terminal "side" of the line
    TerminalPair side2;  // second terminal "side"
};

// A static, level-defined layout (board geometry, buildings, terminals).
struct Level {
    std::unordered_map<char, Coord> buildings;        // 'A'..'M' (no 'J')
    std::array<LineTerminals, 7> terminals{};         // index 1..6 used
};

// The default Linie 1 official board.
const Level& default_level();

// Builds a level whose 12 buildings are randomly placed within the playable
// area, subject to constraints: at least 3 cells apart and not on the central
// 2x2. Terminals are unchanged from the official layout. Deterministic on `seed`.
Level shuffled_level(std::uint64_t seed);

class Board {
public:
    explicit Board(const Level& level);

    int rows() const noexcept { return kGridRows; }
    int cols() const noexcept { return kGridCols; }

    bool in_bounds(Coord c) const noexcept;
    bool playable(Coord c) const noexcept;

    const std::optional<PlacedTile>& at(Coord c) const;
    std::optional<PlacedTile>& at(Coord c);

    // Returns the building letter at c, or 0 if none.
    char building_at(Coord c) const noexcept;
    std::optional<Coord> building_coord(char id) const noexcept;
    const std::unordered_map<char, Coord>& buildings() const noexcept { return level_.buildings; }

    bool building_has_stop(char id) const noexcept { return stops_placed_.count(id) > 0; }
    std::optional<Coord> stop_location(char id) const noexcept {
        auto it = stop_loc_.find(id);
        if (it == stop_loc_.end()) return std::nullopt;
        return it->second;
    }

    void register_stop(char id, Coord c) {
        stops_placed_.insert(id);
        stop_loc_[id] = c;
    }
    void unregister_stop(char id) {
        stops_placed_.erase(id);
        stop_loc_.erase(id);
    }

    const std::array<LineTerminals, 7>& terminals() const noexcept { return level_.terminals; }

    // Returns the two "entry" coordinates (the outer cells facing playable area)
    // for the two sides of the given line. Each side is represented by a pair
    // of adjacent outer cells; we expose the first cell of each side.
    std::pair<Coord, Coord> line_entry_coords(int line) const noexcept {
        return {level_.terminals[line].side1.a, level_.terminals[line].side2.a};
    }

private:
    Level level_;
    std::vector<std::optional<PlacedTile>> grid_;  // row-major
    std::unordered_set<char> stops_placed_;
    std::unordered_map<char, Coord> stop_loc_;
    std::unordered_map<Coord, char> coord_to_building_;

    int idx(Coord c) const noexcept { return c.row * kGridCols + c.col; }
};

}  // namespace linie2
