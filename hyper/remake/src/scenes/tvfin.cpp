// Tvfin (43:00 .. 47:00, records 9900 .. 10747): a camera rolling slowly among seven TV sets on a pipe in a room of
// small lit windows, the TVs' screens showing the previous frame, and a stream of faint green-blue particles from just
// above and below the camera; the writer shows the credits over it (hyper/re/notes-scenes-b.md section 6). Ports the
// init 0x404350 (the scene's file name read at 0x450645), the start-up 0x40436c and the set-up 0x40444c (the first
// camera, black, lens elements on, the full-screen flash off, a particle system of at most 2000 that follows the
// camera), the frame 0x4045b8 (keyframe t, the camera, the scene update, the polygons, the particles, the flares) and
// the particle emitter 0x404670 with the engine's step 0x413a44. The engine (src/hyper/engine.h) does the rest: the
// "feedback" material's screens (filler 0x443e00), the TVs' and the pipe's environment map, the room's face-mapped
// windows, the distance cue, the particle sprites.
//
// The screens show the picture the original reads from its other draw buffer (engine vtable +0x14): the previous
// frame as the part, the writer's layer and the end of frame's blur left it, before the conversion to the screen adds
// the white flash and the line jitter (notes-core.md, end of frame). Neither runs in tvfin's time, so the previous
// frame as the screen showed it (Ctx::renderFrame) is the same picture: the picture of the previous pass, at the same
// fraction of the way to the next (Ctx::previousFrame; 1.22 refreshes back on average in the capture, where tvfin
// draws 0.82 frames per refresh). Each frame inside the screens is rendered at kNestedScale of the size of the frame
// that shows it (a screen covers at most about 40% of the picture's width) and mipmapped, five levels deep; the
// screens of the fifth level are black (at most a few pixels at 2560 x 1920).
//
// Stepped state: the emitter and the step run at the capture's passes (dt refreshes since the previous one: trunc(2
// dt) particles per frame) from the run's start, replayed after a backwards seek; the particles are drawn moved on by
// the fraction of the way to the next pass. The emitter's rand() (0x40b182) starts at the seed the shared sequence has
// at each pass's frame (hyper/rand_stream.h; its calls go into it).
//
// Evaluated exactly instead of the original's shortcuts: the keyframe is the fractional counter (the camera moves at
// every refresh), and the engine's own (perspective-correct, filtered) screens, sprites and shading.
#include <algorithm>
#include <cmath>
#include <deque>
#include <memory>
#include <stdexcept>

#include "demo.h"
#include "exe.h"
#include "hyper/engine.h"

namespace {

namespace eng = hyper::eng;

constexpr uint32_t kSceneFile = 0x450645;   // "tvfin.3ds", read by the init 0x404350
// The particle globals tvfin finds: piikit2's set-up 0x4022ac (27:00) is the last to set them before 43:00.
constexpr uint32_t kDrag = 0x4023dd;        // push 0x3c23d70a (0.01) before particle_wind 0x40e348, wind (0, 0, 0)
constexpr uint32_t kGravityY = 0x4023e7;    // mov edx, 0x42206666 (40.1): particle_gravity 0x40e328 (0, 40.1, 0)
constexpr int kMaxParticles = 2000;         // ps[+0xa0], set by the start-up 0x40436c
constexpr int kNested = 6;                  // Ctx::depth at which the screens are black (the part itself draws at 1)
constexpr float kNestedScale = 0.5f;        // size of a screen's frame against the frame that shows it

// The emitter 0x404670's constants (code and data of HYPER.exe, by address).
constexpr float kCorner = 15.0f;            // 0x450651: the corners' distance from the camera
constexpr float kPerRefresh = 2.0f;         // 0x452fc0: particles per refresh since the last frame
constexpr float kBaseR = 5.0f, kBaseG = 64.0f, kBaseB = 50.0f;   // statics 0x475cd4 .. 0x475cdc (set at 0x404688)
constexpr int kLife = 120;                  // 0x404aa6: life in refreshes
constexpr float kSize = 2.0f;               // 0x404ab4

struct TvFin : Scene {
    eng::Scene scene;
    eng::Physics physics;

    // The particles after the step of one pass.
    struct State {
        int pass = 0;
        eng::ParticleSystem ps;
    };
    int firstPass = 0, lastPass = 0, base = 0;   // the run
    TickStepper stepper;
    State sim;                       // the stepper's state
    std::deque<State> recent;        // the last few states, for the screens' frames (the passes before)
    Target screens[kNested];         // the previous frame, per nesting depth (Ctx::depth)

    void init(Ctx& c) override {
        scene = eng::load3ds(c, c.exe->cstr(kSceneFile));
        if (scene.cameras.empty()) throw std::runtime_error("tvfin: the scene has no camera");
        physics.wind = Vec3(0, 0, 0);
        physics.drag = c.exe->f32(kDrag);
        physics.gravity = Vec3(0, c.exe->f32(kGravityY), 0);
        const hyper::Segment* run = nullptr;
        for (const hyper::Segment& g : c.timeline->segments())
            if (g.scene == "tvfin") run = &g;
        if (!run) throw std::runtime_error("tvfin: the running order has no tvfin");
        firstPass = run->firstPass;
        lastPass = run->lastPass;
        base = run->base;
        stepper.first = firstPass;
        // the frames' rand() calls in the program's sequence, from a state of its own
        auto shadow = std::make_shared<State>();
        reset(*shadow);
        c.rands->frames["tvfin"] = [this, &c, shadow](int pass, uint32_t& seed) {
            eng::WatcomRand rnd{seed};
            step(c, *shadow, pass, rnd);
            seed = rnd.seed;
        };
    }

    static void reset(State& s) {
        s = State();
        s.ps.max = kMaxParticles;
    }

    // 0x404670: one frame's particles (trunc(2 dt), from the corners below, above, left and right of the camera in
    // turn), 8 rand() calls each, then the engine's step 0x413a44.
    void step(const Ctx& c, State& s, int j, eng::WatcomRand& rnd) const {
        const hyper::Pass& pass = c.timeline->passes()[size_t(j)];
        const eng::View v = eng::cameraView(scene.cameras[0], pass.c - base);
        const Vec3 right = v.toCam.r.row(0) * kCorner, up = v.toCam.r.row(1) * kCorner, fwd = v.toCam.r.row(2);
        const Vec3 corner[4] = {v.pos - up, v.pos + up, v.pos - right, v.pos + right};
        s.ps.pos = v.pos;
        const int count = int(kPerRefresh * float(pass.dt));
        for (int k = 0; k < count && s.ps.count() < s.ps.max; k++) {
            auto spread = [&] { return float((rnd() % 1000) * 0.1f * 0.002 - 0.1f); };   // -0.1 .. 0.0998
            float a = spread(), b = spread(), d = spread();
            auto byte = [](float x) { return float(std::clamp(int(x), 0, 255)); };
            eng::Particle p;
            p.colour = Vec3(byte(a * 128 + kBaseR), byte(kBaseG + b * 128), byte(kBaseB + d * 128));
            p.pos = corner[k & 3];
            p.acc = Vec3(0, 0, 0);
            float vx = float((rnd() % 256) * (1 / 512.0) + (fwd.x - 0.25));
            float vy = float((rnd() % 256) * (1 / 512.0) + (fwd.y - 0.25));
            float vz = float((rnd() % 256) * (1 / 512.0) + (fwd.z - 0.25));
            float speed = float(1 + (rnd() % 1000) * 0.04);
            p.vel = Vec3(vx, vy, vz) * speed;
            p.mass = float((rnd() & 0xffff) * (1 / 65536.0) + 4.1);
            p.inv = 1.0f / p.mass;
            p.life = p.left = float(kLife);
            p.size = kSize;
            s.ps.add(p);
        }
        s.ps.step(physics, pass.dt);
        s.pass = j;
    }

    // The particles after pass k's emitter and step, from the recent states or the stepper.
    const State& stateAt(Ctx& c, int k) {
        for (const State& s : recent)
            if (s.pass == k) return s;
        stepper.advance(
            k,
            [&] {
                reset(sim);
                recent.clear();
            },
            [&](int j) {
                eng::WatcomRand rnd{c.rands->seedAt(j)};
                step(c, sim, j, rnd);
                recent.push_back(sim);
                if (recent.size() > kNested + 2) recent.pop_front();
            });
        return recent.back();
    }

    // The previous frame for the screens, at the size the screens need, mipmapped (0, black, below the last level).
    GLuint previousFrame(Ctx& c, double r) {
        if (c.depth >= kNested) return 0;
        const int d = std::max(c.depth, 0);
        const float scale = std::pow(kNestedScale, float(d));
        const int w = std::max(4, int(std::lround(c.w * scale))), h = std::max(3, int(std::lround(c.h * scale)));
        Target& t = screens[d];
        gl::ActiveTexture(GL_TEXTURE0);
        if (t.w != w || t.h != h) {
            t.create(w, h, true, GL_RGBA16);
            gl::BindTexture(GL_TEXTURE_2D, t.tex);
            gl::TexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, 8.0f);
            gl::GetError();   // optional extension
        }
        // without mipmaps while the frame is drawn (the part and the overlay read it back), with them for the screens
        gl::BindTexture(GL_TEXTURE_2D, t.tex);
        gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        c.renderFrame(c.previousFrame(r), t, kNested);
        gl::ActiveTexture(GL_TEXTURE0);
        gl::BindTexture(GL_TEXTURE_2D, t.tex);
        gl::GenerateMipmap(GL_TEXTURE_2D);
        gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        return t.tex;
    }

    void render(Ctx& c, double r) override {
        const double t = std::max(1.0, c.counter(r));
        const Ctx::FrameAt at = c.frameAt(r);
        stateAt(c, at.pass);                    // step first: the screens' frames find their states in `recent`
        const GLuint prev = previousFrame(c, r);   // before this frame's scene update (the nested frames make theirs)
        eng::View view = eng::cameraView(scene.cameras[0], t, c.overlay->zoom(c, r));
        scene.update(t);
        eng::Frame fr(c, view, eng::environment(scene));
        fr.env.lens = true;
        fr.clear(Vec3(0, 0, 0));   // the original clears nothing: the room covers every pixel
        fr.feedback(prev);
        fr.scene(scene);
        const int dtNext = size_t(at.pass + 1) < c.timeline->passes().size() ? c.timeline->passes()[size_t(at.pass + 1)].dt : 0;
        fr.particles(stateAt(c, at.pass).ps, physics, at.frac, 1.0, dtNext);
        fr.flares(scene);
        fr.draw();
    }
};

}  // namespace

REGISTER_SCENE(TvFin, "tvfin");
