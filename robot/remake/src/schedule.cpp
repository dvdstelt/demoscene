// The intro's clocks (schedule.h; robot/re/notes-core.md section 5, notes-music.md section 8): the refresh grid in the
// two video modes, the tick times with the ticks the parts' timer calibrations hold and lose, the parts' exits (main
// 0x3a725 calls them in turn) and the master volume of the first part's fade in and the last part's fade out.
#include "schedule.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "exe.h"

namespace {

constexpr double kTimerUnit = 320e-6;   // GUS timer 2: (256 - count) x 320 us

enum class Exit { Position, Volume };
struct PartRule {
    const char* scene;
    uint32_t entry;
    bool modeX;
    Exit exit;
    int exitPos;       // Exit::Position: leave when the position read (order * 64 + row) >= exitPos
    int testRefresh;   // the exit test of the frame drawn after the retrace wait of refresh j runs in refresh j + this
    double testLine;   // ... at this scan line (notes-core.md 4 and 5.4)
    int setupRefresh;  // the timer install (cli) comes in refresh X + this (part 1: refresh 211) ...
    double setupLine;  // ... at this line: the set-up's duration in the capture (notes-music.md 8.4)
};
// clang-format off
constexpr PartRule kParts[] = {
    {"particles", 0x5b4bc, false, Exit::Position, 0x12 * 64 + 0x3d, 1, 181.0, 0, 415.3},  // 12:3d, after the copy
    {"tunnel",    0x5e143, true,  Exit::Position, 0x1a * 64 + 0x3e, 0, 492.0, 0, 292.2},  // 1a:3e, after the wait
    {"voxel",     0x63069, true,  Exit::Position, 0x22 * 64 + 0x21, 0, 492.0, 0, 498.3},  // 22:21
    {"greetings", 0x61640, false, Exit::Position, 0x2b * 64,        1,  93.5, 6,  56.1},  // 2b:00, after the copy
    {"spotlight", 0x675a5, true,  Exit::Position, 0x33 * 64,        1, 310.0, 0, 119.6},  // 33:00, after the flip
    {"credits",   0x6a942, false, Exit::Position, 0x36 * 64 + 0x3a, 1,  93.5, 5, 504.3},  // 36:3a
    {"relief",    0x6b3a4, false, Exit::Volume,   0,                1,  68.6, 1, 284.8},  // master volume 0
};
// clang-format on

// The GUS timer-2 interrupts as they are served: overflows on the card's grid from the init, the windows in which
// interrupts are off (the first overflow in one is served at its end, a second is lost), each served tick writing
// its count, which the card loads at the next overflow.
struct Ticks {
    struct Window { double a, b; bool used = false; };
    const SongTicks* song = nullptr;
    std::vector<Window> windows;
    std::vector<double> time;   // served time of player tick j
    double overflow = 0;        // time of the last overflow looked at
    int reg = 0;                // the count register
    std::vector<std::pair<double, int>> writes;   // (time, count) written by served ticks, not yet in reg

    void until(double t) {      // every overflow up to time t
        for (;;) {
            // the card reloads at an overflow from the register as it is then
            while (!writes.empty() && writes.front().first < overflow) {
                reg = writes.front().second;
                writes.erase(writes.begin());
            }
            double next = overflow + (256 - reg) * kTimerUnit;
            if (next > t) return;
            overflow = next;
            double at = next;
            bool lost = false;
            for (Window& w : windows)
                if (next >= w.a && next < w.b) {
                    if (w.used) lost = true;
                    w.used = true;
                    at = w.b;
                }
            if (lost) continue;
            size_t j = time.size();
            if (j >= song->pos.size()) throw std::runtime_error("schedule: the song is shorter than the intro");
            time.push_back(at);
            writes.emplace_back(at, song->count[j]);
            std::stable_sort(writes.begin(), writes.end());
        }
    }
    // The tick served last at or before t (-1 if none).
    int tickAt(double t) {
        until(t);
        auto it = std::upper_bound(time.begin(), time.end(), t);
        return int(it - time.begin()) - 1;
    }
    int pos(double t) {
        int j = tickAt(t);
        return j < 0 ? -1 : song->pos[size_t(j)];
    }
};

}  // namespace

// ---------------------------------------------------------------- the refresh grid
bool RecordClock::isModeX(int k) const {
    if (k < first || t.empty()) return false;
    size_t i = std::min(size_t(k - first), modeX.size() - 1);
    return modeX[i] != 0;
}

double RecordClock::len(int k) const {
    if (k < first) return kLen13h;
    return isModeX(k) ? kLenX : kLenA;
}

double RecordClock::start(double kf) const {
    double fl = std::floor(kf);
    int k = int(fl);
    double base;
    if (k < first) {
        base = t.front() - double(first - k) * kLen13h;
    } else if (size_t(k - first) < t.size()) {
        base = t[size_t(k - first)];
    } else {   // past the grid: the last mode's length
        base = t.back() + double(k - first - int(t.size()) + 1) * len(first + int(t.size()) - 1);
    }
    return base + (kf - fl) * len(k);
}

double RecordClock::refreshAt(double time) const {
    if (time < t.front()) return double(first) - (t.front() - time) / kLen13h;
    auto it = std::upper_bound(t.begin(), t.end(), time);
    int i = int(it - t.begin()) - 1;
    int k = first + i;
    return double(k) + (time - t[size_t(i)]) / len(k);
}

int IntroSchedule::positionAtTime(double tm) const {
    const std::vector<double>& tt = music.tickTime;
    auto it = std::upper_bound(tt.begin(), tt.end(), tm);
    if (it == tt.begin() || !song) return -1;
    return song->pos[size_t(it - tt.begin()) - 1];
}

// ---------------------------------------------------------------- the schedule
IntroSchedule buildSchedule(const RobotExe& exe, const SongTicks& song, const std::vector<double>& busy) {
    IntroSchedule s;
    s.song = &song;
    s.music.initTime = 0.0;
    RecordClock& clk = s.clock;
    clk.first = kFirstRecord;
    clk.t = {kFirstRecordTime};
    clk.modeX = {0};
    // extend the grid in mode `mx` so that refresh k has a start and a length
    auto extend = [&](int k, bool mx) {
        while (clk.first + int(clk.t.size()) <= k + 1) {
            int last = clk.first + int(clk.t.size()) - 1;
            clk.t.push_back(clk.t.back() + clk.len(last));
            clk.modeX.push_back(mx ? 1 : 0);
        }
    };
    // from refresh X on, the grid is in mode `mx` (X itself already has the new length)
    auto switchMode = [&](int x, bool mx) {
        size_t n = size_t(x - clk.first) + 1;   // keep the starts up to refresh X
        clk.t.resize(n);
        clk.modeX.resize(n);
        clk.modeX[n - 1] = mx ? 1 : 0;
    };

    Ticks ticks;
    ticks.song = &song;
    ticks.reg = exe.u8(0x3f1fa);   // the GUS init 0x3f7a5 starts timer 2 with the count at 0x3f1fa (0xc2)
    auto handlerEnd = [&](int j) {
        double b = j >= 0 && size_t(j) < busy.size() ? busy[size_t(j)] : 0.0;
        return ticks.time[size_t(j)] + b;
    };
    // whether the main loop misses the retrace of refresh j: a tick's handler runs across both of its lines
    auto missed = [&](int j, double retrace) {
        double a = clk.at(j, retrace), b = clk.at(j, retrace + 2.0);
        int last = ticks.tickAt(b);
        for (int i = last; i >= 0 && ticks.time[size_t(i)] > a - 0.05; i--)
            if (ticks.time[size_t(i)] <= a && handlerEnd(i) >= b) return true;
        return false;
    };

    int x = kFirstRecord;   // part 1's set-up starts in refresh 211
    int volume = 0;         // the master volume [0x3d99c] (main 0x3a6e9: 0)
    for (const PartRule& rule : kParts) {
        PartSchedule p;
        p.scene = rule.scene;
        p.entry = rule.entry;
        p.modeX = rule.modeX;
        p.enter = x;
        if (&rule != &kParts[0]) switchMode(x, rule.modeX);
        const double retrace = rule.modeX ? kRetraceX : kRetraceA;
        // the timer calibration: interrupts off from the install to the end of the second retrace after it
        int si = x + rule.setupRefresh;
        extend(si + 4, rule.modeX);
        int r1 = rule.setupLine < retrace ? si : si + 1;
        double a = clk.at(si, rule.setupLine), b = clk.at(r1 + 1, retrace + 2.0);
        ticks.windows.push_back({a, b});
        s.holds.emplace_back(a, b);
        p.first = r1 + 2;

        // the callbacks and the exit
        int fade = 0, cnt = 0;   // the last part's [0x6cc36], [0x6cc3a]
        for (int c = 1;; c++) {
            int k = p.first + c - 1;   // the refresh of callback c
            if (c > 100000) throw std::runtime_error("schedule: a part never ends");
            extend(k + 2, rule.modeX);
            double tc = clk.at(k, retrace);
            int pos = ticks.pos(tc);
            int order = pos < 0 ? 0 : pos / 64;
            if (&rule == &kParts[0]) {   // 0x5ba4f: the fade in, +1 every 8 callbacks
                if (c % 8 == 0 && volume != 63) s.music.master.push_back({tc, ++volume});
            }
            if (rule.exit == Exit::Volume) {   // 0x6b67e: the fade out from order 0x3f, then the exit
                if (order >= 0x3f && ++cnt == 2) {
                    cnt = 0;
                    if (fade > 0) {
                        fade--;
                        if ((fade >> 3) != volume) s.music.master.push_back({tc, volume = fade >> 3});
                    }
                }
                if (order < 0x3d && fade < 0x200) fade += 2;
                if (volume == 0 && order >= 0x3f) {
                    p.end = k + rule.testRefresh;
                    break;
                }
                continue;
            }
            // the frame drawn after the wait of refresh k tests at (k + testRefresh, testLine), unless the wait was
            // missed
            int tk = k + rule.testRefresh;
            double tt = clk.at(tk, rule.testLine);
            if (!missed(k, retrace) && ticks.pos(tt) >= rule.exitPos) {
                p.end = tk;
                break;
            }
        }
        x = p.end;
        s.parts.push_back(p);
    }
    s.exitRefresh = x;
    s.music.stopTime = clk.at(x, kParts[std::size(kParts) - 1].testLine);
    extend(x + 2, false);
    ticks.until(s.music.stopTime);
    for (double t : ticks.time)
        if (t <= s.music.stopTime) s.music.tickTime.push_back(t);
    return s;
}
