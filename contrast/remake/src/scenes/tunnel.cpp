// Part 5 of Contrast (routine 0x16130, contrast/re/notes-scenes.md sections 2 to 6 and 9): a flight through cirk4.3dm
// drawn by the 3D engine (src/contrast/engine.*): an organic tunnel of red-brown fleshy arches, dark purple stretches,
// twisting green and blue shapes; the palette of ref01.gif fading in, the screen distortion 0x100b5 from counter 6021
// and the fade out from counter 6161. The same code as part 3 (0x15bd0) with its own files and numbers.
//
// Ports: the set-up 0x16130 .. 0x163a8 (the palette GIF, the fade table of 0x10f64, the .3dm, the distortion's tables)
// and the frame loop 0x163a8 .. 0x1660f (the palette per counter, the engine calls 0x1649a .. 0x1655e with sort mode
// 0, the distortion and its per-refresh phases).
//
// Evaluated exactly instead of the original's shortcuts:
//  - the animation at F = c - 2 for counter c (what the screen shows at one frame per refresh), interpolated between
//    the keys, instead of whole frames every 1 to 3 refreshes;
//  - the fades continuous: level min(c, 62) / 64 of the palette, and (6224 - c) / 64 in the fade out (no step up to
//    63/64 at its start), instead of 64 integer palettes;
//  - the distortion per output pixel: p0 = 2F, p1 = F, amp = clamp(F - 6020, 0, 63) continuous (engine.h distort);
//  - the engine's own (engine.h): float geometry, MSAA, depth buffer instead of the sum-of-depths sort, filtered
//    textures. The flat materials FLATNOIR and DALLES keep their palette entry (209: dark blue, not black).
// ref01.cpl is loaded by the part but not used by the engine (no Gouraud material in cirk4.3dm).
#include <algorithm>
#include <cmath>

#include "contrast/engine.h"
#include "demo.h"
#include "exe.h"

namespace {

constexpr uint32_t kPaletteName = 0x3a3fc;   // ref01.gif: the palette (the loader skips its pixels)
constexpr uint32_t kModelName = 0x3a414;     // cirk4.3dm
constexpr int kSortMode = 0;                 // 0x13c40's EDX: the sum of the three depths
constexpr double kDistortFrom = 6020;        // the distortion phase: tops with c > 6020 (F > 6019: amp F - 6020)
constexpr double kFadeOut = 6161;            // fade[63 - (c - 6161)] for c 6161 .. 6223

class Tunnel : public Scene {
    contrast::Flight flight_;

public:
    void init(Ctx& c) override { flight_.init(c, kModelName, kPaletteName); }

    void render(Ctx& c, double r) override {
        const double cnt = c.counter(r);
        const double F = cnt - 2;   // the frame on screen: drawn in the iteration before, at F = c_top - 1
        if (F < 0) return;          // black: the load, the sync wait and the first, cleared picture
        double level = contrast::fadeInLevel(cnt);
        if (cnt >= kFadeOut) level = std::clamp((kFadeOut + 63 - cnt) / 64, 0.0, level);
        if (level <= 0) return;
        const Target& img = flight_.draw(c, F, {level, false, kSortMode});
        const double amp = std::clamp(F - kDistortFrom, 0.0, 63.0);
        if (amp > 0)
            contrast::distort(c, img, amp, 2 * F, F);
        else
            c.drawTarget(img);
    }
};

}  // namespace

REGISTER_SCENE(Tunnel, "tunnel");
