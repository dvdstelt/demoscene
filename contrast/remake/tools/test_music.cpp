// test_music: checks Contrast's soundtrack code (src/xmplay.cpp, src/gusdev.cpp, src/gf1.cpp, src/music.cpp) against
// the capture and the Python model (contrast/re/notes-music.md, contrast/re/models/music), and measures the render.
//
// Build: cmake --build <build dir> --target test_music   (not part of the default build)
//
// Usage: test_music [--re DIR] [--orig DIR] [--rate N] [--bench N] [--wav FILE] [--out-gus FILE] [--out-dram FILE]
//   --re DIR        contrast/re: the capture (full.gus, full.ticks, full.dram, full.log) and the model's runs; default:
//                   the contrast/re of the build (CONTRAST_RE_DIR). Checks, exactly, with the capture's fake GUS, the
//                   run as CONTRAST.EXE makes it (traceMusic), as far as the capture goes (while it is still being
//                   written: the interrupts before its last stamp; full.log ends with "ended at frame" when it is
//                   complete):
//                     full.gus        every register write with its timer-interrupt stamp, in order
//                     full.dram       the GUS memory at the end (written when the capture ends)
//                     positions       the order and row the capture's main line had copied at every record
//                                     (full.ticks): the player's at the record's time
//                     sync            the sync value, if full.ticks has a column for it
//                   against the Python model's run of one pass through the song (models/music/runs/song_model.gus and
//                   song_model.ticks: `python3 player.py full --irqs 70200 --no-end --out runs/song_model.gus --ticks
//                   runs/song_model.ticks`, which reproduces full.gus as far as the capture goes):
//                     model gus       every register write up to the end of the demo, then the stop
//                     model ticks     every tick's interrupt, PIT time, order, row and sync value
//                   then the card's model (as on hardware) against the fake card's ticks, and the remake's timeline
//                   (renderSoundtrack): its rows against the model's, the sync rows, positionAt / syncAt against the
//                   capture's records, and the levels of the mix (clipping, the two channels at GF1 pan 7).
//   --orig DIR      CONTRAST.EXE, CONTRAST.BIN and CONTRAST.XM (default DIR/../original)
//   --rate N        output rate of the render (default 48000);  --bench N  time renderSoundtrack N times
//   --wav FILE      write the render as a 16-bit stereo WAV
//   --out-gus FILE / --out-dram FILE   write the fake-GUS run's register log / its DRAM at the end
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "exe.h"
#include "music.h"

namespace {

constexpr double kPit = 1193182.0;
const double kFrame = kPit / Soundtrack::kRefreshHz;
const double kLine = kFrame / 449.0;

bool fileBytes(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

bool exists(const std::string& path) { return bool(std::ifstream(path)); }

std::string fileText(const std::string& path) {
    std::vector<uint8_t> b;
    fileBytes(path, b);
    return std::string(b.begin(), b.end());
}

// Whole lines only (a capture still being written may end in a partial one).
std::vector<std::string> splitLines(const std::string& s) {
    std::vector<std::string> v;
    size_t a = 0;
    for (;;) {
        const size_t b = s.find('\n', a);
        if (b == std::string::npos) break;
        v.push_back(s.substr(a, b - a));
        a = b + 1;
    }
    return v;
}

std::vector<std::string> words(const std::string& line) {
    std::istringstream ss(line);
    return {std::istream_iterator<std::string>(ss), std::istream_iterator<std::string>()};
}

int stampOf(const std::string& line) { return std::atoi(line.c_str()); }

double since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

bool ok = true;
std::string firstFailure;

void report(bool good, const std::string& what, const std::string& detail) {
    std::printf("%-10s %s: %s\n", good ? "OK" : "MISMATCH", what.c_str(), detail.c_str());
    if (!good && firstFailure.empty()) firstFailure = what + ": " + detail;
    ok &= good;
}

void note(const std::string& what, const std::string& detail) { std::printf("%-10s %s: %s\n", "--", what.c_str(), detail.c_str()); }

std::string fmt(const char* f, ...) {
    char b[1024];
    va_list a;
    va_start(a, f);
    std::vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}

bool writeWav(const std::string& path, const std::vector<int16_t>& pcm, int rate) {
    std::vector<uint8_t> h(44);
    auto put32 = [&](size_t at, uint32_t v) { for (int i = 0; i < 4; i++) h[at + size_t(i)] = uint8_t(v >> (8 * i)); };
    auto put16 = [&](size_t at, uint32_t v) { for (int i = 0; i < 2; i++) h[at + size_t(i)] = uint8_t(v >> (8 * i)); };
    const uint32_t bytes = uint32_t(pcm.size() * 2);
    std::memcpy(&h[0], "RIFF", 4);
    put32(4, 36 + bytes);
    std::memcpy(&h[8], "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, 1);
    put16(22, 2);
    put32(24, uint32_t(rate));
    put32(28, uint32_t(rate) * 4);
    put16(32, 4);
    put16(34, 16);
    std::memcpy(&h[36], "data", 4);
    put32(40, bytes);
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(h.data()), 44);
    f.write(reinterpret_cast<const char*>(pcm.data()), std::streamsize(bytes));
    return bool(f);
}

double retrace(int64_t k) { return double(k) * kFrame + 412.0 * kLine + 1e-4; }

// The reference's register log against the remake's, line by line: the first n lines of both (n = the reference's,
// or the lines before stamp `before` when the reference is still being written).
void compareGus(const std::string& name, const std::vector<std::string>& ref, const std::string& mine,
                const std::string& what) {
    const std::vector<std::string> got = splitLines(mine);
    size_t i = 0;
    while (i < ref.size() && i < got.size() && ref[i] == got[i]) i++;
    const bool same = i == ref.size();
    report(same, name,
           same ? fmt("%zu register writes identical, with their interrupt stamps (%s; last stamp %s); the remake has "
                      "%zu after them",
                      ref.size(), what.c_str(), ref.empty() ? "-" : ref.back().substr(0, ref.back().find(' ')).c_str(),
                      got.size() - i)
                : fmt("reference %zu, remake %zu writes; identical for the first %zu; at line %zu: reference '%s', "
                      "remake '%s'",
                      ref.size(), got.size(), i, i + 1, i < ref.size() ? ref[i].c_str() : "-",
                      i < got.size() ? got[i].c_str() : "-"));
}

void compareDram(const std::string& name, const std::string& path, const std::vector<uint8_t>& mine) {
    std::vector<uint8_t> ref;
    if (!fileBytes(path, ref)) return note(name, "no " + path + " (the capture writes it when it ends)");
    size_t diff = 0, first = 0;
    for (size_t k = 0; k < std::min(mine.size(), ref.size()); k++)
        if (mine[k] != ref[k] && diff++ == 0) first = k;
    report(diff == 0 && mine.size() == ref.size(), name,
           fmt("%zu of %zu bytes differ%s", diff, ref.size(), diff ? fmt(" (first at %#zx)", first).c_str() : ""));
}

// The tick in effect at program time t (the last at or before it), or -1.
int tickAt(const std::vector<MusicTrace::Tick>& ticks, double t) {
    auto it = std::upper_bound(ticks.begin(), ticks.end(), t,
                               [](double v, const MusicTrace::Tick& k) { return v < k.clock; });
    return int(it - ticks.begin()) - 1;
}

// A record of full.ticks with the music playing: "frame time_s order row frames part line irqs eip [sync]".
struct Record {
    int k, order, row, sync;
};

// full.ticks: the records with a position (order >= 0); hasSync: the header names a sync column.
std::vector<Record> readTicks(const std::string& path, bool& hasSync) {
    std::vector<Record> out;
    hasSync = false;
    int syncCol = -1;
    for (const std::string& s : splitLines(fileText(path))) {
        const std::vector<std::string> w = words(s);
        if (w.empty()) continue;
        if (w[0] == "#") {
            for (size_t i = 1; i < w.size(); i++)
                if (w[i] == "sync") syncCol = int(i) - 1;
            hasSync = syncCol >= 0;
            continue;
        }
        if (w.size() < 4) continue;
        const int o = std::atoi(w[2].c_str());
        if (o < 0) continue;
        const int sy = syncCol >= 0 && size_t(syncCol) < w.size() ? std::atoi(w[size_t(syncCol)].c_str()) : 0;
        out.push_back({std::atoi(w[0].c_str()), o, std::atoi(w[3].c_str()), sy});
    }
    return out;
}

// player.py's check_positions: the position the capture's main line had copied at each record (the info block when
// the record is written, at (k + 1) x FRAME) against the player's at that time.
void comparePositions(const std::vector<Record>& recs, bool hasSync, const MusicTrace& tr) {
    if (recs.empty()) return report(false, "positions", "no records with a position in full.ticks");
    const double lastTick = tr.ticks.empty() ? 0 : tr.ticks.back().clock;
    size_t n = 0, same = 0, syncSame = 0;
    std::string first;
    for (const Record& r : recs) {
        const double t = double(r.k + 1) * kFrame;
        if (t > lastTick) break;  // past the remake's run
        const int i = tickAt(tr.ticks, t);
        if (i < 0) continue;
        n++;
        const MusicTrace::Tick& a = tr.ticks[size_t(i)];
        const bool s = a.order == r.order && a.row == r.row;
        same += s;
        syncSame += a.sync == r.sync;
        if (!s && first.empty()) first = fmt(" (first: record %d, capture %d:%d, remake %d:%d)", r.k, r.order, r.row, a.order, a.row);
    }
    report(n > 0 && same == n, "positions",
           fmt("%zu records with the music playing (to record %d): the order and row are the player's at the "
               "record's time in %zu%s",
               n, recs.back().k, same, first.c_str()));
    if (hasSync) report(syncSame == n, "sync", fmt("%zu of %zu records have the player's sync value", syncSame, n));
    else note("sync", "full.ticks has no sync column (run_contrast.py records the order and row only)");
}

void checkCapture(const ContrastExe& exe, const std::string& reDir, const std::string& outGus,
                  const std::string& outDram) {
    const bool complete = fileText(reDir + "/full.log").find("ended at frame") != std::string::npos;
    std::vector<std::string> ref = splitLines(fileText(reDir + "/full.gus"));
    if (ref.empty()) return report(false, "full.gus", "cannot read " + reDir + "/full.gus");
    const int lastStamp = stampOf(ref.back());
    std::string what = "the whole capture";
    if (!complete) {  // the interrupts before the last stamp, whose writes may still be coming
        while (!ref.empty() && stampOf(ref.back()) >= lastStamp) ref.pop_back();
        what = fmt("the capture so far: interrupts before %d", lastStamp);
    }
    const auto t0 = std::chrono::steady_clock::now();
    const MusicTrace tr = traceMusic(exe, complete ? lastStamp + 1000 : lastStamp, true);
    std::printf("traceMusic (fake GUS, to interrupt %d or the end of the demo): %zu ticks, %lld writes, %.1f ms\n",
                complete ? lastStamp + 1000 : lastStamp, tr.ticks.size(), (long long)tr.writes, since(t0) * 1e3);
    if (!outGus.empty()) {
        std::ofstream f(outGus, std::ios::binary);
        f << tr.gus;
    }
    if (!outDram.empty()) {
        std::ofstream f(outDram, std::ios::binary);
        f.write(reinterpret_cast<const char*>(tr.dram.data()), std::streamsize(tr.dram.size()));
    }
    compareGus("full.gus", ref, tr.gus, what);
    compareDram("full.dram", reDir + "/full.dram", tr.dram);
    bool hasSync = false;
    const std::vector<Record> recs = readTicks(reDir + "/full.ticks", hasSync);
    comparePositions(recs, hasSync, tr);
}

// The model's whole-song run (player.py --out / --ticks) against the remake's run to the end of the demo.
void checkModel(const ContrastExe& exe, const std::string& runs, std::vector<double>& rowTimes) {
    const std::string gusPath = runs + "/song_model.gus", ticksPath = runs + "/song_model.ticks";
    if (!exists(gusPath) || !exists(ticksPath)) return note("model", "no " + gusPath + " / song_model.ticks (see the top of this file)");
    const MusicTrace tr = traceMusic(exe, 1 << 20, true);
    if (tr.ticks.empty()) return report(false, "model", "no ticks");
    const int endIrq = tr.ticks.back().irq;
    // ticks: "irq time_pit refresh order row tick sync"
    size_t n = 0, same = 0;
    std::string first;
    for (const std::string& s : splitLines(fileText(ticksPath))) {
        const std::vector<std::string> w = words(s);
        if (w.size() < 7 || w[0] == "#") continue;
        const int irq = std::atoi(w[0].c_str());
        if (irq > endIrq) break;
        const double t = std::atof(w[1].c_str());
        const int o = std::atoi(w[3].c_str()), r = std::atoi(w[4].c_str()), tk = std::atoi(w[5].c_str()),
                  sy = std::atoi(w[6].c_str());
        if (tk == 0) rowTimes.push_back(t);
        if (n < tr.ticks.size()) {
            const MusicTrace::Tick& a = tr.ticks[n];
            const bool e = a.irq == irq && std::fabs(a.clock - t) < 2e-3 && a.order == o && a.row == r && a.sync == sy;
            same += e;
            if (!e && first.empty())
                first = fmt(" (first: tick %zu, model %d %.3f %d:%d sync %d, remake %d %.3f %d:%d sync %d)", n, irq, t,
                            o, r, sy, a.irq, a.clock, a.order, a.row, a.sync);
        }
        n++;
    }
    report(same == n && n == tr.ticks.size(), "model ticks",
           fmt("%zu of the model's %zu ticks up to the end of the demo (interrupt %d) equal (interrupt, PIT time, "
               "order, row, sync); the remake has %zu%s",
               same, n, endIrq, tr.ticks.size(), first.c_str()));
    std::vector<std::string> ref;
    for (std::string& s : splitLines(fileText(gusPath)))
        if (stampOf(s) <= endIrq) ref.push_back(std::move(s));
    compareGus("model gus", ref, tr.gus, fmt("one pass through the song to the end of the demo, interrupt %d", endIrq));
}

void checkRender(const Soundtrack& s, const std::vector<double>& rowTimes, const std::string& reDir) {
    // the rows: one per row tick of the model, at its time; the last sets sync 13
    if (!rowTimes.empty()) {
        size_t same = 0;
        for (size_t i = 0; i < std::min(rowTimes.size(), s.rows.size()); i++)
            same += std::fabs(s.rows[i].at - (rowTimes[i] - 412.0 * kLine) / kFrame) < 1e-7;
        report(same == rowTimes.size() && same == s.rows.size(), "rows",
               fmt("%zu rows at the model's row ticks (record scale) of %zu, the remake has %zu", same,
                   rowTimes.size(), s.rows.size()));
    }
    const Soundtrack::Row& last = s.rows.back();
    report(last.order == 118 && last.row == 32 && last.sync == 13 && last.at == s.endAt, "end",
           fmt("the last row %d:%d sets sync %d at record %.4f (endAt %.4f; seen from record %.0f), music time %.3f s",
               last.order, last.row, last.sync, last.at, s.endAt, last.refresh, s.timeOf(s.endAt)));
    std::string list;
    for (int v = 0; v <= 15; v++) {
        const Soundtrack::Row* w = s.syncRow(v, 0);
        if (w) list += fmt("%s%d: %d:%02d at %.2f", list.empty() ? "" : ", ", v, w->order, w->row, w->at);
    }
    note("syncRow", "the first row that sets each value: " + list);

    // positionAt (the retrace of record k) against the capture's records (written at (k + 1) x FRAME): they differ
    // only where a row is read between the two
    bool hasSync = false;
    const std::vector<Record> recs = readTicks(reDir + "/full.ticks", hasSync);
    size_t n = 0, same = 0, between = 0;
    for (const Record& r : recs) {
        n++;
        const std::pair<int, int> p = s.positionAt(r.k);
        if (p.first == r.order && p.second == r.row) {
            same++;
            continue;
        }
        const double a = (retrace(r.k) - 412.0 * kLine) / kFrame, b = (double(r.k + 1) * kFrame - 412.0 * kLine) / kFrame;
        auto it = std::lower_bound(s.rows.begin(), s.rows.end(), a, [](const Soundtrack::Row& w, double v) { return w.at < v; });
        if (it != s.rows.end() && it->at <= b) between++;
    }
    if (n) report(same + between == n, "positionAt",
                  fmt("%zu capture records: positionAt(k) is the capture's in %zu; the other %zu have a row read between "
                      "the retrace of record k and the end of its refresh (%zu unexplained)",
                      n, same, n - same, n - same - between));
}

void measure(const Soundtrack& s) {
    const size_t frames = s.pcm.size() / 2;
    int peak[2] = {0, 0};
    size_t clipped = 0;
    double sq[2] = {0, 0}, sum[2] = {0, 0}, dev = 0;
    for (size_t i = 0; i < frames; i++) {
        for (int c = 0; c < 2; c++) {
            const int v = s.pcm[2 * i + size_t(c)];
            peak[c] = std::max(peak[c], std::abs(v));
            clipped += v >= 32767 || v <= -32767;
            sq[c] += double(v) * v;
            sum[c] += v;
        }
        dev = std::max(dev, std::fabs(double(s.pcm[2 * i + 1]) - double(s.pcm[2 * i]) * 7.0 / 8.0));
    }
    auto db = [](double x) { return x > 0 ? 20 * std::log10(x) : -999.0; };
    const double f = double(std::max<size_t>(frames, 1));
    const double rmsL = std::sqrt(sq[0] / f) / 32767.0, rmsR = std::sqrt(sq[1] / f) / 32767.0;
    std::printf("  level: peak L %d (%.2f dBFS), R %d (%.2f dBFS); RMS L %.1f, R %.1f dBFS (R - L %.2f dB, pan 7: "
                "%.2f); DC L %.2f, R %.2f LSB\n",
                peak[0], db(peak[0] / 32767.0), peak[1], db(peak[1] / 32767.0), db(rmsL), db(rmsR), db(rmsR / rmsL),
                db(7.0 / 8.0), sum[0] / f, sum[1] / f);
    report(clipped == 0, "clipping", fmt("%zu samples at full scale", clipped));
    report(dev <= 2.0, "pan 7", fmt("R = 7/8 L to %.2f LSB in every frame (every voice at GF1 pan 7: L 8/15, R 7/15)", dev));
    std::printf("  RMS (L) per 10 s (dBFS):");
    for (size_t a = 0, k = 0; a < frames; a += size_t(s.rate) * 10, k++) {
        const size_t b = std::min(frames, a + size_t(s.rate) * 10);
        double e = 0;
        for (size_t i = a; i < b; i++) e += double(s.pcm[2 * i]) * s.pcm[2 * i];
        const double rms = std::sqrt(e / double(b - a)) / 32767.0;
        if (k % 10 == 0) std::printf("\n   ");
        std::printf(" %6.1f", db(rms));
    }
    std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
    std::string reDir, origDir, wavOut, outGus, outDram;
    int rate = 48000, bench = 1;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "%s needs a value\n", a.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--re") reDir = next();
        else if (a == "--orig") origDir = next();
        else if (a == "--wav") wavOut = next();
        else if (a == "--rate") rate = std::atoi(next().c_str());
        else if (a == "--bench") bench = std::max(1, std::atoi(next().c_str()));
        else if (a == "--out-gus") outGus = next();
        else if (a == "--out-dram") outDram = next();
        else {
            std::fprintf(stderr, "unknown option %s (see the comment at the top of tools/test_music.cpp)\n", a.c_str());
            return 2;
        }
    }
#ifdef CONTRAST_RE_DIR
    if (reDir.empty() && exists(std::string(CONTRAST_RE_DIR) + "/full.gus")) reDir = CONTRAST_RE_DIR;
#endif
    if (reDir.empty())
        for (const char* d : {"re", "../re", "../../re", "contrast/re"})
            if (exists(std::string(d) + "/full.gus")) {
                reDir = d;
                break;
            }
    if (origDir.empty()) origDir = (reDir.empty() ? std::string("re") : reDir) + "/../original";

    ContrastExe exe;
    std::string err;
    if (!exe.load(origDir + "/CONTRAST.EXE", origDir + "/CONTRAST.BIN", origDir + "/CONTRAST.XM", &err)) {
        std::fprintf(stderr, "%s: %s\n", origDir.c_str(), err.c_str());
        return 1;
    }
    std::printf("originals: %s; capture: %s\n", origDir.c_str(), reDir.empty() ? "(none)" : reDir.c_str());

    try {
        std::vector<double> rowTimes;
        if (!reDir.empty()) {
            checkCapture(exe, reDir, outGus, outDram);
            checkModel(exe, reDir + "/models/music/runs", rowTimes);
            // the card's model (as on hardware): the same ticks as with the capture's card
            const MusicTrace fake = traceMusic(exe, 1 << 20, true), hw = traceMusic(exe, 1 << 20, false);
            bool same = fake.ticks.size() == hw.ticks.size();
            for (size_t i = 0; same && i < fake.ticks.size(); i++)
                same = fake.ticks[i].irq == hw.ticks[i].irq && fake.ticks[i].clock == hw.ticks[i].clock &&
                       fake.ticks[i].order == hw.ticks[i].order && fake.ticks[i].row == hw.ticks[i].row &&
                       fake.ticks[i].sync == hw.ticks[i].sync;
            report(same, "card model",
                   fmt("the same %zu ticks as with the fake card; %lld register writes (fake card %lld), %lld passes "
                       "of the ramp waits",
                       hw.ticks.size(), (long long)hw.writes, (long long)fake.writes, (long long)hw.passes));
        }
        Soundtrack s;
        double best = 1e9;
        for (int b = 0; b < bench; b++) {
            const auto t0 = std::chrono::steady_clock::now();
            s = renderSoundtrack(exe, rate);
            best = std::min(best, since(t0));
        }
        const size_t frames = s.pcm.size() / 2;
        std::printf("renderSoundtrack: %zu rows, %zu frames at %d Hz (%.3f s: to record %.2f); best of %d: %.1f ms\n",
                    s.rows.size(), frames, s.rate, double(frames) / s.rate, s.endAt, bench, best * 1e3);
        if (!reDir.empty()) checkRender(s, rowTimes, reDir);
        measure(s);
        if (!wavOut.empty()) report(writeWav(wavOut, s.pcm, s.rate), "WAV", "written to " + wavOut);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
    if (ok) std::printf("ALL MATCH\n");
    else std::printf("MISMATCH (first: %s)\n", firstFailure.c_str());
    return ok ? 0 : 1;
}
