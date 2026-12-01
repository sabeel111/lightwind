#include "sky.slang"
[numthreads(4, 4, 4)] void main(uint3 id: SV_DispatchThreadID) {
    float3 d = ray_through((id.xy + 0.5) / 32.0), o = camera_km();
    float w = (id.z + 0.5) / 32, t = w * w * AERIAL_KM;
    rw3d[push.a.x][id] = scatter(o, d, t, push.frame.sun.xyz, 10);
}
