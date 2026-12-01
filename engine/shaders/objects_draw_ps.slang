#include "light.slang"
[shader("fragment")] float4 main(float4 pos: SV_Position, float3 world: WORLD, float3 normal: NORMAL,
                                  nointerpolation float3 albedo: ALBEDO, nointerpolation float3 sky_up: UP,
                                  nointerpolation float3 sky_around: AROUND, nointerpolation float3 sunlight: SUN,
                                  nointerpolation float2 sky: OPEN): SV_Target {
    float3 n = normalize(normal);
    float grain = tex2d[push.frame.lighting.z].Sample(samplers[1], (world.xz + world.y) / 1.9).x;
    float3 c = shade(albedo * (0.6 + 0.8 * grain), n, n, sunlight * sky.y, sunlight, sky.x, sky_up, sky_around);
    float4 air = aerial(pos.xy / push.frame.screen.xy, length(world - push.frame.camera.xyz));
    return float4(c * air.a + air.rgb, 1);
}
