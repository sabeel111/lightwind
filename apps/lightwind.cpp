// The lightwind command. Results are JSON; messages go to stderr.
#include "content/content.h"
#include "game/host.h"
#include "plugins/plugins.h"
#include "render/png.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

using ull = unsigned long long;

struct Options {
    const char *gpu = nullptr, *game = nullptr, *scene = "main.scene", *out = nullptr,
               *cache = "build", *budget_scale = nullptr;
    const char *library = nullptr, *script = nullptr;
    const char *camera = nullptr;
    uint32_t width = 1920, height = 1080, frames = 60;
    uint64_t vram_mib = 0;
    uint32_t timeout_s = 0, threads = 0;
    int32_t world_at[2] = {}; // in cells
    bool validation = false, measure = false;
    uint32_t capture[16] = {};
    uint32_t capture_count = 0;
};

void print_celsius(FILE *f, const char *key, int value) {
    if (value == lw::temperature_unknown)
        std::fprintf(f, "  \"%s\": null,\n", key);
    else
        std::fprintf(f, "  \"%s\": %d,\n", key, value);
}

int probe(const char *gpu) {
    lw::Device d;
    if (!lw::device_create(&d, {.name = gpu}))
        return 1;
    const uint64_t available = lw::os_ram_available();
    const lw::Limits l = lw::limits_for(available, d.vram);
    const lw::Temperatures t = lw::os_temperatures();
    std::printf("{\n  \"gpu\": \"%s\",\n", d.name);
    std::printf("  \"logical_cpus\": %u,\n", lw::os_logical_cpus());
    std::printf("  \"ram_total\": %llu,\n", static_cast<ull>(lw::os_ram_total()));
    std::printf("  \"ram_available\": %llu,\n", static_cast<ull>(available));
    std::printf("  \"vram_total\": %llu,\n", static_cast<ull>(d.vram));
    print_celsius(stdout, "cpu_celsius", t.cpu);
    print_celsius(stdout, "gpu_celsius", t.gpu);
    std::printf("  \"limit_ram\": %llu,\n", static_cast<ull>(l.ram));
    std::printf("  \"limit_vram\": %llu,\n", static_cast<ull>(l.vram));
    std::printf("  \"limit_fps\": %u,\n  \"limit_timeout_s\": %u,\n", l.fps, l.timeout_s);
    std::printf("  \"limit_cpu_celsius\": %d,\n  \"limit_gpu_celsius\": %d\n}\n", l.cpu_celsius,
                l.gpu_celsius);
    return lw::device_destroy(&d) ? 0 : 1;
}

// What a person would do, in a text file: each line is how many ticks, how far to look right and
// down in each, and the keys held: letters, or space, shift, ctrl. `*` before a key presses it
// once. For example `60 0 0 W shift` runs for a second, and `1 0 0 *E` picks something up.
struct Script {
    struct Step {
        uint32_t ticks;
        LwInput first, rest;
    };
    Step steps[256];
    uint32_t count = 0;

    LwInput at(uint32_t tick) const {
        for (uint32_t i = 0; i < count; i++) {
            if (tick < steps[i].ticks)
                return tick ? steps[i].rest : steps[i].first;
            tick -= steps[i].ticks;
        }
        return {};
    }
};

int key_of(const char *name) {
    if (!std::strcmp(name, "space"))
        return LW_KEY_SPACE;
    if (!std::strcmp(name, "shift"))
        return LW_KEY_LEFT_SHIFT;
    if (!std::strcmp(name, "ctrl"))
        return LW_KEY_LEFT_CTRL;
    if (!std::strcmp(name, "["))
        return LW_KEY_LEFT_BRACKET;
    if (!std::strcmp(name, "]"))
        return LW_KEY_RIGHT_BRACKET;
    return name[0] >= 'A' && name[0] <= 'Z' && !name[1] ? name[0] - 'A' + LW_KEY_A : -1;
}

bool script_load(Script *s, const char *path) {
    FILE *f = std::fopen(path, "r");
    if (!f) {
        std::fprintf(stderr, "script: cannot open %s\n", path);
        return false;
    }
    char line[512];
    bool ok = true;
    for (int n = 1; std::fgets(line, sizeof line, f); n++) {
        if (char *comment = std::strchr(line, '#'))
            *comment = 0;
        Script::Step step{};
        int used = 0;
        if (std::strspn(line, " \t\r\n") == std::strlen(line))
            continue;
        bool good = s->count < 256 &&
                    std::sscanf(line, "%u %f %f%n", &step.ticks, &step.rest.look[0],
                                &step.rest.look[1], &used) == 3 &&
                    step.ticks > 0;
        step.first = step.rest;
        for (char *w = std::strtok(line + used, " \t\r\n"); good && w;
             w = std::strtok(nullptr, " \t\r\n")) {
            const bool once = w[0] == '*';
            const int k = key_of(w + once);
            good = k >= 0;
            if (!good)
                break;
            const uint32_t bit = 1u << (k & 31);
            step.first.pressed[k >> 5] |= bit;
            step.first.held[k >> 5] |= bit;
            if (!once)
                step.rest.held[k >> 5] |= bit;
        }
        if (good)
            s->steps[s->count++] = step;
        else
            std::fprintf(stderr, "%s:%d: cannot read this step\n", path, n);
        ok = ok && good;
    }
    std::fclose(f);
    return ok;
}

constexpr uint32_t max_frames = 20000;
constexpr uint32_t settle_frames = 8; // the first frames build tables and caches

struct Times {
    double gpu[max_frames];
    double plugin[lw::plugin_total][max_frames];
    double cpu[lw::plugin_total][max_frames];
    uint32_t count = 0;
};

double percentile(double *v, uint32_t n, double p) {
    if (!n)
        return 0;
    std::sort(v, v + n);
    return v[std::min(n - 1, static_cast<uint32_t>(p * n))];
}

// Where the camera is after `t` seconds, kept above the land.
lw::Camera place(const lw::NamedCamera &c, const lw::World *w, float t) {
    lw::Camera v = c.camera;
    v.position = lw::position_moved(w->centre, c.offset[0] + c.velocity[0] * t, 0,
                                    c.offset[2] + c.velocity[2] * t);
    const float floor = std::max(lw::world_ground(w, v.position), lw::world_water(w, v.position));
    lw_set_height(&v.position, floor + c.offset[1] + c.velocity[1] * t);
    return v;
}

int run_engine(const Options &o, const lw::Scene &scene, lw::Device *d, lw::Engine *e, lw::Arena *a,
               const lw::World *w, lw::Watchdog *dog, lw::GameHost *game, const Script *script,
               FILE *report) {
    auto *times = static_cast<Times *>(lw::arena_push(a, sizeof(Times), 16));
    auto *pixels = static_cast<uint8_t *>(lw::arena_push(a, size_t{o.width} * o.height * 4, 16));
    if (!times || !pixels)
        return 1;
    times->count = 0;
    e->sun_elevation = scene.sun_elevation * 0.01745329252f;
    e->sun_azimuth = scene.sun_azimuth * 0.01745329252f;
    // Captures must not depend on how fast this machine loads. Measurements must.
    e->wait_for_loading = !o.measure;
    lw::Stop stopped = lw::Stop::none;
    bool ok = true;
    for (uint32_t n = 0; n < o.frames && ok; n++) {
        stopped = lw::watchdog_stop(dog);
        if (stopped != lw::Stop::none)
            break;
        e->seconds = static_cast<float>(n) / 60;
        // Performance runs visit every camera in turn; an --camera run stays with one.
        const uint32_t c = n * scene.camera_count / o.frames;
        const uint32_t local = n - (c * o.frames + scene.camera_count - 1) / scene.camera_count;
        lw::Camera camera = place(scene.cameras[c], w, static_cast<float>(local) / 60);
        static LwView view;
        if (game) { // play it: one tick for each frame, as the script says
            const LwInput in = script ? script->at(n) : LwInput{};
            lw::host_tick(game, &in, 1);
            game->owed = 1.0 / LW_TICKS_PER_SECOND; // show the tick that was just made
            lw::host_view(game, 0, &view);
            camera.position = view.position;
            camera.yaw = view.yaw;
            camera.pitch = view.pitch;
            e->sun_elevation = view.sun_elevation;
            e->sun_azimuth = view.sun_azimuth;
            e->highlight = view.highlight;
            e->parts = view.parts;
            e->part_count = view.part_count;
            if (n % 60 == 0)
                std::fprintf(stderr, "tick %u: %s\n", n, view.label);
        }
        ok = lw::engine_begin(e, camera) != VK_NULL_HANDLE &&
             lw::engine_submit(e, VK_NULL_HANDLE, VK_NULL_HANDLE);
        if (ok && n >= settle_frames && times->count < max_frames) {
            times->gpu[times->count] = e->gpu_frame_ms;
            for (uint32_t i = 0; i < e->plugin_count; i++) {
                times->plugin[i][times->count] = e->stats[i].gpu_ms;
                times->cpu[i][times->count] = e->stats[i].cpu_ms;
            }
            times->count++;
        }
        for (uint32_t i = 0; i < o.capture_count && ok; i++) {
            if (o.capture[i] != n || !o.out)
                continue;
            char path[1024];
            std::snprintf(path, sizeof path, "%s/%s-%05u.png", o.out,
                          game ? "play" : scene.cameras[c].name, n);
            ok = lw::engine_capture(e, pixels) && lw::png_write(path, pixels, o.width, o.height);
        }
    }
    const double scale = o.budget_scale ? std::atof(o.budget_scale) : 1;
    const double frame_budget = 16.6 * scale;
    const double p50 = percentile(times->gpu, times->count, .5),
                 p99 = percentile(times->gpu, times->count, .99);
    uint32_t over = 0;
    std::fprintf(report, "{\n  \"gpu\": \"%s\",\n  \"width\": %u,\n  \"height\": %u,\n", d->name,
                 o.width, o.height);
    std::fprintf(report, "  \"frames_measured\": %u,\n  \"stopped\": \"%s\",\n", times->count,
                 lw::stop_name(stopped));
    std::fprintf(
        report, "  \"gpu_ms_median\": %.3f,\n  \"gpu_ms_p99\": %.3f,\n  \"gpu_ms_budget\": %.3f,\n",
        p50, p99, frame_budget);
    over += o.measure && p99 > frame_budget;
    std::fprintf(report, "  \"plugins\": [\n");
    for (uint32_t i = 0; i < e->plugin_count; i++) {
        const lw::Plugin *p = e->plugins[i];
        const double budget = static_cast<double>(p->gpu_budget_ms) * scale;
        const double ms = percentile(times->plugin[i], times->count, .99);
        const bool bad = o.measure && (ms > budget || e->stats[i].vram > p->vram_budget);
        over += bad;
        std::fprintf(report,
                     "    {\"name\": \"%s\", \"gpu_ms_p99\": %.3f, \"gpu_ms_budget\": %.3f, "
                     "\"gpu_ms_median\": %.3f, \"cpu_ms_median\": %.3f, \"cpu_ms_p99\": %.3f, "
                     "\"cpu_ms_max\": %.3f, "
                     "\"vram\": %llu, \"vram_budget\": %llu, \"over_budget\": %s}%s\n",
                     p->name, ms, budget, percentile(times->plugin[i], times->count, .5),
                     percentile(times->cpu[i], times->count, .5),
                     percentile(times->cpu[i], times->count, .99),
                     percentile(times->cpu[i], times->count, 1), static_cast<ull>(e->stats[i].vram),
                     static_cast<ull>(p->vram_budget), bad ? "true" : "false",
                     i + 1 < e->plugin_count ? "," : "");
    }
    const lw::Temperatures t = lw::os_temperatures();
    std::fprintf(report, "  ],\n  \"vram\": %llu,\n  \"vram_limit\": %llu,\n  \"ram\": %llu,\n",
                 static_cast<ull>(e->gpu.vram.used.load()), static_cast<ull>(e->gpu.vram.limit),
                 static_cast<ull>(lw::os_ram_resident()));
    print_celsius(report, "cpu_celsius", t.cpu);
    print_celsius(report, "gpu_celsius", t.gpu);
    std::fprintf(report,
                 "  \"over_budget\": %u,\n  \"validation\": %s,\n  \"validation_errors\": %u,\n",
                 over, o.validation ? "true" : "false", d->validation_errors);
    const bool good = ok && !over && stopped == lw::Stop::none && !d->validation_errors;
    std::fprintf(report, "  \"ok\": %s\n}\n", good ? "true" : "false");
    return good ? 0 : 1;
}

int run(const Options &o) {
    lw::Scene scene;
    char scene_path[1024];
    std::snprintf(scene_path, sizeof scene_path, "%s/%s", o.game ? o.game : "", o.scene);
    if (!o.game || !lw::scene_load(&scene, scene_path))
        return 2;
    if (o.camera) {
        uint32_t found = scene.camera_count;
        for (uint32_t i = 0; i < scene.camera_count; i++)
            if (!std::strcmp(scene.cameras[i].name, o.camera))
                found = i;
        if (found == scene.camera_count) {
            std::fprintf(stderr, "run: no camera named %s\n", o.camera);
            return 2;
        }
        scene.cameras[0] = scene.cameras[found];
        scene.camera_count = 1;
    }
    if (!scene.camera_count || !o.frames || o.width < 64 || o.height < 64 || o.width > 8192 ||
        o.height > 8192) {
        std::fprintf(stderr,
                     "run: needs a camera, at least one frame, and a size from 64 to 8192\n");
        return 2;
    }
    lw::Device d;
    if (!lw::device_create(&d, {.validation = o.validation, .name = o.gpu}))
        return 1;
    lw::Limits l = lw::limits_for(lw::os_ram_available(), d.vram);
    if (o.vram_mib)
        l.vram = o.vram_mib << 20;
    if (o.timeout_s)
        l.timeout_s = o.timeout_s;
    lw::Budget ram;
    ram.limit = l.ram;
    lw::Watchdog *dog = lw::watchdog_start(l);
    lw::Arena a;
    lw::Jobs jobs;
    auto *content = static_cast<lw::Content *>(nullptr);
    int code = 1;
    if (lw::arena_create(&a, &ram, "run", size_t{4} << 30) && lw::jobs_create(&jobs, &a, o.threads))
        content = static_cast<lw::Content *>(lw::arena_push(&a, sizeof(lw::Content), 16));
    if (content && lw::content_load(content, &a, o.game, scene.seed, o.cache, &jobs, o.world_at)) {
        char path[1024];
        FILE *report = stdout;
        if (o.out) {
            std::snprintf(path, sizeof path, "%s/report.json", o.out);
            report = std::fopen(path, "w");
        }
        lw::Engine e;
        e.jobs = &jobs;
        lw::GameHost game;
        auto *script = static_cast<Script *>(lw::arena_push(&a, sizeof(Script), 16));
        bool ready = script != nullptr;
        if (script)
            script->count = 0;
        if (ready && o.library)
            ready = lw::host_open(&game, &a, o.library, &content->objects, &jobs);
        if (ready && o.script)
            ready = o.library && script_load(script, o.script);
        if (!report)
            std::fprintf(stderr, "run: cannot write %s; does the directory exist?\n", path);
        else if (ready && lw::engine_create(&e, &d, content, l.vram, o.width, o.height,
                                            lw::all_plugins, lw::plugin_total))
            code = run_engine(o, scene, &d, &e, &a, &content->world, dog,
                              o.library ? &game : nullptr, o.script ? script : nullptr, report);
        lw::engine_destroy(&e);
        lw::host_close(&game);
        lw::objects_destroy(&content->objects);
        if (report && report != stdout)
            std::fclose(report);
    }
    lw::jobs_destroy(&jobs);
    lw::arena_destroy(&a);
    lw::watchdog_end(dog);
    return lw::device_destroy(&d) ? code : 1;
}

// Made-up input that presses every key and moves the mouse, the same every time.
LwInput scripted(uint32_t tick, uint32_t player) {
    LwInput in{};
    uint32_t h = (tick / 20) * 2654435761u ^ player * 40503u;
    for (int i = 0; i < 8; i++) {
        h = (h ^ (h >> 15)) * 0x2c1b3c6du;
        in.held[i] = h;
        in.pressed[i] = tick % 20 ? 0 : h;
    }
    in.look[0] = static_cast<float>(h & 31) - 15;
    in.look[1] = static_cast<float>((h >> 8) & 31) - 15;
    in.wheel = tick % 50 ? 0.0f : static_cast<float>(h >> 16 & 3) - 1;
    return in;
}

int replay(const Options &o) {
    lw::Scene scene;
    char path[1024];
    std::snprintf(path, sizeof path, "%s/%s", o.game ? o.game : "", o.scene);
    if (!o.game || !o.library || !lw::scene_load(&scene, path))
        return 2;
    lw::Budget ram;
    ram.limit = lw::limits_for(lw::os_ram_available(), 0).ram;
    lw::Arena a;
    lw::Jobs jobs;
    if (!lw::arena_create(&a, &ram, "replay", size_t{4} << 30) ||
        !lw::jobs_create(&jobs, &a, o.threads))
        return 1;
    auto *content = static_cast<lw::Content *>(lw::arena_push(&a, sizeof(lw::Content), 16));
    lw::GameHost hosts[2];
    lw::Objects few; // the second run has a tiny cache, so it keeps loading and forgetting
    bool same =
        content && lw::content_load(content, &a, o.game, scene.seed, o.cache, &jobs, o.world_at) &&
        lw::objects_create(&few, &a, &content->world, &content->kinds, scene.seed, 256, 65536) &&
        lw::host_open(&hosts[0], &a, o.library, &content->objects, &jobs) &&
        lw::host_open(&hosts[1], &a, o.library, &few, nullptr);
    uint32_t bytes = 0, ticks = 0;
    if (same) {
        bytes = hosts[0].game->state_bytes;
        void *first = lw::arena_push(&a, bytes, 16), *saved = lw::arena_push(&a, bytes, 16);
        auto *changes = static_cast<lw::Loose *>(lw::arena_push(&a, sizeof(lw::Loose) * 65536, 16));
        same = first && saved && changes;
        if (same)
            std::memcpy(first, hosts[0].now, bytes);
        for (; ticks < o.frames && same; ticks++) {
            LwInput in[LW_MAX_PLAYERS];
            for (uint32_t i = 0; i < LW_MAX_PLAYERS; i++)
                in[i] = scripted(ticks, i);
            lw::host_tick(&hosts[0], in, LW_MAX_PLAYERS);
            lw::host_tick(&hosts[1], in, LW_MAX_PLAYERS);
            LwView view;
            lw::host_view(&hosts[1], ticks % LW_MAX_PLAYERS, &view);
            // Half way, the second run is saved, ruined and restored, as a late player would be.
            if (ticks == o.frames / 2) {
                std::memcpy(saved, hosts[1].now, bytes);
                const size_t size = lw::physics_save(hosts[1].physics, nullptr, 0);
                void *bodies = lw::arena_push(&a, size, 16);
                same = bodies && lw::physics_save(hosts[1].physics, bodies, size) == size;
                const uint32_t count = few.loose_count;
                const uint64_t made = few.made;
                std::memcpy(changes, few.loose, sizeof(lw::Loose) * count);
                std::memset(hosts[1].now, 0xAB, bytes);
                // Into a new physics, which has never seen any of it.
                lw::physics_destroy(hosts[1].physics);
                hosts[1].physics = lw::physics_create(&few, &a, nullptr);
                same = same && hosts[1].physics && lw::objects_restore(&few, nullptr, 0, 0) &&
                       lw::objects_restore(&few, changes, count, made) &&
                       lw::physics_restore(hosts[1].physics, bodies, size);
                std::memcpy(hosts[1].now, saved, bytes);
            }
            same = same && !std::memcmp(hosts[0].now, hosts[1].now, bytes) &&
                   few.loose_count == content->objects.loose_count &&
                   !std::memcmp(few.loose, content->objects.loose,
                                sizeof(lw::Loose) * few.loose_count);
        }
        same = same && std::memcmp(first, hosts[0].now, bytes) != 0; // it must do something
        const lw::PhysicsStats ps = lw::physics_stats(hosts[0].physics);
        std::printf(
            "{\"bodies\": %u, \"awake\": %u, \"physics_errors\": %u, \"physics_bytes\": %llu,\n ",
            ps.bodies, ps.awake, ps.errors, static_cast<ull>(ps.memory));
        std::printf("\"ticks\": %u, \"players\": %d, \"state_bytes\": %u, \"objects_changed\": "
                    "%u, \"identical\": %s}\n",
                    ticks, LW_MAX_PLAYERS, bytes, content->objects.loose_count,
                    same ? "true" : "false");
    }
    for (lw::GameHost &h : hosts)
        lw::host_close(&h);
    if (content)
        lw::objects_destroy(&content->objects);
    lw::jobs_destroy(&jobs);
    lw::arena_destroy(&a);
    return same ? 0 : 1;
}

bool parse(int argc, char **argv, Options *o) {
    for (int i = 2; i < argc; i++) {
        const char *k = argv[i];
        if (!std::strcmp(k, "--validate")) {
            o->validation = true;
            continue;
        }
        if (!std::strcmp(k, "--measure")) {
            o->measure = true;
            continue;
        }
        if (++i >= argc)
            return false;
        const char *v = argv[i];
        const auto number = static_cast<uint32_t>(std::strtoul(v, nullptr, 10));
        if (!std::strcmp(k, "--game"))
            o->game = v;
        else if (!std::strcmp(k, "--script"))
            o->script = v;
        else if (!std::strcmp(k, "--library"))
            o->library = v;
        else if (!std::strcmp(k, "--gpu"))
            o->gpu = v;
        else if (!std::strcmp(k, "--scene"))
            o->scene = v;
        else if (!std::strcmp(k, "--camera"))
            o->camera = v;
        else if (!std::strcmp(k, "--out"))
            o->out = v;
        else if (!std::strcmp(k, "--cache"))
            o->cache = v;
        else if (!std::strcmp(k, "--budget-scale"))
            o->budget_scale = v;
        else if (!std::strcmp(k, "--frames"))
            o->frames = number;
        else if (!std::strcmp(k, "--vram-mib"))
            o->vram_mib = number;
        else if (!std::strcmp(k, "--threads"))
            o->threads = number;
        else if (!std::strcmp(k, "--timeout"))
            o->timeout_s = number;
        else if (!std::strcmp(k, "--size")) {
            if (std::sscanf(v, "%ux%u", &o->width, &o->height) != 2)
                return false;
        } else if (!std::strcmp(k, "--world-at")) {
            if (std::sscanf(v, "%d,%d", &o->world_at[0], &o->world_at[1]) != 2)
                return false;
        } else if (!std::strcmp(k, "--capture")) {
            for (const char *p = v; *p && o->capture_count < 16;) {
                char *end;
                o->capture[o->capture_count++] = static_cast<uint32_t>(std::strtoul(p, &end, 10));
                if (end == p)
                    return false;
                p = *end == ',' ? end + 1 : end;
            }
        } else
            return false;
    }
    return true;
}

} // namespace

int main(int argc, char **argv) {
    Options o;
    const char *command = argc > 1 ? argv[1] : "";
    if (argc == 2 && !std::strcmp(command, "gpus"))
        return lw::device_list() ? 0 : 1;
    if (parse(argc, argv, &o)) {
        if (!std::strcmp(command, "probe"))
            return probe(o.gpu);
        if (!std::strcmp(command, "run"))
            return run(o);
        if (!std::strcmp(command, "replay"))
            return replay(o);
    }
    std::fprintf(
        stderr,
        "usage: lightwind gpus\n"
        "       lightwind probe [--gpu NAME]\n"
        "       lightwind run --game DIR [--scene FILE] [--camera NAME] [--gpu NAME] [--size WxH]\n"
        "           [--frames N] [--capture N,N] [--out DIR] [--cache DIR] [--measure]\n"
        "           [--validate] [--vram-mib N] [--timeout SECONDS] [--budget-scale X]\n"
        "           [--library FILE [--script FILE]]  plays the game instead of the scene's "
        "cameras\n"
        "           [--threads N]      1 uses no others; 0, the default, uses every core\n"
        "           [--world-at X,Z]   moves the world, in cells of 64 m\n"
        "       lightwind replay --game DIR --library FILE [--frames TICKS] [--cache DIR]\n"
        "replay steps a game twice with the same made-up input, without a GPU, and\n"
        "fails unless both end in exactly the same state.\n"
        "--measure fails the run when a budget is broken. Do not capture while measuring.\n");
    return 2;
}
