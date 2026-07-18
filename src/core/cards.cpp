#include "core/cards.hpp"

namespace linie2 {

const std::vector<RouteVariantSet>& default_route_variants() {
    static const std::vector<RouteVariantSet> sets = []{
        std::vector<RouteVariantSet> v(6);
        // Variant 1
        v[0].routes_2to4[1] = {'A','F'}; v[0].routes_2to4[2] = {'G','L'};
        v[0].routes_2to4[3] = {'C','F'}; v[0].routes_2to4[4] = {'D','F'};
        v[0].routes_2to4[5] = {'A','L'}; v[0].routes_2to4[6] = {'C','E'};
        v[0].routes_5to6[1] = {'A','C','L'}; v[0].routes_5to6[2] = {'C','G','K'};
        v[0].routes_5to6[3] = {'D','H','I'}; v[0].routes_5to6[4] = {'C','E','M'};
        v[0].routes_5to6[5] = {'A','B','M'}; v[0].routes_5to6[6] = {'E','I','K'};
        // Variant 2
        v[1].routes_2to4[1] = {'F','K'}; v[1].routes_2to4[2] = {'F','H'};
        v[1].routes_2to4[3] = {'A','C'}; v[1].routes_2to4[4] = {'D','K'};
        v[1].routes_2to4[5] = {'D','G'}; v[1].routes_2to4[6] = {'E','H'};
        v[1].routes_5to6[1] = {'B','G','L'}; v[1].routes_5to6[2] = {'B','L','M'};
        v[1].routes_5to6[3] = {'C','I','M'}; v[1].routes_5to6[4] = {'A','D','M'};
        v[1].routes_5to6[5] = {'A','G','K'}; v[1].routes_5to6[6] = {'B','F','M'};
        // Variant 3
        v[2].routes_2to4[1] = {'C','M'}; v[2].routes_2to4[2] = {'F','L'};
        v[2].routes_2to4[3] = {'H','K'}; v[2].routes_2to4[4] = {'E','K'};
        v[2].routes_2to4[5] = {'D','I'}; v[2].routes_2to4[6] = {'B','L'};
        v[2].routes_5to6[1] = {'C','G','M'}; v[2].routes_5to6[2] = {'G','H','L'};
        v[2].routes_5to6[3] = {'C','D','M'}; v[2].routes_5to6[4] = {'A','E','I'};
        v[2].routes_5to6[5] = {'D','F','I'}; v[2].routes_5to6[6] = {'E','K','L'};
        // Variant 4
        v[3].routes_2to4[1] = {'B','I'}; v[3].routes_2to4[2] = {'B','M'};
        v[3].routes_2to4[3] = {'D','M'}; v[3].routes_2to4[4] = {'E','I'};
        v[3].routes_2to4[5] = {'B','H'}; v[3].routes_2to4[6] = {'F','I'};
        v[3].routes_5to6[1] = {'C','D','I'}; v[3].routes_5to6[2] = {'E','G','I'};
        v[3].routes_5to6[3] = {'D','H','K'}; v[3].routes_5to6[4] = {'H','K','L'};
        v[3].routes_5to6[5] = {'A','E','L'}; v[3].routes_5to6[6] = {'A','B','L'};
        // Variant 5
        v[4].routes_2to4[1] = {'B','D'}; v[4].routes_2to4[2] = {'B','E'};
        v[4].routes_2to4[3] = {'B','G'}; v[4].routes_2to4[4] = {'H','L'};
        v[4].routes_2to4[5] = {'A','M'}; v[4].routes_2to4[6] = {'A','D'};
        v[4].routes_5to6[1] = {'F','I','K'}; v[4].routes_5to6[2] = {'F','H','K'};
        v[4].routes_5to6[3] = {'G','M','L'}; v[4].routes_5to6[4] = {'E','F','K'};
        v[4].routes_5to6[5] = {'E','H','K'}; v[4].routes_5to6[6] = {'B','F','I'};
        // Variant 6
        v[5].routes_2to4[1] = {'C','I'}; v[5].routes_2to4[2] = {'G','K'};
        v[5].routes_2to4[3] = {'E','G'}; v[5].routes_2to4[4] = {'C','H'};
        v[5].routes_2to4[5] = {'H','M'}; v[5].routes_2to4[6] = {'A','G'};
        v[5].routes_5to6[1] = {'F','H','K'}; v[5].routes_5to6[2] = {'C','F','I'};
        v[5].routes_5to6[3] = {'B','H','L'}; v[5].routes_5to6[4] = {'D','I','M'};
        v[5].routes_5to6[5] = {'A','L','M'}; v[5].routes_5to6[6] = {'B','F','I'};
        return v;
    }();
    return sets;
}

}  // namespace linie2
