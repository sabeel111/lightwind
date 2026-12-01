#include "sky.slang"
[numthreads(8, 8, 1)] void main(uint3 id: SV_DispatchThreadID) {
    float3 d = sky_view_dir((id.xy + 0.5) / float2(256, 144)), o = camera_km();
    float ground = hit_sphere(o, d, GROUND), top = hit_sphere(o, d, TOP);
    rw2d[push.a.x][id.xy] = scatter(o, d, ground > 0 ? ground : top, push.frame.sun.xyz, 32);
}
