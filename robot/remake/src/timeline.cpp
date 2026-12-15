// The running order: main calls the parts one after the other (robot/re/notes-core.md section 1, PARTS.md);
// schedule.cpp works out when each one starts and ends. Scene names are those of src/scenes.
#include <algorithm>

#include "demo.h"
#include "exe.h"
#include "robot/core.h"
#include "schedule.h"

namespace {
// F of every part in the capture (notes-core.md 5.4), to find the capture's record of a remake record
// (Ctx::captureRecord): 213, 4170, 5936, 7602, 9458, 11225, 12077. Part 7 draws over two refreshes, so its whole
// frames in record k show callback k - 12078: it is paired from 12078.
constexpr int kCaptureFirst[] = {213, 4170, 5936, 7602, 9458, 11225, 12078};
}  // namespace

std::vector<Cue> buildTimeline(Ctx& c) {
    std::vector<Cue> cues;
    for (size_t i = 0; i < c.schedule->parts.size(); i++) {
        const PartSchedule& p = c.schedule->parts[i];
        Cue q;
        q.scene = p.scene;
        q.entry = p.entry;
        q.enter = p.enter;
        q.start = p.first;
        q.end = p.end;
        q.vgaH = p.modeX ? 240.0f : 200.0f;
        if (i < std::size(kCaptureFirst)) q.captureStart = kCaptureFirst[i];
        // the capture has no callback in refresh 3038 (part 1; the emulator's quantum, notes-core.md 5.2): its records
        // from 3039 on are a callback behind
        if (p.entry == 0x5b4bc) q.captureMissed = 3038;
        // part 3 (0x63069): main has cleared video memory and the part's set-up writes its palette 0x3970a at full
        // brightness, so its first set-up records show entry 0, dark brown, until its first draw writes the palette
        // scaled by the fade in (0) in refresh F - 1
        if (p.entry == 0x63069) {
            q.setup = robot::palette(*c.exe, 0x3970a, 1)[0];
            q.setupEnd = p.first - 1;
        }
        cues.push_back(q);
    }
    return cues;
}

// The intro ends when the music stops and main sets text mode (the last part's exit refresh, at its exit test): the
// record then on screen.
double demoEnd(const Ctx& c) { return c.schedule->recordAt(c.schedule->music.stopTime); }
