// Physical sky after Hillaire, "A Scalable and Production Ready Sky and Atmosphere
// Rendering Technique" (2020). Distances in kilometres, the Earth's centre as origin.
#pragma once
#include "common.slang"

static const float GROUND = 6360;
static const float TOP = 6460;
static const float3 RAYLEIGH = float3(5.802, 13.558, 33.1) * 1e-3;
static const float MIE_SCATTER = 3.996e-3;
static const float MIE_EXTINCT = 4.44e-3;
static const float3 OZONE = float3(0.650, 1.881, 0.085) * 1e-3;
static const float AERIAL_KM = 32;

struct Medium {
    float3 rayleigh;
    float mie;
    float3 extinction;
};

Medium medium_at(float h) {
    Medium m;
    h = max(h, 0);
    float mie = exp(-h / 1.2);
    m.rayleigh = RAYLEIGH * exp(-h / 8);
    m.mie = MIE_SCATTER * mie;
    m.extinction = m.rayleigh + MIE_EXTINCT * mie + OZONE * max(0, 1 - abs(h - 25) / 15);
    return m;
}

// Distance to a sphere around the origin, or -1.
float hit_sphere(float3 o, float3 d, float r) {
    float b = dot(o, d), c = dot(o, o) - r * r, q = b * b - c;
    if (q < 0)
        return -1;
    q = sqrt(q);
    return (-b - q > 0) ? -b - q : ((-b + q > 0) ? -b + q : -1);
}

float2 transmittance_uv(float r, float mu) {
    float H = sqrt(TOP * TOP - GROUND * GROUND), rho = sqrt(max(0, r * r - GROUND * GROUND));
    float d = max(0, -r * mu + sqrt(max(0, r * r * (mu * mu - 1) + TOP * TOP)));
    float lo = TOP - r, hi = rho + H;
    return float2((d - lo) / (hi - lo), rho / H);
}

float3 transmittance(float r, float mu) {
    return tex2d[push.frame.atmosphere.x].SampleLevel(CLAMP, transmittance_uv(r, mu), 0).rgb;
}

float3 sun_light(float3 p, float3 sun) {
    float r = length(p), mu = dot(p, sun) / r;
    float horizon = -sqrt(max(0, 1 - (GROUND / r) * (GROUND / r)));
    return transmittance(r, mu) * smoothstep(-0.0047, 0.0047, mu - horizon);
}

float3 multi_scatter(float r, float mu) {
    float2 uv = float2(mu * 0.5 + 0.5, (r - GROUND) / (TOP - GROUND));
    return tex2d[push.frame.atmosphere.y].SampleLevel(CLAMP, (uv * 31 + 0.5) / 32, 0).rgb;
}

float phase_rayleigh(float c) { return 3 / (16 * PI) * (1 + c * c); }

float phase_mie(float c) {
    const float g = 0.8;
    return 3 / (8 * PI) * (1 - g * g) * (1 + c * c) / ((2 + g * g) * pow(1 + g * g - 2 * g * c, 1.5));
}

float3 camera_km() { return float3(0, GROUND + max(push.frame.camera.y, 1) * 1e-3, 0); }

// Light scattered toward the eye along a ray, per unit of sunlight.
float4 scatter(float3 o, float3 d, float length_km, float3 sun, int steps) {
    float c = dot(d, sun), pr = phase_rayleigh(c), pm = phase_mie(c);
    float3 light = 0, through = 1;
    float before = 0;
    for (int i = 0; i < steps; i++) {
        float f = (i + 1.0) / steps;
        float t = length_km * f * f, dt = t - before;
        float3 p = o + d * (before + dt * 0.5);
        before = t;
        float r = length(p);
        Medium m = medium_at(r - GROUND);
        float3 s = sun_light(p, sun) * (m.rayleigh * pr + m.mie * pm) +
                   multi_scatter(r, dot(p, sun) / r) * (m.rayleigh + m.mie);
        float3 step = exp(-m.extinction * dt);
        light += through * (s - s * step) / max(m.extinction, 1e-7);
        through *= step;
    }
    return float4(light, dot(through, 1.0 / 3));
}

// The sky-view table spends half its rows near the horizon.
float2 sky_view_uv(float3 d) {
    float r = camera_km().y;
    float dip = acos(sqrt(max(0, r * r - GROUND * GROUND)) / r);
    float lat = asin(clamp(d.y, -1, 1)) + dip;
    float v = lat >= 0 ? 0.5 + 0.5 * sqrt(lat / (PI / 2 + dip)) : 0.5 - 0.5 * sqrt(-lat / (PI / 2 - dip));
    return float2(atan2(d.x, -d.z) / (2 * PI) + 0.5, clamp(v, 0.5 / 144, 1 - 0.5 / 144));
}

float3 sky_view_dir(float2 uv) {
    float r = camera_km().y;
    float dip = acos(sqrt(max(0, r * r - GROUND * GROUND)) / r);
    float s = uv.y * 2 - 1;
    float lat = (s >= 0 ? s * s * (PI / 2 + dip) : -s * s * (PI / 2 - dip)) - dip;
    float a = (uv.x - 0.5) * 2 * PI;
    return float3(sin(a) * cos(lat), sin(lat), -cos(a) * cos(lat));
}

float3 sky_color(float3 d) {
    // Wraps around horizontally, so use the repeating sampler.
    return tex2d[push.frame.atmosphere.z].SampleLevel(samplers[1], sky_view_uv(d), 0).rgb;
}

float4 aerial(float2 screen_uv, float metres) {
    float w = sqrt(saturate(metres * 1e-3 / AERIAL_KM));
    float4 a = tex3d[push.frame.atmosphere.w].SampleLevel(CLAMP, float3(screen_uv, w), 0);
    float fade = saturate(w * 32); // nothing yet at the eye
    return float4(a.rgb * fade, lerp(1, a.a, fade));
}

// Sunlight and skylight at the ground near the camera.
float3 sun_at(float height) { return sun_light(float3(0, GROUND + max(height, 1) * 1e-3, 0), push.frame.sun.xyz); }
