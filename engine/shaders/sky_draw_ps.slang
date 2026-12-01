#include "sky.slang"
[shader("fragment")] float4 main(float2 uv: UV): SV_Target {
    float3 d = ray_through(uv), c = sky_color(d);
    float a = dot(d, push.frame.sun.xyz);
    if (hit_sphere(camera_km(), d, GROUND) < 0)
        c += transmittance(camera_km().y, d.y) * smoothstep(0.999985, 0.999992, a) * 60;
    return float4(c, 1);
}
