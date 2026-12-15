// Part 8 of Contrast (routine 0x16a7c, contrast/re/notes-scenes.md sections 2 to 5 and 9): a flight through
// poto4.3dm drawn by the 3D engine (src/contrast/engine.*): a chamber of brown rocky walls around a grey metal floor,
// a glossy red twisted object (environment-mapped) in the middle that turns; the palette of centre.gif fading in. From
// counter 3312 the camera looks into empty space and the screen is black until the part ends (no palette fade out).
//
// Ports: the set-up 0x16a7c .. 0x16b9c (the palette GIF, the fade table of 0x10f64, the .3dm) and the frame loop
// (the palette per counter, the engine calls 0x16be0 .. 0x16c9c with sort mode 2).
//
// Evaluated exactly instead of the original's shortcuts:
//  - the animation at F = c - 2 for counter c (what the screen shows at one frame per refresh), interpolated between
//    the keys, instead of whole frames every 1 or 2 refreshes;
//  - the fade in continuous: level min(c, 62) / 64 of the palette, instead of 64 integer palettes;
//  - the engine's own (engine.h): float geometry, MSAA, depth buffer, filtered textures, continuous shade.
// The .cpl shade table (centre.cpl) is replaced by the continuous brightness it approximates (notes-engine.md 9); its
// rows past the table (stray colours in about 1.5 % of the original's frames) do not occur.
#include "contrast/engine.h"
#include "demo.h"
#include "exe.h"

namespace {

constexpr uint32_t kPaletteName = 0x3a450;   // centre.gif: the palette (the loader skips its pixels)
constexpr uint32_t kModelName = 0x3a468;     // poto4.3dm
constexpr int kSortMode = 2;                 // 0x13c40's EDX: the farthest vertex

class Chamber : public Scene {
    contrast::Flight flight_;

public:
    void init(Ctx& c) override { flight_.init(c, kModelName, kPaletteName); }

    void render(Ctx& c, double r) override {
        const double cnt = c.counter(r);
        const double F = cnt - 2;   // the frame on screen: drawn in the iteration before, at F = c_top - 1
        if (F < 0) return;          // black: the load, the sync wait and the first, cleared picture
        c.drawTarget(flight_.draw(c, F, {contrast::fadeInLevel(cnt), false, kSortMode}));
    }
};

}  // namespace

REGISTER_SCENE(Chamber, "chamber");
