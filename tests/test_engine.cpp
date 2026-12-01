#include "content/content.h"
#include "game/host.h"
#include "render/engine.h"
#include "render/png.h"
#include <cstdio>
#include <cstring>
#include <initializer_list>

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

bool text(const char *path, const char *body) {
    FILE *f = std::fopen(path, "w");
    if (!f)
        return false;
    std::fputs(body, f);
    return std::fclose(f) == 0;
}

bool test_recipe_and_materials() {
    const char *path = "build/test.txt";
    lw::Recipe r;
    REQUIRE(text(path, "size 4096 # a comment\nsea 1\nridge 1 2 3 4 5 6\nridge 6 5 4 3 2 1\n"));
    REQUIRE(lw::recipe_load(&r, path) && r.size == 4096 && r.sea == 1 && r.range_count == 2 &&
            r.ranges[1][0] == 6);
    for (const char *bad :
         {"size\n", "size x\n", "size 1 2\n", "size 1e9\n", "ridge 1 2\n", "nonsense 1\n"}) {
        REQUIRE(text(path, bad));
        REQUIRE(!lw::recipe_load(&r, path));
    }
    const lw::Recipe plain;
    lw::Recipe other = plain;
    other.rise += 1;
    REQUIRE(lw::world_key(plain, 1) == lw::world_key(lw::Recipe{}, 1));
    REQUIRE(lw::world_key(plain, 1) != lw::world_key(plain, 2) &&
            lw::world_key(plain, 1) != lw::world_key(other, 1));
    lw::Materials m;
    REQUIRE(text(
        path, "layer a\ncolor 1 2 3 4 5 6\nnoise strata\nslope 0.4 0.2 0.1\nlayer b\ncover 0.5\n"));
    REQUIRE(lw::materials_load(&m, path) && m.count == 2 && m.layers[0].high[2] == 6 &&
            m.layers[0].high[3] == 3);
    REQUIRE(m.layers[0].slope[0] == 0.4f && m.layers[1].low[3] == 0.5f);
    for (const char *bad :
         {"", "color 1 2 3 4 5 6\n", "layer a\nnoise no\n", "layer a\nslope 1 1 0\n"}) {
        REQUIRE(text(path, bad));
        REQUIRE(!lw::materials_load(&m, path));
    }
    std::remove(path);
    return true;
}

// However frames fall, the same time gives the same ticks; a long pause is dropped.
bool test_fixed_step() {
    for (const double frame : {1.0 / 30, 1.0 / 60, 1.0 / 144, 0.011}) {
        lw::GameHost h;
        uint32_t ticks = 0;
        for (double t = 0; t < 10; t += frame)
            ticks += lw::host_advance(&h, frame);
        REQUIRE(ticks >= 598 && ticks <= 602);
        REQUIRE(h.owed >= 0 && h.owed < 1.0 / 59);
    }
    lw::GameHost h;
    REQUIRE(lw::host_advance(&h, 100) <= 15);
    REQUIRE(lw::host_advance(&h, -5) == 0);
    return true;
}

} // namespace

int main() {
    bool ok = test_schedule();
    ok = test_scene() && ok;
    ok = test_png() && ok;
    ok = test_recipe_and_materials() && ok;
    ok = test_fixed_step() && ok;
    return ok ? 0 : 1;
}
