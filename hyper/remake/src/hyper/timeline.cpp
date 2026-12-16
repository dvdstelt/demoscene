// The running order (timeline.h): reads the script at 0x453aa0, runs it against the music's positions as the main loop
// 0x4004e4 does (one read per pass, at the instants of the capture's schedule frame_steps.h), and cuts the demo into
// runs of the parts by the start-up and set-up routines the entries call (hyper/re/PARTS.md "Script entries other than
// the writer's").
#include "hyper/timeline.h"

#include <algorithm>
#include <cmath>

#include "exe.h"
#include "hyper/frame_steps.h"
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

// The capture's passes from frame_steps.h.
std::vector<Pass> schedule() {
    namespace fs = frame_steps;
    std::vector<Pass> out(size_t(fs::kPasses));
    int c = fs::kFirstCounter;
    for (int j = 0; j < fs::kPasses; j++) {
        Pass& p = out[size_t(j)];
        p.dt = fs::kSteps[j] - '0';
        c += p.dt;
        p.c = c;
        p.read = kReadOffset + c + fs::kRead[j] / 5250.0;
        p.shown = c + kFirstRecord + (fs::kShown[j] - '1');
    }
    return out;
}

}  // namespace

bool Timeline::build(const HyperExe& exe, const Soundtrack& music, std::string* err) {
    music_ = &music;
    script_.clear();
    segments_.clear();
    passes_ = schedule();
    const int n = int(passes_.size());
    // the pictures the capture shows: per record the last pass flipped before it
    knotR_.clear();
    knotX_.clear();
    for (int j = 0; j < n; j++) {
        if (j + 1 < n && passes_[size_t(j + 1)].shown <= passes_[size_t(j)].shown) continue;   // never shown
        knotR_.push_back(passes_[size_t(j)].shown);
        knotX_.push_back(passes_[size_t(j)].c);
    }

    // the entries, each in the first pass whose read has reached its position
    int j = 0;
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
        while (j < n && music.scriptPosAt(passes_[size_t(j)].read) < e.pos) j++;
        if (j >= n) {
            if (err) *err = "script entry " + std::to_string(i) + " lies after the capture's last pass";
            return false;
        }
        e.pass = j;
        e.iteration = passes_[size_t(j)].c;
        e.record = j + 1 < n ? passes_[size_t(j + 1)].shown : passes_[size_t(j)].shown + 1;
        script_.push_back(e);
    }
    if (script_.empty() || script_.back().routine != kClearRoutines) {
        if (err) *err = "the script does not end as HYPER.exe's does";
        return false;
    }

    // Cut into runs: a start-up or set-up entry starts a run; an end entry stops the frame routine.
    auto stopAt = [&](Segment& g, const ScriptEntry& e) {
        g.lastPass = e.pass;
        g.stop = e.record;
    };
    size_t nextBase = 0;
    const size_t nBases = sizeof frame_steps::kBases / sizeof frame_steps::kBases[0];
    int part = 0;
    for (const ScriptEntry& e : script_) {
        if (const Start* s = findStart(e.routine)) {
            if (!segments_.empty()) {
                Segment& prev = segments_.back();
                prev.end = e.record;
                if (prev.stop == 0) stopAt(prev, e);
            }
            Segment g;
            g.scene = s->scene;
            g.part = ++part;
            g.routine = s->routine;
            g.frame = s->frame;
            g.start = e.record;
            g.firstPass = e.pass + 1;
            g.entry = e.index;
            if (nextBase >= nBases || frame_steps::kBases[nextBase].frame != s->frame) {
                if (err) *err = "the capture's counter bases do not match the script at entry " + std::to_string(e.index);
                return false;
            }
            g.base = frame_steps::kBases[nextBase++].base;
            if (s->counter == Counter::Keep) {
                for (auto it = segments_.rbegin(); it != segments_.rend(); ++it)
                    if (it->scene == g.scene) {
                        if (it->base != g.base) {
                            if (err) *err = "the capture's counter base of " + g.scene + " changes on resuming";
                            return false;
                        }
                        break;
                    }
            }
            segments_.push_back(g);
        } else if (isEnd(e.routine) && !segments_.empty() && segments_.back().stop == 0) {
            stopAt(segments_.back(), e);
        } else if (e.routine == kClearRoutines && !segments_.empty()) {
            end_ = e.record;
            segments_.back().end = end_;
            if (segments_.back().stop == 0) stopAt(segments_.back(), e);
        }
    }
    if (segments_.empty() || end_ <= 0 || nextBase != nBases) {
        if (err) *err = "the script starts no part, or other parts than the capture";
        return false;
    }
    return true;
}

int Timeline::passOf(double x) const {
    auto it = std::upper_bound(passes_.begin(), passes_.end(), x, [](double v, const Pass& p) { return v < p.c; });
    return it == passes_.begin() ? 0 : int(it - passes_.begin()) - 1;
}

double Timeline::iteration(double r) const {
    if (knotR_.empty()) return r - kFirstRecord;
    auto it = std::upper_bound(knotR_.begin(), knotR_.end(), r);
    if (it == knotR_.begin()) return knotX_.front() + (r - knotR_.front());
    size_t k = size_t(it - knotR_.begin()) - 1;
    if (k + 1 >= knotR_.size()) return knotX_[k] + (r - knotR_[k]);
    return knotX_[k] + (r - knotR_[k]) * (knotX_[k + 1] - knotX_[k]) / (knotR_[k + 1] - knotR_[k]);
}

double Timeline::recordOf(double x) const {
    if (knotX_.empty()) return x + kFirstRecord;
    auto it = std::upper_bound(knotX_.begin(), knotX_.end(), x);
    if (it == knotX_.begin()) return knotR_.front() + (x - knotX_.front());
    size_t k = size_t(it - knotX_.begin()) - 1;
    if (k + 1 >= knotX_.size()) return knotR_[k] + (x - knotX_[k]);
    return knotR_[k] + (x - knotX_[k]) * (knotR_[k + 1] - knotR_[k]) / (knotX_[k + 1] - knotX_[k]);
}

double Timeline::readAt(double x) const {
    if (passes_.empty()) return kReadOffset + x;
    int j = passOf(x);
    const Pass& p = passes_[size_t(j)];
    if (j + 1 >= int(passes_.size())) return p.read + (x - p.c);
    const Pass& q = passes_[size_t(j + 1)];
    return p.read + (x - p.c) * (q.read - p.read) / (q.c - p.c);
}

const Segment* Timeline::segmentAt(double r) const {
    for (const Segment& s : segments_)
        if (r >= s.start && r < s.end) return &s;
    return nullptr;
}

}  // namespace hyper
