#include "engine/png.h"
#include "engine/scene.h"
#include <cstdio>
#include <cstring>

#define REQUIRE(x)                                                                                 \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #x);                   \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

namespace {

lw::Plugin plugin(const char *name, uint32_t reads, uint32_t writes) {
    lw::Plugin p{};
    p.name = name;
    p.reads = reads;
    p.writes = writes;
    return p;
}

bool test_schedule() {
    const lw::Plugin last = plugin("last", 2, 4), first = plugin("first", 0, 1),
                     middle = plugin("middle", 1, 2);
    const lw::Plugin *list[3] = {&last, &first, &middle};
    uint32_t order[3];
    REQUIRE(lw::plugins_schedule(list, 3, order));
    REQUIRE(list[order[0]] == &first && list[order[1]] == &middle && list[order[2]] == &last);
    const lw::Plugin a = plugin("a", 1, 2), b = plugin("b", 2, 1);
    const lw::Plugin *cycle[2] = {&a, &b};
    REQUIRE(!lw::plugins_schedule(cycle, 2, order));
    return true;
}

bool scene_text(lw::Scene *s, const char *text) {
    const char *path = "build/test.scene";
    FILE *f = std::fopen(path, "w");
    std::fputs(text, f);
    std::fclose(f);
    const bool ok = lw::scene_load(s, path);
    std::remove(path);
    return ok;
}

bool test_scene() {
    lw::Scene s;
    REQUIRE(scene_text(
        &s,
        "# a comment\nseed 7\nsun 10 20\n\ncamera a 1 2 3 90 0 # here\nfly b 1 2 3 0 0 4 5 6\n"));
    REQUIRE(s.seed == 7 && s.sun_elevation == 10 && s.camera_count == 2);
    REQUIRE(!std::strcmp(s.cameras[0].name, "a") && s.cameras[0].camera.yaw > 1.57f &&
            s.cameras[1].velocity[2] == 6);
    std::fprintf(stderr, "(three complaints about test.scene are expected)\n");
    REQUIRE(!scene_text(&s, "camera a 1 2 3 90\n"));
    REQUIRE(!scene_text(&s, "seed\n"));
    REQUIRE(!scene_text(&s, "unknown 1\n"));
    REQUIRE(!lw::scene_load(&s, "build/no-such.scene"));
    return true;
}

bool test_png() {
    uint8_t pixels[3 * 2 * 4] = {255, 0, 0, 9, 0, 255, 0, 9, 0, 0, 255, 9};
    const char *path = "build/test.png";
    REQUIRE(lw::png_write(path, pixels, 3, 2));
    FILE *f = std::fopen(path, "rb");
    uint8_t b[256];
    const size_t n = std::fread(b, 1, sizeof b, f);
    std::fclose(f);
    std::remove(path);
    // Signature 8, IHDR 25, IDAT 12 + 2 + 2 rows of (5 + 10) + 4, IEND 12.
    REQUIRE(n == 8 + 25 + 12 + 2 + 30 + 4 + 12);
    static const uint8_t end[12] = {0, 0, 0, 0, 'I', 'E', 'N', 'D', 0xAE, 0x42, 0x60, 0x82};
    REQUIRE(!std::memcmp(b + n - 12, end, 12)); // this checksum is the well-known one
    return true;
}

} // namespace

int main() {
    bool ok = test_schedule();
    ok = test_scene() && ok;
    ok = test_png() && ok;
    return ok ? 0 : 1;
}
