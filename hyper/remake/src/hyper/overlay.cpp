// The writer's overlay and the end of frame (demo.h Overlay): a placeholder that draws nothing until the writer
// (0x405030..0x406270, the per-frame draw 0x405a48) and the end of frame 0x40c6fc are ported
// (hyper/re/notes-writer.md, notes-core.md "Frame-wide effects").
#include "demo.h"

namespace {
struct NoOverlay : Overlay {
    void render(Ctx&, double) override {}
};
}  // namespace

std::unique_ptr<Overlay> makeOverlay() { return std::make_unique<NoOverlay>(); }
