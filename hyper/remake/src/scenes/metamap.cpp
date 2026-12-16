// Metamap (47:00 .. 50:60, records 10747 .. 11581, the demo's last part): ten large soft balls rise and sink through a
// fixed view and wrap around, merging into pink, bumpy, shiny blobs on black, with a continuous burst of orange
// particles from the origin (hyper/re/notes-fx2d.md section 6). Ports the load 0x40659c (the material 0x419470 with
// the texture metamap0.png, the reflection map metaenv0.png and the bump map bump.png, maps 0x47 and no shading;
// beISO 0x419550 with N = 16 and cells of 100), the start-up 0x406620 / 0x406814 (the camera at z = -1000 with an
// FOV of 78 degrees, the particle system's physics, the ten balls' start positions from rand()), the frame 0x4069bc
// (the camera looking at (2, 2, 0), the black clear, the blob, the particles), the field function 0x406ac0 (the
// balls' motion and wrap), the emitter 0x406d48 and the mover 0x40706c. The field and beISO's surface are in
// meta_common.h; the engine (src/hyper/engine.h) draws the surface with the bump-displaced environment filler and the
// particles as additive sprites.
//
// Stepped state: the balls move by their speed per drawn frame and the emitter makes trunc(7 dt) particles per frame
// (seven rand() calls each); both are stepped at the capture's passes (dt refreshes since the previous one) with
// TickStepper, replayed from the run's start after a backwards seek. Between steps the balls and the particles move on
// by the fraction of the way to the next pass. rand() is the original's generator at the seed the shared sequence has
// at the start-up and at each pass's frame (hyper/rand_stream.h; this part's calls go into it).
//
// Evaluated exactly instead of the original's shortcuts: the surface (meta_common.h): the continuous field on a fine
// grid, vertices on the exact level, analytic normals, no seam streak; its texture coordinates are the ones the
// original's own triangles give (u around the y axis, v up the blob: the start-up sets beISO's flag +0x184).
#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>

#include "demo.h"
#include "exe.h"
#include "meta_common.h"

namespace {

namespace eng = hyper::eng;

// The files the load 0x40659c passes.
constexpr uint32_t kTextureFile = 0x450aed, kEnvFile = 0x450afa, kBumpFile = 0x450b07;
constexpr uint8_t kMaps = 0x47;            // material +0x20 (0x4065e4): texture, reflection and bump map
constexpr uint8_t kMaterialFlags = 8;      // material +0x1c (0x4065dd)
// Code immediates: beISO's constructor arguments (0x406608: push 100.0, mov edx, 16), the camera (0x406814: FOV
// 78.0, z -1000.0; 0x4069bc: the target's x and y 2.0; the camera constructor 0x4149d0: far 5000.0), the physics
// (0x406620: drag 0.001 to the wind target 0, gravity -1.0 in y).
constexpr uint32_t kGridCell = 0x406610, kGridN = 0x40660b;
constexpr uint32_t kFov = 0x406835, kCameraZ = 0x40683c, kTarget = 0x4069d1, kFar = 0x414a14;
constexpr uint32_t kDrag = 0x406798, kGravity = 0x4067bc;
// The field function 0x406ac0: the balls' speeds (10 floats) and constants.
constexpr uint32_t kSpeeds = 0x4554a0, kWrapLow = 0x450b35;   // -1000.0 (float); the high wrap 1000.0 at 0x406b0f
constexpr uint32_t kWrapHigh = 0x406b0f;
constexpr meta::KernelConstants kKernel = {0x450b1d, 0x450b25, 0x450b2d, 0x450b3d, 0x450b45, 0x450b4d};
// 0x406814's start positions: rand() % 500 - 250 (the offset a double); the wrap's new x, z: rand() % 400.
constexpr uint32_t kStartOffset = 0x450b15;
constexpr int kStartRange = 500, kNewRange = 400;   // 0x40692f, 0x406af2
// The emitter 0x406d48: trunc(dt x 7) particles a frame, base colour (100, 40, 25) set on its first call, colour
// offsets (rand() % 1000 x 0.1 x 0.002 - 0.1) x 128, velocities rand() % 1000 x 0.5 - 250, mass 4.1, life 250,
// size rand() % 1000 x 0.005 + 30; the mover 0x40706c grows the size by 1.02 per second.
constexpr uint32_t kPerRefresh = 0x4530b0, kBaseR = 0x406de0, kBaseG = 0x406dbd, kBaseB = 0x406dc2;
constexpr uint32_t kTenth = 0x4530b4, kColourStep = 0x450b6d, kColourScale = 0x450b75;
constexpr uint32_t kVelStep = 0x450b5d, kVelOffset = 0x450b7d, kSizeStep = 0x450b65, kSizeBase = 0x450b85;
constexpr uint32_t kMass = 0x40700e, kLife = 0x40701f, kGrow = 0x450b8d;
constexpr int kRandRange = 1000;            // 0x3e8
constexpr int kMaxParticles = 2000;         // the system's +0xa0 (0x406620)
constexpr uint32_t kStartUp = 0x406620;     // the start-up entry's routine (its 0x406814 places the balls)
constexpr int kFine = 4;                    // fine cells per cell of beISO's grid (cells of 25 units)

constexpr int kBalls = 10;

struct Metamap : Scene {
    std::vector<eng::Material> materials;
    meta::Grid grid;
    meta::Field field;
    meta::Surface surface;
    eng::Mesh blob;
    eng::Physics physics;
    eng::View view;
    float speed[kBalls] = {};
    float wrapLow = 0, wrapHigh = 0, startOffset = 0;
    float perRefresh = 7, base[3] = {}, tenth = 0, colourStep = 0, colourScale = 0;
    float velStep = 0, velOffset = 0, sizeStep = 0, sizeBase = 0, mass = 1, life = 1;
    double grow = 1;

    // the state the original steps once per drawn frame
    struct State {
        Vec3 balls[kBalls];
        eng::ParticleSystem particles;
    } st;
    TickStepper stepper;
    uint32_t startSeed = 0;   // the shared sequence's seed at the start-up's calls

    void init(Ctx& c) override {
        const HyperExe& x = *c.exe;
        eng::Material m = eng::material(c, x.cstr(kTextureFile), x.cstr(kEnvFile), x.cstr(kBumpFile), kMaps, 0);
        m.flags = kMaterialFlags;
        materials = {m};
        grid.n = std::clamp(int(x.s32(kGridN)), 1, 64);
        grid.cell = x.f32(kGridCell);
        grid.linearV = true;   // 0x4066d8: iso +0x184 = 1, v = 4 + 4 y / h (the texture runs up the blob, u around y)
        field.kernel.set(x, kKernel, grid.half());
        field.balls.resize(kBalls);
        surface.init(x, kFine);
        float target = x.f32(kTarget);
        view = eng::lookAtView(Vec3(0, 0, x.f32(kCameraZ)), Vec3(target, target, 0), 0.0f, x.f32(kFov), x.f32(kFar));
        physics.gravity = Vec3(0, x.f32(kGravity), 0);
        physics.wind = Vec3(0, 0, 0);
        physics.drag = x.f32(kDrag);
        for (int i = 0; i < kBalls; i++) speed[i] = x.f32(kSpeeds + 4 * uint32_t(i));
        wrapLow = x.f32(kWrapLow);
        wrapHigh = x.f32(kWrapHigh);
        startOffset = float(x.f64(kStartOffset));
        perRefresh = x.f32(kPerRefresh);
        base[0] = x.f32(kBaseR);
        base[1] = x.f32(kBaseG);
        base[2] = x.f32(kBaseB);
        tenth = x.f32(kTenth);
        colourStep = float(x.f64(kColourStep));
        colourScale = float(x.f64(kColourScale));
        velStep = float(x.f64(kVelStep));
        velOffset = float(x.f64(kVelOffset));
        sizeStep = float(x.f64(kSizeStep));
        sizeBase = float(x.f64(kSizeBase));
        mass = x.f32(kMass);
        life = float(x.s32(kLife));
        grow = x.f32(kGrow);
        for (const hyper::Segment& g : c.timeline->segments())
            if (g.scene == "metamap") stepper.first = g.firstPass;
        // the start-up's and the frames' rand() calls in the program's sequence, from a state of its own
        auto shadow = std::make_shared<State>();
        c.rands->starts[kStartUp] = [this, shadow](uint32_t& seed) {
            startSeed = seed;
            eng::WatcomRand rnd{seed};
            reset(*shadow, rnd);
            seed = rnd.seed;
        };
        c.rands->frames["metamap"] = [this, &c, shadow](int pass, uint32_t& seed) {
            eng::WatcomRand rnd{seed};
            step(*shadow, dtOf(c, pass), rnd);
            seed = rnd.seed;
        };
    }

    static int dtOf(const Ctx& c, int pass) {
        const std::vector<hyper::Pass>& ps = c.timeline->passes();
        return pass >= 0 && size_t(pass) < ps.size() ? ps[size_t(pass)].dt : 0;
    }

    // 0x406814's ten balls: x and z from rand() (x first), y = 0 (20 calls in the start-up's script entry).
    void reset(State& s, eng::WatcomRand& rnd) const {
        for (Vec3& b : s.balls) {
            float bx = float(rnd() % kStartRange) + startOffset;
            float bz = float(rnd() % kStartRange) + startOffset;
            b = Vec3(bx, 0, bz);
        }
        s.particles = eng::ParticleSystem();
        s.particles.max = kMaxParticles;
    }

    // One drawn frame of the original, dt refreshes after the previous one: the field function's ball motion (per
    // frame), the emitter (trunc(7 dt) particles), the mover (by dt).
    void step(State& s, int dt, eng::WatcomRand& rnd) const {
        for (int i = 0; i < kBalls; i++) {   // 0x406ac0
            Vec3& b = s.balls[i];
            b.y += speed[i];
            bool wrapped = true;
            if (b.y >= wrapHigh) b.y = wrapLow;
            else if (!(b.y > wrapLow)) b.y = wrapHigh;
            else wrapped = false;
            if (!wrapped) continue;
            b.x = float(rnd() % kNewRange);
            b.z = float(rnd() % kNewRange);
        }
        int count = int(perRefresh * float(dt));   // 0x406d48: trunc(dt x 7)
        for (int k = 0; k < count && s.particles.count() < s.particles.max; k++) {
            eng::Particle p;
            float e[3];
            for (float& v : e) v = float(rnd() % kRandRange) * tenth * colourStep - tenth;
            float col[3];
            for (int ch = 0; ch < 3; ch++) col[ch] = std::clamp(std::trunc(base[ch] + e[ch] * colourScale), 0.0f, 255.0f);
            p.colour = Vec3(col[0], col[1], col[2]);
            p.pos = s.particles.pos;
            float v[3];
            for (float& w : v) w = float(rnd() % kRandRange) * velStep + velOffset;
            p.vel = Vec3(v[0], v[1], v[2]);
            p.acc = Vec3(0, 0, 0);
            p.mass = mass;
            p.inv = 1.0f / mass;
            p.life = p.left = life;
            p.size = float(rnd() % kRandRange) * sizeStep + sizeBase;
            s.particles.add(p);
        }
        s.particles.step(physics, dt, grow);   // 0x40706c
    }

    void render(Ctx& c, double r) override {
        const Ctx::FrameAt at = c.frameAt(r);
        stepper.advance(
            at.pass,
            [&] {
                eng::WatcomRand rnd{startSeed};
                reset(st, rnd);
            },
            [&](int j) {
                eng::WatcomRand rnd{c.rands->seedAt(j)};
                step(st, dtOf(c, j), rnd);
            });
        const double frac = at.frac;
        // the balls moved on by the fraction of the next step (a wrap happens at the step)
        for (int i = 0; i < kBalls; i++) {
            Vec3 b = st.balls[i];
            b.y += float(frac) * speed[i];
            field.balls[size_t(i)] = b;
        }
        surface.build(field, grid, blob);

        // The FOV is set once at the start-up (0x4153a4), so the zoom pulse of the end of frame, switched on again
        // after the start-up (entry 157), does not reach this camera.
        eng::Frame fr(c, view, eng::Environment());
        fr.clear(Vec3(0, 0, 0));
        fr.mesh(blob, eng::Xform(), nullptr, &materials);
        fr.particles(st.particles, physics, frac, grow, dtOf(c, at.pass + 1));
        fr.draw();
    }
};

}  // namespace

REGISTER_SCENE(Metamap, "metamap");
