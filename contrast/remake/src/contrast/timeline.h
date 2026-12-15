// The running order: Contrast's nine parts with the records at which they start, begin counting and end
// (contrast/re/PARTS.md, notes-core.md sections 1 and 8), worked out from the module's sync rows (music.h).
//
// Main (0x10564) calls the parts one after another; nothing is drawn between them. A part loads and sets itself up
// (the screen black), then most wait in a tight loop for a sync value of the module (XM effect W), set the refresh
// counter [0x44e20] to 0 and run their main loop: one iteration per frame, each starting at a retrace. A part ends when
// its own condition holds (a counter, a number of sync edges); the next part starts at the next record. The remake
// runs every load in no time, except where a part starts counting after its load: there it keeps the capture's load
// time (part 1's 27 refreshes, part 9's), as PARTS.md advises.
//
// Records: record k is the frame on screen from the retrace of refresh period k (contrast/re/full.frames); the
// remake's refresh r shows record floor(r), its motion evaluated at r. A main-loop iteration starts at a retrace,
// copies the frame the previous iteration drew to the screen with the palette for this record, draws the next frame
// and polls the module's sync value, before or after its draw (each part's notes say which).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "music.h"

class ContrastExe;

namespace contrast {

struct Segment {
    std::string scene;             // the scene that draws it (REGISTER_SCENE name)
    int part = 0;                  // 1..9, in the order main calls them
    uint32_t routine = 0;          // the part's routine in CONTRAST.EXE
    double start = 0, end = 0;     // records [start, end): from the part's first record (its load, black) to the
                                   // next part's first record
    double first = 0;              // the record of the main loop's first iteration: the counter [0x44e20] reads
                                   // 1 there, and k - first + 1 in the iteration of record k
};

// The record of the main-loop iteration that first sees a row's sync value, for a part that polls it `delay`
// refreshes after the iteration's retrace (0: at the iteration's start or in a tight wait loop; after the draw: the
// draw's time in the capture). Iteration k polls at the instant k + delay of the record scale (Soundtrack::Row::at).
double seenBy(const Soundtrack::Row& row, double delay);

// The rows at or after `from` (record scale, by their tick instants) whose tick changes the sync value from `prev`
// to `value` (prev -1: from any other value).
std::vector<const Soundtrack::Row*> syncEdges(const Soundtrack& music, int prev, int value, double from);

class Timeline {
public:
    bool build(const ContrastExe& exe, const Soundtrack& music, std::string* err);

    const std::vector<Segment>& segments() const { return segs_; }
    const Segment* segmentAt(double r) const;
    const Segment& part(int n) const { return segs_[size_t(n - 1)]; }
    double begin() const { return segs_.empty() ? 0 : segs_.front().start; }   // record 19: the music starts
    double end() const { return end_; }       // the record after the last one: main stops the music (text mode)

private:
    std::vector<Segment> segs_;
    double end_ = 0;
};

}  // namespace contrast
