#include "ai/opponent_inference.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace linie2 {

namespace {

struct P2 {
    float x, y;
};

float point_segment_dist(P2 p, P2 a, P2 b) {
    float dx = b.x - a.x, dy = b.y - a.y;
    float len2 = dx * dx + dy * dy;
    float t = len2 > 0.f ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0.f;
    t = std::clamp(t, 0.f, 1.f);
    float px = a.x + t * dx - p.x, py = a.y + t * dy - p.y;
    return std::sqrt(px * px + py * py);
}

// Mean distance from the opponent's placed cells to the polyline through the
// hypothesised waypoints (terminal → stops → terminal). Lower = the placements
// look more like track being laid for that line.
float corridor_cost(const std::vector<Coord>& cells,
                    const std::vector<Coord>& waypoints) {
    float total = 0.f;
    for (Coord c : cells) {
        P2 p{(float)c.col, (float)c.row};
        float best = std::numeric_limits<float>::max();
        for (std::size_t i = 0; i + 1 < waypoints.size(); ++i) {
            P2 a{(float)waypoints[i].col, (float)waypoints[i].row};
            P2 b{(float)waypoints[i + 1].col, (float)waypoints[i + 1].row};
            best = std::min(best, point_segment_dist(p, a, b));
        }
        total += best;
    }
    return total / (float)cells.size();
}

}  // namespace

std::optional<OpponentRead> infer_opponent_line(const Game& g, const Player& opp,
                                                int exclude_line,
                                                int min_evidence) {
    const Board& board = g.board();

    std::vector<Coord> cells;
    for (int r = kPlayableMin; r <= kPlayableMax; ++r)
        for (int c = kPlayableMin; c <= kPlayableMax; ++c) {
            const auto& slot = board.at(Coord{r, c});
            if (slot && slot->placed_by == opp.id) cells.push_back({r, c});
        }
    if ((int)cells.size() < min_evidence) return std::nullopt;

    float best_cost = std::numeric_limits<float>::max();
    float runner_up_cost = std::numeric_limits<float>::max();  // best of the OTHER lines
    int best_line = 0;
    const std::vector<char>* best_stops = nullptr;

    for (int line = 1; line <= 6; ++line) {
        if (line == exclude_line) continue;
        auto [t1, t2] = board.line_entry_coords(line);
        float line_best = std::numeric_limits<float>::max();
        const std::vector<char>* line_stops = nullptr;

        for (const RouteVariantSet& v : default_route_variants()) {
            const auto& stops = (int)g.players().size() >= 5 ? v.routes_5to6[line]
                                                             : v.routes_2to4[line];
            std::vector<Coord> wps;
            wps.push_back(t1);
            for (char s : stops)
                if (auto bc = board.building_coord(s)) wps.push_back(*bc);
            wps.push_back(t2);

            float cost = corridor_cost(cells, wps);
            if (cost < line_best) { line_best = cost; line_stops = &stops; }
        }

        if (line_best < best_cost) {
            runner_up_cost = best_cost;
            best_cost = line_best;
            best_line = line;
            best_stops = line_stops;
        } else if (line_best < runner_up_cost) {
            runner_up_cost = line_best;
        }
    }
    if (!best_stops) return std::nullopt;

    // Margin over the runner-up line, damped while evidence is thin.
    float margin = runner_up_cost >= std::numeric_limits<float>::max()
        ? 1.f
        : (runner_up_cost - best_cost) / std::max(runner_up_cost, 0.001f);
    float conf = std::clamp(margin, 0.f, 1.f) *
                 std::min(1.f, (float)cells.size() / 4.f);

    OpponentRead read;
    read.player_id  = opp.id;
    read.line       = best_line;
    read.stops      = *best_stops;
    read.confidence = conf;
    read.evidence   = (int)cells.size();
    return read;
}

}  // namespace linie2
