#pragma once
//
// Light-weight POD types for First Class mode that need to live on Player.
// Pulled out of first_class_mode.hpp so player.hpp doesn't transitively pull
// <deque> / <unordered_map> from the full mode definition.
//

namespace linie2 {

struct Contract {
    int  id{-1};
    char from_building{0};
    char to_building{0};
    int  vp_value{0};
    // Departure-board timer while in the open pool: rounds left before this
    // unclaimed offer leaves and is replaced. Frozen/meaningless once claimed.
    int  departs_in{0};
    // Express window, stamped at claim time: deliver on or before this round
    // for the express bonus; later deliveries score base VP only. -1 = in pool.
    int  deadline_round{-1};
};

}  // namespace linie2
