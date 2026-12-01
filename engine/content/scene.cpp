#include "content/scene.h"
#include <cstdio>
#include <cstring>

namespace lw {

bool scene_load(Scene *s, const char *path) {
    FILE *f = std::fopen(path, "r");
    if (!f) {
        std::fprintf(stderr, "scene: cannot open %s\n", path);
        return false;
    }
    *s = {};
    constexpr float degree = 0.01745329252f;
    char line[512], key[16];
    bool ok = true;
    for (int n = 1; std::fgets(line, sizeof line, f); n++) {
        if (char *comment = std::strchr(line, '#'))
            *comment = 0;
        if (std::sscanf(line, "%15s", key) != 1)
            continue;
        bool good = false;
        NamedCamera c{};
        Camera &v = c.camera;
        if (!std::strcmp(key, "seed")) {
            good = std::sscanf(line, "%*s %u", &s->seed) == 1;
        } else if (!std::strcmp(key, "sun")) {
            good = std::sscanf(line, "%*s %f %f", &s->sun_elevation, &s->sun_azimuth) == 2;
        } else if (!std::strcmp(key, "camera") || !std::strcmp(key, "fly")) {
            const int want = key[0] == 'f' ? 9 : 6;
            good = std::sscanf(line, "%*s %31s %f %f %f %f %f %f %f %f", c.name, &v.position[0],
                               &v.position[1], &v.position[2], &v.yaw, &v.pitch, &c.velocity[0],
                               &c.velocity[1], &c.velocity[2]) == want &&
                   s->camera_count < max_cameras;
            v.yaw *= degree;
            v.pitch *= degree;
            if (good)
                s->cameras[s->camera_count++] = c;
        }
        if (!good) {
            std::fprintf(stderr, "%s:%d: cannot read: %s", path, n, line);
            ok = false;
        }
    }
    std::fclose(f);
    return ok;
}

} // namespace lw
