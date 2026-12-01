#include "sky.slang"
[numthreads(8, 8, 1)] void main(uint3 id: SV_DispatchThreadID) {
    float2 uv = (id.xy + 0.5) / float2(256, 64);
    float H = sqrt(TOP * TOP - GROUND * GROUND), rho = H * uv.y;
    float r = sqrt(rho * rho + GROUND * GROUND);
    float lo = TOP - r, d = lo + uv.x * (rho + H - lo);
    float mu = d == 0 ? 1 : clamp((H * H - rho * rho - d * d) / (2 * r * d), -1, 1);
    float3 depth = 0;
    for (int i = 0; i < 40; i++) {
        float t = d * (i + 0.5) / 40;
        depth += medium_at(sqrt(r * r + t * t + 2 * r * mu * t) - GROUND).extinction * d / 40;
    }
    rw2d[push.a.x][id.xy] = float4(exp(-depth), 1);
}
