#pragma once
#include <cstdint>

namespace lw {
// Writes an opaque PNG without compression. Alpha is ignored.
bool png_write(const char *path, const uint8_t *rgba, uint32_t width, uint32_t height);
} // namespace lw
