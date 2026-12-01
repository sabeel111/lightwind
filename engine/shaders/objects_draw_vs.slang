#include "objects.slang"
struct Out {
    float4 position: SV_Position;
    float3 world: WORLD;
    float3 normal: NORMAL;
    nointerpolation float3 albedo: ALBEDO;
    nointerpolation float3 sky_up: UP;
    nointerpolation float3 sky_around: AROUND;
    nointerpolation float3 sunlight: SUN;
    nointerpolation float2 sky: OPEN; // sky visibility, sun visibility
};
[shader("vertex")] Out main(uint id: SV_VulkanVertexID, uint instance: SV_VulkanInstanceID) {
    Tables *t = (Tables *)push.data;
    uint packed = t.instances[instance], i = packed & 31;
    Block *b = &t.blocks[packed >> 5];
    uint kind_scale = b.kind_scale[i];
    KindLook look = t.kinds[kind_scale & 0xffff];
    float4 q = unpack_rotation(b.rotation[i]);
    float3 v = t.vertices[id * 2].xyz, n = t.vertices[id * 2 + 1].xyz;
    float scale = (kind_scale >> 16) / 4096.0;
    float3 middle = object_place(b, i, t.camera_cell);
    Out o;
    o.world = middle + rotate(q, v * look.size.xyz * scale);
    o.normal = rotate(q, normalize(n / look.size.xyz));
    o.position = to_clip(o.world);
    float own = own_number(kind_scale), low = saturate(v.y + 0.75);
    o.albedo = lerp(look.colors[0].rgb, look.colors[1].rgb, own);
    if (packed == push.a.x)
        o.albedo = o.albedo * 1.6 + 0.12;
    float2 uv = world_uv(middle.xz);
    o.sky_up = light_above();
    o.sky_around = light_around();
    o.sunlight = sun_at(middle.y);
    o.sky = float2(tex2d[push.frame.terrain.w].SampleLevel(CLAMP, uv, 0).z * lerp(0.55, 1, low),
                   tex2d[push.frame.lighting.x].SampleLevel(CLAMP, uv, 0).x);
    return o;
}
