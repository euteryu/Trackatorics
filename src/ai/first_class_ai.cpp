#include "ai/first_class_ai.hpp"

#include <array>

#include "core/game.hpp"
#include "core/mode/first_class_mode.hpp"
#include "core/player.hpp"

namespace linie2 {

int pick_contract_claim(const Game& g, int player_idx, Difficulty diff) {
    const auto* fc = as_first_class(g.mode());
    if (!fc) return -1;
    if (player_idx < 0 || player_idx >= (int)g.players().size()) return -1;
    const Player& p = g.players()[player_idx];
    if (p.state != PlayerState::LayingTrack) return -1;
    if ((int)p.claimed_contract_ids.size() >= FirstClassMode::kPortfolioCap) return -1;
    // Pace the claims: express windows start ticking at claim time, so filling
    // the portfolio on round 1 guarantees every bonus is dead by the time the
    // tram rolls. Allow one held contract early, one more every 5 rounds.
    int allowed = 1 + g.round_count() / 5;
    if ((int)p.claimed_contract_ids.size() >= allowed) return -1;

    // Deliveries only happen when the tram passes BOTH endpoints, and the
    // placement AI never detours off its assigned route — so an off-route
    // endpoint is undeliverable. Normal/Hard claim strictly on-route; Easy's
    // sloppy claiming (one off-route endpoint) is a deliberate weakness.
    int max_off_route = (diff == Difficulty::Easy) ? 1 : 0;
    std::array<bool, 128> on_route{};
    for (char b : p.route.stops) on_route[(int)(unsigned char)b] = true;

    char rn = fc->rush_building_now(g);
    char rx = fc->rush_building_next(g);
    auto claim_score = [&](const Contract& c) {
        int s = c.vp_value * 2;
        if (c.departs_in <= 1) s += 3;
        if (c.from_building == rn || c.to_building == rn ||
            c.from_building == rx || c.to_building == rx) s += 2;
        return s;
    };

    const auto& pool = fc->contract_pool();
    int best = -1, best_score = -1;
    for (int i = 0; i < (int)pool.size(); ++i) {
        const Contract& c = pool[i];
        int off = 0;
        if (!on_route[(int)(unsigned char)c.from_building]) ++off;
        if (!on_route[(int)(unsigned char)c.to_building])   ++off;
        if (off > max_off_route) continue;
        int s = claim_score(c);
        if (s > best_score) { best_score = s; best = i; }
    }
    return best;
}

}  // namespace linie2
