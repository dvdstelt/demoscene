// The writer's overlay and the end of frame (demo.h Overlay): HYPER.exe's writer (0x405030 .. 0x406270, the per-frame
// draw 0x405a48, the script command 0x4052c4, the sync parameters 0x4056d0), the sync handling 0x4007af, the routines
// 0x4011d0 .. 0x401260 and the engine's end of frame 0x40c6fc (hyper/re/notes-writer.md, notes-core.md). The model
// (writer.*) steps every pass of the capture's main-loop schedule once at start-up; the drawer (writer_draw.*) draws the
// pass on screen at the record asked for, moved on by the refreshes since it, so a frame depends only on its record.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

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
        ok = c.exe && c.timeline && c.music && c.rands &&
             model.build(*c.exe, *c.timeline, *c.music, *c.rands, &err);
        if (!ok) {
            SDL_Log("writer: %s", err.c_str());
            return;
        }
        drawer.init(c, model);
        if (const char* path = std::getenv("HYPER_WRITER_LOG")) dump(c, path);
    }
    // The model's passes as text, for tools/check_writer.py: per pass "f pass c writer seed sync late" (seed: at the
    // frame-routine call), then its sprites "s sprite x y alpha blur", its noise frame "n frame level" and the script
    // entries it runs "e index".
    void dump(const Ctx& c, const char* path) const {
        FILE* f = std::fopen(path, "w");
        if (!f) return;
        const std::vector<hyper::ScriptEntry>& script = c.timeline->script();
        size_t e = 0;
        for (int j = 0; j < model.passes(); j++) {
            const hyper::writer::Frame* fr = model.frame(j);
            std::fprintf(f, "f %d %d %d %08x %d %d\n", j, c.timeline->passes()[size_t(j)].c, fr->writer ? 1 : 0,
                         c.rands->seedAt(j), fr->sync, fr->late);
            for (uint32_t k = 0; fr->writer && k < fr->count; k++) {
                const hyper::writer::Item& i = model.items()[fr->first + k];
                if (i.draw == hyper::writer::Draw::Sprite)
                    std::fprintf(f, "s %d %.4f %.4f %.6f %d\n", i.sprite, i.x, i.y, i.alpha, i.blur);
            }
            if (fr->writer && fr->noise >= 0) std::fprintf(f, "n %d %.4f\n", fr->noise, fr->noiseLevel);
            for (; e < script.size() && script[e].pass <= j; e++) std::fprintf(f, "e %d\n", script[e].index);
        }
        std::fclose(f);
    }
    // The pass on screen at record r (the whole demo's schedule: the overlay goes on while a part's last picture
    // stays) and the refreshes since it.
    void render(Ctx& c, double r) override {
        if (!ok) return;
        const std::vector<hyper::Pass>& ps = c.timeline->passes();
        const double x = c.timeline->iteration(r);
        const int j = c.timeline->passOf(x);
        double u = x - ps[size_t(j)].c;
        if (size_t(j + 1) < ps.size()) u = std::clamp(u, 0.0, double(ps[size_t(j + 1)].dt));
        drawer.render(c, model, j, std::max(0.0, u));
    }
    // The zoom pulse for the camera of the part's picture at r (held at the run's last picture after it).
    double zoom(const Ctx& c, double r) const override {
        if (!ok) return 1.0;
        Ctx::FrameAt f = c.frameAt(r);
        if (!c.seg) {
            const double x = c.timeline->iteration(r);
            f.pass = c.timeline->passOf(x);
            f.frac = 0;
        }
        return model.zoomFactor(f.pass, f.frac);
    }
};
}  // namespace

std::unique_ptr<Overlay> makeOverlay() { return std::make_unique<WriterOverlay>(); }
