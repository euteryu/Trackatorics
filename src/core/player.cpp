#include "core/player.hpp"

namespace linie2 {

int find_in_hand(const std::vector<TileType>& hand, TileType t, bool anyRotation) {
    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (anyRotation) {
            if (hand[i].shape == t.shape) return static_cast<int>(i);
        } else {
            if (hand[i] == t) return static_cast<int>(i);
        }
    }
    return -1;
}

}  // namespace linie2
