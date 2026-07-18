#pragma once
#include <array>
#include <string>
#include <vector>

namespace linie2 {

struct LineCard {
    int line{0};  // 1..6
};

struct RouteCard {
    std::vector<char> stops;  // ordered building IDs ('A'..'M', no 'J')
};

// Provide all default route variants from the 1995 ruleset.
// Each variant has 6 routes (one per line). Players are dealt one route each.
struct RouteVariantSet {
    // 1-4 player routes (2 stops); 5-6 player routes (3 stops). Indexed by line.
    std::array<std::vector<char>, 7> routes_2to4{};  // index 1..6 used
    std::array<std::vector<char>, 7> routes_5to6{};
};

const std::vector<RouteVariantSet>& default_route_variants();

}  // namespace linie2
