#include "sky.slang"
[numthreads(8, 8, 1)] void main(uint3 id: SV_DispatchThreadID) {
    float2 uv = id.xy / 31.0;
    float mu = uv.x * 2 - 1;
    float3 sun = float3(sqrt(max(0, 1 - mu * mu)), mu, 0);
    float3 o = float3(0, clamp(GROUND + uv.y * (TOP - GROUND), GROUND + 0.01, TOP - 0.01), 0);
    float3 second = 0, factor = 0;
    for (int k = 0; k < 64; k++) {
        float y = 1 - 2 * (k + 0.5) / 64, a = k * 2.399963, s = sqrt(1 - y * y);
        float3 d = float3(cos(a) * s, y, sin(a) * s);
        float ground = hit_sphere(o, d, GROUND), end = ground > 0 ? ground : hit_sphere(o, d, TOP);
        float3 through = 1;
        for (int i = 0; i < 20; i++) {
            float dt = end / 20;
            float3 p = o + d * ((i + 0.5) * dt);
            Medium m = medium_at(length(p) - GROUND);
            float3 scat = m.rayleigh + m.mie, step = exp(-m.extinction * dt);
            float3 w = through * (1 - step) / max(m.extinction, 1e-7);
            second += w * scat * sun_light(p, sun) / (4 * PI) / 64;
            factor += w * scat / 64;
            through *= step;
        }
        if (ground > 0) {
            float3 p = o + d * ground;
            second += through * sun_light(p * 1.00001, sun) * saturate(dot(normalize(p), sun)) * 0.3 / PI / 64;
        }
    }
    rw2d[push.a.x][id.xy] = float4(second / (1 - factor), 1);
}
