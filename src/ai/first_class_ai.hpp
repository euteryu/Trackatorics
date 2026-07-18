#pragma once
//
// First Class contract-claim heuristic, shared by GameScene's AI turns and
// the headless balance simulator so both exercise identical policy.
//
#include "ai/heuristic_ai.hpp"

namespace linie2 {

class Game;

// Best contract-pool index for player_idx to claim right now, or -1 for
// "claim nothing". Value = VP, plus urgency (offer on its last round before
// departing) and rush-hour endpoints (current or telegraphed next building).
// Difficulty widens how many off-route endpoints (detour risk) are accepted:
// Easy/Normal 1, Hard 2. Respects portfolio cap and LayingTrack state.
int pick_contract_claim(const Game& g, int player_idx, Difficulty diff);

}  // namespace linie2
