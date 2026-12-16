// Room3 (13:00 .. 16:60, records 3083 .. 3916): a flight through a tall room with wooden walls, floor and pillars in
// purple fog, the 3D Studio scene 0ROOM3.3DS played through Camera01 (hyper/re/notes-scenes-a.md section 4). Ports the
// init 0x401ea0 (the scene's file name read at 0x450410), the start-up 0x401ebc (the first camera, lens elements on, the
// full-screen flash off) and the frame 0x402040: keyframe 1.2 t, the camera, the scene update, the polygons, the lights'
// glows and lens elements. The engine (src/hyper/engine.h) does the rest.
//
// The keyframe is 1.2 t without the original's truncation, so the flight moves at every refresh instead of in steps
// of one or two keyframes.
#include <stdexcept>

#include "demo.h"
#include "exe.h"
#include "hyper/engine.h"

namespace {

namespace eng = hyper::eng;

constexpr uint32_t kSceneFile = 0x450410;   // the scene's file name, read by the init 0x401ea0

struct Room3 : Scene {
    eng::Scene scene;

    void init(Ctx& c) override {
        scene = eng::load3ds(c, c.exe->cstr(kSceneFile));
        if (scene.cameras.empty()) throw std::runtime_error("room3: the scene has no camera");
    }

    void render(Ctx& c, double r) override {
        double f = 1.2 * c.counter(r);
        eng::View view = eng::cameraView(scene.cameras[0], f, c.overlay->zoom(c, r));
        scene.update(f);
        eng::Frame fr(c, view, eng::environment(scene));
        fr.env.lens = true;
        fr.clear(scene.fogColour);   // the clear colour stays the fog colour; the room covers the whole picture
        fr.scene(scene);
        fr.flares(scene);
        fr.draw();
    }
};

}  // namespace

REGISTER_SCENE(Room3, "room3");
