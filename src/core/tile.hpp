#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/direction.hpp"

namespace linie2 {

// A bitmask over the four ports of a tile, indexed by Dir.
struct PortMask {
    std::uint8_t bits{0};
    constexpr bool has(Dir d) const noexcept { return (bits >> static_cast<int>(d)) & 1; }
    constexpr void set(Dir d) noexcept { bits = static_cast<std::uint8_t>(bits | (1u << static_cast<int>(d))); }
    constexpr int count() const noexcept {
        int n = 0;
        for (auto d : kAllDirs) n += has(d) ? 1 : 0;
        return n;
    }
    constexpr bool operator==(const PortMask&) const = default;
};

// A connection pair: an unordered edge between two ports.
struct Conn {
    Dir a;
    Dir b;
    friend constexpr bool operator==(Conn x, Conn y) noexcept {
        return (x.a == y.a && x.b == y.b) || (x.a == y.b && x.b == y.a);
    }
};

// All 12 canonical tile shapes. The track on a tile is a set of internal
// edges between the 4 ports (N/E/S/W). Shapes are defined in their base
// orientation; rotation is computed lazily.
enum class Shape : std::uint8_t {
    Straight = 0,            // N-S
    Curve,                   // N-E
    StraightLeftCurve,       // N-S, S-W
    StraightRightCurve,      // N-S, S-E
    DoubleCurveY,            // N-W, N-E
    DiagonalCurve,           // S-W, N-E
    Tree_JunctionTop,        // E-W, W-N, N-E
    Tree_JunctionRight,      // E-W, N-E, S-E
    Tree_Roundabout,         // W-N, N-E, E-S, S-W
    Tree_Crossroad,          // N-S, E-W
    Tree_StraightDiagonal1,  // N-S, S-W, N-E
    Tree_StraightDiagonal2,  // N-S, N-W, S-E
    Count
};

constexpr int kShapeCount = static_cast<int>(Shape::Count);

struct ShapeInfo {
    std::string_view name;
    bool swappable;
    std::array<Conn, 4> conns;  // padded; only first `connCount` valid
    int connCount;
    int defaultCount;  // tiles in the original 1-4 player draw pile
};

// Built-in shape table (matches Linie 1 official tile distribution).
const ShapeInfo& shape_info(Shape s) noexcept;
Shape shape_from_name(std::string_view name);  // throws std::invalid_argument

// Rotate a Conn by quarter-turn count.
constexpr Conn rotate_conn(Conn c, int q) noexcept {
    return {rotate(c.a, q), rotate(c.b, q)};
}

// A type-id tile: shape + a rotation. Cheap to copy.
struct TileType {
    Shape shape{Shape::Straight};
    int rotation{0};  // quarter-turns, 0..3
    constexpr bool operator==(const TileType&) const = default;
};

// Compute effective port mask of a tile type at its rotation.
PortMask effective_ports(TileType t) noexcept;

// Compute effective connection pairs (rotated). Returns up to 4 entries.
struct EffectiveConns {
    std::array<Conn, 4> conns{};
    int count{0};
    bool has_pair(Dir a, Dir b) const noexcept;
    bool has(Dir d) const noexcept;  // any conn touching d
};
EffectiveConns effective_conns(TileType t) noexcept;

// True if there is a straight track segment along the axis perpendicular to `edge`.
// Used for the stop-sign rule (parallel straight to the building edge).
bool has_parallel_straight(TileType t, Dir building_relative_dir) noexcept;

// A tile placed on the board.
struct PlacedTile {
    TileType type{};
    bool has_stop_sign{false};
    bool is_terminal{false};
    // Player id of whoever laid (or last exchanged) this tile; -1 for board
    // furniture (terminals). Public information — anyone at the table saw who
    // played what — and the evidence trail the Expert AI's line inference reads.
    int placed_by{-1};
};

}  // namespace linie2
