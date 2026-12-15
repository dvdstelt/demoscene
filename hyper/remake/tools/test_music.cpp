// test_music: checks Hyperventilation's soundtrack code (src/xmplay.cpp, src/gusdev.cpp, src/gf1.cpp, src/music.cpp:
// the port of MIDAS 0.7 beta 1's XM player and GUS device v4.10, and the 0.7 timer) against the capture and the Python
// model (hyper/re/notes-music.md, hyper/re/models/music), and measures the render.
//
// Build: cmake --build <build dir> --target test_music   (not part of the default build)
//
// Usage: test_music [--re DIR] [--orig DIR] [--rate N] [--bench N] [--wav FILE] [--out-gus FILE] [--out-dram FILE]
//   --re DIR        hyper/re: the capture (full.gus, full.ticks, full.dram, full.log) and the model's runs; default:
//                   the hyper/re of the build (HYPER_RE_DIR). Checks, exactly:
//                     full.gus        traceMusic with the capture's fake GUS: every register write of the capture
//                                     with its timer-interrupt stamp, in order, from the device's Detect to MIDASclose
//                     full.dram       the GUS memory at the end
//                     positions       the order and row the capture's main line had copied at every record with the
//                                     music playing (full.ticks): the player's at the record's time
//                     model ticks     every player tick of the model's run of the capture
//                                     (models/music/runs/full_model.ticks: `python3 player.py ../../full.gus --end
//                                     21268 --ticks runs/full_model.ticks`): interrupt, PIT time, order, row, sync
//                     card model      the run on the card's model (as on hardware): the same ticks
//                     rows, syncs     renderSoundtrack's rows (the model's row ticks, on the record scale) and sync
//                                     callbacks (models/music/runs/song_events.txt), playAt, endAt
//                     positionAt      Soundtrack::positionAt(k) against every record k of full.ticks up to the stop
//                   and the levels of the mix (clipping, silence, the two channels).
//   --orig DIR      HYPER.exe, Hyper.dat and Hypermmx.xm (default DIR/../original)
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
#include <sstream>
#include <string>
#include <vector>

#include "exe.h"
#include "music.h"

namespace {

constexpr double kPit = 1193182.0;
const double kFrame = kPit / Soundtrack::kRefreshHz;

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

// The reference's register log against the remake's, line by line.
void compareGus(const std::string& name, const std::vector<std::string>& ref, const std::string& mine,
                const std::string& what) {
    const std::vector<std::string> got = splitLines(mine);
    size_t i = 0;
    while (i < ref.size() && i < got.size() && ref[i] == got[i]) i++;
    const bool same = i == ref.size() && got.size() == ref.size();
    report(same, name,
           same ? fmt("all %zu register writes identical, with their interrupt stamps (%s; last stamp %s)", ref.size(),
                      what.c_str(), ref.empty() ? "-" : ref.back().substr(0, ref.back().find(' ')).c_str())
                : fmt("reference %zu, remake %zu writes; identical for the first %zu; at line %zu: reference '%s', "
                      "remake '%s'",
                      ref.size(), got.size(), i, i + 1, i < ref.size() ? ref[i].c_str() : "-",
                      i < got.size() ? got[i].c_str() : "-"));
}

void compareDram(const std::string& name, const std::string& path, const std::vector<uint8_t>& mine) {
    std::vector<uint8_t> ref;
    if (!fileBytes(path, ref)) return report(false, name, "cannot read " + path);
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

// A record of full.ticks: "frame time_s order pattern row refresh refresh2 script framefn draws irqs eip".
struct Record {
    int k, order, row, irqs;
};

std::vector<Record> readTicks(const std::string& path) {
    std::vector<Record> out;
    for (const std::string& s : splitLines(fileText(path))) {
        const std::vector<std::string> w = words(s);
        if (w.size() < 11 || w[0] == "#") continue;
        out.push_back({std::atoi(w[0].c_str()), std::atoi(w[2].c_str()), std::atoi(w[4].c_str()),
                       std::atoi(w[10].c_str())});
    }
    return out;
}

// player.py's check_positions: the position the capture's main line had copied at each record with the music playing
// (the info block when the record is written, at (k + 1) x FRAME) against the player's at that time.
void comparePositions(const std::vector<Record>& recs, const MusicTrace& tr) {
    size_t n = 0, same = 0;
    int k0 = -1, k1 = -1;
    std::string first;
    for (const Record& r : recs) {
        if (r.order < 0) continue;
        const int i = tickAt(tr.ticks, double(r.k + 1) * kFrame);
        if (i < 0) continue;
        n++;
        if (k0 < 0) k0 = r.k;
        k1 = r.k;
        const MusicTrace::Tick& a = tr.ticks[size_t(i)];
        const bool s = a.order == r.order && a.row == r.row;
        same += s;
        if (!s && first.empty())
            first = fmt(" (first: record %d, capture %d:%d, remake %d:%d)", r.k, r.order, r.row, a.order, a.row);
    }
    report(n > 0 && same == n, "positions",
           fmt("%zu of %zu records with the music playing (records %d..%d): the order and row are the player's at "
               "the record's time%s",
               same, n, k0, k1, first.c_str()));
}

void checkCapture(const HyperExe& exe, const std::string& reDir, const std::string& outGus,
                  const std::string& outDram) {
    if (fileText(reDir + "/full.log").find("ended at frame") == std::string::npos)
        note("capture", "full.log does not say the capture ended: it may still be being written");
    const std::vector<std::string> ref = splitLines(fileText(reDir + "/full.gus"));
    if (ref.empty()) return report(false, "full.gus", "cannot read " + reDir + "/full.gus");
    const int lastStamp = stampOf(ref.back());
    const auto t0 = std::chrono::steady_clock::now();
    const MusicTrace tr = traceMusic(exe, lastStamp + 1000, true);
    std::printf("traceMusic (fake GUS, to the end of the demo): %zu ticks (interrupts %d..%d), %lld writes, %.1f ms\n",
                tr.ticks.size(), tr.ticks.empty() ? 0 : tr.ticks.front().irq, tr.ticks.empty() ? 0 : tr.ticks.back().irq,
                (long long)tr.writes, since(t0) * 1e3);
    if (!outGus.empty()) {
        std::ofstream f(outGus, std::ios::binary);
        f << tr.gus;
    }
    if (!outDram.empty()) {
        std::ofstream f(outDram, std::ios::binary);
        f.write(reinterpret_cast<const char*>(tr.dram.data()), std::streamsize(tr.dram.size()));
    }
    compareGus("full.gus", ref, tr.gus, "the whole capture, from MIDASinit to MIDASclose");
    compareDram("full.dram", reDir + "/full.dram", tr.dram);
    comparePositions(readTicks(reDir + "/full.ticks"), tr);
}

// The model's run of the capture (player.py --ticks) against the remake's run to the end of the demo. Returns the
// model's ticks (irq, time, order, row, tick, sync).
struct ModelTick {
    int irq;
    double clock;
    int order, row, tick, sync;
};

std::vector<ModelTick> checkModel(const HyperExe& exe, const std::string& runs) {
    std::vector<ModelTick> model;
    const std::string ticksPath = runs + "/full_model.ticks";
    for (const std::string& s : splitLines(fileText(ticksPath))) {
        const std::vector<std::string> w = words(s);
        if (w.size() < 7 || w[0] == "#") continue;
        model.push_back({std::atoi(w[0].c_str()), std::atof(w[1].c_str()), std::atoi(w[3].c_str()),
                         std::atoi(w[4].c_str()), std::atoi(w[5].c_str()), std::atoi(w[6].c_str())});
    }
    if (model.empty()) {
        report(false, "model ticks", "cannot read " + ticksPath);
        return model;
    }
    const MusicTrace tr = traceMusic(exe, 1 << 20, true);
    size_t same = 0;
    std::string first;
    for (size_t n = 0; n < model.size() && n < tr.ticks.size(); n++) {
        const ModelTick& m = model[n];
        const MusicTrace::Tick& a = tr.ticks[n];
        const bool e = a.irq == m.irq && std::fabs(a.clock - m.clock) < 2e-3 && a.order == m.order && a.row == m.row &&
                       a.sync == m.sync;
        same += e;
        if (!e && first.empty())
            first = fmt(" (first: tick %zu, model %d %.3f %d:%d sync %d, remake %d %.3f %d:%d sync %d)", n, m.irq,
                        m.clock, m.order, m.row, m.sync, a.irq, a.clock, a.order, a.row, a.sync);
    }
    report(same == model.size() && model.size() == tr.ticks.size(), "model ticks",
           fmt("%zu of the model's %zu ticks (interrupts %d..%d) equal (interrupt, PIT time to 1e-3, order, row, "
               "sync); the remake has %zu%s",
               same, model.size(), model.front().irq, model.back().irq, tr.ticks.size(), first.c_str()));
    return model;
}

void checkRender(const Soundtrack& s, const std::vector<ModelTick>& model, const std::string& reDir) {
    // the rows: the model's row ticks (tick 0), on the record scale (at = PIT time / FRAME - 1)
    size_t nrows = 0, same = 0;
    std::string first;
    for (const ModelTick& m : model) {
        if (m.tick != 0) continue;
        if (nrows < s.rows.size()) {
            const Soundtrack::Row& w = s.rows[nrows];
            const bool e = std::fabs(w.at - (m.clock / kFrame - 1.0)) < 1e-7 && w.order == m.order && w.row == m.row &&
                           w.sync == m.sync;
            same += e;
            if (!e && first.empty())
                first = fmt(" (first: row %zu, model %d:%d sync %d at %.6f, remake %d:%d sync %d at %.6f)", nrows,
                            m.order, m.row, m.sync, m.clock / kFrame - 1.0, w.order, w.row, w.sync, w.at);
        }
        nrows++;
    }
    report(same == nrows && nrows == s.rows.size(), "rows",
           fmt("%zu of the model's %zu row ticks equal (order, row, sync, at to 1e-7); the remake has %zu rows, "
               "%d:%02d at %.4f to %d:%02d at %.4f%s",
               same, nrows, s.rows.size(), s.rows.empty() ? -1 : s.rows.front().order,
               s.rows.empty() ? -1 : s.rows.front().row, s.rows.empty() ? 0.0 : s.rows.front().at,
               s.rows.empty() ? -1 : s.rows.back().order, s.rows.empty() ? -1 : s.rows.back().row,
               s.rows.empty() ? 0.0 : s.rows.back().at, first.c_str()));
    const Soundtrack::Row& last = s.rows.back();
    report(last.order == 50 && last.row == 60 && last.at == s.endAt, "end",
           fmt("the last row is %d:%02d at record %.4f, endAt %.4f (music time %.3f s); the pcm ends at music time "
               "%.3f s (record %.3f)",
               last.order, last.row, last.at, s.endAt, s.timeOf(s.endAt), double(s.pcm.size() / 2) / s.rate,
               s.refreshOf(double(s.pcm.size() / 2) / s.rate)));

    // the sync callbacks: song_events.txt lists every row tick with a sync call ("syncN" in its change column)
    const int lastIrq = model.empty() ? 0 : model.back().irq;
    std::vector<std::pair<int, double>> want;
    for (const std::string& line : splitLines(fileText(reDir + "/models/music/runs/song_events.txt"))) {
        const std::vector<std::string> w = words(line);
        if (w.size() < 5 || w[0] == "#" || std::atoi(w[3].c_str()) > lastIrq) continue;
        const size_t p = w[2].find("sync");
        if (p != std::string::npos) want.push_back({std::atoi(w[2].c_str() + p + 4), std::atof(w[4].c_str()) / kFrame - 1.0});
    }
    size_t syncSame = 0;
    for (size_t i = 0; i < want.size() && i < s.syncs.size(); i++)
        syncSame += s.syncs[i].value == want[i].first && std::fabs(s.syncs[i].at - want[i].second) < 1e-7;
    report(!want.empty() && syncSame == want.size() && want.size() == s.syncs.size(), "syncs",
           fmt("%zu of the model's %zu sync callbacks up to interrupt %d equal (value, at); the remake has %zu; the "
               "first %d at %.4f, the last %d at %.4f",
               syncSame, want.size(), lastIrq, s.syncs.size(), s.syncs.empty() ? -1 : s.syncs.front().value,
               s.syncs.empty() ? 0.0 : s.syncs.front().at, s.syncs.empty() ? -1 : s.syncs.back().value,
               s.syncs.empty() ? 0.0 : s.syncs.back().at));

    // positionAt (record k is written at at = k) against every record of the capture up to the stop: -1 before
    // MIDASplayModule, 0:00 until the first row, then the rows
    const std::vector<Record> recs = readTicks(reDir + "/full.ticks");
    const double stopAt = s.refreshOf(double(s.pcm.size() / 2) / s.rate);
    size_t n = 0, posSame = 0, scriptSame = 0;
    std::string detail, firstBad;
    for (const Record& r : recs) {
        if (double(r.k) >= stopAt) break;
        n++;
        const std::pair<int, int> p = s.positionAt(double(r.k));
        const bool e = p.first == r.order && p.second == r.row;
        posSame += e;
        scriptSame += s.scriptPosAt(double(r.k)) == (r.order < 0 ? -1 : r.order * 64 + r.row);
        if (r.k >= 430 && r.k <= 440) detail += fmt("%s%d %d:%d/%d:%d", detail.empty() ? "" : ", ", r.k, r.order, r.row, p.first, p.second);
        if (!e && firstBad.empty()) firstBad = fmt(" (first: record %d capture %d:%d remake %d:%d)", r.k, r.order, r.row, p.first, p.second);
    }
    report(n > 0 && posSame == n && scriptSame == n, "positionAt",
           fmt("%zu of %zu records (0..%zu) equal the capture's order and row (scriptPosAt %zu); playAt %.4f%s", posSame,
               n, n - 1, scriptSame, s.playAt, firstBad.c_str()));
    note("positionAt", "records 430..440, capture / remake: " + detail);
}

void measure(const Soundtrack& s) {
    const size_t frames = s.pcm.size() / 2;
    int peak[2] = {0, 0};
    size_t clipped = 0;
    double sq[2] = {0, 0}, sum[2] = {0, 0}, lr = 0;
    for (size_t i = 0; i < frames; i++) {
        for (int c = 0; c < 2; c++) {
            const int v = s.pcm[2 * i + size_t(c)];
            peak[c] = std::max(peak[c], std::abs(v));
            clipped += v >= 32767 || v <= -32767;
            sq[c] += double(v) * v;
            sum[c] += v;
        }
        lr += double(s.pcm[2 * i]) * s.pcm[2 * i + 1];
    }
    auto db = [](double x) { return x > 0 ? 20 * std::log10(x) : -999.0; };
    const double f = double(std::max<size_t>(frames, 1));
    const double rmsL = std::sqrt(sq[0] / f) / 32767.0, rmsR = std::sqrt(sq[1] / f) / 32767.0;
    std::printf("  level: peak L %d (%.2f dBFS), R %d (%.2f dBFS); RMS L %.1f, R %.1f dBFS (R - L %.2f dB); L/R "
                "correlation %.3f; DC L %.2f, R %.2f LSB\n",
                peak[0], db(peak[0] / 32767.0), peak[1], db(peak[1] / 32767.0), db(rmsL), db(rmsR), db(rmsR / rmsL),
                lr / std::sqrt(sq[0] * sq[1]), sum[0] / f, sum[1] / f);
    report(clipped == 0, "clipping", fmt("%zu samples at full scale", clipped));
    // RMS per 10 s: the song plays from about 0.3 s (the first notes) to about 181 s (the last music writes, interrupt
    // 21,080); no 10 s span in between may be near silence
    std::printf("  RMS (L+R) per 10 s (dBFS):");
    double quietest = 0;
    for (size_t a = 0, k = 0; a < frames; a += size_t(s.rate) * 10, k++) {
        const size_t b = std::min(frames, a + size_t(s.rate) * 10);
        double e = 0;
        for (size_t i = a; i < b; i++) e += (double(s.pcm[2 * i]) * s.pcm[2 * i] + double(s.pcm[2 * i + 1]) * s.pcm[2 * i + 1]) / 2;
        const double rms = db(std::sqrt(e / double(b - a)) / 32767.0);
        if (b <= size_t(s.rate) * 180) quietest = std::min(quietest, rms);
        if (k % 10 == 0) std::printf("\n   ");
        std::printf(" %6.1f", rms);
    }
    std::printf("\n");
    report(peak[0] > 16384 && peak[1] > 16384 && rmsL > 0.03 && rmsR > 0.03 && quietest > -40, "levels",
           fmt("peaks above -6 dBFS, RMS L %.1f / R %.1f dBFS, the quietest 10 s up to 180 s at %.1f dBFS", db(rmsL),
               db(rmsR), quietest));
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
#ifdef HYPER_RE_DIR
    if (reDir.empty() && exists(std::string(HYPER_RE_DIR) + "/full.gus")) reDir = HYPER_RE_DIR;
#endif
    if (reDir.empty())
        for (const char* d : {"re", "../re", "../../re", "hyper/re"})
            if (exists(std::string(d) + "/full.gus")) {
                reDir = d;
                break;
            }
    if (origDir.empty()) origDir = (reDir.empty() ? std::string("re") : reDir) + "/../original";

    HyperExe exe;
    std::string err;
    if (!exe.load(origDir + "/HYPER.exe", origDir + "/Hyper.dat", origDir + "/Hypermmx.xm", &err)) {
        std::fprintf(stderr, "%s: %s\n", origDir.c_str(), err.c_str());
        return 1;
    }
    std::printf("originals: %s; capture: %s\n", origDir.c_str(), reDir.empty() ? "(none)" : reDir.c_str());

    try {
        std::vector<ModelTick> model;
        if (!reDir.empty()) {
            checkCapture(exe, reDir, outGus, outDram);
            model = checkModel(exe, reDir + "/models/music/runs");
            // the card's model (as on hardware): the same ticks as with the capture's card
            const auto t0 = std::chrono::steady_clock::now();
            const MusicTrace fake = traceMusic(exe, 1 << 20, true), hw = traceMusic(exe, 1 << 20, false);
            bool same = fake.ticks.size() == hw.ticks.size();
            for (size_t i = 0; same && i < fake.ticks.size(); i++)
                same = fake.ticks[i].irq == hw.ticks[i].irq && fake.ticks[i].clock == hw.ticks[i].clock &&
                       fake.ticks[i].order == hw.ticks[i].order && fake.ticks[i].row == hw.ticks[i].row &&
                       fake.ticks[i].sync == hw.ticks[i].sync;
            // the end (MIDASstopModule, MIDASclose) with the same writes and stamp; the card's model ramps the
            // volume from where it is, so it needs fewer ramp writes than the fake card (whose ramps all start at 0x05)
            auto endWrites = [](const std::string& log) {
                std::vector<std::string> l = splitLines(log), out;
                for (const std::string& x : l)
                    if (!l.empty() && stampOf(x) == stampOf(l.back())) out.push_back(x);
                return out;
            };
            const std::vector<std::string> fe = endWrites(fake.gus), he = endWrites(hw.gus);
            report(same && fe == he && !fe.empty(), "card model",
                   fmt("the same %zu ticks as with the fake card and the same %zu writes at the end (stamp %d); %lld "
                       "register writes (fake card %lld), %lld passes of the ramp waits (%.0f ms for both runs)",
                       hw.ticks.size(), he.size(), he.empty() ? -1 : stampOf(he.back()), (long long)hw.writes,
                       (long long)fake.writes, (long long)hw.passes, since(t0) * 1e3));
        }
        Soundtrack s;
        double best = 1e9;
        for (int b = 0; b < bench; b++) {
            const auto t0 = std::chrono::steady_clock::now();
            s = renderSoundtrack(exe, rate);
            best = std::min(best, since(t0));
        }
        const size_t frames = s.pcm.size() / 2;
        std::printf("renderSoundtrack: %zu rows, %zu syncs, %zu frames at %d Hz (%.3f s: to record %.2f); best of %d: "
                    "%.1f ms\n",
                    s.rows.size(), s.syncs.size(), frames, s.rate, double(frames) / s.rate,
                    s.refreshOf(double(frames) / s.rate), bench, best * 1e3);
        if (!reDir.empty() && !model.empty()) checkRender(s, model, reDir);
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
