// Meta1 (29:00 .. 33:00, records 6470 .. 7316): a blue blob of five soft balls, textured and environment-mapped, that
// floats in from the right next to a photograph of a person in an orange sweater (hyper/re/notes-scenes-a.md section
// 8). Ports the init 0x40727c (the scene META1.3DS, the material 0x419470 with the texture isomap.png and the
// reflection map envi2.png, maps 0x45 and no shading, the photograph metanain.png), the start-up 0x407318 (beISO
// 0x419550 with N = 16 and cells of 45, placed at the position track of the object "meta"), the frame 0x407578 (the
// keyframe ten per music row since 29:00, the photograph as the background, Camera01, the blob) and the field
// function 0x407698 (five balls on closed-form paths inside the blob). The field and beISO's surface are in
// meta_common.h; the engine (src/hyper/engine.h) draws the surface with the material's averaged texture and
// environment filler.
//
// Evaluated exactly instead of the original's shortcuts:
// - The keyframe moves with the music position between rows, f = 10 x (rows since 29:00 + the fraction of the row),
//   instead of in steps of ten keyframes per row.
// - The balls' angles are evaluated at the exact time instead of per drawn frame: A = SA t, B = SB t, C = SC t
//   (mod 1024) with t the refreshes since the start-up, and the third angle B - C / 2 without the original's rounding
//   of C / 2 (half a step at most).
// - The surface (meta_common.h): the continuous field on a fine grid, vertices on the exact level, analytic normals,
//   no seam streak; its texture coordinates are the ones the original's own triangles give.
// The photograph is drawn from its redraw (art/metanain.png), or from the original pixels with --original-art.
#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "demo.h"
#include "exe.h"
#include "meta_common.h"
#include "music.h"
#include "pictures.h"

namespace {

namespace eng = hyper::eng;

// Names passed by the init 0x40727c and the start-up 0x407318.
constexpr uint32_t kSceneFile = 0x450b9d, kTextureFile = 0x450ba7, kEnvFile = 0x450bb2, kPhotoFile = 0x450bbc;
constexpr uint32_t kObjectName = 0x450bc9;
constexpr uint8_t kMaps = 0x45;            // material +0x20 (0x4072f7): texture and reflection map
constexpr uint8_t kMaterialFlags = 8;      // material +0x1c (0x4072f0)
// beISO's constructor arguments in the start-up (0x407419: push 45.0, mov edx, 16): code immediates.
constexpr uint32_t kGridCell = 0x407421, kGridN = 0x40741c;
// The field function 0x407698: the angle speeds (3 x 5 ints) and its constants (doubles).
constexpr uint32_t kSpeeds[3] = {0x455568, 0x455590, 0x4555b8};
constexpr uint32_t kPi = 0x450be5, kAngleScale = 0x450bed, kOrbit = 0x450bf5;   // pi, 1 / 512, 0.4
constexpr meta::KernelConstants kKernel = {0x450bfd, 0x450c05, 0x450c0d, 0x450c15, 0x450c1d, 0x450c25};
constexpr int kStartPos = 29 * 64;         // 0x740: the music position the keyframe counts from (0x407593)
constexpr double kKeysPerRow = 10.0;       // 0x407599 .. 0x4075a2: x 5 x 2
constexpr int kFine = 4;                   // fine cells per cell of beISO's grid (cells of 11.25 units)

constexpr int kBalls = 5;

struct Meta1 : Scene {
    eng::Scene scene;
    const eng::Mesh* object = nullptr;
    std::vector<eng::Material> materials;
    std::string photo;
    int speed[3][kBalls] = {};
    double angleScale = 0, orbit = 0;
    meta::Grid grid;
    meta::Field field;
    meta::Surface surface;
    eng::Mesh blob;

    void init(Ctx& c) override {
        scene = eng::load3ds(c, c.exe->cstr(kSceneFile));
        if (scene.cameras.empty()) throw std::runtime_error("meta1: the scene has no camera");
        object = scene.mesh(c.exe->cstr(kObjectName));
        if (!object) throw std::runtime_error("meta1: no object found");   // 0x40742f
        eng::Material m = eng::material(c, c.exe->cstr(kTextureFile), c.exe->cstr(kEnvFile), "", kMaps, 0);
        m.flags = kMaterialFlags;
        materials = {m};
        photo = c.exe->cstr(kPhotoFile);
        for (int t = 0; t < 3; t++)
            for (int i = 0; i < kBalls; i++) speed[t][i] = c.exe->s32(kSpeeds[t] + 4 * uint32_t(i));
        angleScale = c.exe->f64(kPi) * c.exe->f64(kAngleScale);
        grid.n = std::clamp(int(c.exe->s32(kGridN)), 1, 64);
        grid.cell = c.exe->f32(kGridCell);
        orbit = c.exe->f64(kOrbit) * grid.half();
        field.kernel.set(*c.exe, kKernel, grid.half());
        field.balls.resize(kBalls);
        surface.init(*c.exe, kFine);
    }

    // The frame routine's keyframe: ten per music row since 29:00 at the position main's read of the pass saw
    // ([0x45db78], [0x45db80]), here with the fraction of the row.
    static double keyframe(const Ctx& c, double r) {
        const double at = c.readAt(r);
        const auto& rows = c.music->rows;
        auto it = std::upper_bound(rows.begin(), rows.end(), at, [](double v, const Soundtrack::Row& w) { return v < w.at; });
        if (it == rows.begin()) return 0;
        const Soundtrack::Row& a = *(it - 1);
        double pos = a.order * 64 + a.row;
        if (it != rows.end() && it->at > a.at) {
            double next = it->order * 64 + it->row;
            pos += (next - pos) * std::min(1.0, (at - a.at) / (it->at - a.at));
        }
        return std::max(0.0, kKeysPerRow * (pos - kStartPos));
    }

    // 0x407698's ball centres at t refreshes since the start-up: angles stepped by speed x dt (mod 1024) add up to
    // speed x t.
    void placeBalls(double t) {
        auto wrap = [](double a) { return a - 1024.0 * std::floor(a / 1024.0); };
        for (int i = 0; i < kBalls; i++) {
            double A = wrap(speed[0][i] * t), B = wrap(speed[1][i] * t), C = wrap(speed[2][i] * t);
            double a1 = wrap(A + B + C), a2 = wrap(A + C), a3 = wrap(B - C / 2.0);
            field.balls[size_t(i)] = Vec3(float(orbit * std::sin(a1 * angleScale)), float(orbit * std::cos(a2 * angleScale)),
                                          float(orbit * std::sin(a3 * angleScale)));
        }
    }

    void render(Ctx& c, double r) override {
        const double f = keyframe(c, r);
        eng::View view = eng::cameraView(scene.cameras[0], f, c.overlay->zoom(c, r));
        eng::Xform at;
        at.t = object->tracks.pos.vec(f);   // 0x41bfc0: the blob's centre
        // the refreshes since the start-up's pass: the sum of the frames' dt
        const double since = c.seg ? c.iteration(r) - c.timeline->passes()[size_t(c.seg->firstPass - 1)].c : 0.0;
        placeBalls(std::max(0.0, since));
        surface.build(field, grid, blob);

        // the photograph copied into the back buffer
        const Texture* redraw = c.pictures->redraw(photo);
        setBlend(Blend::None);
        c.drawTexture(redraw ? redraw->id : c.pictures->texture(photo).id, 0, 0, 320, 200);

        eng::Frame fr(c, view, eng::environment(scene));
        fr.env.lens = true;
        fr.mesh(blob, at, nullptr, &materials);
        fr.draw();
    }
};

}  // namespace

REGISTER_SCENE(Meta1, "meta1");
