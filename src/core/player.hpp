#pragma once
#include <optional>
#include <string>
#include <vector>

#include "core/cards.hpp"
#include "core/direction.hpp"
#include "core/mode/first_class_types.hpp"
#include "core/tile.hpp"

namespace linie2 {

enum class PlayerState : std::uint8_t { LayingTrack, Driving, Finished };

struct Player {
    int id{0};
    std::string name;
    bool is_ai{false};

    std::vector<TileType> hand;
    LineCard line{};
    RouteCard route{};

    PlayerState state{PlayerState::LayingTrack};

    // Driving state
    std::optional<Coord> streetcar;
    std::optional<Dir> arrival_dir;     // direction of last movement
    int next_required_index{0};         // next index in [term1, stops..., term2]
    bool started_at_side1{true};        // which terminal side we left from

    // For UI: a snapshot of the route waypoint coordinates filled when entering
    // driving phase, plus the destination terminal.
    std::vector<Coord> waypoints;
    std::vector<std::optional<Dir>> arrival_dirs;  // parallel to waypoints

    // Economy mode currency (0 in Classic mode).
    int coins{0};

    // Linie 2 economy additions:
    int reroll_tokens{2};   // spendable in driving phase to reroll the die
    int consecutive_passes{0};  // auto-eliminated after kMaxConsecutivePasses
    bool eliminated{false};     // set when eliminated by consecutive passes (vs legitimate finish)

    // Stats / display
    int tiles_placed{0};        // total tiles this player has put down
    int color_idx{0};           // index into theme().player_colors (defaults to id)
    int finish_rank{0};         // 1 = first to win; 2,3... = order driving players finished; 0 = N/A

    // ── Mode-agnostic scoring fields (used by First Class and any future
    // VP-based modes). 0 in modes that don't score by VP. ─────────────────────
    int vp{0};
    // First Class portfolio: claimed contract IDs (parallel to contract_payloads).
    std::vector<int>      claimed_contract_ids;
    std::vector<Contract> contract_payloads;
    // Buildings this player's tram has visited during the driving phase.
    // Used by First Class to resolve contracts; harmless in other modes.
    std::vector<char>     visited_buildings;
};

// Find a hand tile matching `t` (any rotation by default if anyRotation==true).
// Returns the index in `hand`, or -1 if not present.
int find_in_hand(const std::vector<TileType>& hand, TileType t, bool anyRotation = true);

}  // namespace linie2
