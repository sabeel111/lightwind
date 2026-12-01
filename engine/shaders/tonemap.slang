#include "common.slang"
// The ACES fit by Stephen Hill, then a little ordered noise against banding.
float3 aces(float3 c) {
    c = float3(dot(c, float3(0.59719, 0.35458, 0.04823)), dot(c, float3(0.07600, 0.90834, 0.01566)),
               dot(c, float3(0.02840, 0.13383, 0.83777)));
    c = (c * (c + 0.0245786) - 0.000090537) / (c * (0.983729 * c + 0.4329510) + 0.238081);
    return saturate(float3(dot(c, float3(1.60475, -0.53108, -0.07367)), dot(c, float3(-0.10208, 1.10813, -0.00605)),
                           dot(c, float3(-0.00327, -0.07276, 1.07602))));
}
[numthreads(8, 8, 1)] void main(uint3 id: SV_DispatchThreadID) {
    if (any(id.xy >= uint2(push.frame.screen.xy)))
        return;
    float3 c = tex2d[push.frame.lighting.y].Load(int3(id.xy, 0)).rgb * push.frame.forward.w;
    c = aces(c);
    c = select(c < 0.0031308, c * 12.92, 1.055 * pow(max(c, 1e-6), 1 / 2.4) - 0.055);
    c += (hash21(id.xy) - 0.5) / 255;
    rw2d[push.a.x][id.xy] = float4(c, 1);
}
