#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace linie2 {

enum class Dir : std::uint8_t { N = 0, E = 1, S = 2, W = 3 };

constexpr std::array<Dir, 4> kAllDirs{Dir::N, Dir::E, Dir::S, Dir::W};

constexpr Dir opposite(Dir d) noexcept {
    return static_cast<Dir>((static_cast<int>(d) + 2) & 3);
}

// Rotate a direction clockwise by `quarterTurns` 90° steps.
constexpr Dir rotate(Dir d, int quarterTurns) noexcept {
    int q = ((quarterTurns % 4) + 4) & 3;
    return static_cast<Dir>((static_cast<int>(d) + q) & 3);
}

// (dRow, dCol) deltas; rows grow southward.
constexpr std::pair<int, int> delta(Dir d) noexcept {
    switch (d) {
        case Dir::N: return {-1, 0};
        case Dir::E: return {0, 1};
        case Dir::S: return {1, 0};
        case Dir::W: return {0, -1};
    }
    return {0, 0};
}

constexpr std::string_view name(Dir d) noexcept {
    switch (d) {
        case Dir::N: return "N";
        case Dir::E: return "E";
        case Dir::S: return "S";
        case Dir::W: return "W";
    }
    return "?";
}

struct Coord {
    int row{0};
    int col{0};
    constexpr bool operator==(const Coord&) const = default;
};

}  // namespace linie2

namespace std {
template <>
struct hash<linie2::Coord> {
    size_t operator()(const linie2::Coord& c) const noexcept {
        return static_cast<size_t>(c.row) * 131u + static_cast<size_t>(c.col);
    }
};
}  // namespace std
