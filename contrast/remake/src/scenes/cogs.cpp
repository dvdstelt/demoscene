// Part 3 of Contrast (routine 0x15bd0, contrast/re/notes-scenes.md sections 2 to 6 and 9): a flight through
// scenebis.3dm drawn by the 3D engine (src/contrast/engine.*): a brown cloudy space with blue-grey textured cog rings,
// later chrome rings around a chrome sphere; the palette of scene2.gif fading in, the screen distortion 0x100b5 from
// counter 5741 and the fade out from counter 5881.
//
// Ports: the set-up 0x15bd0 .. 0x15e70 (the palette GIF, the fade table of 0x10f64, the .3dm, the distortion's tables)
// and the frame loop 0x15e70 .. 0x160e2 (the palette per counter, the engine calls 0x15f61 .. 0x16031 with sort mode
// 2, the distortion and its per-refresh phases).
//
// Evaluated exactly instead of the original's shortcuts:
//  - the animation at F = c - 2 for counter c (what the screen shows at one frame per refresh), interpolated between
//    the keys, instead of whole frames every 1 to 3 refreshes;
//  - the fades continuous: level min(c, 62) / 64 of the palette, and (5944 - c) / 64 in the fade out (no step up to
//    63/64 at its start), instead of 64 integer palettes;
//  - the distortion per output pixel: p0 = 2F, p1 = F, amp = clamp(F - 5740, 0, 63) continuous (engine.h distort);
//  - the engine's own (engine.h): float geometry, MSAA, depth buffer, filtered textures, continuous shade.
// The .cpl shade table (scene2.cpl) is replaced by the continuous brightness it approximates (notes-engine.md 9).
#include <algorithm>
#include <cmath>

#include "contrast/engine.h"
#include "demo.h"
#include "exe.h"

namespace {

constexpr uint32_t kPaletteName = 0x3a3b8;   // scene2.gif: the palette (the loader skips its pixels)
constexpr uint32_t kModelName = 0x3a3d4;     // scenebis.3dm
constexpr int kSortMode = 2;                 // 0x13c40's EDX: the farthest vertex
constexpr double kDistortFrom = 5740;        // the distortion phase: tops with c > 5740 (F > 5739: amp F - 5740)
constexpr double kFadeOut = 5881;            // fade[63 - (c - 5881)] for c 5881 .. 5943

class Cogs : public Scene {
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

REGISTER_SCENE(Cogs, "cogs");
