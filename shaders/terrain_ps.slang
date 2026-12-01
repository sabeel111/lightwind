#include "sky.slang"

struct Surface {
    float3 albedo, normal;
    float shine;
};

// Two fractal sums and the slope of the first. One tile spans `metres`.
float4 noise(float2 p, float metres) {
    return tex2d[push.frame.lighting.z].Sample(samplers[1], p / metres);
}

Surface ground(float3 p, float dist, float4 m, float3 n) {
    float near = saturate(1 - dist / 120), mid = saturate(1 - dist / 1500);
    float4 huge = noise(p.xz, 1830), big = noise(p.xz.yx + 91, 313), mean = noise(p.xz, 47);
    float4 fine = lerp(0.5, noise(p.xz.yx, 5.3), saturate(1 - dist / 300));
    float4 micro = lerp(0.5, noise(p.xz + 3.7, 1.27), saturate(1 - dist / 45));
    float4 face = noise(float2((p.x - p.z) * 0.7, p.y * 1.6), 61);
    float broad = huge.x, patch = big.x, grain = mean.x;
    // Beds of rock run level across a cliff, bent a little.
    float strata = noise(float2(p.y * 2.6 + broad * 90, (p.x + p.z) * 0.10), 130).y;
    float slope = 1 - n.y;
    float bare = smoothstep(0.23, 0.37, slope + (grain - 0.5) * 0.22 + (strata - 0.5) * 0.14);

    // Bumps fade before they would shimmer.
    float2 bump = (mean.zw - 0.5) * (0.45 + bare * 1.1) + (fine.zw - 0.5) * (0.6 + bare * 0.5) + (micro.zw - 0.5) * 0.7 +
                  (big.wz - 0.5) * (0.25 + bare * 0.9);
    float2 rocky = (face.zw - 0.5) * bare * 1.5;
    n = normalize(n - float3(bump.x + rocky.x, rocky.y, bump.y - rocky.x));

    float3 meadow = lerp(float3(0.080, 0.128, 0.026), float3(0.150, 0.165, 0.042), smoothstep(0.35, 0.7, patch));
    float3 lush = lerp(float3(0.040, 0.092, 0.017), float3(0.078, 0.130, 0.026), big.y);
    float3 woods = lerp(float3(0.013, 0.036, 0.010), float3(0.042, 0.074, 0.018), smoothstep(0.3, 0.7, mean.y));
    float3 dry = lerp(float3(0.215, 0.185, 0.085), float3(0.135, 0.140, 0.052), smoothstep(0.35, 0.65, patch));
    float3 rock = lerp(float3(0.125, 0.117, 0.108), float3(0.300, 0.275, 0.245), strata) * (0.50 + face.x);
    float3 scree = float3(0.200, 0.185, 0.165) * (0.55 + 0.9 * grain);
    float3 sand = float3(0.40, 0.335, 0.23) * (0.8 + 0.4 * fine.x);
    float3 gravel = lerp(float3(0.10, 0.092, 0.082), float3(0.29, 0.27, 0.24), saturate(fine.y * 1.2 + micro.y * 1.4 - 0.9));
    float3 snow = float3(0.80, 0.83, 0.88);

    float h = p.y + (broad - 0.5) * 220 + (patch - 0.5) * 90;
    float wet = m.y + (huge.y - 0.5) * 0.35;
    float3 c = lerp(dry, meadow, smoothstep(0.30, 0.46, wet + (patch - 0.5) * 0.3));
    c = lerp(c, lush, smoothstep(0.50, 0.75, wet + (big.y - 0.5) * 0.3));
    c = lerp(c, dry * float3(0.72, 0.78, 0.7), smoothstep(380, 640, h) * 0.8);
    c *= 0.55 + 0.90 * lerp(0.5, micro.x * 0.3 + fine.x * 0.35 + grain * 0.35, 0.4 + 0.6 * mid);
    float tree = smoothstep(0.46, 0.58, wet * 0.55 + broad * 0.22 + grain * 0.24) * smoothstep(560, 380, h) *
                 smoothstep(0.40, 0.26, slope) * smoothstep(0.9, 0.5, m.w) * smoothstep(4, 14, p.y);
    c = lerp(c, woods, tree);
    c = lerp(c, scree, smoothstep(0.15, 0.27, slope + (patch - 0.5) * 0.2) * smoothstep(220, 520, h));
    c = lerp(c, rock, bare);
    c = lerp(c, snow, smoothstep(690, 860, h) * smoothstep(0.42, 0.22, slope + (grain - 0.5) * 0.15));
    c = lerp(c, sand, smoothstep(6, 2, p.y + (patch - 0.5) * 5) * (1 - bare));
    float shore = smoothstep(0.80, 0.95, m.w + (grain - 0.5) * 0.2);
    c = lerp(c, gravel, shore * (1 - bare * 0.5));

    Surface s;
    s.albedo = c;
    s.normal = n;
    s.shine = 0;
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
    if (inside < 0.5) { cover = 1; depth = 60; }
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
