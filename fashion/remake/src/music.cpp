// Fashion's soundtrack (music.h): main's side of the music (0xd86..0xde1, the end part 0x1ebc7..0x1ed49, 0xe93), the card's
// timer 2, which calls the player, and the rendering of the card's voices.
//
// The run: the player on gus::Card gives every register write with its instant. gus::Synth renders the voices from these
// writes in blocks on worker threads, each from a snapshot of the voices at the block's start, so the result does not
// depend on the number of threads. Then a 5 Hz high-pass (the card's output is AC coupled: a stopped voice's level does
// not stay) and a gain that puts the highest peak at -1 dBFS.
#include "music.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <stdexcept>
#include <thread>

#include "exe.h"
#include "gf1.h"

namespace {

constexpr int kModuleFile = 0;
constexpr uint8_t kBeginTicks = 0x1e;              // 0xdda
constexpr uint8_t kEndOrder = 0x61, kEndRow = 0x20, kEndTicks = 1;   // 0x1ed05..0x1ed13
constexpr double kLevel = 0.89125093813374556;     // -1 dBFS
constexpr double kHighPassHz = 5.0;
constexpr int64_t kBlock = 1 << 15;                // frames per block
constexpr int kMaxThreads = 32;

// ------------------------------------------------------------------------------------------------ the run

// Timer 2 of the card: it overflows every (256 - count) x 320 microseconds and takes the count that register 0x47 has at
// that moment, so a new tempo, which the player writes at the next interrupt, starts one interval after that.
class Timer2 {
public:
    explicit Timer2(uint8_t count) : count_(count) {}
    double next() const { return next_; }
    void overflow() { next_ += (256 - count_) * gus::kTimer2Step; }
    void setCount(uint8_t count) { count_ = count; }

private:
    double next_ = 0;                              // music time: the first overflow
    uint8_t count_;
};

// The whole soundtrack on one card.
class Run {
public:
    Run(const FashionExe& exe, const Soundtrack::Cues& cues, gus::Card& card)
        : module_(vrf::loadModule(exe.file(kModuleFile))), player_(exe, module_, card), card_(card), cues_{
              {cues.begin, [this] { player_.setPaused(false); player_.setTicksLeft(kBeginTicks); }},
              {cues.endPause, [this] { player_.setPaused(true); }},
              {cues.endPosition, [this] { player_.setTicksLeft(kEndTicks); player_.setOrderRow(kEndOrder, kEndRow); }},
              {cues.endResume, [this] { player_.setPaused(false); }}}, stop_(cues.stop) {}

    std::vector<Soundtrack::Row> rows;
    std::vector<Soundtrack::Change> changes;

    void go() {
        card_.now = -1;                            // before the music
        player_.setUpCard();
        player_.upload();
        player_.start();
        note(-1);
        Timer2 timer(player_.timerCount());
        while (timer.next() < stop_) {
            const double at = timer.next();
            runCues(at);
            timer.overflow();
            timer.setCount(player_.timerCount());
            interrupt(at);
        }
        runCues(stop_);
        card_.now = stop_;
        player_.stop();
    }

private:
    struct Cue { double at; std::function<void()> action; };

    void runCues(double until) {
        for (; nextCue_ < cues_.size() && cues_[nextCue_].at <= until; ++nextCue_) {
            cues_[nextCue_].action();
            note(cues_[nextCue_].at);
        }
    }

    void interrupt(double at) {
        card_.now = at;
        ++card_.tick;
        if (card_.log) {
            char b[64];
            const int n = std::snprintf(b, sizeof b, "%d irq t %.6f\n", card_.tick, at + Soundtrack::kProgramStart);
            if (n > 0) card_.log->append(b, size_t(n));
        }
        player_.timerInterrupt();
        if (player_.rowRead()) rows.push_back({player_.playedOrder(), player_.playedRow(), at});
        note(at);
    }

    void note(double at) {
        const vrf::Position& p = player_.position();
        if (!changes.empty()) {
            const vrf::Position& q = changes.back().position;
            if (p.order == q.order && p.row == q.row && p.speed == q.speed && p.ticksLeft == q.ticksLeft) return;
        }
        changes.push_back({at, p});
    }

    const vrf::Module module_;
    vrf::Player player_;
    gus::Card& card_;
    std::vector<Cue> cues_;
    size_t nextCue_ = 0;
    double stop_;
};

// ------------------------------------------------------------------------------------------------ the mix

// fn(i) for i = 0..n-1 on the machine's threads, the calling one included.
template <class F> void parallelFor(int64_t n, F&& fn) {
    const int64_t wanted = std::clamp<int64_t>(std::thread::hardware_concurrency(), 1, kMaxThreads);
    std::atomic<int64_t> next{0};
    auto worker = [&] {
        for (int64_t i; (i = next.fetch_add(1)) < n;) fn(i);
    };
    std::vector<std::thread> pool;
    for (int64_t t = 1; t < std::min(wanted, n); ++t) pool.emplace_back(worker);
    worker();
    for (std::thread& t : pool) t.join();
}

struct Block { int64_t begin, end; };              // frames
int64_t blockCount(int64_t total) { return (total + kBlock - 1) / kBlock; }
Block blockOf(int64_t i, int64_t total) { return {i * kBlock, std::min(total, (i + 1) * kBlock)}; }

struct Mix {
    std::vector<float> left, right;
};

class Mixer {
public:
    Mixer(const gus::Card& card, int rate, int64_t total) : writes_(card.writes), rate_(rate), total_(total) {
        snapshots_.reserve(size_t(blockCount(total)));
        gus::Synth synth(gus::Synth::decode(card.memory()), rate);
        size_t next = 0;
        int64_t at = 0;
        for (int64_t b = 0; b < blockCount(total); ++b) {
            const int64_t begin = blockOf(b, total).begin;
            for (; next < writes_.size() && frameOf(next) < begin; ++next) {
                synth.advance(frameOf(next) - at);
                at = std::max(at, frameOf(next));
                synth.write(writes_[next]);
            }
            synth.advance(begin - at);
            at = begin;
            snapshots_.push_back({synth, next});
        }
    }

    Mix render() const {
        Mix out;
        out.left.resize(size_t(total_));
        out.right.resize(size_t(total_));
        parallelFor(blockCount(total_), [&](int64_t b) { renderBlock(b, out); });
        return out;
    }

private:
    struct Snapshot { gus::Synth synth; size_t next; };      // next: the first write at or after the block's start

    int64_t frameOf(size_t i) const { return std::max<int64_t>(0, int64_t(std::ceil(writes_[i].at * rate_))); }

    void renderBlock(int64_t b, Mix& out) const {
        const Block block = blockOf(b, total_);
        const size_t n = size_t(block.end - block.begin);
        std::vector<double> l(n, 0.0), r(n, 0.0), stepL(n + 1, 0.0), stepR(n + 1, 0.0);
        gus::Synth synth = snapshots_[size_t(b)].synth;
        size_t next = snapshots_[size_t(b)].next;
        for (int64_t at = block.begin; at < block.end;) {
            for (; next < writes_.size() && frameOf(next) <= at; ++next) synth.write(writes_[next]);
            const int64_t to = next < writes_.size() ? std::min(block.end, frameOf(next)) : block.end;
            const size_t k = size_t(at - block.begin);
            synth.mix(int(to - at), &l[k], &r[k], &stepL[k], &stepR[k]);
            at = to;
        }
        double sumL = 0, sumR = 0;
        for (size_t k = 0; k < n; ++k) {
            out.left[size_t(block.begin) + k] = float(l[k] + (sumL += stepL[k]));
            out.right[size_t(block.begin) + k] = float(r[k] + (sumR += stepR[k]));
        }
    }

    const std::vector<gus::Write>& writes_;
    double rate_;
    int64_t total_;
    std::vector<Snapshot> snapshots_;
};

// y[n] = x[n] - x[n - 1] + a y[n - 1], in blocks: first every block from a zero state, then the state it should have had,
// which decays by a per frame. Returns the highest peak.
double highPass(std::vector<float>& x, int rate) {
    const double a = std::exp(-2.0 * 3.14159265358979323846 * kHighPassHz / rate);
    const int64_t total = int64_t(x.size()), blocks = blockCount(total);
    std::vector<double> before(size_t(blocks) + 1, 0.0), own(before), carried(before), peak(before);
    for (int64_t b = 1; b < blocks; ++b) before[size_t(b)] = x[size_t(blockOf(b, total).begin) - 1];
    parallelFor(blocks, [&](int64_t b) {
        double in = before[size_t(b)], y = 0;
        for (int64_t i = blockOf(b, total).begin; i < blockOf(b, total).end; ++i) {
            const double v = x[size_t(i)];
            y = v - in + a * y;
            in = v;
            x[size_t(i)] = float(y);
        }
        own[size_t(b)] = y;
    });
    for (int64_t b = 0; b < blocks; ++b)
        carried[size_t(b) + 1] = own[size_t(b)] + std::pow(a, double(blockOf(b, total).end - blockOf(b, total).begin)) * carried[size_t(b)];
    parallelFor(blocks, [&](int64_t b) {
        double c = carried[size_t(b)], highest = 0;
        for (int64_t i = blockOf(b, total).begin; i < blockOf(b, total).end; ++i) {
            c *= a;
            const double v = x[size_t(i)] + c;
            x[size_t(i)] = float(v);
            highest = std::max(highest, std::fabs(v));
        }
        peak[size_t(b)] = highest;
    });
    return *std::max_element(peak.begin(), peak.end());
}

std::vector<int16_t> interleave(const Mix& m, double gain) {
    const int64_t total = int64_t(m.left.size());
    std::vector<int16_t> pcm(size_t(total) * 2);
    auto toInt = [gain](float v) { return int16_t(std::lrint(std::clamp(v * gain, -1.0, 1.0) * 32767.0)); };
    parallelFor(blockCount(total), [&](int64_t b) {
        for (int64_t i = blockOf(b, total).begin; i < blockOf(b, total).end; ++i) {
            pcm[size_t(2 * i)] = toInt(m.left[size_t(i)]);
            pcm[size_t(2 * i + 1)] = toInt(m.right[size_t(i)]);
        }
    });
    return pcm;
}

}  // namespace

// ------------------------------------------------------------------------------------------------ the interface

Soundtrack::Position Soundtrack::positionAt(double seconds) const {
    auto it = std::upper_bound(changes.begin(), changes.end(), seconds, [](double v, const Change& c) { return v < c.at; });
    return it == changes.begin() ? Position{} : (it - 1)->position;
}

Soundtrack renderSoundtrack(const FashionExe& exe, int rate) {
    if (rate < 8000 || rate > 768000) throw std::runtime_error("music: bad output rate");
    Soundtrack s;
    s.rate = rate;
    const Soundtrack::Cues cues;
    s.length = cues.stop;
    gus::Card card;
    Run run(exe, cues, card);
    run.go();
    s.rows = std::move(run.rows);
    s.changes = std::move(run.changes);
    const int64_t total = int64_t(std::ceil(s.length * rate));
    Mix mix = Mixer(card, rate, total).render();
    const double peak = std::max(highPass(mix.left, rate), highPass(mix.right, rate));
    s.pcm = interleave(mix, peak > 0 ? kLevel / peak : 1.0);
    return s;
}

MusicTrace traceMusic(const FashionExe& exe) {
    MusicTrace t;
    gus::Card card;
    card.log = &t.log;
    Run run(exe, Soundtrack::Cues(), card);
    run.go();
    t.memory = card.memory();
    t.changes = std::move(run.changes);
    t.ticks = card.tick;
    return t;
}
