#include "core/board.hpp"
#include "core/panic.hpp"

#include <algorithm>
#include <random>
#include <stdexcept>
#include <vector>

namespace linie2 {

namespace {

Level make_default_level() {
    Level lvl;
    // Building coordinates from the official 12x12 playable board (no 'J').
    lvl.buildings = {
        {'A', {8, 12}},  {'B', {11, 9}}, {'C', {12, 5}}, {'D', {8, 2}},
        {'E', {5, 1}},   {'F', {2, 4}},  {'G', {1, 8}},  {'H', {4, 11}},
        {'I', {6, 9}},   {'K', {9, 7}},  {'L', {7, 4}},  {'M', {4, 6}},
    };
    // Each terminal pair is two adjacent outer cells whose pre-placed curves
    // point inward. Rotations are CW quarter-turns of the base Curve (N-E).
    auto P = [](int r, int c, int rot) { return std::pair<Coord, int>{Coord{r, c}, rot}; };
    auto Pair = [&](std::pair<Coord, int> a, std::pair<Coord, int> b) {
        return TerminalPair{a.first, a.second, b.first, b.second};
    };
    // (rotation in quarter-turns; 90° => rot=1, 180° => 2, 270° => 3)
    lvl.terminals[1] = {Pair(P(6, 0, 1),  P(7, 0, 0)),  Pair(P(2, 13, 2), P(3, 13, 3))};
    lvl.terminals[2] = {Pair(P(10, 0, 1), P(11, 0, 0)), Pair(P(6, 13, 2), P(7, 13, 3))};
    lvl.terminals[3] = {Pair(P(2, 0, 1),  P(3, 0, 0)),  Pair(P(10, 13, 2), P(11, 13, 3))};
    lvl.terminals[4] = {Pair(P(0, 6, 1),  P(0, 7, 2)),  Pair(P(13, 10, 0), P(13, 11, 3))};
    lvl.terminals[5] = {Pair(P(0, 2, 1),  P(0, 3, 2)),  Pair(P(13, 6, 0),  P(13, 7, 3))};
    lvl.terminals[6] = {Pair(P(0, 10, 1), P(0, 11, 2)), Pair(P(13, 2, 0),  P(13, 3, 3))};
    return lvl;
}

}  // namespace

const Level& default_level() {
    static const Level lvl = make_default_level();
    return lvl;
}

Level shuffled_level(std::uint64_t seed) {
    Level lvl = make_default_level();
    lvl.buildings.clear();
    std::mt19937_64 rng(seed);

    // Build candidate cells (whole 12x12 playable area).
    std::vector<Coord> candidates;
    for (int r = kPlayableMin; r <= kPlayableMax; ++r)
        for (int c = kPlayableMin; c <= kPlayableMax; ++c)
            candidates.push_back({r, c});
    std::shuffle(candidates.begin(), candidates.end(), rng);

    static const char kIds[] = {'A','B','C','D','E','F','G','H','I','K','L','M'};
    constexpr int kMinDist = 3;
    std::vector<Coord> placed;
    for (Coord c : candidates) {
        // Skip the very middle 2x2 (rows 6-7, cols 6-7) so the center stays open
        // for early connections.
        if (c.row >= 6 && c.row <= 7 && c.col >= 6 && c.col <= 7) continue;
        bool ok = true;
        for (Coord p : placed) {
            int d = std::abs(p.row - c.row) + std::abs(p.col - c.col);
            if (d < kMinDist) { ok = false; break; }
        }
        if (!ok) continue;
        placed.push_back(c);
        if ((int)placed.size() == 12) break;
    }
    // If we couldn't place all 12 (very rare with these constraints), fall back
    // to the official layout.
    if ((int)placed.size() < 12) return default_level();
    for (int i = 0; i < 12; ++i) lvl.buildings[kIds[i]] = placed[i];
    return lvl;
}

Board::Board(const Level& level) : level_(level), grid_(kGridRows * kGridCols) {
    for (auto& [c, pos] : level_.buildings) {
        coord_to_building_[pos] = c;
    }
    // Pre-place terminal curve tiles at each outer-pair coordinate.
    for (int line = 1; line <= 6; ++line) {
        const auto& term = level_.terminals[line];
        for (const TerminalPair* p : {&term.side1, &term.side2}) {
            auto place = [&](Coord c, int rot) {
                if (in_bounds(c)) {
                    grid_[idx(c)] = PlacedTile{TileType{Shape::Curve, rot}, false, true};
                }
            };
            place(p->a, p->rotA);
            place(p->b, p->rotB);
        }
    }
}

bool Board::in_bounds(Coord c) const noexcept {
    return c.row >= 0 && c.row < kGridRows && c.col >= 0 && c.col < kGridCols;
}

bool Board::playable(Coord c) const noexcept {
    return c.row >= kPlayableMin && c.row <= kPlayableMax &&
           c.col >= kPlayableMin && c.col <= kPlayableMax;
}

const std::optional<PlacedTile>& Board::at(Coord c) const {
    if (!in_bounds(c)) {
        static const std::optional<PlacedTile> empty;
        return empty;
    }
    return grid_[idx(c)];
}

std::optional<PlacedTile>& Board::at(Coord c) {
    if (!in_bounds(c)) LINIE2_PANIC(std::out_of_range, "Board::at out of bounds");
    return grid_[idx(c)];
}

char Board::building_at(Coord c) const noexcept {
    auto it = coord_to_building_.find(c);
    return it == coord_to_building_.end() ? char{0} : it->second;
}

std::optional<Coord> Board::building_coord(char id) const noexcept {
    auto it = level_.buildings.find(id);
    if (it == level_.buildings.end()) return std::nullopt;
    return it->second;
}

}  // namespace linie2
