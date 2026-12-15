// Hallu (21:00 .. 24:00 and 25:00 .. 27:00, records 4777 .. 5411 and 5623 .. 6046): a flight through blades of
// glowing green grass around a green dome, with three streams of orange particles, each carrying a large lens flare,
// and the flash lights' glows; the 3D Studio scene HALLU.3DS played through Camera01 (hyper/re/notes-scenes-a.md
// section 6). Ports the init 0x401390 (the scene's file name read at 0x450380), the start-up 0x4013ac (three particle
// systems that follow the lights named at 0x45038a, 0x450395, 0x4503a0, whose flare type gets bit 4 and whose
// multiplier is made 5 times larger), the set-up 0x401634 (black clear colour, the distance cue, lens elements on, the
// particles' wind and gravity; run again at 25:00, which keeps the part's clock), the frame 0x4017d8 (keyframe 1.2 t),
// the emitter 0x4018e8 and the step 0x401c24. The engine (src/hyper/engine.h) draws the polygons, the particles
// (0x415f10) and the flares (0x414180).
//
// The particles are stepped at the capture's passes (dt refreshes since the previous one: trunc(dt) particles per
// system and frame) from the first run's start, with the original's rand() at the seed the shared sequence has at
// each pass's frame (hyper/rand_stream.h; this part's calls go into it); they stand still while piikit2 runs (24:00
// .. 25:00) and go on at 25:00. Each emission starts at its light's position at the pass's exact keyframe. Evaluated
// exactly instead of the original's shortcuts: the keyframe 1.2 t without the truncation, the particles drawn between
// two steps (moved on by the fraction of the way to the next), the sprites at sub-pixel positions and sizes with
// continuous colours (the engine).
#include <memory>
#include <stdexcept>

#include "demo.h"
#include "exe.h"
#include "hyper/engine.h"
#include "scenes_a_common.h"

namespace {

namespace eng = hyper::eng;
namespace sa = scenes_a;

constexpr uint32_t kSceneFile = 0x450380;                          // read by the init 0x401390
constexpr uint32_t kLightNames[3] = {0x45038a, 0x450395, 0x4503a0};   // the lights the three systems follow
constexpr double kKeyRate = 1.2;                                   // keyframe = trunc(t * 1.2), 0x4017e1
constexpr float kFlareScale = 5.0f;                                // the start-up: light +0xe0 *= 5
constexpr int kFlareType = 4;                                      // ... and +0xe8 |= 4
constexpr int kMaxParticles = 1000;                                // sys[+0xa0]
constexpr double kGrow = 1.02;                                     // the step 0x401c24: size *= 1.02 ^ dtf
// The emitter 0x4018e8: one particle per refresh, colour (100, 40, 25) +- 0.4 * 128, mass 4.1 .. 4.6, life 200,
// size 3 .. 8.
constexpr sa::Emitter kEmitter = {1.0, {100.0, 40.0, 25.0}, 0.4, false, 4.1, 200.0, 3.0};

struct State {
    eng::ParticleSystem sys[3];
};

struct Hallu : Scene {
    eng::Scene scene;
    int lights[3] = {0, 0, 0};       // indices into scene.lights
    eng::Physics physics;
    std::vector<sa::Run> runs;
    sa::StepHistory<State> history;

    void init(Ctx& c) override {
        scene = eng::load3ds(c, c.exe->cstr(kSceneFile));
        if (scene.cameras.empty()) throw std::runtime_error("hallu: the scene has no camera");
        for (int i = 0; i < 3; i++) {
            eng::Light* L = scene.light(c.exe->cstr(kLightNames[i]));
            if (!L) throw std::runtime_error("hallu: a particle light is missing");
            L->flare |= kFlareType;      // a flare light without the glow sprite: lens elements only
            L->multiplier *= kFlareScale;
            lights[i] = int(L - scene.lights.data());
        }
        // the set-up 0x401634: particle_wind((0, 0, 0), 0.01), particle_gravity((0, -1, 0))
        physics.wind = Vec3(0, 0, 0);
        physics.drag = 0.01f;
        physics.gravity = Vec3(0, -1, 0);
        runs = sa::runsOf(c, "hallu");
        if (runs.empty()) throw std::runtime_error("hallu: the running order has no hallu");
        history.setFirst(runs.front().first);
        // the frames' rand() calls in the program's sequence, from a state of its own
        auto shadow = std::make_shared<State>();
        reset(*shadow);
        c.rands->frames["hallu"] = [this, &c, shadow](int pass, uint32_t& seed) {
            eng::WatcomRand rnd{seed};
            step(c, *shadow, pass, rnd);
            seed = rnd.seed;
        };
    }

    static void reset(State& s) {
        s = State{};
        for (eng::ParticleSystem& ps : s.sys) ps.max = kMaxParticles;
    }

    // The particles of pass k: each system's emitter 0x4018e8, then its step 0x401c24 (scene_particles 0x414168).
    void step(const Ctx& c, State& s, int k, eng::WatcomRand& rnd) const {
        const sa::Run* run = sa::runAt(runs, k);
        if (!run) return;   // piikit2's turn: hallu's systems are not stepped
        const hyper::Pass& p = c.timeline->passes()[size_t(k)];
        double f = kKeyRate * (p.c - run->base);
        for (int i = 0; i < 3; i++) {
            s.sys[i].pos = sa::lightPos(scene.lights[size_t(lights[i])], f);
            sa::emit(s.sys[i], kEmitter, rnd, p.dt);
            s.sys[i].step(physics, p.dt, kGrow);
        }
    }

    void render(Ctx& c, double r) override {
        const Ctx::FrameAt at = c.frameAt(r);
        const State& st = history.at(at.pass, reset, [&](State& s, int k) {
            eng::WatcomRand rnd{c.rands->seedAt(k)};
            step(c, s, k, rnd);
        });

        double f = kKeyRate * c.counter(r);
        eng::View view = eng::cameraView(scene.cameras[0], f, c.overlay->zoom(c, r));
        scene.update(f);
        eng::Frame fr(c, view, eng::environment(scene));
        fr.env.lens = true;
        fr.clear(Vec3(0, 0, 0));
        fr.scene(scene);
        for (const eng::ParticleSystem& ps : st.sys) fr.particles(ps, physics, at.frac, kGrow, sa::dtOf(c, at.pass + 1));
        fr.flares(scene);
        fr.draw();
    }
};

}  // namespace

REGISTER_SCENE(Hallu, "hallu");
