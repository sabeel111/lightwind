// Writes index * 3 + 1 so the CPU can verify every element.
struct Push {
    uint *output;
    uint count;
};
[[vk::push_constant]] Push push;

[numthreads(64, 1, 1)]
void main(uint3 id: SV_DispatchThreadID) {
    if (id.x < push.count)
        push.output[id.x] = id.x * 3 + 1;
}
