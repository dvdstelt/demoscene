// Piikit2 (24:00 .. 25:00 and 27:00 .. 29:00, records 5412 .. 5622 and 6047 .. 6469): a dark plant of long spiky
// leaves with faint falling particles, and a quarter-size copy of the previous frame added at half strength in the
// top-left corner, which repeats itself into a tunnel of ever smaller copies; at 27:00 a slow rolling flight close
// along the leaves. The 3D Studio scene PIIKIT2.3DS played through Camera01 and, from 27:00, Camera03
// (hyper/re/notes-scenes-a.md section 7). Ports the init 0x40213c (the scene's file name read at 0x450428), the
// start-up 0x402178 (the feedback blit's rectangle and strength, one particle system), the set-up 0x4022ac (black
// clear colour, the distance cue, lens elements on, the particles' wind and gravity; run again at 27:00, which keeps
// the part's clock), the next camera 0x402424 (the script's entries at 27:00), the frame 0x40245c (keyframe t), the
// emitter 0x402544, the step 0x402858 and the feedback blit through 0x425738 (span 0x436c15). The engine
// (src/hyper/engine.h) draws the polygons, the particles (0x415f10) and the flares (0x414180).
//
// The particles are stepped at the capture's passes (dt refreshes since the previous one: trunc(2 dt) particles per
// frame while the system has room) from the first run's start, with the original's rand() at the seed the shared
// sequence has at each pass's frame (hyper/rand_stream.h; this part's calls go into it); they stand still while hallu
// runs (25:00 .. 27:00) and go on at 27:00. The feedback reads the whole previous frame as the screen showed it (the
// part, the writer's layer and the end of frame; at a run's first frame that is hallu's last): the picture of the
// previous pass, at the same fraction of the way to the next (Ctx::previousFrame), which holds its own copy, and so
// on: the previous frame is rendered at the size it is shown at, half the size of the frame it goes into, for five
// copies (the fifth at 1/32 of the strength; the original's are gone after eight halvings).
//
// Evaluated exactly instead of the original's shortcuts: the keyframe at the exact refresh time, the particles drawn
// between two steps, the sprites at sub-pixel positions and sizes with continuous colours (the engine), and the copy
// minified with a filter (the original takes the nearest texel of about every second pixel and row, and reads its
// colour one texel to the right of the texel it tests for black: half a pixel of the copy, dropped) and added as
// float maths (the original halves each 8-bit channel with a table, (c * 32) >> 6, and adds with saturation).
#include <memory>
#include <stdexcept>

#include "demo.h"
#include "exe.h"
#include "hyper/engine.h"
#include "scenes_a_common.h"

namespace {

namespace eng = hyper::eng;
namespace sa = scenes_a;

constexpr uint32_t kSceneFile = 0x450428;   // read by the init 0x40213c
constexpr uint32_t kStartUp = 0x402178;     // the start-up: Camera01
constexpr uint32_t kNextCamera = 0x402424;  // camera = camera[+0x80], or the first one after the last
constexpr int kMaxParticles = 1000;         // sys[+0xa0]
constexpr double kGrow = 1.14;              // the step 0x402858: size *= 1.14 ^ dtf
// The emitter 0x402544: two particles per refresh on the square at y = -1000, colour (25, 45, 28) +- 0.01 * 128,
// mass 1.1 .. 1.6, life 900, size 8 .. 13.
constexpr sa::Emitter kEmitter = {2.0, {25.0, 45.0, 28.0}, 0.01, true, 1.1, 900.0, 8.0};
// The feedback blit B (0x45dc40, set by the start-up): centre (80, 50), 160 x 100 pixels, scale 1, mode 2 with
// alpha 0.5 (a = trunc(0.5 * 64) = 32: + (c * 32) >> 6, saturating).
constexpr float kCopyX = 80.0f, kCopyY = 50.0f, kCopyW = 160.0f, kCopyH = 100.0f, kCopyAlpha = 0.5f;
// The copies of copies drawn: the fifth is 10 x 6 original pixels at 1/32 of the strength (the original's 8-bit
// halvings reach 0 after eight), and none smaller than kMinCopy target pixels.
constexpr int kCopies = 5;
constexpr int kMinCopy = 4;

struct State {
    eng::ParticleSystem sys;
};

struct Piikit2 : Scene {
    eng::Scene scene;
    eng::Physics physics;
    std::vector<sa::Run> runs;
    std::vector<int> cameras;   // the camera of each run
    sa::StepHistory<State> history;

    void init(Ctx& c) override {
        scene = eng::load3ds(c, c.exe->cstr(kSceneFile));
        if (scene.cameras.empty()) throw std::runtime_error("piikit2: the scene has no camera");
        // the set-up 0x4022ac: particle_wind((0, 0, 0), 0.01), particle_gravity((0, 40.1, 0))
        physics.wind = Vec3(0, 0, 0);
        physics.drag = 0.01f;
        physics.gravity = Vec3(0, 40.1f, 0);
        runs = sa::runsOf(c, "piikit2");
        if (runs.empty()) throw std::runtime_error("piikit2: the running order has no piikit2");
        for (const sa::Run& run : runs) cameras.push_back(cameraOf(c, run.first));
        history.setFirst(runs.front().first);
        // the frames' rand() calls in the program's sequence, from a state of its own
        auto shadow = std::make_shared<State>();
        reset(*shadow);
        c.rands->frames["piikit2"] = [this, &c, shadow](int pass, uint32_t& seed) {
            eng::WatcomRand rnd{seed};
            step(c, *shadow, pass, rnd);
            seed = rnd.seed;
        };
    }

    static void reset(State& s) {
        s = State{};
        s.sys.max = kMaxParticles;
    }

    // The camera when the frame of pass `pass` is drawn: the start-up's first camera, moved on by every next-camera
    // entry of the script that has run since (the script runs its entries after the pass's frame).
    int cameraOf(const Ctx& c, int pass) const {
        int n = int(scene.cameras.size()), cam = 0;
        for (const hyper::ScriptEntry& e : c.timeline->script()) {
            if (e.pass >= pass) break;
            if (e.routine == kStartUp) cam = 0;
            else if (e.routine == kNextCamera) cam = (cam + 1) % n;
        }
        return cam;
    }

    // The particles of pass k: the emitter 0x402544, then the step 0x402858 (scene_particles 0x414168).
    void step(const Ctx& c, State& s, int k, eng::WatcomRand& rnd) const {
        if (!sa::runAt(runs, k)) return;   // hallu's turn: piikit2's system is not stepped
        const int dt = sa::dtOf(c, k);
        sa::emit(s.sys, kEmitter, rnd, dt);
        s.sys.step(physics, dt, kGrow);
    }

    int cameraAt(const Ctx& c) const {
        if (!c.seg) return 0;
        for (size_t i = 0; i < runs.size(); i++)
            if (runs[i].first == c.seg->firstPass) return cameras[i];
        return 0;
    }

    void render(Ctx& c, double r) override {
        // the frame shown last (0x40245c: prev.pixels = the other buffer), rendered first (it updates this scene for
        // its own keyframe; nothing below touches OpenGL before Frame::draw), at half this frame's size: the size it
        // is shown at, so each copy in the tunnel costs a quarter of the one around it
        int pw = c.out->w / 2, ph = c.out->h / 2;
        TargetPool::Lease prev;
        if (pw >= kMinCopy && ph >= kMinCopy) {
            prev = c.tempSized(pw, ph, false, GL_RGBA16);
            c.renderFrame(c.previousFrame(r), *prev, kCopies + 1);
        }

        const Ctx::FrameAt at = c.frameAt(r);
        const State& st = history.at(at.pass, reset, [&](State& s, int k) {
            eng::WatcomRand rnd{c.rands->seedAt(k)};
            step(c, s, k, rnd);
        });

        double f = c.counter(r);
        eng::View view = eng::cameraView(scene.cameras[size_t(cameraAt(c))], f, c.overlay->zoom(c, r));
        scene.update(f);
        eng::Frame fr(c, view, eng::environment(scene));
        fr.env.lens = true;
        fr.clear(Vec3(0, 0, 0));
        fr.scene(scene);
        fr.particles(st.sys, physics, at.frac, kGrow, sa::dtOf(c, at.pass + 1));
        fr.flares(scene);
        fr.draw();

        // the feedback blit: the previous frame shrunk into the rectangle and added at half strength (saturating:
        // the frame's targets clamp)
        if (!prev.t) return;
        setBlend(Blend::Add);
        gl::BlendFunc(GL_ONE, GL_ONE);
        c.drawTexture(prev->tex, kCopyX - kCopyW * 0.5f, kCopyY - kCopyH * 0.5f, kCopyW, kCopyH, 1.0f, 0, 1, 1, 0,
                      Vec3(kCopyAlpha, kCopyAlpha, kCopyAlpha));
        setBlend(Blend::None);
    }
};

}  // namespace

REGISTER_SCENE(Piikit2, "piikit2");
