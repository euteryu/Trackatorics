#include "core/tile.hpp"
#include "core/panic.hpp"

#include <stdexcept>

namespace linie2 {

namespace {

constexpr ShapeInfo kShapes[kShapeCount] = {
    {"Straight",                true,  {{{Dir::N, Dir::S}}}, 1, 21},
    {"Curve",                   true,  {{{Dir::N, Dir::E}}}, 1, 20},
    {"StraightLeftCurve",       true,  {{{Dir::N, Dir::S}, {Dir::S, Dir::W}}}, 2, 10},
    {"StraightRightCurve",      true,  {{{Dir::N, Dir::S}, {Dir::S, Dir::E}}}, 2, 10},
    {"DoubleCurveY",            true,  {{{Dir::N, Dir::W}, {Dir::N, Dir::E}}}, 2, 10},
    {"DiagonalCurve",           true,  {{{Dir::S, Dir::W}, {Dir::N, Dir::E}}}, 2, 6},
    {"Tree_JunctionTop",        false, {{{Dir::E, Dir::W}, {Dir::W, Dir::N}, {Dir::N, Dir::E}}}, 3, 6},
    {"Tree_JunctionRight",      false, {{{Dir::E, Dir::W}, {Dir::N, Dir::E}, {Dir::S, Dir::E}}}, 3, 6},
    {"Tree_Roundabout",         false, {{{Dir::W, Dir::N}, {Dir::N, Dir::E}, {Dir::E, Dir::S}, {Dir::S, Dir::W}}}, 4, 4},
    {"Tree_Crossroad",          false, {{{Dir::N, Dir::S}, {Dir::E, Dir::W}}}, 2, 4},
    {"Tree_StraightDiagonal1",  false, {{{Dir::N, Dir::S}, {Dir::S, Dir::W}, {Dir::N, Dir::E}}}, 3, 2},
    {"Tree_StraightDiagonal2",  false, {{{Dir::N, Dir::S}, {Dir::N, Dir::W}, {Dir::S, Dir::E}}}, 3, 2},
};

}  // namespace

const ShapeInfo& shape_info(Shape s) noexcept {
    return kShapes[static_cast<int>(s)];
}

Shape shape_from_name(std::string_view name) {
    for (int i = 0; i < kShapeCount; ++i) {
        if (kShapes[i].name == name) return static_cast<Shape>(i);
    }
    LINIE2_PANIC(std::invalid_argument,
                 (std::string{"unknown shape: "} + std::string{name}).c_str());
}

EffectiveConns effective_conns(TileType t) noexcept {
    const ShapeInfo& info = kShapes[static_cast<int>(t.shape)];
    EffectiveConns out;
    out.count = info.connCount;
    for (int i = 0; i < info.connCount; ++i) {
        out.conns[i] = rotate_conn(info.conns[i], t.rotation);
    }
    return out;
}

bool EffectiveConns::has_pair(Dir a, Dir b) const noexcept {
    for (int i = 0; i < count; ++i) {
        if (conns[i] == Conn{a, b}) return true;
    }
    return false;
}

bool EffectiveConns::has(Dir d) const noexcept {
    for (int i = 0; i < count; ++i) {
        if (conns[i].a == d || conns[i].b == d) return true;
    }
    return false;
}

PortMask effective_ports(TileType t) noexcept {
    PortMask m;
    auto ec = effective_conns(t);
    for (int i = 0; i < ec.count; ++i) {
        m.set(ec.conns[i].a);
        m.set(ec.conns[i].b);
    }
    return m;
}

bool has_parallel_straight(TileType t, Dir building_relative_dir) noexcept {
    auto ec = effective_conns(t);
    // Building to N or S => need E-W straight; building to E or W => need N-S straight.
    if (building_relative_dir == Dir::N || building_relative_dir == Dir::S) {
        return ec.has_pair(Dir::E, Dir::W);
    } else {
        return ec.has_pair(Dir::N, Dir::S);
    }
}

}  // namespace linie2
