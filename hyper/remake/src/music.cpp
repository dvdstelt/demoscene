// Hyperventilation's soundtrack (music.h): Hypermmx.xm loaded by MIDAS 0.7's XM loader and played by its Generic
// Module Player (xmplay.cpp) through its GUS sound device v4.10 (gusdev.cpp) on the card's model (gus::Hardware, at the
// card's own rate, so the device's volume reads and ramp waits are a real card's), as HYPER.exe runs them (main
// 0x400034, notes-core.md "Main" step 13, notes-music.md sections 1 and 6): MIDASinit 0x40a4e4 (midasDetectSD and
// MIDASinit's own Detect, then Init(44100, mode 0): stereo), MIDASloadModule 0x40a94c (xmLoadModule 0x421520: the
// samples uploaded), MIDASsetTimerCallbacks 0x40a7fc (tmrSyncScr 0x41e2e4 at the retrace of refresh 431, after 5
// interrupts of MIDAS's 50 Hz timer), MIDASplayModule 0x40aa44 before the synchronised timer's first interrupt
// (OpenChannels(6), gmpPlaySong 0x41ec90, gmpSetUpdRateFunct 0x41ec5c), MIDASsetMusicSyncCallback 0x40b108 (the demo's
// 0x400d2c gets every Wxx), and at the end of the demo MIDASstopModule 0x40abe8 (CloseChannels) and MIDASclose
// 0x40a688 (Close).
//
// The timer is dostimer.c 0.7 in display-synchronised mode (tmrSyncScr 0x41e2e4, setNext 0x41d92c, the interrupt
// 0x41db58, tmrSetUpdRate 0x41e4bc), in PIT clocks as hyper/re/models/music/player.py runs it: from the refresh rate
// in mHz (59,940, MIDASgetDisplayRefreshRate in the capture) a refresh counts 19,906 clocks, the screen interrupt comes
// S = 19,209 clocks after each retrace and the other R = 697 are counted as passed there; the player's interrupts come
// every 0x71ca5f0 / (40 x BPM) clocks in between, a count below 10 is raised to 10; refresh k's retrace is at PIT time
// k x FRAME + 490 x LINE (FRAME = 1,193,182 / 59.94048, LINE = FRAME / 525). At each player interrupt the device's
// Play writes the registers, then the GMP ticks. Every register write is recorded with its instant (its interrupt plus
// the card frames the ramp waits ran before it); gus::Synth then renders the voices from these writes at the output
// rate, in parallel blocks from snapshots of the voices (so the result does not depend on the number of threads), in
// stereo. The mix goes through a 5 Hz one-pole high-pass (the card's AC-coupled line output) and is normalised so that
// its peak is at -1 dBFS (as Inside's music.cpp). Nothing depends on the parts: the song plays the same whatever the
// main line does.
//
// The end: the script's last entries (the entry before its end marker, order 1000, read from the script at 0x453aa0:
// 50:60) end the demo; main stops the music in an iteration after the one that read that row. In the capture the row
// is read in refresh period 11,579 and main stops the music in period 11,582 after the inVR of period 11,581
// (full.script; the stop is stamped 21,268, the screen interrupt before that inVR), so the remake stops it at the
// retrace of the second refresh period after the one in which the row is read (kEndLag, measured). The song is quiet
// from interrupt 21,080 on, so the instant only decides where the pcm ends.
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
const double kFrame = kPitHz / Soundtrack::kRefreshHz;  // PIT clocks per refresh (19,906.1148)
const double kLine = kFrame / 525.0;
constexpr int kRateMhz = 59940;    // [0x45dbcc]: MIDASgetDisplayRefreshRate() in the capture (measured with the PIT)
constexpr int kSyncRecord = 431;   // tmrSyncScr returns at the retrace of refresh 431 ...
constexpr int kIrqs0 = 5;          // ... after 5 interrupts of the 50 Hz timer (MIDASinit to tmrSyncScr)
constexpr int kPlayCount0 = 0x5d37;  // the 50 Hz countdown tmrSyncScr keeps
constexpr int kEndLag = 2;         // the stop: the retrace of the 2nd period after the end row's (measured, above)
constexpr uint32_t kScript = 0x453aa0;  // the script: 28-byte entries {order, row, type, routine, args}
constexpr int kScriptEnd = 1000;        // the order of its end marker
constexpr int kMaxIrqs = 1 << 20;
constexpr double kLevel = 0.89125093813374556;  // output peak: -1 dBFS
constexpr int64_t kBlock = 1 << 15;             // frames per parallel block
constexpr uint8_t kDramSwitch = 0xff;           // pseudo-register of a write: the DRAM after the upload

// The retrace of refresh k starts at k x FRAME + 490 LINE (run_hyper.py's timing; player.py's retrace()).
double retrace(int64_t k) { return double(k) * kFrame + 490.0 * kLine + 1e-4; }

// Program time t (PIT clocks) on the record scale: record k is on screen from the start of period k + 1, at = k.
double recordOf(double t) { return t / kFrame - 1.0; }

// The order and row of the script's last entry before its end marker: where the demo ends.
std::pair<int, int> scriptEnd(const HyperExe& exe) {
    std::pair<int, int> last{-1, -1};
    for (uint32_t a = kScript;; a += 28) {
        const int order = exe.s32(a), row = exe.s32(a + 4);
        if (order == kScriptEnd) break;
        if (a > kScript + 28 * 4096) throw std::runtime_error("music: the script has no end marker");
        last = {order, row};
    }
    if (last.first < 0) throw std::runtime_error("music: the script is empty");
    return last;
}

// dostimer.c 0.7 in display-synchronised mode with a tempo-polled sound device (player.py's Timer).
class Timer {
public:
    Timer(int rateMhz, int64_t frame0, int irqs0, int playCount)
        : irqs(irqs0), S_(refresh(rateMhz) * 0x3c5 / 1000), R_(refresh(rateMhz) - S_), playCount_(playCount) {
        scrCount_ = S_;
        t_ = retrace(frame0);  // tmrSyncScr: PIT = S at the start of the retrace
        count_ = S_;
    }
    int irqs;          // interrupts so far
    double last = 0;   // the time of the last interrupt

    void setUpdRate(int rate) { P_ = 0x71ca5f0 / rate; }  // 0x41e4bc tmrSetUpdRate
    double next() const { return t_ + count_; }
    // Runs the next interrupt; true for a player interrupt (then the caller runs the device and the GMP and calls
    // playerDone).
    bool interrupt() {
        const double t = next();
        last = t;
        irqs++;
        if (mode_ == 2) {  // 0x41db58 the screen: (waits for the end of the retrace) preVR, waits for the next
                           // retrace, immVR, sets the PIT there
            int64_t k = int64_t(std::floor((t - 490.0 * kLine) / kFrame)) + 1;
            while (retrace(k) <= t) k++;
            while (retrace(k - 1) > t) k--;
            playCount_ -= scrCount_ + R_;
            scrCount_ = S_;
            setNext(retrace(k));
            return false;
        }
        scrCount_ -= playCount_;  // the player (playSD 0x41da90: the device's Play, then gmpPlay)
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
    static int refresh(int rateMhz) { return int(0x471e7b60u / uint32_t(rateMhz)); }  // 1,193,180,000 / mHz
    void setNext(double t) {  // 0x41d92c
        if (playCount_ < scrCount_) {
            playCount_ = std::max(playCount_, 10);
            mode_ = 1;
            count_ = playCount_;
        } else {
            scrCount_ = std::max(scrCount_, 10);
            mode_ = 2;
            count_ = scrCount_;
        }
        t_ = t;
    }
    const int S_, R_;
    int P_ = 0x5d37, playCount_, scrCount_ = 0, p0_ = 0;  // 50 Hz until the player sets its tempo
    int mode_ = 2, count_ = 0;
    double t_ = 0;
};

// The music of the run (player.py's Run.go), on one card: MIDASinit, the module, the song, the end.
class Run {
public:
    Run(const HyperExe& exe, gus::Card& card, gus::Hardware* hw, MusicTrace* trace)
        : exe_(exe), card_(card), hw_(hw), trace_(trace), sd_(exe, card) {}

    // Plays until interrupt `irqs` (0: no limit) or the end of the demo, whichever comes first; the rows and syncs
    // into `out`. At the end (kEndLag refreshes after the row of the script's last entry) the module is stopped and
    // MIDAS closed. Returns whether it ended.
    bool go(int irqs, Soundtrack* out) {
        // MIDASinit: midasDetectSD's Detect, MIDASinit's own, Init (mode 0); MIDASloadModule: the upload
        card_.tick = 0;
        setClock(0);
        sd_.detect();
        sd_.detect();
        sd_.init(0);
        midas::Module module = midas::loadXM(exe_.xm(), exe_, sd_);
        if (module.tempo == 0) throw std::runtime_error("music: the module has tempo 0");
        if (hw_ && hw_->writes)  // the samples are in the card's DRAM now
            hw_->writes->push_back({hw_->clock, 0, uint8_t(hw_->voices()), 0, kDramSwitch, 0});
        dram_ = card_.dram();
        const std::pair<int, int> endRow = scriptEnd(exe_);

        // tmrSyncScr returns at the retrace of refresh 431; MIDASplayModule before the next interrupt
        Timer timer(kRateMhz, kSyncRecord, kIrqs0, kPlayCount0);
        card_.tick = timer.irqs;
        const double start = retrace(kSyncRecord);
        setClock(start);
        playAt_ = recordOf(start);
        sd_.openChannels(module.numChans);
        midas::Player gmp(module, exe_, sd_);
        gmp.playSong();
        gmp.tempoChanged();
        timer.setUpdRate(gmp.tempo() * 40);  // gmpSetUpdRateFunct(tmrSetUpdRate): P from the song's tempo at once
        int calls = 0, lastValue = 0;        // MIDASsetMusicSyncCallback(0x400d2c): the calls of this tick
        gmp.onSync = [&](int value, int, int) {
            calls++;
            lastValue = value;
        };
        bool endRead = false;
        double stop = 0;
        for (;;) {
            if (endRead && timer.next() >= stop) {  // main ends the demo: MIDASstopModule, MIDASclose
                card_.tick = timer.irqs;
                if (hw_) hw_->advanceTo(stop / kPitHz);
                setClock(stop);
                sd_.closeChannels();
                sd_.close();
                stop_ = stop;
                return true;
            }
            if (irqs > 0 && timer.irqs >= irqs) return false;
            if (timer.irqs > kMaxIrqs) throw std::runtime_error("music: the song never reaches the script's end");
            if (!timer.interrupt()) continue;
            // the player interrupt: the device's Play, then the GMP's tick
            const double t = timer.last;
            card_.tick = timer.irqs;
            if (hw_) {
                hw_->advanceTo(t / kPitHz);
                setClock(t);
            }
            calls = 0;
            if (sd_.play()) {
                gmp.play();
                if (gmp.tempoChanged()) timer.setUpdRate(gmp.tempo() * 40);
                const midas::Player::Position pos = gmp.position();
                const int sync = gmp.sync();
                const double at = recordOf(t);
                if (out && gmp.rowRead() && !endRead) out->rows.push_back({pos.order, pos.row, sync, at});
                if (out && calls) out->syncs.push_back({lastValue, at});
                if (trace_) trace_->ticks.push_back({timer.irqs, t, pos.order, pos.row, sync});
                if (!endRead && gmp.rowRead() && pos.order == endRow.first && pos.row == endRow.second) {
                    endRead = true;
                    endAt_ = at;
                    stop = retrace(int64_t(std::floor(t / kFrame)) + kEndLag);
                }
            }
            timer.playerDone();
        }
    }

    const std::vector<uint8_t>& dram() const { return dram_; }  // the card's DRAM after the upload
    double playAt() const { return playAt_; }                    // MIDASplayModule (record scale)
    double endAt() const { return endAt_; }                      // the tick that reads the end row (record scale)
    double stop() const { return stop_; }                        // the stop's PIT time

private:
    void setClock(double t) {
        if (!hw_) return;
        hw_->clock = t;
        hw_->waited = 0;
    }
    const HyperExe& exe_;
    gus::Card& card_;
    gus::Hardware* hw_;
    MusicTrace* trace_;
    midas::GusDevice sd_;
    std::vector<uint8_t> dram_;
    double playAt_ = 0, endAt_ = 0, stop_ = 0;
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

// The program time (PIT clocks) of music time 0: the display start of record 431 (the start of period 432).
double musicStart() { return (Soundtrack::kStartRecord + 1.0) * kFrame; }

// The voices from the writes, frames [0, total) at `rate`, left and right; frame 0 sounds at music time 0.
void mix(const std::vector<gus::Write>& writes, const std::vector<uint8_t>& dram, int rate, int64_t total,
         std::vector<float>& outL, std::vector<float>& outR) {
    const std::shared_ptr<const std::vector<float>> image = gus::Synth::dramSamples(dram);
    std::vector<Event> ev(writes.size());
    const double t0 = musicStart();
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

}  // namespace

// ---------------------------------------------------------------------------------------------- Soundtrack

std::pair<int, int> Soundtrack::positionAt(double at) const {
    if (at < playAt) return {-1, -1};
    auto it = std::upper_bound(rows.begin(), rows.end(), at, [](double v, const Row& w) { return v < w.at; });
    if (it == rows.begin()) return {0, 0};  // gmpPlaySong's position before the first row
    return {(it - 1)->order, (it - 1)->row};
}

int Soundtrack::scriptPosAt(double at) const {
    const std::pair<int, int> p = positionAt(at);
    return p.first < 0 ? -1 : p.first * 64 + p.second;
}

Soundtrack renderSoundtrack(const HyperExe& exe, int rate) {
    if (rate < 8000 || rate > 768000) throw std::runtime_error("music: bad output rate");
    Soundtrack s;
    s.rate = rate;

    // ---- the run on the card's model: the rows, the syncs, every write with its instant ----
    gus::Hardware hw;
    std::vector<gus::Write> writes;
    writes.reserve(size_t(1) << 19);
    hw.writes = &writes;
    Run run(exe, hw, &hw, nullptr);
    if (!run.go(0, &s)) throw std::runtime_error("music: the song never reaches the script's end");
    s.playAt = run.playAt();
    s.endAt = run.endAt();

    // ---- the mix, from music time 0 to the stop ----
    const int64_t total =
        std::max<int64_t>(0, int64_t(std::ceil((run.stop() - musicStart()) / kPitHz * double(rate))));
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

MusicTrace traceMusic(const HyperExe& exe, int irqs, bool fakeGus) {
    MusicTrace tr;
    gus::Card fake;
    gus::Hardware model;
    gus::Card& card = fakeGus ? fake : static_cast<gus::Card&>(model);
    tr.gus.reserve(size_t(4) << 20);
    card.log = &tr.gus;
    Run run(exe, card, fakeGus ? nullptr : &model, &tr);
    run.go(irqs, nullptr);
    tr.dram = card.dram();
    tr.writes = int64_t(std::count(tr.gus.begin(), tr.gus.end(), '\n'));
    tr.passes = fakeGus ? 0 : model.passes;
    return tr;
}
