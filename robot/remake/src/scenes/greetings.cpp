// The fourth part (0x61640, robot/re/notes-texts.md sections 1 to 9): the greetings, two pages of eight
// letter-spaced names in der piipo's font fading in and out over the boiling brown texture, which fades in at the
// start and out at the end. The shared code is in pages.h; this file gives part 4's addresses and ports its
// callback 0x6193d (the fades and the page flag; the random step is in pages.h; the byte counters 0x5eebc..0x5eec8
// and the phase 0x5eecc it also steps are never read).
#include "scenes/pages.h"

namespace {

// 0x6193d after the random step, from the music position the callback sees.
void callback4(pages::Fades& f, int order, int row) {
    if (order >= 0x23 && order < 0x25 && f.text < 0x100) f.text++;      // page 1 in
    if (order >= 0x25 && order < 0x27 && f.text > 0) f.text--;          // page 1 out
    if (order == 0x27) f.page2 = true;                                   // [0x60d05] = 1: the next draw lays out page 2
    if (order >= 0x27 && order < 0x29 && f.text < 0x100) f.text++;      // page 2 in
    if (order >= 0x29 && order < 0x2b && f.text > 0) f.text--;          // page 2 out
    if (order >= 0x2a && row > 0x2a && f.bg > 0) f.bg -= 4;             // the background out
    if (order <= 0x28 && f.bg < 0x100) f.bg += 2;                       // the background in
}

constexpr pages::PartData kPart4 = {
    .rnd = 0x5eeac,
    .textFade = 0x5eeb8,
    .bgFade = 0x5eedc,
    .page = 0x5eed8,     // 0x61246
    .page2 = 0x61715,    // mov dword ptr [0x5eed8], 0x612bf (0x6170f)
    .brown = 0x60d07,
    .rowTab = 0x606e4,
    .rule = callback4,
};

class GreetingsScene : public pages::PagesScene {
public:
    GreetingsScene() : PagesScene(kPart4) {}
};

}  // namespace

REGISTER_SCENE(GreetingsScene, "greetings");
