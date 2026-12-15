// Ball2 (39:00 .. 40:00 and 40:50 .. 43:00, records 9054 .. 9265 and 9431 .. 9900): three dimpled, reflection-mapped
// balls swinging in front of the photograph raita.png while the camera circles them, the 3D Studio scene BALL2.3DS
// played through Camera01 (hyper/re/notes-scenes-b.md section 5). Ports the init 0x407c90 (the scene's and the
// photograph's file names read at 0x450c4e and 0x450c58), the start-up 0x407ce8 and the set-up 0x407d9c (the first
// camera, black, lens elements on, the full-screen flash off; the unused particle system is left out) and the frame
// 0x407f08: the photograph copied over the whole picture, the keyframe from the music position, the camera, the scene
// update, the polygons and the lights' flares (the scene has none to draw). The engine (src/hyper/engine.h) does the
// rest: the balls are environment-mapped (filler 0x42658c) with Gouraud light.
//
// Time base: the original's keyframe is trunc(12.5 * (order * 64 + row - 2495)) at the position the iteration reads,
// so the balls and the camera stand still between rows and jump 12 or 13 keyframes at each row (about 18 times a
// second). The remake evaluates 12.5 * (position - 2495) with the fraction of the row the music has played: the same
// keyframe at every row's tick, moving smoothly in between (kStepPerRow keeps the original's steps).
//
// The photograph is the redraw art/raita.png where there is one (filtered), else the original's pixels, filtered.
#include <algorithm>
#include <stdexcept>

#include "demo.h"
#include "exe.h"
#include "hyper/engine.h"
#include "music.h"

namespace {

namespace eng = hyper::eng;

constexpr uint32_t kSceneFile = 0x450c4e;   // "ball2.3ds", read by the init 0x407c90
constexpr uint32_t kPhotoFile = 0x450c58;   // "raita.png", loaded by the init 0x407c90
constexpr uint32_t kRowBase = 0x455608;     // int 2495 = 38:63: the frame routine subtracts it from the position
constexpr uint32_t kPerRow = 0x450c66;      // double 12.5: keyframes per row
constexpr bool kStepPerRow = false;         // true: the original's keyframe, whole rows truncated

struct Ball2 : Scene {
    eng::Scene scene;
    std::string photo;
    double rowBase = 0, perRow = 0;

    void init(Ctx& c) override {
        scene = eng::load3ds(c, c.exe->cstr(kSceneFile));
        if (scene.cameras.empty()) throw std::runtime_error("ball2: the scene has no camera");
        photo = c.exe->cstr(kPhotoFile);
        c.pictures->picture(photo);   // throws if Hyper.dat has no such picture
        rowBase = double(c.exe->s32(kRowBase));
        perRow = c.exe->f64(kPerRow);
    }

    // The music position (order * 64 + row) main's read of the pass on screen at record r saw ([0x45db78] and
    // [0x45db80]), with the fraction of the row played (whole rows with kStepPerRow).
    double position(const Ctx& c, double r) const {
        const double at = c.readAt(kStepPerRow ? std::floor(r) : r);
        const auto& rows = c.music->rows;
        auto it = std::upper_bound(rows.begin(), rows.end(), at,
                                   [](double a, const Soundtrack::Row& row) { return a < row.at; });
        if (it == rows.begin()) return 0;
        const Soundtrack::Row& row = *(it - 1);
        double pos = row.order * 64.0 + row.row;
        if (!kStepPerRow && it != rows.end()) {
            double next = it->order * 64.0 + it->row;
            if (next == pos + 1) pos += (at - row.at) / (it->at - row.at);   // within a pattern
        }
        return pos;
    }

    double keyframe(const Ctx& c, double r) const {
        double f = perRow * (position(c, r) - rowBase);
        return kStepPerRow ? std::trunc(f) : f;
    }

    void drawPhoto(Ctx& c) {
        const Texture* tex = c.pictures->redraw(photo);
        if (!tex) tex = &c.pictures->texture(photo);
        setBlend(Blend::None);
        c.drawTexture(tex->id, 0, 0, 320, 200);
    }

    void render(Ctx& c, double r) override {
        drawPhoto(c);
        double f = keyframe(c, r);
        eng::View view = eng::cameraView(scene.cameras[0], f, c.overlay->zoom(c, r));
        scene.update(f);
        eng::Frame fr(c, view, eng::environment(scene));
        fr.env.lens = true;
        fr.scene(scene);   // no clear: the balls are drawn over the photograph
        fr.flares(scene);
        fr.draw();
    }
};

}  // namespace

REGISTER_SCENE(Ball2, "ball2");
