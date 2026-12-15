// Contrast's soundtrack (music.h): CONTRAST.XM loaded by MIDAS's XM loader and played by its Generic Module Player
// (xmplay.cpp) through its GUS sound device (gusdev.cpp) on the card's model (gus::Hardware, at the card's own rate, so
// the device's volume reads and ramp waits are a real card's), as CONTRAST.EXE runs them (main 0x10564, notes-core.md
// section 1): midasInit 0x19e18 (the device's Detect once, its Init: stereo), xmLoadModule 0x1badc (the samples
// uploaded), tmrSyncScr 0x1d363 at the retrace of refresh 19 after 11 interrupts of MIDAS's 50 Hz timer,
// midasPlayModule 0x1a1c8 right after it (before the synchronised timer's first interrupt), the parts, and
// midasStopModule 0x1a2d8 / midasClose 0x19f80 right after the tick that sets sync 13 (part 9 waits for it in a tight
// loop and returns). The timer is MIDAS's screen-synchronised one (0x1cd80..0x1d485, notes-music.md section 6), in PIT
// clocks as contrast/re/models/music/player.py runs it: an interrupt 95 % of a measured refresh after each retrace,
// the player's interrupts at the module's tempo in between, a refresh accounted as 17,024 clocks; at each player
// interrupt the device's Play writes the registers, then the GMP ticks. Every register write is recorded with its
// instant (its interrupt plus the card frames the ramp waits ran before it); gus::Synth then renders the voices from
// these writes at the output rate, in parallel blocks from snapshots of the voices (so the result does not depend on
// the number of threads), in stereo (every voice that plays is at GF1 pan 7). The mix goes through a 5 Hz one-pole
// high-pass (the card's AC-coupled line output) and is normalised so that its peak is at -1 dBFS (as Inside's
// music.cpp). Nothing depends on the parts: the song plays the same whatever the main line does, and the main line
// only reads the sync value.
#include "music.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <thread>

#include "exe.h"
#include "gf1.h"
#include "gusdev.h"
#include "xmplay.h"

namespace {

constexpr double kPitHz = 1193182.0;
const double kFrame = kPitHz / Soundtrack::kRefreshHz;  // PIT clocks per refresh (17,024.47)
const double kLine = kFrame / 449.0;
constexpr int kSync = 34049;      // [0x44e44]: tmrGetScrSync's measurement (2 x PIT clocks per refresh)
constexpr int kSyncRecord = 19;   // tmrSyncScr returns at the retrace of refresh 19 ...
constexpr int kIrqs0 = 11;        // ... after 11 interrupts of the 50 Hz timer (midasInit to tmrGetScrSync)
constexpr int kEndSync = 13;      // part 9 returns when it sees it; then main stops the module
constexpr int kMaxIrqs = 1 << 20;
constexpr double kLevel = 0.89125093813374556;  // output peak: -1 dBFS
constexpr int64_t kBlock = 1 << 15;             // frames per parallel block
constexpr uint8_t kDramSwitch = 0xff;           // pseudo-register of a write: the DRAM after the upload

// The retrace of refresh k starts at k x FRAME + 412 LINE (run_contrast.py's timing; player.py's retrace()).
double retrace(int64_t k) { return double(k) * kFrame + 412.0 * kLine + 1e-4; }

// Program time t (PIT clocks) on the record scale: the retrace of record k is at k.
double recordOf(double t) { return (t - 412.0 * kLine) / kFrame; }

// The first record whose retrace comes after program time t: when the main line sees what happened at t.
double seenAt(double t) {
    int64_t k = int64_t(std::floor((t - 412.0 * kLine) / kFrame));
    while (retrace(k) <= t) k++;
    while (retrace(k - 1) > t) k--;
    return double(k);
}

// MIDAS's timer in screen-synchronised mode with a tempo-polled sound device (0x1cd80..0x1d485; player.py's Timer).
class Timer {
public:
    Timer(int sync, int64_t frame0, int irqs0) : irqs(irqs0), S_((0x3b6 * sync / 1000) >> 1), R_((sync >> 1) - S_) {
        scrCount_ = S_;
        t_ = retrace(frame0);  // tmrSyncScr: PIT = scrTmrCnt at the retrace
        count_ = S_;
    }
    int irqs;          // interrupts so far
    double last = 0;   // the time of the last interrupt

    void setUpdRate(int rate) { P_ = 0x71ca5f0 / rate; }  // 0x1d461 tmrSetUpdRate
    double next() const { return t_ + count_; }
    // Runs the next interrupt; true for a player interrupt (then the caller runs the device and the GMP and calls
    // playerDone).
    bool interrupt() {
        const double t = next();
        last = t;
        irqs++;
        if (mode_ == 2) {  // 0x1ce42: the refresh interrupt; waits for the retrace
            int64_t k = int64_t(std::floor((t - 412.0 * kLine) / kFrame)) + 1;
            while (retrace(k) <= t) k++;
            playCount_ -= scrCount_ + R_;
            scrCount_ = S_;
            setNext(retrace(k));
            return false;
        }
        scrCount_ -= playCount_;  // the player interrupt
        playCount_ = P_;
        setNext(t);
        p0_ = P_;
        return true;
    }
    void playerDone() {  // the tick changed the tempo: the new period from now
        if (P_ != p0_) {
            playCount_ = P_;
            if (mode_ == 1) setNext(t_);
        }
    }

private:
    void setNext(double t) {  // 0x1cd8d
        if (playCount_ < 0) {
            playCount_ = 10;
            mode_ = 1;
            count_ = 10;
        } else if (playCount_ < scrCount_) {
            mode_ = 1;
            count_ = playCount_;
        } else {
            if (scrCount_ < 0) scrCount_ = 10;
            mode_ = 2;
            count_ = scrCount_;
        }
        t_ = t;
    }
    const int S_, R_;
    int P_ = 0x5d37, playCount_ = 0x5d37, scrCount_ = 0, p0_ = 0;  // 50 Hz until the player sets its tempo
    int mode_ = 2, count_ = 0;
    double t_ = 0;
};

// The music of the run (player.py's Run.go), on one card: midasInit, the module, the song, the end.
class Run {
public:
    Run(const ContrastExe& exe, gus::Card& card, gus::Hardware* hw, MusicTrace* trace)
        : exe_(exe), card_(card), hw_(hw), trace_(trace), sd_(exe, card) {}

    // Plays until interrupt `irqs` (0: no limit) or the end of the demo, whichever comes first; the rows into `rows`.
    // At the end (the tick that sets sync 13) the module is stopped and MIDAS closed. Returns whether it ended.
    bool go(int irqs, std::vector<Soundtrack::Row>* rows) {
        // midasInit: Detect, Init (stereo whatever the mode), at program start; xmLoadModule: the upload
        card_.tick = 0;
        setClock(0);
        sd_.detect();
        sd_.init(0);
        midas::Module module = midas::loadXM(exe_.xm(), exe_, sd_);
        if (hw_ && hw_->writes)  // the samples are in the card's DRAM now
            hw_->writes->push_back({hw_->clock, 0, uint8_t(hw_->voices()), 0, kDramSwitch, 0});
        dram_ = card_.dram();

        // tmrSyncScr returns at the retrace of refresh 19; midasPlayModule before the next interrupt
        Timer timer(kSync, kSyncRecord, kIrqs0);
        card_.tick = timer.irqs;
        setClock(retrace(kSyncRecord));
        sd_.openChannels(module.numChans);
        int curType = 0;  // [0x698d8]
        midas::Player gmp(module, exe_, sd_, curType);
        gmp.playSong();
        gmp.tempoChanged();
        timer.setUpdRate(gmp.tempo() * 40);  // gmpSetUpdRateFunct 0x1d7fc
        int lastSync = gmp.sync();
        bool ended = false;
        double endTime = 0;
        for (;;) {
            if (ended || (irqs > 0 && timer.irqs >= irqs)) break;
            if (timer.irqs > kMaxIrqs) throw std::runtime_error("music: the demo does not end (no sync 13)");
            if (!timer.interrupt()) continue;
            // the player interrupt: the device's Play, then the GMP's tick
            const double t = timer.last;
            card_.tick = timer.irqs;
            if (hw_) {
                hw_->advanceTo(t / kPitHz);
                setClock(t);
            }
            if (sd_.play()) {
                gmp.play();
                if (gmp.tempoChanged()) timer.setUpdRate(gmp.tempo() * 40);
                const midas::Player::Position pos = gmp.position();
                const int sync = gmp.sync();
                if (rows && gmp.rowRead()) rows->push_back({pos.order, pos.row, sync, recordOf(t), seenAt(t)});
                if (trace_) trace_->ticks.push_back({timer.irqs, t, pos.order, pos.row, sync});
                if (sync == kEndSync && lastSync != kEndSync) {
                    ended = true;
                    endTime = t;
                }
                lastSync = sync;
            }
            timer.playerDone();
        }
        if (ended) {  // part 9 returns; midasStopModule, xmFreeModule, midasClose (no interrupt in between)
            card_.tick = timer.irqs;
            setClock(endTime);
            sd_.closeChannels();
            sd_.close();
            end_ = endTime;
        }
        return ended;
    }

    const std::vector<uint8_t>& dram() const { return dram_; }  // the card's DRAM after the upload
    double end() const { return end_; }                         // the stop's PIT time

private:
    void setClock(double t) {
        if (!hw_) return;
        hw_->clock = t;
        hw_->waited = 0;
    }
    const ContrastExe& exe_;
    gus::Card& card_;
    gus::Hardware* hw_;
    MusicTrace* trace_;
    midas::GusDevice sd_;
    std::vector<uint8_t> dram_;
    double end_ = 0;
};

// ---- the mix

struct Event {
    int64_t frame;
    uint8_t voice, reg;
    uint16_t d;
};

struct Snapshot {
    gus::Synth g;
    size_t next;  // first event at or after the block start
};

// fn(item, thread) for items 0..n-1 on up to 32 threads (the calling one included)
template <class F> void parallelFor(int64_t n, int threads, F&& fn) {
    std::atomic<int64_t> next{0};
    auto worker = [&](int t) {
        for (int64_t i; (i = next.fetch_add(1)) < n;) fn(i, t);
    };
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; t++) pool.emplace_back(worker, t);
    worker(0);
    for (std::thread& t : pool) t.join();
}

int threadCount(int64_t items) {
    return int(std::clamp<int64_t>(std::thread::hardware_concurrency(), 1, std::clamp<int64_t>(items, 1, 32)));
}

// The voices from the writes, frames [0, total) at `rate`, left and right. pcm frame 0 sounds at the display time of
// record kSyncRecord (PIT time (19 + 1) x FRAME).
void mix(const std::vector<gus::Write>& writes, const std::vector<uint8_t>& dram, int rate, int64_t total,
         std::vector<float>& outL, std::vector<float>& outR) {
    const std::shared_ptr<const std::vector<float>> image = gus::Synth::dramSamples(dram);
    std::vector<Event> ev(writes.size());
    const double t0 = double(kSyncRecord + 1) * kFrame;
    int64_t last = std::numeric_limits<int64_t>::min();
    for (size_t i = 0; i < writes.size(); i++) {
        const gus::Write& w = writes[i];
        const double t = (w.clock - t0) / kPitHz + double(w.waited) * double(w.voices) / gus::kGf1Clock;
        last = std::max(last, int64_t(std::ceil(t * double(rate))));
        ev[i] = {last, w.voice, w.reg, w.d};
    }

    // snapshots: the GF1 state at every block start
    const int64_t nb = (total + kBlock - 1) / kBlock;
    std::vector<Snapshot> snaps;
    snaps.reserve(size_t(nb));
    gus::Synth g(static_cast<double>(rate));
    auto apply = [&](gus::Synth& s, const Event& e) {
        if (e.reg == kDramSwitch) s.setDram(image);
        else s.write(e.voice, e.reg, e.d);
    };
    size_t e = 0;
    int64_t f = ev.empty() ? 0 : std::min<int64_t>(0, ev[0].frame);
    for (int64_t b = 0; b < nb; b++) {
        const int64_t b0 = b * kBlock;
        for (; e < ev.size() && ev[e].frame < b0; e++) {
            g.advance(ev[e].frame - f);
            f = ev[e].frame;
            apply(g, ev[e]);
        }
        g.advance(b0 - f);
        f = b0;
        snaps.push_back({g, e});
    }

    // the blocks, in parallel
    outL.resize(size_t(total));
    outR.resize(size_t(total));
    const int nt = threadCount(nb);
    struct Scratch {
        std::vector<double> l, r, dl, dr;
    };
    std::vector<Scratch> scratch(static_cast<size_t>(nt));
    parallelFor(nb, nt, [&](int64_t b, int t) {
        Scratch& sc = scratch[size_t(t)];
        if (sc.l.empty()) {
            sc.l.resize(kBlock);
            sc.r.resize(kBlock);
            sc.dl.resize(kBlock + 1);
            sc.dr.resize(kBlock + 1);
        }
        double *xl = sc.l.data(), *xr = sc.r.data(), *dl = sc.dl.data(), *dr = sc.dr.data();
        const int64_t b0 = b * kBlock, b1 = std::min(total, b0 + kBlock);
        const int n = int(b1 - b0);
        std::fill(xl, xl + n, 0.0);
        std::fill(xr, xr + n, 0.0);
        std::fill(dl, dl + n + 1, 0.0);
        std::fill(dr, dr + n + 1, 0.0);
        gus::Synth v = snaps[size_t(b)].g;
        size_t i = snaps[size_t(b)].next;
        int64_t at = b0;
        while (at < b1) {
            const int64_t to = i < ev.size() && ev[i].frame < b1 ? std::max(at, ev[i].frame) : b1;
            if (to > at) {
                const int64_t k = at - b0;  // the constant part of [at, to) in dc[k] .. dc[k + (to - at)]
                v.mix(int(to - at), xl + k, xr + k, dl + k, dr + k);
                at = to;
            }
            for (; i < ev.size() && ev[i].frame <= at && at < b1; i++) apply(v, ev[i]);
        }
        double accL = 0, accR = 0;
        float* ol = outL.data() + b0;
        float* orr = outR.data() + b0;
        for (int k = 0; k < n; k++) {
            accL += dl[k];
            accR += dr[k];
            ol[k] = float(xl[k] + accL);
            orr[k] = float(xr[k] + accR);
        }
    });
}

// The card's line output is AC-coupled: a one-shot sample that ends on a non-zero value (or a voice parked on one)
// leaves a constant level, which the output capacitors of a real GUS block. A one-pole high-pass at 5 Hz models that
// (as Inside's and STARS's remakes): y[n] = x[n] - x[n - 1] + a y[n - 1]. Evaluated in parallel blocks: each block's
// response from a zero state, then the state carried into it, decaying by a per frame, is added. Returns the peak.
double blockDC(std::vector<float>& x, double rate) {
    const double a = std::exp(-2.0 * 3.14159265358979323846 * 5.0 / rate);
    const int64_t total = int64_t(x.size()), nb = (total + kBlock - 1) / kBlock;
    const size_t blocks = static_cast<size_t>(nb);
    std::vector<double> lastIn(blocks), endZero(blocks), carry(blocks + 1, 0.0), peaks(blocks);
    for (int64_t b = 0; b < nb; b++) lastIn[size_t(b)] = x[size_t(std::min(total, (b + 1) * kBlock) - 1)];
    const int nt = threadCount(nb);
    parallelFor(nb, nt, [&](int64_t b, int) {
        const int64_t b0 = b * kBlock, b1 = std::min(total, b0 + kBlock);
        double x1 = b > 0 ? lastIn[size_t(b - 1)] : 0.0, y1 = 0;
        for (int64_t i = b0; i < b1; i++) {
            const double y = double(x[size_t(i)]) - x1 + a * y1;
            x1 = x[size_t(i)];
            y1 = y;
            x[size_t(i)] = float(y);
        }
        endZero[size_t(b)] = y1;
    });
    for (int64_t b = 0; b < nb; b++) {  // the state at each block's end: its own response + the decayed carry
        const int64_t n = std::min(total, (b + 1) * kBlock) - b * kBlock;
        carry[size_t(b) + 1] = endZero[size_t(b)] + std::pow(a, double(n)) * carry[size_t(b)];
    }
    parallelFor(nb, nt, [&](int64_t b, int) {
        const int64_t b0 = b * kBlock, b1 = std::min(total, b0 + kBlock);
        double c = carry[size_t(b)] * a, pk = 0;
        for (int64_t i = b0; i < b1; i++) {
            x[size_t(i)] = float(double(x[size_t(i)]) + c);
            c *= a;
            pk = std::max(pk, std::fabs(double(x[size_t(i)])));
        }
        peaks[size_t(b)] = pk;
    });
    return peaks.empty() ? 0.0 : *std::max_element(peaks.begin(), peaks.end());
}

// The last row the main line sees at the retrace of record floor(r), or nullptr before the first.
const Soundtrack::Row* rowAt(const std::vector<Soundtrack::Row>& rows, double r) {
    const double k = std::floor(r);
    auto it = std::upper_bound(rows.begin(), rows.end(), k,
                               [](double v, const Soundtrack::Row& w) { return v < w.refresh; });
    return it == rows.begin() ? nullptr : &*(it - 1);
}

}  // namespace

// ---------------------------------------------------------------------------------------------- Soundtrack

std::pair<int, int> Soundtrack::positionAt(double r) const {
    const Row* w = rowAt(rows, r);
    return w ? std::pair<int, int>{w->order, w->row} : std::pair<int, int>{0, 0};
}

int Soundtrack::syncAt(double r) const {
    const Row* w = rowAt(rows, r);
    return w ? w->sync : -1;
}

// Every Wxx of CONTRAST.XM changes the value, so the row that sets v is the one whose sync differs from the row
// before's (-1 before the first row).
const Soundtrack::Row* Soundtrack::syncRow(int v, double from) const {
    for (size_t i = 0; i < rows.size(); i++) {
        const Row& w = rows[i];
        const int before = i ? rows[i - 1].sync : -1;
        if (w.at >= from && w.sync == v && before != v) return &w;
    }
    return nullptr;
}

Soundtrack renderSoundtrack(const ContrastExe& exe, int rate) {
    if (rate < 8000 || rate > 768000) throw std::runtime_error("music: bad output rate");
    Soundtrack s;
    s.rate = rate;

    // ---- the run on the card's model: the rows, every write with its instant ----
    gus::Hardware hw;
    std::vector<gus::Write> writes;
    writes.reserve(size_t(1) << 19);
    hw.writes = &writes;
    Run run(exe, hw, &hw, nullptr);
    if (!run.go(0, &s.rows)) throw std::runtime_error("music: the song never sets sync 13");
    s.endAt = recordOf(run.end());

    // ---- the mix, from music time 0 to the stop ----
    const double t0 = double(kSyncRecord + 1) * kFrame;
    const int64_t total = std::max<int64_t>(0, int64_t(std::ceil((run.end() - t0) / kPitHz * double(rate))));
    std::vector<float> l, r;
    mix(writes, run.dram(), rate, total, l, r);
    const double peak = std::max(blockDC(l, double(rate)), blockDC(r, double(rate)));
    const float gain = peak > 0 ? float(kLevel / peak) : 1.0f;
    s.pcm.resize(size_t(total) * 2);
    const int64_t nb = (total + kBlock - 1) / kBlock;
    parallelFor(nb, threadCount(nb), [&](int64_t blk, int) {
        const int64_t a0 = blk * kBlock, a1 = std::min(total, a0 + kBlock);
        for (int64_t i = a0; i < a1; i++) {
            s.pcm[size_t(2 * i)] = int16_t(std::lrintf(std::clamp(l[size_t(i)] * gain, -1.0f, 1.0f) * 32767.0f));
            s.pcm[size_t(2 * i + 1)] = int16_t(std::lrintf(std::clamp(r[size_t(i)] * gain, -1.0f, 1.0f) * 32767.0f));
        }
    });
    return s;
}

MusicTrace traceMusic(const ContrastExe& exe, int irqs, bool fakeGus) {
    MusicTrace tr;
    gus::Card fake;
    gus::Hardware model;
    gus::Card& card = fakeGus ? fake : static_cast<gus::Card&>(model);
    tr.gus.reserve(size_t(16) << 20);
    card.log = &tr.gus;
    Run run(exe, card, fakeGus ? nullptr : &model, &tr);
    run.go(irqs, nullptr);
    tr.dram = card.dram();
    tr.writes = int64_t(std::count(tr.gus.begin(), tr.gus.end(), '\n'));
    tr.passes = fakeGus ? 0 : model.passes;
    return tr;
}
