#include "core/deck.hpp"

#include <algorithm>

namespace linie2 {

namespace {

// Tile counts: official 1-4 player base, multiplied by kScarcityMultiplier.
// We keep slight oversupply over the cardboard game so multi-game sessions
// don't deadlock, but stay scarce enough that exchanges remain a real lever.
constexpr int kScarcityMultiplier = 2;
constexpr std::pair<Shape, int> kBaseCounts[] = {
    {Shape::Straight, 21}, {Shape::Curve, 20},
    {Shape::StraightLeftCurve, 10}, {Shape::StraightRightCurve, 10},
    {Shape::DoubleCurveY, 10}, {Shape::DiagonalCurve, 6},
    {Shape::Tree_JunctionTop, 6}, {Shape::Tree_JunctionRight, 6},
    {Shape::Tree_Roundabout, 4}, {Shape::Tree_Crossroad, 4},
    {Shape::Tree_StraightDiagonal1, 2}, {Shape::Tree_StraightDiagonal2, 2},
};

}  // namespace

Deck Deck::standard(int numPlayers, std::uint64_t seed) {
    Deck d;
    std::vector<std::pair<Shape, int>> counts(std::begin(kBaseCounts), std::end(kBaseCounts));
    if (numPlayers >= 5) {
        for (auto& [s, n] : counts) {
            if (s == Shape::Straight) n += 15;
            if (s == Shape::Curve) n += 10;
        }
    }
    // Apply the scarcity multiplier first, *then* remove starting hands so the
    // starter subtraction stays at the original cardboard value (3 Straight,
    // 2 Curve per player) and isn't itself amplified.
    for (auto& [s, n] : counts) {
        n *= kScarcityMultiplier;
        if (s == Shape::Straight) n -= 3 * numPlayers;
        if (s == Shape::Curve)    n -= 2 * numPlayers;
    }
    for (auto [s, n] : counts) {
        for (int i = 0; i < n; ++i)
            d.tiles_.push_back(TileType{s, 0});
    }
    std::mt19937_64 rng(seed);
    std::shuffle(d.tiles_.begin(), d.tiles_.end(), rng);
    return d;
}

std::optional<TileType> Deck::draw() {
    if (tiles_.empty()) return std::nullopt;
    auto t = tiles_.back();
    tiles_.pop_back();
    return t;
}

std::vector<TileType> make_starting_hand() {
    return {
        TileType{Shape::Straight, 0}, TileType{Shape::Straight, 0}, TileType{Shape::Straight, 0},
        TileType{Shape::Curve, 0},    TileType{Shape::Curve, 0},
    };
}

}  // namespace linie2
