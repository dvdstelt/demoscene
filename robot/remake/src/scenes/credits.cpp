// The sixth part (0x6a942, robot/re/notes-texts.md sections 1 to 9): the credits, part 4's code at +0x9302 with one
// page (DUNE, DER PIIPO, LEMMING, "the super jazz quartet") over the same boiling brown texture; text and background
// fade in together until order 0x34 (they stop at 211/256) and out together from order 0x36 (to 11/256 at the end).
// The shared code is in pages.h; this file gives part 6's addresses and ports its callback 0x6ac37 (the fades; the
// random step is in pages.h; the byte counters 0x68250..0x6825c it also steps are never read).
#include "scenes/pages.h"

namespace {

// 0x6ac37 after the random step, from the music position the callback sees.
void callback6(pages::Fades& f, int order, int) {
    if (order < 0x34) {
        if (f.text < 0x100) f.text++;
        if (f.bg < 0x100) f.bg++;
    }
    if (order >= 0x36 && f.bg > 0) {
        f.bg--;
        f.text--;
    }
}

constexpr pages::PartData kPart6 = {
    .rnd = 0x68240,
    .textFade = 0x6824c,
    .bgFade = 0x68270,
    .page = 0x6826c,     // 0x6a5da
    .page2 = 0,          // one page
    .brown = 0x6a09b,
    .rowTab = 0x69a78,
    .rule = callback6,
};

class CreditsScene : public pages::PagesScene {
public:
    CreditsScene() : PagesScene(kPart6) {}
};

}  // namespace

REGISTER_SCENE(CreditsScene, "credits");
