#include "core/mode/game_mode.hpp"

#include "core/game.hpp"
#include "core/mode/classic_mode.hpp"
#include "core/mode/economy_mode.hpp"
#include "core/mode/first_class_mode.hpp"

namespace linie2 {

std::unique_ptr<IGameMode> make_game_mode(GameMode id) {
    switch (id) {
        case GameMode::Economy:    return std::make_unique<EconomyMode>();
        case GameMode::FirstClass: return std::make_unique<FirstClassMode>();
        case GameMode::Business:   // not yet implemented — fall through to Classic
        case GameMode::Classic:
        default:                   return std::make_unique<ClassicMode>();
    }
}

}  // namespace linie2
