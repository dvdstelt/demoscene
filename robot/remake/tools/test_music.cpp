// test_music: checks the soundtrack code (src/modplay.cpp, src/gf1.cpp, src/music.cpp) and the tick times of
// src/schedule.cpp against the capture and the Python model robot/re/models/music/robotplay.py (see
// robot/re/notes-music.md and the README in robot/re/models/music).
//
// Build: cmake --build <build dir> --target test_music   (not part of the default build)
//
// Usage: test_music [--re DIR] [options]
//   --re DIR        robot/re: reads DIR/../original/RELIGION.EXE and the capture DIR/full.gus, full.dram, full.ticks
//                   (default: the source tree's robot/re)
//   --exe F, --gus F, --dram F, --ticks F   override single files ("" skips the checks that need it)
//   --pywav F       the mix at the GF1's own rate against the WAV of `robotplay.py --wav F` (16-bit, 0.9 / peak;
//                   default: DIR/models/music/robot_music.wav if it exists, "" skips it)
//   --wav F         write the soundtrack (48 kHz stereo 16-bit)
//   --out-gus F     write the register log of the capture-schedule run
//   --bench N       time the start-up's music work (songTicks, buildSchedule, handlerTimes, buildSchedule,
//                   renderSoundtrack) N times (best)
//
// Checks:
//   1. the player with the capture's interrupt service times (the `irq` lines of full.gus) and the master volume of
//      the parts' callbacks at the capture's refreshes: the GUS register log from the GUS init to the stop line by
//      line against full.gus, the GUS DRAM after the upload against full.dram, and the music position (order, row,
//      tick countdown) after every timer interrupt against full.ticks;
//   2. songTicks (the positions and timer counts the schedule is computed from) against that run;
//   3. the tick-time rule of notes-music.md section 8 (the GUS timer's grid from the init, the counts the ticks write,
//      the parts' calibration windows of a real PC; tickRule below) against the capture: every timer overflow of the
//      capture on the rule's grid, every late interrupt explained; then schedule.cpp against the rule (tick times,
//      master volume steps; schedule.cpp's times are compared from its GUS init, which may be its program time 0), on
//      main's sequence buildSchedule(exe, song, {}), handlerTimes on it, buildSchedule with those; handlerTimes against
//      the capture-schedule run's handler times (modplay::Run timerDone - timerServed);
//   4. the player on the rule's schedule (ramp IRQs at the card model's ramp ends): its register log against full.gus
//      without the irq lines' times (as robotplay.py --hw), and the player on schedule.cpp's schedule against that;
//   5. the soundtrack (on schedule.cpp's schedule if it follows the rule, else on the rule's): render time, level,
//      clipping, silence; per-tick RMS against robotplay.py's WAV;
//   6. the mix at the card's own rate on robotplay.py's hardware schedule (the rule) against its WAV, sample by sample.
// The checks of schedule.cpp are counted apart: the last two lines give the verdict for the music code and for
// schedule.cpp; the exit status is the music code's.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "exe.h"
#include "gf1.h"
#include "modplay.h"
#include "music.h"
#include "schedule.h"

#ifndef ROBOT_RE_DIR
#define ROBOT_RE_DIR "../../re"
#endif

namespace {

// The capture's GUS init (timer 2 starts with count 0xc2): robotplay.py T_INIT, measured in the capture.
constexpr double kInitTime = 3.003305;
// The parts' timer calibrations as traced in the capture (robotplay.py HOLDS_HW, notes-music.md section 8.4): from
// the calibration's `cli` to the end of the second vertical retrace that starts after it, per part 5b4bc, 5e143,
// 63069, 61640, 675a5, 6a942, 6b3a4. A timer overflow in a window is served at its end; a second one is lost.
constexpr double kHolds[][2] = {{3.023901, 3.041641},     {69.568505, 69.591600},   {99.133107, 99.166400},
                                {127.036369, 127.065637}, {158.252492, 158.281074}, {187.840035, 187.871735},
                                {202.178705, 202.200632}};
constexpr uint32_t kCount0Addr = 0x3f1fa;  // u8 0xc2: the init's timer-2 count
constexpr uint32_t kFadeInAddr = 0x3feb4;  // u32: the first part's callback counter (master + 1 every 8th)
constexpr uint32_t kLevelAddr = 0x6cc36;   // u32: the last part's level (master = level >> 3)
constexpr uint32_t kDivAddr = 0x6cc3a;     // u32: the last part's callback counter (level - 1 every 2nd)
const char* const kFirstPart = "5b4bc";    // callback 0x5ba32: the fade in
const char* const kLastPart = "6b3a4";     // callback 0x6b67e: the fade out

bool readBytes(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

std::vector<std::string> splitLines(const std::string& s) {
    std::vector<std::string> v;
    size_t a = 0;
    while (a < s.size()) {
        size_t b = s.find('\n', a);
        if (b == std::string::npos) b = s.size();
        v.push_back(s.substr(a, b - a));
        a = b + 1;
    }
    return v;
}

std::vector<std::string> logLines(const std::string& path) {
    std::vector<uint8_t> raw;
    std::vector<std::string> v;
    if (!readBytes(path, raw)) return v;
    for (std::string& s : splitLines(std::string(raw.begin(), raw.end())))
        if (!s.empty() && s[0] != '#') v.push_back(std::move(s));
    return v;
}

double since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

bool ok = true, schedOk = true;

void report(bool good, const char* what, const std::string& detail, bool schedule = false) {
    std::printf("%-9s %s: %s\n", good ? "OK" : "MISMATCH", what, detail.c_str());
    std::fflush(stdout);
    (schedule ? schedOk : ok) &= good;
}

std::string fmt(const char* f, ...) {
    char b[4096];
    va_list a;
    va_start(a, f);
    std::vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}

bool writeWav(const std::string& path, const std::vector<int16_t>& pcm, int rate) {
    std::ofstream f(path, std::ios::binary);
    auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };  // (little-endian hosts)
    auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    const uint32_t bytes = uint32_t(pcm.size() * 2);
    f.write("RIFF", 4);
    u32(36 + bytes);
    f.write("WAVEfmt ", 8);
    u32(16);
    u16(1);
    u16(2);
    u32(uint32_t(rate));
    u32(uint32_t(rate) * 4);
    u16(4);
    u16(16);
    f.write("data", 4);
    u32(bytes);
    f.write(reinterpret_cast<const char*>(pcm.data()), std::streamsize(bytes));
    return bool(f);
}

bool readWav16(const std::string& path, std::vector<int16_t>& out) {
    std::vector<uint8_t> raw;
    if (!readBytes(path, raw) || raw.size() < 12) return false;
    size_t at = 12;
    while (at + 8 <= raw.size()) {
        uint32_t sz;
        std::memcpy(&sz, &raw[at + 4], 4);
        if (!std::memcmp(&raw[at], "data", 4)) {
            size_t len = std::min<size_t>(sz, raw.size() - at - 8);
            out.resize(len / 2);
            std::memcpy(out.data(), &raw[at + 8], out.size() * 2);
            return true;
        }
        at += 8 + sz + (sz & 1);
    }
    return false;
}

// the `irq` lines of a full.gus-format log: kind and time
std::vector<modplay::CaptureIrq> readIrqs(const std::vector<std::string>& lines) {
    std::vector<modplay::CaptureIrq> out;
    for (const std::string& ln : lines) {
        int tick;
        char kind;
        double t;
        if (std::sscanf(ln.c_str(), "%d irq %c %lf", &tick, &kind, &t) == 3) out.push_back({kind, t});
    }
    return out;
}

// a log line without the time of an irq line
std::string noTime(const std::string& s) {
    const size_t i = s.find(" irq ");
    return i == std::string::npos ? s : s.substr(0, i + 6);
}

// One record of full.ticks: frame, start time, position after the last timer interrupt, timer interrupts served,
// the part running, IRQ 0 interrupts so far and the video mode.
struct Record {
    long frame = 0, order = 0, row = 0, cnt = 0, g = 0, irq0 = 0;
    double time = 0;
    std::string part, mode;
};

std::vector<Record> readRecords(const std::string& path) {
    std::vector<Record> out;
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        Record r;
        char part[32], start[32], mode[32];
        long flips;
        if (std::sscanf(line.c_str(), "%ld %lf %ld %ld %ld %ld %31s %31s %ld %ld %31s", &r.frame, &r.time, &r.order,
                        &r.row, &r.cnt, &r.g, part, start, &flips, &r.irq0, mode) != 11)
            continue;
        r.part = part;
        r.mode = mode;
        out.push_back(r);
    }
    return out;
}

// The parts' retrace callbacks of the capture: one in each refresh whose IRQ 0 count rises, at the start of that
// refresh's vertical retrace (mode A 320x200: line 442 of 808-dot lines; mode B 320x240: line 490 of 800-dot lines;
// robotplay.py capture_callbacks).
struct Callback {
    double t;
    std::string part;
};
std::vector<Callback> callbacks(const std::vector<Record>& recs, std::string* err) {
    std::vector<Callback> out;
    long prev = 0;
    for (const Record& r : recs) {
        if (r.irq0 > prev) {
            if (r.irq0 != prev + 1) *err = fmt("two IRQ 0 in refresh %ld", r.frame);
            const bool b = r.mode == "320x240x";
            out.push_back({r.time + (b ? 490.0 * 800 : 442.0 * 808) / 25.175e6, r.part});
        }
        prev = r.irq0;
    }
    return out;
}

// The master volume [0x3d99c] as main and the parts' callbacks set it (robotplay.py class Master): 0 from main
// 0x3a6e9; the first part's callback 0x5ba32 adds 1 every 8th callback up to 63; the last part's callback 0x6b67e
// raises its level by 2 (to 0x200) while the order is below 0x3d, and from order 0x3f on lowers it by 1 every 2nd
// callback and sets the master to level >> 3. (The second and the last part also set 63 at their entry, which changes
// nothing in this run.) Each callback sees the order after the last tick served at or before it. Returns the changes
// (time, master from then on).
std::vector<std::pair<double, int>> masterSteps(const RobotExe& exe, const std::vector<Callback>& cbs,
                                                const std::vector<double>& tickTime, const std::vector<int>& pos) {
    std::vector<std::pair<double, int>> out;
    int master = 0;
    uint32_t fadein = exe.u32(kFadeInAddr), level = exe.u32(kLevelAddr), div = exe.u32(kDivAddr);
    for (const Callback& c : cbs) {
        if (c.part == kFirstPart) {
            fadein = (fadein + 1) & 7;
            if (fadein == 0 && master != 0x3f) out.push_back({c.t, ++master});
        } else if (c.part == kLastPart) {
            const size_t n = size_t(std::upper_bound(tickTime.begin(), tickTime.end(), c.t) - tickTime.begin());
            const int order = int(int8_t(n ? pos[n - 1] / 64 : 0));  // (s8) [0x3d986]
            if (order >= 0x3f && ++div == 2) {
                div = 0;
                if (int32_t(level) > 0) {
                    level--;
                    if (int(level >> 3) != master) out.push_back({c.t, master = int(level >> 3)});
                }
            }
            if (order < 0x3d && level < 0x200) level += 2;
        }
    }
    return out;
}

int masterAt(const std::vector<std::pair<double, int>>& m, double t) {
    int v = 0;
    for (const auto& s : m)
        if (s.first < t) v = s.second;
    return v;
}

// The tick-time rule (notes-music.md section 8): GUS timer 2 starts at the init with the count 0xc2 and overflows
// every (256 - count) x 320 us, reloading the count register at each overflow; player tick j (from the first
// overflow on) writes the count song.count[j] when it is served. An overflow inside a calibration window is served at
// the window's end, and the overflows that come before that service are lost. Card arithmetic as gf1.cpp.
struct Rule {
    std::vector<double> tick;      // service time of player tick j
    std::vector<double> overflow;  // its overflow
    int held = 0, lost = 0;
    double next = 0;               // the overflow after the last tick
};
// The tick rule (notes-music.md section 8.1) with the calibration windows `holds` (capture times).
using Holds = std::vector<std::pair<double, double>>;
Holds captureHolds() {
    Holds h;
    for (const auto& w : kHolds) h.emplace_back(w[0], w[1]);
    return h;
}
Rule tickRule(const SongTicks& song, int count0, double initTime, size_t n, const Holds& holds) {
    Rule r;
    int reg = count0;
    double next = initTime + (256 - reg) * 320e-6;
    while (r.tick.size() < n && r.tick.size() < song.count.size()) {
        const double t = next;
        next += (256 - reg) * 320e-6;
        double s = t;
        for (const auto& h : holds)
            if (t >= h.first && t < h.second) s = h.second;
        r.held += s > t;
        for (; next <= s; r.lost++) next += (256 - reg) * 320e-6;
        reg = song.count[r.tick.size()];
        r.tick.push_back(s);
        r.overflow.push_back(t);
    }
    r.next = next;
    return r;
}

// the player on a schedule of tick times; returns its register log
std::string runOn(const RobotExe& exe, const MusicSchedule& ms, bool stopAtOverflow, modplay::Run& r, int& lost) {
    gus::Card card;
    std::string log;
    log.reserve(size_t(8) << 20);
    card.log = &log;
    modplay::Options opt;
    opt.initTime = ms.initTime;
    opt.tickTime = &ms.tickTime;
    opt.stopTime = stopAtOverflow ? -1.0 : ms.stopTime;
    opt.master = [&](double t) { return masterAt(ms.master, t); };
    modplay::run(exe, card, opt, r);
    lost = card.lost;
    return log;
}

}  // namespace

int main(int argc, char** argv) {
    std::string re = ROBOT_RE_DIR, exePath, gusRef, dramRef, ticksRef, pyWav, outWav, outGus;
    bool setExe = false, setGus = false, setDram = false, setTicks = false, setPyWav = false;
    int bench = 1;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "%s needs a value\n", a.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--re") re = next();
        else if (a == "--exe") exePath = next(), setExe = true;
        else if (a == "--gus") gusRef = next(), setGus = true;
        else if (a == "--dram") dramRef = next(), setDram = true;
        else if (a == "--ticks") ticksRef = next(), setTicks = true;
        else if (a == "--pywav") pyWav = next(), setPyWav = true;
        else if (a == "--wav") outWav = next();
        else if (a == "--out-gus") outGus = next();
        else if (a == "--bench") bench = std::max(1, std::atoi(next().c_str()));
        else {
            std::fprintf(stderr, "unknown option %s (see the comment at the top of tools/test_music.cpp)\n", a.c_str());
            return 2;
        }
    }
    if (!setExe) exePath = re + "/../original/RELIGION.EXE";
    if (!setGus) gusRef = re + "/full.gus";
    if (!setDram) dramRef = re + "/full.dram";
    if (!setTicks) ticksRef = re + "/full.ticks";
    if (!setPyWav) {
        pyWav = re + "/models/music/robot_music.wav";
        if (!std::ifstream(pyWav)) pyWav.clear();
    }
    RobotExe exe;
    std::string err;
    if (!exe.load(exePath, &err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    const int count0 = exe.u8(kCount0Addr);
    constexpr int kSongTicks = 14000;  // more than the intro plays (12807 in the capture)

    // the song's positions and counts (what the schedule is computed from)
    SongTicks song;
    try {
        song = songTicks(exe, kSongTicks);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "songTicks: %s\n", e.what());
        return 1;
    }
    // the capture's refreshes: the parts' callbacks (the master volume)
    const std::vector<Record> recs = ticksRef.empty() ? std::vector<Record>{} : readRecords(ticksRef);
    std::vector<Callback> cbs;
    if (!recs.empty()) {
        std::string e;
        cbs = callbacks(recs, &e);
        if (!e.empty()) report(false, "full.ticks", e);
    } else if (!ticksRef.empty()) {
        report(false, "full.ticks", "cannot read " + ticksRef);
    }

    // ---- 1. the player with the capture's interrupt service times ----
    const std::vector<std::string> ref = gusRef.empty() ? std::vector<std::string>{} : logLines(gusRef);
    const std::vector<modplay::CaptureIrq> irqs = readIrqs(ref);
    std::vector<double> capTick;  // the capture's service time of player tick j (timer interrupt j + 1)
    for (const auto& q : irqs)
        if (q.kind == 't') capTick.push_back(q.time);
    std::vector<std::pair<double, int>> capMaster;  // the callbacks' master volume on the capture's tick times
    modplay::Run run;
    if (!irqs.empty()) {
        capMaster = masterSteps(exe, cbs, capTick, song.pos);
        gus::Card card;
        std::string log;
        log.reserve(size_t(8) << 20);
        card.log = &log;
        modplay::Options opt;
        opt.initTime = kInitTime;
        opt.capture = &irqs;
        opt.master = [&](double t) { return masterAt(capMaster, t); };
        auto t0 = std::chrono::steady_clock::now();
        try {
            modplay::run(exe, card, opt, run);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "player: %s\n", e.what());
            return 1;
        }
        std::printf("player (capture schedule): %d interrupts, %zu timer, %zu log bytes in %.1f ms\n", run.irqs,
                    run.pos.size(), log.size(), since(t0) * 1e3);
        if (!outGus.empty()) std::ofstream(outGus, std::ios::binary).write(log.data(), std::streamsize(log.size()));
        const std::vector<std::string> mine = splitLines(log);
        size_t n = std::min(mine.size(), ref.size()), i = 0;
        while (i < n && mine[i] == ref[i]) i++;
        if (i == n && mine.size() == ref.size())
            report(true, "full.gus", fmt("%zu lines (register and port writes, irq lines with their times), identical "
                                         "(GUS init to stop)", ref.size()));
        else
            report(false, "full.gus", fmt("%zu vs %zu lines, first difference at line %zu: '%s' vs '%s'", mine.size(),
                                          ref.size(), i + 2, i < mine.size() ? mine[i].c_str() : "-",
                                          i < ref.size() ? ref[i].c_str() : "-"));
        size_t up = 0;
        for (const auto& s : capMaster) up += s.first < 100;
        const size_t down = capMaster.size() - up;
        report(run.early == 0 && card.lost == 2 && run.notes == 6730 && run.retriggers == 19 && run.ramps == 6749 &&
                   up == 63 && down == 63,
               "interrupts",
               fmt("%d (%zu timer), %d served more than 1.5 us after their event (max %.3f ms), %d before it; %d timer "
                   "overflows lost; %d note starts, %d retriggers, %d ramps; master volume 0 -> 63 in %zu steps "
                   "(%.4f .. %.4f s), 63 -> 0 in %zu steps (%.4f .. %.4f s)",
                   run.irqs, run.pos.size(), run.late, run.maxLate * 1e3, run.early, card.lost, run.notes,
                   run.retriggers, run.ramps, up, up ? capMaster.front().first : 0.0,
                   up ? capMaster[up - 1].first : 0.0, down, down ? capMaster[up].first : 0.0,
                   down ? capMaster.back().first : 0.0));
        if (!dramRef.empty()) {
            std::vector<uint8_t> d;
            if (!readBytes(dramRef, d)) {
                report(false, "full.dram", "cannot read " + dramRef);
            } else {
                size_t diff = 0, m = std::min(d.size(), card.dram().size());
                for (size_t k = 0; k < m; k++) diff += d[k] != card.dram()[k];
                report(diff == 0 && d.size() == card.dram().size(), "full.dram",
                       fmt("%zu bytes, %zu differ (samples 0..0x%x, probe bytes 0x3ffff, 0x7ffff, 0xbffff, 0xfffff)",
                           d.size(), diff, unsigned(run.dramEnd)));
            }
        }
    } else if (!gusRef.empty()) {
        report(false, "full.gus", "cannot read " + gusRef);
    }
    if (!recs.empty() && !irqs.empty()) {
        size_t n = 0, n0 = 0, bad = 0;
        long firstBad = -1;
        for (const Record& r : recs) {
            if (size_t(r.g) > run.pos.size()) continue;
            const modplay::Position c{int(r.order), int(r.row), int(r.cnt)};
            const modplay::Position& m = r.g ? run.pos[size_t(r.g - 1)] : run.prestart;
            (r.g ? n : n0)++;
            if (m != c && bad++ == 0) firstBad = r.frame;
        }
        report(n > 0 && bad == 0, "full.ticks",
               fmt("position (order, row, countdown) after the last timer interrupt of %zu capture records and before "
                   "the first of %zu, %zu differ%s",
                   n, n0, bad, bad ? fmt(" (first: record %ld)", firstBad).c_str() : ""));
    }

    // ---- 2. songTicks against the run ----
    if (!run.pos.empty()) {
        size_t n = 0, bad = 0, rows = 0, badCount = 0, counts = 0;
        for (size_t j = 0; j < song.pos.size() && j < run.pos.size(); j++, n++) {
            const modplay::Position& p = run.pos[j];
            bad += song.pos[j] != p.order * 64 + p.row;
            rows += song.newRow[j];
        }
        // the count each tick writes: the r47 line of timer interrupt j + 1 in the capture
        for (const std::string& ln : ref) {
            int tick, voice;
            unsigned val;
            if (std::sscanf(ln.c_str(), "%d v%d r47 %x", &tick, &voice, &val) == 3 && tick >= 1 &&
                size_t(tick) <= song.count.size()) {
                counts++;
                badCount += song.count[size_t(tick - 1)] != val;
            }
        }
        report(bad == 0 && badCount == 0 && counts == run.pos.size(), "songTicks",
               fmt("%zu player ticks (%zu rows) against the capture-schedule run: %zu positions differ; timer counts "
                   "against the capture's %zu r47 writes: %zu differ",
                   n, rows, bad, counts, badCount));
    }

    // ---- 3. the tick-time rule against the capture, schedule.cpp against the rule ----
    const size_t nTicks = capTick.empty() ? size_t(modplay::kCaptureTicks) : capTick.size();
    const Rule rule = tickRule(song, count0, kInitTime, nTicks, captureHolds());
    // how long each player tick's handler runs after it is served (it waits for the ramp IRQs of the tick's new
    // notes): from the capture-schedule run, for buildSchedule
    std::vector<double> busy;
    for (size_t j = 0; j < std::min(run.timerDone.size(), run.timerServed.size()); j++)
        busy.push_back(run.timerDone[j] - run.timerServed[j]);
    MusicSchedule hw;  // the rule as a schedule (robotplay.py --hw / --wav)
    hw.initTime = kInitTime;
    hw.tickTime = rule.tick;
    hw.master = masterSteps(exe, cbs, rule.tick, song.pos);
    hw.stopTime = rule.next;
    if (!run.timerEvent.empty()) {
        // every overflow of the capture on the rule's grid (the overflows the rule serves and the ones it would lose
        // are the same times: the capture's lost overflows only shift which tick an overflow is)
        std::vector<double> grid;
        {
            int reg = count0;
            double t = kInitTime + (256 - reg) * 320e-6;
            for (size_t j = 0; j < rule.tick.size(); j++) {
                while (t < rule.overflow[j] - 1e-9) grid.push_back(t), t += (256 - reg) * 320e-6;
                grid.push_back(t);
                t += (256 - reg) * 320e-6;
                reg = song.count[j];
            }
            for (int k = 0; k < 8; k++) grid.push_back(t), t += (256 - reg) * 320e-6;
        }
        size_t off = 0;
        for (double te : run.timerEvent) {
            const auto it = std::lower_bound(grid.begin(), grid.end(), te - 1e-6);
            off += it == grid.end() || std::fabs(*it - te) > 1e-6;
        }
        // the capture's late interrupts (> 0.2 ms after their overflow)
        size_t late = 0, inWindow = 0, other = 0;
        std::string list;
        for (size_t j = 0; j < capTick.size() && j < run.timerEvent.size(); j++) {
            const double te = run.timerEvent[j], td = capTick[j];
            if (td - te <= 0.2e-3) continue;
            late++;
            bool explained = false;
            for (const auto& h : kHolds)
                if (te >= h[0] && te < h[1] && td >= h[1] - 1e-6 && td < h[1] + 3e-3) {
                    explained = true;
                    inWindow++;
                    list += fmt(" %zu: held in the window to %.6f, served %.3f ms after its end%s;", j + 1, h[1],
                                (td - h[1]) * 1e3, td > te + 0.0192 - 1e-6 ? " at the next overflow (lost)" : "");
                }
            if (!explained) {
                other++;
                list += fmt(" %zu: overflow %.6f served %.3f ms later (no window);", j + 1, te, (td - te) * 1e3);
            }
        }
        report(off == 0 && other == 2 && inWindow == 6 && rule.lost == 0 && rule.held == 6, "tick rule",
               fmt("the capture's %zu timer overflows: %zu off the rule's grid (GUS init %.6f s, counts 0x%x then "
                   "songTicks', reloaded at each overflow); %zu interrupts served over 0.2 ms after their overflow:%s "
                   "%zu in a calibration window, %zu without (the first 0.36 ms: not traced; the 11.4 ms one: the "
                   "emulator delivered the part's IRQ 0 after the retrace, and its handler waited a refresh). The rule "
                   "(no emulator delays): %d ticks held, %d overflows lost",
                   run.timerEvent.size(), off, kInitTime, unsigned(count0), late, list.c_str(), inWindow, other,
                   rule.held, rule.lost));
    }
    // main's sequence: the schedule without handler times, handlerTimes on it, the schedule with them
    IntroSchedule sched;
    bool haveSched = false;
    auto partList = [](const IntroSchedule& is) {
        std::string parts;
        for (const PartSchedule& p : is.parts) parts += fmt(" %s %d/%d/%d", p.scene.c_str(), p.enter, p.first, p.end);
        return parts;
    };
    try {
        const IntroSchedule sched0 = buildSchedule(exe, song, {});
        const auto th = std::chrono::steady_clock::now();
        const std::vector<double> busyMain = handlerTimes(exe, song, sched0.music);
        const double thandler = since(th);
        sched = buildSchedule(exe, song, busyMain);
        haveSched = true;
        // handlerTimes against the capture-schedule run's handler times
        size_t nb = std::min(busyMain.size(), busy.size()), off = 0;
        double maxb = 0, maxd = 0;
        for (size_t j = 0; j < nb; j++) {
            const double d = std::fabs(busyMain[j] - busy[j]);
            off += d > 0.01e-3;
            maxd = std::max(maxd, d);
            maxb = std::max(maxb, busyMain[j]);
        }
        report(off * 100 < nb, "handlerTimes",
               fmt("on buildSchedule(exe, song, {}): %zu ticks in %.1f ms, longest %.3f ms; against the "
                   "capture-schedule run's handler times: %zu of %zu differ by more than 0.01 ms (max %.3f ms)",
                   busyMain.size(), thandler * 1e3, maxb * 1e3, off, nb, maxd * 1e3));
        std::printf("          parts (enter / first callback / exit refresh; the capture's first refreshes: 211 4168 "
                    "5933 7594 9456 11217 12074, end 14857)\n"
                    "          without handler times:%s\n          with handlerTimes (main):%s\n",
                    partList(sched0).c_str(), partList(sched).c_str());
        std::printf("          with the capture-schedule run's handler times:%s\n",
                    partList(buildSchedule(exe, song, busy)).c_str());
    } catch (const std::exception& e) {
        report(false, "schedule", fmt("buildSchedule / handlerTimes: %s", e.what()), true);
    }
    const MusicSchedule& ms = sched.music;
    const double shift = kInitTime - ms.initTime;   // schedule.cpp's program time + shift = capture time
    bool schedLikeRule = false;
    if (haveSched) {
        // (a) schedule.cpp serves the ticks by the rule, on its own calibration windows
        Holds own;
        for (const auto& h : sched.holds) own.emplace_back(h.first + shift, h.second + shift);
        const Rule mine = tickRule(song, count0, kInitTime, std::min(ms.tickTime.size(), song.count.size()), own);
        size_t over = 0;
        double maxd = 0;
        long first = -1;
        const size_t n = std::min(ms.tickTime.size(), mine.tick.size());
        for (size_t j = 0; j < n; j++) {
            const double d = std::fabs(ms.tickTime[j] + shift - mine.tick[j]);
            if (d > 1e-6 && over++ == 0) first = long(j);
            maxd = std::max(maxd, d);
        }
        schedLikeRule = n > 0 && over == 0 && ms.tickTime.size() >= rule.tick.size();
        report(schedLikeRule, "schedule",
               fmt("schedule.cpp: GUS init at its program time %.6f s (capture %.6f: its times + %.6f s are compared), "
                   "%zu tick times (the intro plays %zu) against the tick rule on schedule.cpp's own calibration "
                   "windows: %zu differ by more than 1 us (first: tick %ld), max %.6f ms; %d held, %d lost; stop at "
                   "%.6f s (refresh %d)",
                   ms.initTime, kInitTime, shift, ms.tickTime.size(), rule.tick.size(), over, first, maxd * 1e3,
                   mine.held, mine.lost, ms.stopTime + shift, sched.exitRefresh),
               true);
        // (b) its windows and part changes against the capture's: the same up to the greetings; after them the
        // capture's music runs a tick behind (the emulator lost overflow 6460 at the greetings' calibration), so the
        // parts change up to two refreshes earlier in schedule.cpp, on a PC's timing
        constexpr int kCapEnter[] = {211, 4168, 5933, 7594, 9456, 11217, 12074};
        constexpr int kCapEnd = 14857;
        std::string wl;
        bool winOk = sched.holds.size() == std::size(kHolds), partsOk = sched.parts.size() == std::size(kCapEnter);
        for (size_t i = 0; i < std::min(sched.holds.size(), std::size(kHolds)); i++) {
            const double d0 = sched.holds[i].first + shift - kHolds[i][0], d1 = sched.holds[i].second + shift - kHolds[i][1];
            wl += fmt(" %+.3f/%+.3f", d0 * 1e3, d1 * 1e3);
            if (i < 4) winOk &= std::fabs(d0) < 10e-6 && std::fabs(d1) < 10e-6;
        }
        std::string pl;
        for (size_t i = 0; i < std::min(sched.parts.size(), std::size(kCapEnter)); i++) {
            const int d = sched.parts[i].enter - kCapEnter[i];
            pl += fmt(" %d(%+d)", sched.parts[i].enter, d);
            partsOk &= i < 4 ? d == 0 : d <= 0 && d >= -2;
        }
        const int de = sched.exitRefresh - kCapEnd;   // the refresh of the last part's exit test (main stops the music)
        partsOk &= de <= 0 && de >= -2;
        report(winOk && partsOk, "schedule parts",
               fmt("schedule.cpp's calibration windows against the capture's (start/end, ms):%s; parts entered in "
                   "refreshes%s, end %d (%+d) (the same as the capture's up to the greetings, at most 2 earlier after "
                   "them: the capture's two lost overflows)",
                   wl.c_str(), pl.c_str(), sched.exitRefresh, de),
               true);
        // (c) the master volume: the same steps; the fade in at the capture's times, the fade out (from order 0x3f,
        // two ticks earlier on a PC) within 2 refreshes
        size_t same = 0;
        double maxIn = 0, maxOut = 0;
        for (size_t k = 0; k < std::min(ms.master.size(), hw.master.size()); k++) {
            same += ms.master[k].second == hw.master[k].second;
            const double d = std::fabs(ms.master[k].first + shift - hw.master[k].first);
            (k < 63 ? maxIn : maxOut) = std::max(k < 63 ? maxIn : maxOut, d);
        }
        report(ms.master.size() == hw.master.size() && same == hw.master.size() && maxIn < 0.2e-3 && maxOut < 0.034,
               "schedule fade",
               fmt("schedule.cpp: %zu master volume steps (the callbacks at the capture's refreshes on the rule's tick "
                   "times: %zu), %zu with the same value; the fade in within %.3f ms, the fade out within %.3f ms",
                   ms.master.size(), hw.master.size(), same, maxIn * 1e3, maxOut * 1e3),
               true);
    }

    // ---- 4. the player on the rule's schedule against full.gus (without the irq times) ----
    std::vector<std::string> hwLog;
    if (!ref.empty()) {
        modplay::Run r;
        int lost = 0;
        hwLog = splitLines(runOn(exe, hw, true, r, lost));
        size_t diff = 0, other = 0;
        std::string list;
        for (size_t i = 0; i < std::min(hwLog.size(), ref.size()); i++) {
            if (noTime(hwLog[i]) == noTime(ref[i])) continue;
            diff++;
            const bool vol = hwLog[i].find(" r09 ") != std::string::npos && ref[i].find(" r09 ") != std::string::npos;
            other += !vol;
            if (diff <= 8) list += fmt(" %s / %s;", ref[i].c_str(), hwLog[i].c_str());
        }
        report(hwLog.size() == ref.size() && other == 0 && diff == 6 && lost == 0 && r.early == 0, "rule schedule",
               fmt("ramp IRQs at the card's ramp ends, ticks at the rule's times: %zu lines (capture %zu), %zu differ "
                   "but for the irq times, %zu of them not volume writes; %d interrupts served more than 1.5 us after "
                   "their event (max %.3f ms), %d before it; %d overflows lost. The differing volume writes (capture / "
                   "rule) are in the fade out, which starts 2 refreshes earlier without the capture's 2 lost "
                   "overflows:%s",
                   hwLog.size(), ref.size(), diff, other, r.late, r.maxLate * 1e3, r.early, lost, list.c_str()));
    }
    if (haveSched && !hwLog.empty()) {
        modplay::Run r;
        int lost = 0;
        std::vector<std::string> mine;
        try {
            mine = splitLines(runOn(exe, ms, false, r, lost));
        } catch (const std::exception& e) {
            report(false, "schedule player", fmt("the player on schedule.cpp's schedule: %s", e.what()), true);
        }
        if (!mine.empty()) {
            const size_t n = std::min(mine.size(), hwLog.size());
            size_t diff = 0, other = 0;
            std::string list;
            for (size_t i = 0; i < n; i++) {
                if (noTime(mine[i]) == noTime(hwLog[i])) continue;
                diff++;
                const bool vol = mine[i].find(" r09 ") != std::string::npos && hwLog[i].find(" r09 ") != std::string::npos;
                other += !vol;
                if (!vol && other <= 4) list += fmt(" line %zu: '%s' vs '%s';", i + 2, mine[i].c_str(), hwLog[i].c_str());
            }
            // (the stop may come at another time: the comparison ends at the shorter log)
            report(other == 0 && r.early == 0, "schedule player",
                   fmt("the player on schedule.cpp's schedule: %zu lines, on the rule's %zu; %zu differ but for the irq "
                       "times, %zu of them not volume writes (the master volume of the fade out, which starts earlier "
                       "on a PC);%s %d interrupts before their event",
                       mine.size(), hwLog.size(), diff, other, list.c_str(), r.early),
                   true);
        }
    }

    // ---- 5. the soundtrack ----
    const MusicSchedule& play = schedLikeRule ? ms : hw;
    Soundtrack s;
    double best = 1e9, bestRender = 1e9;
    for (int b = 0; b < bench; b++) {
        auto t0 = std::chrono::steady_clock::now();
        try {
            SongTicks st = songTicks(exe, kSongTicks);
            MusicSchedule sc = hw;
            if (schedLikeRule)
                sc = buildSchedule(exe, st, handlerTimes(exe, st, buildSchedule(exe, st, {}).music)).music;
            auto t1 = std::chrono::steady_clock::now();
            s = renderSoundtrack(exe, st, sc, 48000);
            bestRender = std::min(bestRender, since(t1));
        } catch (const std::exception& e) {
            std::fprintf(stderr, "render: %s\n", e.what());
            return 1;
        }
        best = std::min(best, since(t0));
    }
    const size_t frames = s.pcm.size() / 2;
    std::printf("soundtrack (%s schedule): %zu frames at %d Hz (%.3f s, to the stop at %.6f s), %zu rows; songTicks "
                "+ %srenderSoundtrack best of %d: %.1f ms (render %.1f ms, %u threads)\n",
                schedLikeRule ? "schedule.cpp's" : "the rule's", frames, s.rate, double(frames) / s.rate, s.endTime,
                s.rowTime.size(), schedLikeRule ? "buildSchedule + handlerTimes + buildSchedule + " : "", bench,
                best * 1e3, bestRender * 1e3, std::thread::hardware_concurrency());
    if (haveSched) {
        // main's start-up music work as main.cpp does it, on schedule.cpp's schedule
        double t[6] = {};
        try {
            auto c = std::chrono::steady_clock::now();
            auto lap = [&](int i) { t[i] = since(c), c = std::chrono::steady_clock::now(); };
            const SongTicks st = songTicks(exe, kSongTicks);
            lap(0);
            const IntroSchedule s0 = buildSchedule(exe, st, {});
            lap(1);
            const std::vector<double> b = handlerTimes(exe, st, s0.music);
            lap(2);
            const IntroSchedule s1 = buildSchedule(exe, st, b);
            lap(3);
            const Soundtrack snd = renderSoundtrack(exe, st, s1.music, 48000);
            lap(4);
            std::printf("main's music work on schedule.cpp's schedule: %.1f ms (songTicks %.1f, buildSchedule %.1f, "
                        "handlerTimes %.1f, buildSchedule %.1f, renderSoundtrack %.1f; %zu frames)\n",
                        (t[0] + t[1] + t[2] + t[3] + t[4]) * 1e3, t[0] * 1e3, t[1] * 1e3, t[2] * 1e3, t[3] * 1e3,
                        t[4] * 1e3, snd.pcm.size() / 2);
        } catch (const std::exception& e) {
            report(false, "main's sequence", e.what(), true);
        }
    }
    if (!outWav.empty()) report(writeWav(outWav, s.pcm, s.rate), "WAV", "wrote " + outWav);
    if (frames) {
        int peak = 0;
        size_t clipped = 0;
        double sumL = 0, sumR = 0;
        for (size_t i = 0; i < s.pcm.size(); i++) {
            const int v = s.pcm[i];
            peak = std::max(peak, std::abs(v));
            clipped += std::abs(v) >= 32767;
            (i & 1 ? sumR : sumL) += double(v) * v;
        }
        const double rmsL = std::sqrt(sumL / double(frames)), rmsR = std::sqrt(sumR / double(frames));
        // longest stretch between the end of the fade in (master 63) and the start of the fade out whose 50 ms RMS
        // stays below -60 dBFS
        double inEnd = 0, outStart = 1e9;
        for (const auto& m : play.master) {
            if (m.second == 63 && inEnd == 0) inEnd = m.first;
            if (inEnd > 0 && m.second < 63) outStart = std::min(outStart, m.first);
        }
        const size_t win = size_t(s.rate / 20);
        size_t quiet = 0, longest = 0, at = 0;
        for (size_t w0 = size_t(inEnd * s.rate); w0 + win <= frames && double(w0 + win) / s.rate < outStart;
             w0 += win) {
            double e = 0;
            for (size_t k = w0; k < w0 + win; k++)
                e += double(s.pcm[2 * k]) * s.pcm[2 * k] + double(s.pcm[2 * k + 1]) * s.pcm[2 * k + 1];
            if (std::sqrt(e / double(2 * win)) < 32.767) {
                quiet += win;
                if (quiet > longest) longest = quiet, at = w0 + win - quiet;
            } else {
                quiet = 0;
            }
        }
        const size_t t0 = size_t(std::ceil(s.schedule.tickTime[0] * s.rate));
        int pre = 0;  // before the first tick (the GUS init and the load write nothing audible)
        for (size_t k = 0; k < t0 && 2 * k + 1 < s.pcm.size(); k++)
            pre = std::max(pre, std::max(std::abs(int(s.pcm[2 * k])), std::abs(int(s.pcm[2 * k + 1]))));
        const double pk = 20 * std::log10(peak / 32767.0);
        report(pk > -1.05 && pk < -0.95 && clipped == 0 && longest < size_t(s.rate) && pre < 2, "level",
               fmt("peak %d (%.2f dBFS) after the 5 Hz high-pass, %zu samples at full scale, RMS left %.1f dBFS, right "
                   "%.1f dBFS, longest stretch below -60 dBFS between the fades (%.2f .. %.2f s) %.2f s (at %.2f s), "
                   "before the first tick at most %d",
                   peak, pk, clipped, 20 * std::log10(rmsL / 32767.0), 20 * std::log10(rmsR / 32767.0), inEnd,
                   outStart, double(longest) / s.rate, double(at) / s.rate, pre),
               schedLikeRule);
    }

    // ---- 6. robotplay.py's WAV: the rule's schedule (robotplay.py --wav: ticks on the timer's grid, the calibration
    // windows of a real PC, the master volume of the callbacks at the capture's refreshes), from the first player
    // tick to the overflow after timer interrupt 12807, GF1 at its own 38,587.5 Hz ----
    if (!pyWav.empty()) {
        std::vector<int16_t> pref;
        if (!readWav16(pyWav, pref)) {
            report(false, "robotplay.py WAV", "cannot read " + pyWav);
        } else {
            MixSpec spec;
            spec.rate = gus::kGf1Clock / 16;
            spec.origin = hw.tickTime[0];  // robotplay.py: frame 0 = the first timer interrupt
            spec.stopAtOverflow = true;
            auto t2 = std::chrono::steady_clock::now();
            const MusicMix mx = renderMix(exe, hw, spec);
            const double dt = since(t2);
            // robotplay.py --wav: int16(clip(x / peak * 0.9) * 32767) (truncated), peak over the WAV's frames
            const size_t total = mx.pcm.size() / 2;
            double pk = 0;
            for (float v : mx.pcm) pk = std::max(pk, double(std::fabs(v)));
            const size_t n = std::min(pref.size(), mx.pcm.size());
            size_t same = 0, off1 = 0, worst = 0, at = 0;
            for (size_t i = 0; i < n; i++) {
                const double x = std::clamp(double(mx.pcm[i]) / pk * 0.9, -1.0, 1.0) * 32767.0;
                const size_t d = size_t(std::abs(int(x) - pref[i]));
                same += d == 0;
                off1 += d == 1;
                if (d > worst) worst = d, at = i;
            }
            report(pref.size() == 2 * total && worst <= 1, "robotplay.py WAV",
                   fmt("%zu vs %zu samples at %.4f Hz (%.1f ms), mix peak %.6f; %zu identical, %zu off by 1 LSB, max "
                       "%zu LSB (frame %zu)",
                       2 * total, pref.size(), spec.rate, dt * 1e3, pk, same, off1, worst, at / 2));

            // the soundtrack against the WAV tick by tick: RMS over one tick period from each player tick on, the WAV
            // through the soundtrack's 5 Hz high-pass
            std::vector<double> wav(pref.size());
            {
                const double c = std::exp(-2.0 * 3.14159265358979323846 * 5.0 / spec.rate);
                for (int ch = 0; ch < 2; ch++) {
                    double x1 = 0, y1 = 0;
                    for (size_t i = size_t(ch); i < pref.size(); i += 2) {
                        const double x = pref[i], y = x - x1 + c * y1;
                        x1 = x;
                        y1 = y;
                        wav[i] = y;
                    }
                }
            }
            std::vector<double> a, b;
            for (size_t j = 0; j + 1 < hw.tickTime.size() && j < s.schedule.tickTime.size(); j++) {
                auto rms = [](auto* p, size_t f1, size_t f2, size_t nf) {
                    double e = 0;
                    size_t m = 0;
                    for (size_t k = f1; k < f2 && k < nf; k++, m++)
                        e += double(p[2 * k]) * p[2 * k] + double(p[2 * k + 1]) * p[2 * k + 1];
                    return m ? std::sqrt(e / double(2 * m)) : 0.0;
                };
                const double len = rule.overflow[j + 1] - rule.overflow[j];
                const double c0 = hw.tickTime[j] - spec.origin, t0 = s.schedule.tickTime[j];
                a.push_back(rms(wav.data(), size_t(c0 * spec.rate), size_t((c0 + len) * spec.rate), wav.size() / 2));
                b.push_back(rms(s.pcm.data(), size_t(t0 * s.rate), size_t((t0 + len) * s.rate), frames));
            }
            double ma = 0, mb = 0;
            for (size_t k = 0; k < a.size(); k++) ma += a[k], mb += b[k];
            ma /= double(a.size());
            mb /= double(b.size());
            double sab = 0, saa = 0, sbb = 0;
            for (size_t k = 0; k < a.size(); k++) {
                sab += (a[k] - ma) * (b[k] - mb);
                saa += (a[k] - ma) * (a[k] - ma);
                sbb += (b[k] - mb) * (b[k] - mb);
            }
            const double corr = sab / std::sqrt(saa * sbb);
            std::vector<double> ratio;
            for (size_t k = 0; k < a.size(); k++)
                if (a[k] > 300 && b[k] > 300) ratio.push_back(20 * std::log10(b[k] / a[k]));
            std::sort(ratio.begin(), ratio.end());
            auto q = [&](double p) { return ratio.empty() ? 0.0 : ratio[size_t(p * double(ratio.size() - 1))]; };
            report(corr > 0.99, "tick RMS",
                   fmt("the 48 kHz soundtrack against robotplay.py's WAV, RMS per player tick over %zu ticks: "
                       "correlation %.5f; level difference (soundtrack - WAV) median %+.2f dB, 1 %% %+.2f, 99 %% %+.2f "
                       "(the two are normalised to their own peaks)",
                       a.size(), corr, q(0.5), q(0.01), q(0.99)),
                   schedLikeRule);
        }
    }
    std::printf("%s (music code)\n%s (schedule.cpp)\n", ok ? "ALL MATCH" : "MISMATCH",
                schedOk ? "ALL MATCH" : "MISMATCH");
    return ok ? 0 : 1;
}
