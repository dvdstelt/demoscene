// The running order (timeline.h): reads the script at 0x453aa0, runs it against the music's positions as the main loop
// 0x4004e4 does (one read per iteration, at the retrace that starts it), and cuts the demo into runs of the parts by
// the start-up and set-up routines the entries call (hyper/re/PARTS.md "Script entries other than the writer's").
#include "hyper/timeline.h"

#include <algorithm>
#include <cmath>

#include "exe.h"
#include "music.h"

namespace hyper {
namespace {

// The parts' start-up and set-up routines (code addresses), and what each does to the part's counter [0x45db9c].
enum class Counter { Reset, Keep };
struct Start {
    uint32_t routine;
    const char* scene;
    uint32_t frame;      // the frame routine the part runs
    Counter counter;     // Reset: the counter starts from 0 at this entry; Keep: it goes on from the part's first run
};
constexpr Start kStarts[] = {
    {0x403dec, "space2", 0x403f68, Counter::Reset},
    {0x40629c, "forcemap", 0x406528, Counter::Reset},
    {0x401ebc, "room3", 0x402040, Counter::Reset},
    {0x407a28, "dmoykk2", 0x407bac, Counter::Reset},
    {0x4013ac, "hallu", 0x4017d8, Counter::Reset},
    {0x401634, "hallu", 0x4017d8, Counter::Keep},      // hallu set up again at 25:00
    {0x402178, "piikit2", 0x40245c, Counter::Reset},
    {0x4022ac, "piikit2", 0x40245c, Counter::Keep},    // piikit2 set up again at 27:00
    {0x407318, "meta1", 0x407578, Counter::Reset},
    {0x402e50, "holemap", 0x403bc4, Counter::Reset},
    {0x408060, "fil", 0x4084a8, Counter::Reset},
    {0x404b44, "mulju", 0x404f28, Counter::Reset},
    {0x408c9c, "mefis", 0x408d80, Counter::Reset},
    {0x408d0c, "mefis", 0x408d80, Counter::Reset},     // mefis again at 40:00, its counter from 0
    {0x408580, "blob", 0x408ac8, Counter::Reset},
    {0x407ce8, "ball2", 0x407f08, Counter::Reset},
    {0x407d9c, "ball2", 0x407f08, Counter::Keep},      // ball2 set up again at 40:50
    {0x40436c, "tvfin", 0x4045b8, Counter::Reset},
    {0x406620, "metamap", 0x4069bc, Counter::Reset},
};
// The parts' end routines: they clear the frame routine, so the last picture stays until the next part starts.
constexpr uint32_t kEnds[] = {0x404020, 0x4062f4, 0x4020c0, 0x407c60, 0x401878, 0x4024fc, 0x407640, 0x402f7c,
                              0x4081d4, 0x404bac, 0x408d20, 0x4086fc, 0x407fc0, 0x404628, 0x406a78};
constexpr uint32_t kClearRoutines = 0x4012bc;   // the last entry: clears the routines; the end marker follows
constexpr int kEndMarker = 1000;                // order 1000 ends the script (and the demo)
constexpr int kMaxEntries = 1024;

const Start* findStart(uint32_t routine) {
    for (const Start& s : kStarts)
        if (s.routine == routine) return &s;
    return nullptr;
}
bool isEnd(uint32_t routine) { return std::find(std::begin(kEnds), std::end(kEnds), routine) != std::end(kEnds); }

}  // namespace

int Timeline::iterationOf(int pos) const {
    // positions only grow, so the first iteration whose read has reached `pos` follows from the first row at or after
    // it; before the first row the player reports 0:00 from playAt
    double at = -1;
    if (pos <= 0) {
        at = music_->playAt;
    } else {
        for (const Soundtrack::Row& row : music_->rows)
            if (row.order * 64 + row.row >= pos) { at = row.at; break; }
        if (at < 0) return -1;
    }
    return std::max(1, int(std::ceil(at - kReadOffset)));
}

bool Timeline::build(const HyperExe& exe, const Soundtrack& music, std::string* err) {
    music_ = &music;
    script_.clear();
    segments_.clear();
    for (int i = 0; i < kMaxEntries; i++) {
        uint32_t a = kScript + uint32_t(i) * 28;
        ScriptEntry e{};
        e.index = i;
        e.order = int32_t(exe.u32(a));
        if (e.order >= kEndMarker) break;
        e.row = int32_t(exe.u32(a + 4));
        e.pos = e.order * 64 + e.row;
        e.type = int32_t(exe.u32(a + 8));
        e.routine = exe.u32(a + 12);
        for (int k = 0; k < 3; k++) e.arg[k] = int32_t(exe.u32(a + 16 + 4 * uint32_t(k)));
        e.iteration = iterationOf(e.pos);
        if (e.iteration < 0) {
            if (err) *err = "script entry " + std::to_string(i) + " lies after the end of the music";
            return false;
        }
        script_.push_back(e);
    }
    if (script_.empty() || script_.back().routine != kClearRoutines) {
        if (err) *err = "the script does not end as HYPER.exe's does";
        return false;
    }

    // Cut into runs: a start-up or set-up entry starts a run; an end entry stops the frame routine.
    std::vector<int> firstBase(sizeof kStarts / sizeof kStarts[0], -1);
    int part = 0;
    for (const ScriptEntry& e : script_) {
        if (const Start* s = findStart(e.routine)) {
            double startRec = e.record();
            if (!segments_.empty()) {
                segments_.back().end = startRec;
                if (segments_.back().stop > startRec || segments_.back().stop == 0) segments_.back().stop = startRec;
            }
            Segment g;
            g.scene = s->scene;
            g.part = ++part;
            g.routine = s->routine;
            g.frame = s->frame;
            g.start = startRec;
            g.entry = e.index;
            g.base = e.iteration;
            if (s->counter == Counter::Keep) {
                for (auto it = segments_.rbegin(); it != segments_.rend(); ++it)
                    if (it->scene == g.scene) { g.base = it->base; break; }
            }
            segments_.push_back(g);
        } else if (isEnd(e.routine) && !segments_.empty() && segments_.back().stop == 0) {
            segments_.back().stop = e.record();
        } else if (e.routine == kClearRoutines && !segments_.empty()) {
            end_ = e.record();
            segments_.back().end = end_;
            if (segments_.back().stop == 0 || segments_.back().stop > end_) segments_.back().stop = end_;
        }
    }
    for (Segment& g : segments_)
        if (g.stop == 0) g.stop = g.end;
    if (segments_.empty() || end_ <= 0) {
        if (err) *err = "the script starts no part";
        return false;
    }
    return true;
}

const Segment* Timeline::segmentAt(double r) const {
    for (const Segment& s : segments_)
        if (r >= s.start && r < s.end) return &s;
    return nullptr;
}

}  // namespace hyper
