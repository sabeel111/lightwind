#include "light.slang"
// Mirrors Part in engine/plugins/parts.cpp.
struct Part {
    float4 place; // from the corner of the camera's cell; w: glow
    float4 rotation, size, color;
};
struct Out {
    float4 position: SV_Position;
    float3 world: WORLD;
    float3 normal: NORMAL;
    nointerpolation float3 albedo: ALBEDO;
    nointerpolation float glow: GLOW;
    nointerpolation float3 sky_up: UP;
    nointerpolation float3 sky_around: AROUND;
    nointerpolation float3 sunlight: SUN;
    nointerpolation float2 sky: OPEN; // sky visibility, sun visibility
};
float3 turned(float4 q, float3 v) { return v + 2 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
[shader("vertex")] Out main(uint id: SV_VulkanVertexID, uint instance: SV_VulkanInstanceID) {
    Part part = ((Part *)push.data)[instance];
    float4 *vertices = (float4 *)push.more;
    Out o;
    o.world = part.place.xyz + turned(part.rotation, vertices[id * 2].xyz * part.size.xyz);
    o.normal = turned(part.rotation, normalize(vertices[id * 2 + 1].xyz / part.size.xyz));
    o.position = to_clip(o.world);
    o.albedo = part.color.rgb;
    o.glow = part.place.w;
    float2 uv = world_uv(part.place.xz);
    o.sky_up = light_above();
    o.sky_around = light_around();
    o.sunlight = sun_at(part.place.y);
    o.sky = float2(tex2d[push.frame.terrain.w].SampleLevel(CLAMP, uv, 0).z, tex2d[push.frame.lighting.x].SampleLevel(CLAMP, uv, 0).x);
    return o;
}
