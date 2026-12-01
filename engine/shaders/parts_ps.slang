#include "light.slang"
[shader("fragment")] float4 main(float4 pos: SV_Position, float3 world: WORLD, float3 normal: NORMAL,
                                  nointerpolation float3 albedo: ALBEDO, nointerpolation float glow: GLOW,
                                  nointerpolation float3 sky_up: UP, nointerpolation float3 sky_around: AROUND,
                                  nointerpolation float3 sunlight: SUN, nointerpolation float2 sky: OPEN): SV_Target {
    float3 n = normalize(normal), v = normalize(push.frame.camera.xyz - world), sun = push.frame.sun.xyz;
    float3 c = shade(albedo, n, n, sunlight * sky.y, sunlight, sky.x, sky_up, sky_around) + albedo * glow;
    // A soft sheen, like painted metal.
    c += sunlight * sky.y * pow(saturate(dot(n, normalize(v + sun))), 40) * 0.12;
    c += sky_color(reflect(-v, n)) * (0.03 + 0.25 * pow(1 - saturate(dot(n, v)), 5)) * sky.x;
    float4 air = aerial(pos.xy / push.frame.screen.xy, length(world - push.frame.camera.xyz));
    return float4(c * air.a + air.rgb, 1);
}
