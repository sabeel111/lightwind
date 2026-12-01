// Shared by every shader. Frame mirrors FrameData in src/engine/engine.h.
#pragma once

struct Frame {
    float4 view_proj[4];
    float4 origin, camera, right, up, forward, sun, world, screen;
    uint4 atmosphere, terrain, lighting;
};

struct Push {
    Frame *frame;
    uint64_t data, more; // a plugin's own buffers
    uint64_t unused;
    uint4 a;
    uint4 b;
};
[[vk::push_constant]] Push push;

[[vk::binding(0, 0)]] Texture2D<float4> tex2d[];
[[vk::binding(0, 0)]] Texture3D<float4> tex3d[];
[[vk::binding(1, 0)]] RWTexture2D<float4> rw2d[];
[[vk::binding(1, 0)]] RWTexture3D<float4> rw3d[];
[[vk::binding(2, 0)]] SamplerState samplers[2];
#define CLAMP samplers[0]

static const float PI = 3.14159265;

float4 to_clip(float3 p) {
    float4 h = float4(p, 1);
    return float4(dot(push.frame.view_proj[0], h), dot(push.frame.view_proj[1], h),
                  dot(push.frame.view_proj[2], float4(0, 0, 0, 1)), dot(push.frame.view_proj[3], h));
}

float3 ray_through(float2 uv) {
    float2 n = uv * 2 - 1;
    Frame *f = push.frame;
    return normalize(f.forward.xyz + f.right.xyz * (n.x * f.right.w) - f.up.xyz * (n.y * f.up.w));
}

// Positions are measured from the corner of the camera's cell, so that they stay small.
float2 from_centre(float2 xz) { return xz + push.frame.origin.xy; }

float2 world_uv(float2 xz) { return from_centre(xz) / push.frame.world.x + 0.5; }

float unpack_height(float v) { return push.frame.world.y + v * push.frame.world.z; }

float ground_at(float2 xz, float lod) {
    return unpack_height(tex2d[push.frame.terrain.x].SampleLevel(CLAMP, world_uv(xz), lod).x);
}

float water_at(float2 xz, float lod) {
    return unpack_height(tex2d[push.frame.terrain.y].SampleLevel(CLAMP, world_uv(xz), lod).x);
}

float hash21(float2 p) {
    float3 q = frac(p.xyx * float3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return frac((q.x + q.y) * q.z);
}

// Value noise in [0, 1].
float vnoise(float2 p) {
    float2 i = floor(p), f = p - i;
    f = f * f * (3 - 2 * f);
    return lerp(lerp(hash21(i), hash21(i + float2(1, 0)), f.x),
                lerp(hash21(i + float2(0, 1)), hash21(i + float2(1, 1)), f.x), f.y);
}

float fbm(float2 p, int octaves) {
    float sum = 0, amp = 0.5;
    for (int i = 0; i < octaves; i++) {
        sum += amp * vnoise(p);
        p = float2(p.x * 1.6 - p.y * 1.2, p.x * 1.2 + p.y * 1.6) + 11.3;
        amp *= 0.5;
    }
    return sum;
}
