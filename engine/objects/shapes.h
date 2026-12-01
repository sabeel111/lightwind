#pragma once
#include "objects/objects.h"

namespace lw {

// The shapes objects have, about a metre across, scaled by their kind. Drawing and physics use
// the same ones, so that things touch where they seem to.
struct ShapeVertex {
    float p[4], n[4];
};

constexpr uint32_t shape_vertices = 256, shape_indices = 1024; // at most, for one shape

// Indices count from the shape's own first vertex. `far` is a simpler form.
void shape_mesh(Shape s, bool far, ShapeVertex *v, uint32_t *vertices, uint16_t *i,
                uint32_t *indices);

} // namespace lw
