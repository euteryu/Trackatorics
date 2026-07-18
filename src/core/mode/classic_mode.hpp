#pragma once
#include "core/mode/game_mode.hpp"

namespace linie2 {

// Classic = original Linie-1 ruleset. No coins, no auctions, no contracts.
// Race to complete your route and finish first.
class ClassicMode final : public IGameMode {
public:
    GameMode id() const override;
    const char* name() const override { return "Classic"; }

    int  starting_coins() const override { return 0; }
    int  free_draws_per_turn() const override { return 2; }
    bool wants_market() const override { return false; }
    bool coins_visible() const override { return false; }
    SidebarKind sidebar_kind() const override { return SidebarKind::Shortcuts; }
};

}  // namespace linie2
