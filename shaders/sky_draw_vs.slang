// A triangle over the whole screen, infinitely far away.
[shader("vertex")] float4 main(uint id: SV_VertexID, out float2 uv: UV): SV_Position {
    uv = float2((id << 1) & 2, id & 2);
    return float4(uv * 2 - 1, 0, 1);
}
