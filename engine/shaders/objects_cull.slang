#include "objects.slang"
// One group for each block. Keeps what is alive, on screen and large enough to see.
[numthreads(32, 1, 1)] void main(uint3 id: SV_DispatchThreadID, uint3 group: SV_GroupID) {
    Tables *t = (Tables *)push.data;
    uint block = t.visible[group.x], i = id.x & 31;
    Block *b = &t.blocks[block];
    if ((b.alive >> i & 1) == 0)
        return;
    Frame *f = push.frame;
    float3 p = object_place(b, i, t.camera_cell);
    float r = b.radius[i];
    float3 d = p - f.camera.xyz;
    float depth = dot(d, f.forward.xyz), side = dot(d, f.right.xyz), up = dot(d, f.up.xyz);
    float wx = sqrt(1 + f.right.w * f.right.w), wy = sqrt(1 + f.up.w * f.up.w);
    if (depth < -r || abs(side) > depth * f.right.w + r * wx || abs(up) > depth * f.up.w + r * wy)
        return;
    float distance = length(d), pixels = r / max(distance, 0.01) / f.up.w * f.screen.y;
    // Small ones leave one by one, each at its own size, rather than all at a line.
    float own = own_number(b.kind_scale[i]);
    if (pixels < 1.5 + own * 1.5)
        return;
    uint shape = uint(t.kinds[b.kind_scale[i] & 0xffff].size.w);
    uint mesh = shape * 2 + (pixels < 22 ? 1 : 0), at;
    InterlockedAdd(t.commands[mesh * 5 + 1], 1, at);
    if (at < REGION)
        t.instances[mesh * REGION + at] = block * 32 + i;
}
