// How things are lit. Shared by everything that is drawn in the scene.
#pragma once
#include "sky.slang"

// The sky's light changes so slowly across a view that vertices carry it to pixels.
float3 light_above() {
    float3 sun = push.frame.sun.xyz;
    return sky_color(normalize(float3(sun.x * 0.15, 1, sun.z * 0.15)));
}

// Most skylight comes from the bright band above the horizon, not from overhead.
float3 light_around() {
    float3 sum = 0;
    for (int k = 0; k < 4; k++) {
        float2 d = k < 2 ? float2(k * 2 - 1, 0) : float2(0, k * 2 - 5);
        sum += sky_color(normalize(float3(d.x, 0.42, d.y))) * 0.25;
    }
    return sum;
}

// `light` is the sunlight that arrives, `sunlight` what would arrive without shadow, and
// `open` how much of the sky the place sees.
float3 shade(float3 albedo, float3 normal, float3 ground_normal, float3 light, float3 sunlight, float open, float3 above,
             float3 around) {
    float3 sun = push.frame.sun.xyz;
    float3 side = sky_color(normalize(float3(ground_normal.x, 0.45, ground_normal.z)));
    float3 sky_light = above * 0.35 + around * 0.45 + side * 0.20;
    // 1.7 stands in for light that bounces more than once. Tuned by eye, not derived.
    float3 ambient = 1.7 * PI * sky_light * lerp(0.6, 1, saturate(normal.y)) * open;
    // What the sky loses to valley walls comes back as light those walls reflect.
    float3 walls = (sunlight * (max(sun.y, 0) * 0.55 + 0.1) + ambient) * float3(0.20, 0.19, 0.12);
    float3 bounce = walls * (1 - open) + light * max(sun.y, 0) * float3(0.10, 0.10, 0.06) * (1 - normal.y);
    return albedo / PI * (light * saturate(dot(normal, sun)) + ambient + bounce);
}
