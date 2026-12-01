#include "sky.slang"

struct Surface {
    float3 albedo, normal;
};

// Mirrors MaterialLayer in engine/world/recipe.h. Games define the layers.
struct Layer { float4 low, high, wet, height, slope, river; };

float ramp(float2 edge, float x) {
    float t = saturate((x - edge.x) / (edge.y - edge.x));
    return t * t * (3 - 2 * t);
}

// Two fractal sums and the slope of the first. One tile spans `metres`.
float4 noise(float2 p, float metres) {
    return tex2d[push.frame.lighting.z].Sample(samplers[1], p / metres);
}

Surface ground(float3 p, float dist, float4 m, float3 n) {
    float mid = saturate(1 - dist / 1500);
    float4 huge = noise(p.xz, 1830), big = noise(p.xz.yx + 91, 313), mean = noise(p.xz, 47);
    float4 fine = lerp(0.5, noise(p.xz.yx, 5.3), saturate(1 - dist / 300));
    float4 micro = lerp(0.5, noise(p.xz + 3.7, 1.27), saturate(1 - dist / 45));
    float4 face = noise(float2((p.x - p.z) * 0.7, p.y * 1.6), 61);
    // Beds of rock run level across a cliff, bent a little.
    float strata = noise(float2(p.y * 2.6 + huge.x * 90, (p.x + p.z) * 0.10), 130).y;
    float kinds[6] = { big.x, big.y, mean.y, strata, saturate(fine.y * 0.6 + micro.y * 0.7 - 0.2), face.x };
    float slope = 1 - n.y, wet = m.y + (huge.y - 0.5) * 0.35;
    float detail = micro.x * 0.3 + fine.x * 0.35 + mean.x * 0.35;
    float wide = huge.x * 0.7 + big.x * 0.3 - 0.5, close = mean.x * 0.6 + strata * 0.4 - 0.5;

    Surface s;
    s.albedo = 0;
    float bumps = 0.5;
    Layer *layers = (Layer *)push.more;
    for (uint i = 0; i < push.a.x; i++) {
        Layer l = layers[i];
        float cover = l.low.w * ramp(l.wet.xy, wet + (big.y * 0.5 + mean.x * 0.5 - 0.5) * l.wet.z) *
                      ramp(l.height.xy, p.y + wide * l.height.z) * ramp(l.slope.xy, slope + close * l.slope.z) *
                      ramp(l.river.xy, m.w + (mean.x - 0.5) * l.river.z);
        float3 c = lerp(l.low.rgb, l.high.rgb, smoothstep(0.3, 0.7, kinds[uint(l.high.w)]));
        c *= 1 + l.height.w * (lerp(0.5, detail, 0.4 + 0.6 * mid) - 0.5) * 2;
        s.albedo = lerp(s.albedo, c, cover);
        bumps = lerp(bumps, l.wet.w, cover);
    }
    // Bumps fade before they would shimmer.
    float2 bump = (mean.zw - 0.5) * (0.45 + bumps * 1.1) + (fine.zw - 0.5) * (0.6 + bumps * 0.5) +
                  (micro.zw - 0.5) * 0.7 + (big.wz - 0.5) * (0.25 + bumps * 0.9);
    float2 rocky = (face.zw - 0.5) * saturate(bumps * 1.2 - 0.2) * 1.5;
    s.normal = normalize(n - float3(bump.x + rocky.x, rocky.y, bump.y - rocky.x));
    return s;
}

// Slopes of drifting noise at three sizes. Mips turn far waves into smooth water.
float3 waves(float2 p, float t, float depth) {
    float2 a = noise(p + float2(t * 0.9, t * 0.5), 23).zw - 0.5;
    float2 b = noise(p.yx + float2(-t * 0.6, t * 0.8), 9.7).wz - 0.5;
    float2 c = noise(p + float2(t * 1.6, -t * 1.1), 71).zw - 0.5;
    float2 s = (a * 0.20 + b * 0.16 + c * 0.34) * lerp(0.35, 1.0, saturate(depth / 8));
    return normalize(float3(s.x, 1, s.y));
}

[shader("fragment")] float4 main(float4 pos: SV_Position, float3 world: WORLD): SV_Target {
    Frame *f = push.frame;
    float3 to_eye = f.camera.xyz - world;
    float dist = length(to_eye);
    float3 v = to_eye / dist, sun = f.sun.xyz;
    float2 uv = world_uv(world.xz);
    float inside = step(max(abs(uv.x - 0.5), abs(uv.y - 0.5)), 0.5);
    float4 m = tex2d[f.terrain.w].Sample(CLAMP, uv);
    float2 nm = tex2d[f.terrain.z].Sample(CLAMP, uv).xy;
    float3 n = float3(nm.x, sqrt(max(0.01, 1 - dot(nm, nm))), nm.y);
    float ground_y = ground_at(world.xz, 0), water_y = water_at(world.xz, 0);
    float depth = water_y - ground_y - (noise(world.xz, 9).y - 0.5) * 0.5 * saturate(4 - abs(water_y - ground_y));
    float lit = tex2d[f.lighting.x].SampleLevel(CLAMP, uv, 0).x;
    float3 light = sun_at(world.y) * lit;
    float3 sky_up = sky_color(normalize(float3(sun.x * 0.15, 1, sun.z * 0.15)));
    float3 sky_side = sky_color(normalize(float3(n.x, 0.35, n.z) + float3(0, 0.1, 0)));

    float3 p = float3(world.x, ground_y, world.z);
    Surface s = ground(p, dist, m, n);
    s.albedo *= lerp(0.45, 1, smoothstep(-0.1, 0.9, -depth)); // wet ground is darker
    // Most skylight comes from the bright band above the horizon, not from overhead.
    float3 around = 0;
    for (int k = 0; k < 4; k++) {
        float2 d = k < 2 ? float2(k * 2 - 1, 0) : float2(0, k * 2 - 5);
        around += sky_color(normalize(float3(d.x, 0.42, d.y))) * 0.25;
    }
    float3 sky_light = sky_up * 0.35 + around * 0.45 + sky_side * 0.20;
    // 1.7 stands in for light that bounces more than once. Tuned by eye, not derived.
    float3 ambient = 1.7 * PI * sky_light * lerp(0.6, 1, saturate(s.normal.y)) * m.z;
    // What the sky loses to valley walls comes back as light those walls reflect.
    float3 walls = (sun_at(world.y) * (max(sun.y, 0) * 0.55 + 0.1) + ambient) * float3(0.20, 0.19, 0.12);
    float3 bounce = walls * (1 - m.z) + light * max(sun.y, 0) * float3(0.10, 0.10, 0.06) * (1 - s.normal.y);
    float3 c = s.albedo / PI * (light * saturate(dot(s.normal, sun)) + ambient + bounce);

    float cover = smoothstep(0.0, 0.10, depth) * inside;
    if (inside < 0.5 && f.screen.w > 0) { cover = 1; depth = 60; }
    if (cover > 0) {
        float3 w = waves(world.xz, f.camera.w, depth);
        float cosv = saturate(dot(w, v));
        float fresnel = 0.02 + 0.98 * pow(1 - cosv, 5);
        float3 r = reflect(-v, w);
        r.y = abs(r.y);
        float path = depth / max(cosv * 0.7 + 0.3, 0.2);
        float3 absorb = exp(-float3(0.46, 0.13, 0.095) * path);
        float3 deep = (light * max(sun.y, 0) + PI * sky_up) * float3(0.0035, 0.0115, 0.0135);
        float3 under = c * absorb + deep * (1 - absorb);
        // Nearby land blocks part of the low sky a river would reflect.
        float3 mirror = sky_color(r) * lerp(1, m.z, saturate(1.4 - r.y * 2));
        float3 h = normalize(v + sun);
        float a = 0.004 + 0.00006 * min(dist, 1200);
        float nh = saturate(dot(w, h)), dd = nh * nh * (a - 1) + 1;
        float3 glint = light * min(a / (PI * dd * dd), 900) * fresnel * 0.22 * saturate(dot(w, sun));
        c = lerp(c, under * (1 - fresnel) + mirror * fresnel + glint, cover);
    }
    float4 air = aerial(pos.xy / f.screen.xy, dist);
    return float4(c * air.a + air.rgb, 1);
}
