// The writer's overlay and the end of frame (demo.h Overlay): HYPER.exe's writer (0x405030 .. 0x406270, the per-frame
// draw 0x405a48, the script command 0x4052c4, the sync parameters 0x4056d0), the sync handling 0x4007af, the routines
// 0x4011d0 .. 0x401260 and the engine's end of frame 0x40c6fc (hyper/re/notes-writer.md, notes-core.md). The model
// (writer.*) steps every iteration of the demo once at start-up; the drawer (writer_draw.*) draws the iteration of the
// record asked for at its fraction of a refresh, so a frame depends only on its record.
#include <SDL3/SDL.h>

#include "demo.h"
#include "hyper/writer.h"
#include "hyper/writer_draw.h"

namespace {
struct WriterOverlay : Overlay {
    hyper::writer::Model model;
    hyper::writer::Drawer drawer;
    bool ok = false;

    void init(Ctx& c) override {
        std::string err;
        ok = c.exe && c.timeline && c.music && model.build(*c.exe, *c.timeline, *c.music, &err);
        if (!ok) {
            SDL_Log("writer: %s", err.c_str());
            return;
        }
        drawer.init(c, model);
    }
    void render(Ctx& c, double r) override {
        if (ok) drawer.render(c, model, Ctx::iteration(r));
    }
    double zoom(const Ctx&, double r) const override { return ok ? model.zoomFactor(Ctx::iteration(r)) : 1.0; }
};
}  // namespace

std::unique_ptr<Overlay> makeOverlay() { return std::make_unique<WriterOverlay>(); }
