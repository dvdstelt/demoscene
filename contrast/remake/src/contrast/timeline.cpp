// The running order (timeline.h): the nine parts' records from the module's sync rows and the parts' end conditions
// (contrast/re/PARTS.md; the part notes give each condition with its address).
#include "contrast/timeline.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "exe.h"

namespace contrast {

namespace {

// Load times the remake keeps (refreshes, measured in the capture at 100 MIPS; PARTS.md "Notes for the remake").
constexpr double kPart1Load = 28;      // part 1: start 19, the main loop's first iteration 47 (notes-intro.md 3.1)
constexpr double kPart9Load = 9;       // part 9: start 32334, the first iteration 32343 (notes-scenes.md section 1)

// When the parts poll the sync value in their main loops (refreshes after the iteration's retrace).
constexpr double kPart2Poll = 0.33;    // part 2 polls after its draw: the capture's events put it 0.22..0.43
                                       // refreshes after the retrace (notes-intro.md 4.3; the draw's time)

// End conditions (code constants of the parts' routines).
constexpr int kPart1Stages = 9;        // 0x11f89: stage 9 ...
constexpr int kPart1Fade = 127;        // ... and counter >= 127 (the fade out)
constexpr int kPart2Stages = 5;        // 0x12f2a: stage 4 (the fifth 2-to-0 edge) ...
constexpr int kPart2Fade = 253;        // ... and counter >= 253
// Parts 4 and 6 (notes-2d.md 2.7, 4.5): three sections each, with loads between them; the capture's lengths from
// the first iteration (A's counter 1) to the next part's first record, loads included (part 4: 113 refreshes before
// section C)
constexpr int kPart4Length = 2925;
constexpr int kPart6Length = 4367;
// Parts 3, 5, 7, 8 end at the first loop top with the counter at this value or more (notes-scenes.md section 9); the
// remake draws one frame per refresh, so that is the iteration of counter n exactly
constexpr int kPart3Count = 5950;
constexpr int kPart5Count = 6370;
constexpr int kPart7Count = 1650;      // part 7 tests it at the end of the iteration: the same record
constexpr int kPart8Count = 3360;

struct PartInfo {
    const char* scene;
    uint32_t routine;
    int sync;                          // the sync value its wait loop waits for (-1: none)
};
constexpr PartInfo kParts[9] = {
    {"twirl", 0x11720, -1},     {"bump", 0x127f0, 15},  {"cogs", 0x15bd0, 3},
    {"metaballs", 0x184a0, 4},  {"tunnel", 0x16130, 5}, {"bobs", 0x18ba0, 6},
    {"wireframe", 0x16644, 7},  {"chamber", 0x16a7c, 8}, {"meduse", 0x16cf0, -1},
};

}  // namespace

double seenBy(const Soundtrack::Row& row, double delay) { return std::floor(row.at - delay) + 1; }

std::vector<const Soundtrack::Row*> syncEdges(const Soundtrack& music, int prev, int value, double from) {
    std::vector<const Soundtrack::Row*> out;
    int last = -1;
    for (const Soundtrack::Row& row : music.rows) {
        if (row.at >= from && row.sync == value && last != value && (prev < 0 || last == prev)) out.push_back(&row);
        last = row.sync;
    }
    return out;
}

bool Timeline::build(const ContrastExe&, const Soundtrack& music, std::string* err) {
    auto fail = [&](const char* m, int part) {
        if (err) {
            char b[160];
            std::snprintf(b, sizeof b, "the running order: part %d: %s", part, m);
            *err = b;
        }
        return false;
    };
    segs_.clear();
    double start = Soundtrack::kStartRecord;   // part 1 starts with the music (main 0x10564: the call after
                                               // midasPlayModule)
    for (int p = 1; p <= 9; p++) {
        const PartInfo& info = kParts[p - 1];
        Segment s;
        s.scene = info.scene;
        s.part = p;
        s.routine = info.routine;
        s.start = start;
        if (info.sync >= 0) {
            // the wait loop: the first row at or after the part's start that sets the value (a value already set
            // when the wait begins ends it at once)
            const Soundtrack::Row* row = music.syncRow(info.sync, start);
            if (!row) return fail("its sync value never comes", p);
            s.first = std::max(start, seenBy(*row, 0));
        } else {
            s.first = start + (p == 1 ? kPart1Load : kPart9Load);
        }
        switch (p) {
        case 1: {   // ends 127 refreshes into stage 9, which the ninth 1-to-0 edge starts (notes-intro.md 3.3)
            auto edges = syncEdges(music, 1, 0, s.first);
            if (int(edges.size()) < kPart1Stages) return fail("fewer than nine stages", p);
            s.end = seenBy(*edges[kPart1Stages - 1], 0) + kPart1Fade + 1;
            break;
        }
        case 2: {   // ends 253 refreshes into stage 4, which the fifth 2-to-0 edge starts (notes-intro.md 4.3)
            auto edges = syncEdges(music, 2, 0, s.first);
            if (int(edges.size()) < kPart2Stages) return fail("fewer than five stages", p);
            s.end = seenBy(*edges[kPart2Stages - 1], kPart2Poll) + kPart2Fade + 1;
            break;
        }
        case 3: s.end = s.first + kPart3Count; break;
        case 4: s.end = s.first + kPart4Length; break;
        case 5: s.end = s.first + kPart5Count; break;
        case 6: s.end = s.first + kPart6Length; break;
        case 7: s.end = s.first + kPart7Count; break;
        case 8: s.end = s.first + kPart8Count; break;
        case 9: {   // returns when it sees sync 13 (0x1714a); main stops the music (notes-core.md section 1)
            const Soundtrack::Row* row = music.syncRow(13, s.first);
            if (!row) return fail("no sync 13", p);
            s.end = seenBy(*row, 0);
            break;
        }
        }
        if (s.end <= s.first) return fail("it ends before it begins", p);
        segs_.push_back(s);
        start = s.end;
    }
    end_ = start;
    return true;
}

const Segment* Timeline::segmentAt(double r) const {
    for (const Segment& s : segs_)
        if (r >= s.start && r < s.end) return &s;
    return nullptr;
}

}  // namespace contrast
