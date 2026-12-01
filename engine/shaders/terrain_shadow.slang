#include "common.slang"
// How much of the sun each place sees, marched over the heightfield toward it.
[numthreads(8, 8, 1)] void main(uint3 id: SV_DispatchThreadID) {
    uint2 px = uint2(id.x, id.y + push.a.y);
    float texel = push.frame.world.x / 2048;
    float2 xz = (px + 0.5) * texel - push.frame.world.x * 0.5 - push.frame.origin.xy;
    float3 sun = push.frame.sun.xyz;
    float flat = max(length(sun.xz), 1e-3), rise = sun.y / flat;
    float2 dir = sun.xz / flat;
    float ground = max(ground_at(xz, 1), water_at(xz, 1)) + 1;
    float seen = 1, t = texel;
    for (int i = 0; i < 72 && seen > 0 && t < 9000; i++) {
        float over = ground + t * rise - ground_at(xz + dir * t, clamp(log2(t * 0.012), 0, 4));
        seen = min(seen, saturate(0.5 + over / (t * 0.012 + 2)));
        t += max(texel, max(t * 0.045, over * 0.35));
    }
    rw2d[push.a.x][px] = float4(seen * smoothstep(-0.03, 0.01, sun.y), 0, 0, 1);
}
