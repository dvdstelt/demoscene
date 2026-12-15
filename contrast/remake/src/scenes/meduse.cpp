// Part 9 of Contrast (routine 0x16cf0 with its ending 0x16fbb .. 0x1716e, contrast/re/notes-scenes.md sections 2 to 5,
// 8 and 9): a flight through meduse2.3dm drawn by the 3D engine (src/contrast/engine.*), lilac stony shapes around a
// red and white star-shaped body whose four tentacles hang from it (the only scene with a hierarchy), with the palette
// of meduse.gif fading in; then the names: "contrast" (contr.gif) two refreshes after the module's sync 9 (115:00),
// "OXYGENE" (oxyge.gif) at sync 10 (116:00), "thank you." (tank.gif) at sync 11 (117:00), faded to black over 128
// refreshes from sync 12 (118:00); the demo ends at sync 13 (118:32).
//
// Ports: the set-up 0x16cf0 .. 0x16e40 (the palette GIF, the fade table of 0x10f64, the .3dm, the three name
// pictures), the frame loop (the palette per counter, the engine calls 0x16ea7 .. 0x16f6e with sort mode 0, the
// sync test) and the ending 0x16fbb .. 0x1716e.
//
// Evaluated exactly instead of the original's shortcuts:
//  - the animation at F = c - 2 for counter c (what the screen shows at one frame per refresh), interpolated between
//    the keys and through the hierarchy, instead of whole frames every 1 or 2 refreshes;
//  - the fade in continuous (level min(c, 62) / 64 of the palette), and the names' fade out too: level
//    (126 - i) / 126, i refreshes after the first refresh that follows sync 12's tick (the original sets
//    fade[i / 2] = (64 - i / 2) / 64 of the palette, black after the DAC's >> 2 from i = 126), instead of 64 integer
//    palettes;
//  - the name pictures read filtered in colour (their indices 239 .. 255 through oxyge.gif's grey ramp), or their
//    redraws (art/contr.png, oxyge.png, tank.png) when there are, faded by the same level;
//  - the engine's own (engine.h): float geometry, MSAA, depth buffer instead of the sum-of-depths sort, filtered
//    textures. meduse.cpl is loaded by the part but not used by the engine (no Gouraud material in meduse2.3dm).
// The 3D part starts 9 refreshes after the part is called, its loading time in the capture (the timeline's).
#include <algorithm>
#include <cmath>

#include "contrast/engine.h"
#include "contrast/timeline.h"
#include "demo.h"
#include "exe.h"
#include "music.h"

namespace {

constexpr uint32_t kPaletteName = 0x3a474;   // meduse.gif: the palette (the loader skips its pixels)
constexpr uint32_t kModelName = 0x3a48c;     // meduse2.3dm
constexpr uint32_t kNamesPalette = 0x3a498;  // oxyge.gif: its pixels and the names' palette
constexpr uint32_t kNames[3] = {0x3a4b0, 0x3a498, 0x3a4a4};   // contr.gif, oxyge.gif, tank.gif, in the order shown
constexpr int kSortMode = 0;                 // 0x13c40's EDX: the sum of the three depths
constexpr int kSyncEnd3D = 9;                // the frame loop ends after the iteration that reads sync 9
constexpr double kLoopPoll = 0.1;            // the loop reads the music after show_and_clear: the capture's sync 9
                                             // tick, 0.044 refresh after record 34897's retrace, is read in 34897
constexpr int kSyncNames[3] = {-1, 10, 11};  // the wait loops for oxyge and tank
constexpr int kSyncFade = 12;                // the fade to black (128 refreshes, one step every 2)
constexpr float kNamesRow = 84;              // the strip's top row: back + 0x6900
constexpr float kNamesHeight = 32;

class Meduse : public Scene {
    contrast::Flight flight_;
    Texture names_[3];        // the original pictures through the names' palette, as colours
    std::string files_[3];
    // records (from the module's rows): the last 3D picture, the names, the fade's first refresh
    double last3D_ = 0, nameAt_[3] = {0, 0, 0}, fadeAt_ = 0;
    const contrast::Segment* timed_ = nullptr;

    // The records of the ending, from the sync rows after the part's first iteration (notes-scenes.md section 8).
    void timing(const Ctx& c) {
        if (timed_ == c.seg || !c.music || !c.seg) return;
        timed_ = c.seg;
        const double from = c.seg->first;
        auto seen = [&](int v, double delay) {
            const Soundtrack::Row* row = c.music->syncRow(v, from);
            return row ? contrast::seenBy(*row, delay) : c.seg->end;
        };
        last3D_ = seen(kSyncEnd3D, kLoopPoll);          // the iteration that reads sync 9 shows its last 3D picture
        nameAt_[0] = last3D_ + 2;                       // then one refresh black, then contr
        for (int k = 1; k < 3; k++) nameAt_[k] = seen(kSyncNames[k], 0);   // wait loops: shown at the next retrace
        fadeAt_ = seen(kSyncFade, 0);                   // fade[0] at the first two refreshes after the tick
    }

public:
    void init(Ctx& c) override {
        flight_.init(c, kModelName, kPaletteName);
        const contrast::Indexed& palPic = c.pictures->indexed(c.exe->cstr(kNamesPalette));
        for (int k = 0; k < 3; k++) {
            files_[k] = c.exe->cstr(kNames[k]);
            const contrast::Indexed& p = c.pictures->indexed(files_[k]);
            Image im;
            im.w = p.w;
            im.h = p.h;
            im.rgba.resize(size_t(p.w) * size_t(p.h) * 4);
            for (size_t i = 0; i < p.px.size(); i++) {
                for (int ch = 0; ch < 3; ch++)
                    im.rgba[i * 4 + size_t(ch)] =
                        uint8_t(std::lround(contrast::dac(palPic.pal[size_t(p.px[i]) * 3 + size_t(ch)]) * 255.0f));
                im.rgba[i * 4 + 3] = 255;
            }
            names_[k].create(im, false, false);
        }
    }

    void render(Ctx& c, double r) override {
        timing(c);
        const double rec = std::floor(r);
        if (rec <= last3D_) {
            const double cnt = c.counter(r);
            const double F = cnt - 2;   // the frame on screen: drawn in the iteration before, at F = c_top - 1
            if (F < 0) return;          // black: the load and the first, cleared picture
            c.drawTarget(flight_.draw(c, F, {contrast::fadeInLevel(cnt), false, kSortMode}));
            return;
        }
        if (rec < nameAt_[0]) return;   // set_palette(NULL): one refresh black
        int k = rec >= nameAt_[2] ? 2 : rec >= nameAt_[1] ? 1 : 0;
        double level = 1;               // the names' palette, set whole
        if (r >= fadeAt_) level = std::clamp((126 - (r - fadeAt_)) / 126, 0.0, 1.0);
        if (level <= 0) return;
        const Texture* redraw = c.pictures->redraw(files_[k]);
        const Texture& t = redraw ? *redraw : names_[k];
        setBlend(Blend::None);
        c.drawTexture(t.id, 0, kNamesRow, 320, kNamesHeight, 1.0f, 0, 0, 1, 1, Vec3(1, 1, 1) * float(level));
    }
};

}  // namespace

REGISTER_SCENE(Meduse, "meduse");
