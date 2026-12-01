#include "render/png.h"
#include <algorithm>
#include <cstdio>

namespace lw {
namespace {

struct Out {
    FILE *f;
    uint32_t crc = 0, a = 1, b = 0; // a and b are the Adler-32 sums
};

uint32_t crc_step(uint32_t crc, uint8_t byte) {
    static const auto table = [] {
        struct {
            uint32_t v[256];
        } t;
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++)
                c = (c >> 1) ^ (c & 1 ? 0xEDB88320u : 0u);
            t.v[i] = c;
        }
        return t;
    }();
    return table.v[(crc ^ byte) & 255] ^ (crc >> 8);
}

void put(Out *o, uint8_t byte) {
    o->crc = crc_step(o->crc, byte);
    std::fputc(byte, o->f);
}

void put32(Out *o, uint32_t v) {
    for (int s = 24; s >= 0; s -= 8)
        put(o, static_cast<uint8_t>(v >> s));
}

void chunk_begin(Out *o, uint32_t bytes, const char *type) {
    put32(o, bytes);
    o->crc = UINT32_MAX;
    for (int i = 0; i < 4; i++)
        put(o, static_cast<uint8_t>(type[i]));
}

void chunk_end(Out *o) { put32(o, ~o->crc); }

void pixel(Out *o, uint8_t byte) {
    o->a = (o->a + byte) % 65521;
    o->b = (o->b + o->a) % 65521;
    put(o, byte);
}

} // namespace

bool png_write(const char *path, const uint8_t *rgba, uint32_t width, uint32_t height) {
    Out o{std::fopen(path, "wb")};
    if (!o.f)
        return false;
    for (const int byte : {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A})
        put(&o, static_cast<uint8_t>(byte));
    chunk_begin(&o, 13, "IHDR");
    put32(&o, width);
    put32(&o, height);
    for (const int byte : {8, 2, 0, 0, 0})
        put(&o, static_cast<uint8_t>(byte));
    chunk_end(&o);
    // Stored deflate blocks hold at most 65535 bytes: one or more per row.
    const uint32_t row = width * 3 + 1, blocks = (row + 65534) / 65535;
    chunk_begin(&o, 2 + height * (row + blocks * 5) + 4, "IDAT");
    put(&o, 0x78);
    put(&o, 0x01);
    for (uint32_t y = 0; y < height; y++)
        for (uint32_t done = 0; done < row;) {
            const uint32_t n = std::min(row - done, 65535u);
            put(&o, y + 1 == height && done + n == row);
            for (const uint32_t v : {n, ~n}) {
                put(&o, static_cast<uint8_t>(v));
                put(&o, static_cast<uint8_t>(v >> 8));
            }
            for (uint32_t k = done; k < done + n; k++)
                pixel(&o, k == 0 ? uint8_t{0} : rgba[(y * width + (k - 1) / 3) * 4 + (k - 1) % 3]);
            done += n;
        }
    put32(&o, (o.b << 16) | o.a);
    chunk_end(&o);
    chunk_begin(&o, 0, "IEND");
    chunk_end(&o);
    return std::fclose(o.f) == 0;
}

} // namespace lw
