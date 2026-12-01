#pragma once
#include "game/game.h"
#include <cmath>

namespace lw {

// A place in the world: a 64 m cell and an offset within it. Equally precise everywhere.
using Position = LwPosition;
constexpr float cell_size = LW_CELL_SIZE;

inline Position position_moved(Position p, float x, float y, float z) {
    lw_move(&p, x, y, z);
    return p;
}

// From metres. Doubles are exact enough to about 4,000 km from the origin.
inline Position position_at(double x, double y, double z) {
    Position p;
    const double v[3] = {x, y, z};
    for (int i = 0; i < 3; i++) {
        const double c = std::floor(v[i] / static_cast<double>(cell_size));
        p.cell[i] = static_cast<int32_t>(c);
        p.local[i] = static_cast<float>(v[i] - c * static_cast<double>(cell_size));
    }
    return position_moved(p, 0, 0, 0); // rounding may have reached the next cell
}

// The vector from `a` to `b`. Good while they are within some hundreds of kilometres.
inline void position_between(const Position &a, const Position &b, float out[3]) {
    lw_between(&a, &b, out);
}

// Metres along one axis, seen from the corner of a cell.
inline float position_from(const Position &p, const int32_t cell[3], int axis) {
    return static_cast<float>(p.cell[axis] - cell[axis]) * cell_size + p.local[axis];
}

} // namespace lw
