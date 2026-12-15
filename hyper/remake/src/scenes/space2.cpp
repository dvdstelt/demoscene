// Space2 (0:00 .. 9:00, records 432 .. 2235): a flight low over dark green hills under a blue cloudy sky, the 3D
// Studio scene SPACE2.3DS played through its only camera (hyper/re/notes-scenes-a.md section 3). Ports the init
// 0x403dd0 (the scene's file name read at 0x450630), the start-up 0x403dec (the first camera, black clear colour, fog
// off, lens elements on, the full-screen flash off) and the frame 0x403f68: keyframe t, the camera, the scene update
// (the sky box "lock" follows the camera), the polygons, the flash lights' glows and lens elements. The engine
// (src/hyper/engine.h) does the rest.
//
// The keyframe is the exact refresh time instead of the original's whole refreshes.
#include <stdexcept>

#include "demo.h"
#include "exe.h"
#include "hyper/engine.h"

namespace {

namespace eng = hyper::eng;

constexpr uint32_t kSceneFile = 0x450630;   // the scene's file name, read by the init 0x403dd0

struct Space2 : Scene {
    eng::Scene scene;

    void init(Ctx& c) override {
        scene = eng::load3ds(c, c.exe->cstr(kSceneFile));
        if (scene.cameras.empty()) throw std::runtime_error("space2: the scene has no camera");
    }

    void render(Ctx& c, double r) override {
        double f = c.counter(r);
        eng::View view = eng::cameraView(scene.cameras[0], f, c.overlay->zoom(c, r));
        scene.update(f);
        eng::Frame fr(c, view, eng::environment(scene));
        fr.env.lens = true;
        fr.clear(Vec3(0, 0, 0));   // the sky box covers the picture; the clear colour is black
        fr.scene(scene);
        fr.flares(scene);
        fr.draw();
    }
};

}  // namespace

REGISTER_SCENE(Space2, "space2");
