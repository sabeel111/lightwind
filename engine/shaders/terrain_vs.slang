#include "light.slang"
struct Node { float4 rect; };  // corner x, corner z, size, distance at which it morphs away
struct Out {
    float4 position: SV_Position;
    float3 world: WORLD;
    nointerpolation float3 sky_up: UP;
    nointerpolation float3 sky_around: AROUND;
    float3 sunlight: SUN;
};
static const float QUADS = 32;

float surface(float2 xz, float lod) { return max(ground_at(xz, lod), water_at(xz, lod)); }

[shader("vertex")] Out main(uint id: SV_VertexID, uint instance: SV_VulkanInstanceID) {
    float4 n = ((Node *)push.data)[instance].rect;
    float2 grid = float2(id % 33, id / 33);
    float step = n.z / QUADS, lod = log2(max(step / (push.frame.world.x / push.frame.world.w), 1));
    float2 xz = n.xy + grid * step;
    // Slide odd vertices onto their even neighbours before the coarser level takes over.
    float d = length(float3(xz.x, surface(xz, lod), xz.y) - push.frame.camera.xyz);
    float morph = saturate((d / n.w - 0.79) / 0.18);
    xz -= frac(grid * 0.5) * 2 * step * morph;
    Out o;
    o.world = float3(xz.x, surface(xz, lod + morph), xz.y);
    o.position = to_clip(o.world);
    o.sky_up = light_above();
    o.sky_around = light_around();
    o.sunlight = sun_at(o.world.y);
    return o;
}
