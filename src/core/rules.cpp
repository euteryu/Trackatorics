#include "core/rules.hpp"
#include "core/panic.hpp"

#include <stdexcept>

namespace linie2 {

namespace {

// Validate connections of a hypothetical tile-with-effective-conns at `c`.
RuleResult validate_neighbors(const Board& board, const EffectiveConns& ec, Coord c) {
    for (Dir d : kAllDirs) {
        const bool out_here = ec.has(d);
        auto [dr, dc] = delta(d);
        Coord n{c.row + dr, c.col + dc};

        const auto& nslot = board.in_bounds(n) ? board.at(n) : board.at(c);  // unused if oob
        const bool has_neighbor_tile = board.in_bounds(n) && nslot.has_value();

        if (has_neighbor_tile) {
            const bool back = effective_conns(nslot->type).has(opposite(d));
            if (out_here != back) {
                return RuleResult::no("Connection mismatch with adjacent tile");
            }
        } else {
            if (!out_here) continue;
            // Track points outward but no neighbor tile: must not point off-board
            // (unless the adjacent square is a valid terminal coordinate, which
            // are pre-placed so the `has_neighbor_tile` branch handled that), and
            // must not point into a building square.
            if (!board.in_bounds(n) || !board.playable(n)) {
                return RuleResult::no("Track points off board");
            }
            if (board.building_at(n) != 0) {
                return RuleResult::no("Track points into a building");
            }
        }
    }
    return RuleResult::yes();
}

void try_auto_stop_sign(Board& board, Coord c) {
    auto& slot = board.at(c);
    if (!slot) return;
    PlacedTile& pt = *slot;
    if (pt.is_terminal) return;

    for (Dir d : kAllDirs) {
        auto [dr, dc] = delta(d);
        Coord n{c.row + dr, c.col + dc};
        if (!board.in_bounds(n)) continue;
        char b = board.building_at(n);
        if (b == 0) continue;
        if (board.building_has_stop(b)) continue;
        if (!has_parallel_straight(pt.type, d)) continue;
        pt.has_stop_sign = true;
        board.register_stop(b, c);
        return;  // at most one stop sign per placement
    }
}

}  // namespace

RuleResult check_placement(const Board& board, TileType t, Coord c) {
    if (!board.in_bounds(c) || !board.playable(c))
        return RuleResult::no("Out of playable area");
    if (board.at(c).has_value()) return RuleResult::no("Square already occupied");
    if (board.building_at(c) != 0) return RuleResult::no("Square is a building");

    auto ec = effective_conns(t);
    return validate_neighbors(board, ec, c);
}

RuleResult check_exchange(const Board& board, TileType /*unused*/, TileType new_tile, Coord c) {
    const auto& slot = board.at(c);
    if (!slot) return RuleResult::no("No tile to exchange");
    const PlacedTile& old = *slot;
    if (old.is_terminal) return RuleResult::no("Cannot exchange terminal");
    if (!shape_info(old.type.shape).swappable) return RuleResult::no("Tile is non-swappable (Tree)");
    // Stop-sign tiles CAN be exchanged: the connection-preservation rule below
    // guarantees the parallel-straight that justified the stop sign is kept.

    auto old_ec = effective_conns(old.type);
    auto new_ec = effective_conns(new_tile);

    // Block functionally identical replacements (same effective connection set).
    // This catches both exact type equality and rotationally equivalent tiles
    // (e.g. straight/rot=0 vs straight/rot=2 share the same N-S connections).
    if (old_ec.count == new_ec.count) {
        bool same = true;
        for (int i = 0; i < old_ec.count && same; ++i) {
            bool found = false;
            for (int j = 0; j < new_ec.count; ++j)
                if (old_ec.conns[i] == new_ec.conns[j]) { found = true; break; }
            same = found;
        }
        if (same) return RuleResult::no("Cannot replace with an identical tile");
    }

    // Connection-preservation: every old conn must appear in new conns.
    for (int i = 0; i < old_ec.count; ++i) {
        const Conn oc = old_ec.conns[i];
        bool found = false;
        for (int j = 0; j < new_ec.count; ++j) {
            if (new_ec.conns[j] == oc) { found = true; break; }
        }
        if (!found) return RuleResult::no("Exchange would remove an existing connection");
    }

    // Added-connection legality vs neighbors.
    auto in_old = [&](Conn x) {
        for (int i = 0; i < old_ec.count; ++i)
            if (old_ec.conns[i] == x) return true;
        return false;
    };
    auto dirname = [](Dir d) -> const char* {
        switch (d) { case Dir::N: return "north"; case Dir::E: return "east";
                     case Dir::S: return "south"; case Dir::W: return "west"; }
        return "?";
    };
    for (int i = 0; i < new_ec.count; ++i) {
        if (in_old(new_ec.conns[i])) continue;
        for (Dir d : {new_ec.conns[i].a, new_ec.conns[i].b}) {
            auto [dr, dc] = delta(d);
            Coord nb{c.row + dr, c.col + dc};
            const bool has_neighbor_tile = board.in_bounds(nb) && board.at(nb).has_value();
            if (has_neighbor_tile) {
                const bool back = effective_conns(board.at(nb)->type).has(opposite(d));
                if (!back) {
                    std::string msg = "New ";
                    msg += dirname(d);
                    msg += " connection conflicts with neighbour tile";
                    return RuleResult::no(msg);
                }
            } else {
                if (!board.in_bounds(nb) || !board.playable(nb)) {
                    std::string msg = "New ";
                    msg += dirname(d);
                    msg += " connection points off the board";
                    return RuleResult::no(msg);
                }
                if (board.building_at(nb) != 0) {
                    std::string msg = "New ";
                    msg += dirname(d);
                    msg += " connection points into building ";
                    msg.push_back(board.building_at(nb));
                    return RuleResult::no(msg);
                }
            }
        }
    }
    return RuleResult::yes();
}

PlacedTile& place_tile(Board& board, TileType t, Coord c) {
    if (board.at(c).has_value())
        LINIE2_PANIC(std::logic_error, "place_tile: cell already occupied");
    board.at(c) = PlacedTile{t, false, false};
    try_auto_stop_sign(board, c);
    return *board.at(c);
}

PlacedTile exchange_tile(Board& board, TileType t, Coord c) {
    auto& slot = board.at(c);
    if (!slot) LINIE2_PANIC(std::logic_error, "exchange_tile: empty cell");
    PlacedTile old = *slot;
    slot = PlacedTile{t, old.has_stop_sign, false};
    return old;
}

int tile_market_price(TileType t) {
    int exits = effective_ports(t).count();
    if (exits <= 1) return 1;
    if (exits == 2) return 3;
    if (exits == 3) return 5;
    if (t.shape == Shape::Tree_Roundabout) return 8;
    return 7;
}

}  // namespace linie2
