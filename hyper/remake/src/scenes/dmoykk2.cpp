// Dmoykk2 (16:60 .. 20:63, records 3917 .. 4772; the last picture stays until 4776): a lumpy, environment-mapped
// object turning in front of a photograph of a person in a light green coat on yellow, the 3D Studio scene
// DMOYKK2.3DS played through Camera01 (hyper/re/notes-scenes-a.md section 5). Ports the init 0x4079d0 (the scene's and
// the photograph's file names read at 0x450c35 and 0x450c41), the start-up 0x407a28 (the first camera, no fog, lens
// elements on, the full-screen flash off) and the frame 0x407bac: keyframe t + 100, the photograph copied into the
// picture as its background, the camera with the zoom pulse, the scene update, the polygons and the lights' flares.
// The engine (src/hyper/engine.h) does the rest.
//
// The keyframe is t + 100 at the exact refresh time instead of the original's whole refreshes. The photograph is its
// redraw (art/keltanai.png), or the original's pixels read filtered with --original-art.
#include <stdexcept>

#include "demo.h"
#include "exe.h"
#include "hyper/engine.h"

namespace {

namespace eng = hyper::eng;

constexpr uint32_t kSceneFile = 0x450c35;   // the scene's file name, read by the init 0x4079d0
constexpr uint32_t kPhotoFile = 0x450c41;   // the photograph's, loaded by the same init into a 320 x 200 bitmap
constexpr double kFirstKey = 100;           // the frame 0x407bac plays keyframe t + 100

struct Dmoykk2 : Scene {
    eng::Scene scene;
    std::string photo;

    void init(Ctx& c) override {
        scene = eng::load3ds(c, c.exe->cstr(kSceneFile));
        if (scene.cameras.empty()) throw std::runtime_error("dmoykk2: the scene has no camera");
        photo = c.exe->cstr(kPhotoFile);
        c.pictures->picture(photo);   // decode it now (throws if Hyper.dat lacks it)
    }

    void render(Ctx& c, double r) override {
        // the photograph is the background: rep movsd of 320 x 200 pixels into the back buffer
        const Texture* tex = c.pictures->redraw(photo);
        if (!tex) tex = &c.pictures->texture(photo);
        setBlend(Blend::None);
        c.drawTexture(tex->id, 0, 0, 320, 200);

        double f = c.counter(r) + kFirstKey;
        eng::View view = eng::cameraView(scene.cameras[0], f, c.overlay->zoom(c, r));
        scene.update(f);
        eng::Frame fr(c, view, eng::environment(scene));
        fr.env.lens = true;
        fr.scene(scene);   // no clear: the 3D is drawn over the photograph
        fr.flares(scene);
        fr.draw();
    }
};

}  // namespace

REGISTER_SCENE(Dmoykk2, "dmoykk2");
