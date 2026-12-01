#pragma once
#include "light.slang"

// Mirrors Block in engine/objects/objects.h.
struct Block {
    float x[32], y[32], z[32], radius[32];
    uint rotation[32];
    uint kind_scale[32];
    uint alive, spare;
    int cell[2];
    uint next, first_slot;
    float low, high;
};

struct KindLook {
    float4 size;  // w: shape
    float4 colors[2]; // first w: radius
};

// Where everything is. Mirrors Tables in engine/plugins/objects.cpp.
struct Tables {
    Block *blocks;
    KindLook *kinds;
    uint *visible;   // blocks to look at
    uint *instances; // what to draw: block * 32 + slot, a region for each mesh
    uint *commands;  // indirect draws, five words each
    float4 *vertices;
    int4 camera_cell;
};

static const uint MESHES = 8; // four shapes, each in a near and a far form
static const uint REGION = 131072;

float3 object_place(Block *b, uint i, int4 camera_cell) {
    return float3((b.cell[0] - camera_cell.x) * 64.0 + b.x[i], b.y[i], (b.cell[1] - camera_cell.z) * 64.0 + b.z[i]);
}

// A number from 0 to 1 that stays with an object wherever it goes: it comes from its size.
float own_number(uint kind_scale) { return frac((kind_scale >> 16) * 0.61803399); }

float4 unpack_rotation(uint p) {
    uint big = p >> 30;
    float3 v = (float3(p >> 20 & 1023, p >> 10 & 1023, p & 1023) / 1023 - 0.5) * 1.41421356;
    float w = sqrt(max(0, 1 - dot(v, v)));
    return big == 0 ? float4(w, v) : big == 1 ? float4(v.x, w, v.yz) : big == 2 ? float4(v.xy, w, v.z) : float4(v, w);
}

float3 rotate(float4 q, float3 v) { return v + 2 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
