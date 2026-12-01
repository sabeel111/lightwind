#include "objects/shapes.h"
#include <cmath>
#include <initializer_list>

namespace lw {
namespace {

struct Builder {
    ShapeVertex *v;
    uint16_t *i;
    uint32_t vertices = 0, indices = 0;
    uint16_t add(float x, float y, float z, float nx, float ny, float nz) {
        v[vertices] = {{x, y, z, 1}, {nx, ny, nz, 0}};
        return static_cast<uint16_t>(vertices++);
    }
    void triangle(uint16_t a, uint16_t b, uint16_t c) {
        i[indices++] = a;
        i[indices++] = b;
        i[indices++] = c;
    }
};

void ball(Builder *b, int rings, int sides, float bump) {
    for (int r = 0; r <= rings; r++)
        for (int s = 0; s <= sides; s++) {
            const float a = 3.14159265f * static_cast<float>(r) / static_cast<float>(rings);
            const int wrapped = r == 0 || r == rings ? 0 : s % sides;
            const float t = 6.2831853f * static_cast<float>(wrapped) / static_cast<float>(sides);
            const float x = std::sin(a) * std::cos(t), y = std::cos(a),
                        z = std::sin(a) * std::sin(t);
            const float l = .5f * (1 - bump +
                                   bump * std::sin(x * 5.1f + 1) * std::sin(y * 4.3f + 2) *
                                       std::sin(z * 5.7f + .5f));
            b->add(x * l, y * l, z * l, x, y, z);
        }
    for (int r = 0; r < rings; r++)
        for (int s = 0; s < sides; s++) {
            const auto k = static_cast<uint16_t>(r * (sides + 1) + s);
            const auto down = static_cast<uint16_t>(k + sides + 1);
            b->triangle(k, static_cast<uint16_t>(k + 1), down);
            b->triangle(static_cast<uint16_t>(k + 1), static_cast<uint16_t>(down + 1), down);
        }
}

void box(Builder *b) {
    for (int axis = 0; axis < 3; axis++)
        for (const float side : {-1.0f, 1.0f}) {
            uint16_t corner[4];
            for (int k = 0; k < 4; k++) {
                float p[3], n[3] = {0, 0, 0};
                n[axis] = side;
                p[axis] = side * .5f;
                p[(axis + 1) % 3] = k & 1 ? .5f : -.5f;
                p[(axis + 2) % 3] = k & 2 ? .5f : -.5f;
                corner[k] = b->add(p[0], p[1], p[2], n[0], n[1], n[2]);
            }
            b->triangle(corner[0], corner[1], corner[2]);
            b->triangle(corner[1], corner[3], corner[2]);
        }
}

// Lies along x.
void log_shape(Builder *b, int sides) {
    for (int s = 0; s <= sides; s++) {
        const float t = 6.2831853f * static_cast<float>(s) / static_cast<float>(sides);
        for (const float x : {-.5f, .5f}) {
            b->add(x, std::cos(t) * .5f, std::sin(t) * .5f, 0, std::cos(t), std::sin(t));
            b->add(x, std::cos(t) * .5f, std::sin(t) * .5f, x * 2, 0, 0);
        }
    }
    for (int s = 0; s < sides; s++) {
        const auto k = static_cast<uint16_t>(s * 4), n = static_cast<uint16_t>(k + 4);
        b->triangle(k, n, static_cast<uint16_t>(k + 2));
        b->triangle(n, static_cast<uint16_t>(n + 2), static_cast<uint16_t>(k + 2));
        b->triangle(1, static_cast<uint16_t>(k + 1), static_cast<uint16_t>(n + 1));
        b->triangle(3, static_cast<uint16_t>(k + 3), static_cast<uint16_t>(n + 3));
    }
}

} // namespace

void shape_mesh(Shape s, bool far, ShapeVertex *v, uint32_t *vertices, uint16_t *i,
                uint32_t *indices) {
    Builder b{v, i};
    switch (s) {
    case Shape::rock:
        ball(&b, far ? 3 : 6, far ? 5 : 9, .22f);
        break;
    case Shape::box:
        box(&b);
        break;
    case Shape::log:
        log_shape(&b, far ? 4 : 8);
        break;
    case Shape::bush:
        ball(&b, far ? 3 : 7, far ? 5 : 11, .30f);
        break;
    }
    *vertices = b.vertices;
    *indices = b.indices;
}

} // namespace lw
