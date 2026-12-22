// The Gravis Ultrasound of Fashion's player: the ports and registers as the program sees them (what 0x4618, 0x4819,
// 0x42d5 and 0x7981 write and 0x7c04 reads), and the GF1's voices at any output rate. See gf1.h.
#include "gf1.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gus {

// ------------------------------------------------------------------------------------------------ the card

void Card::port(int offset, int value) {
    if (!log || offset == 8) return;               // the capture leaves the timer control's index port out
    char b[48];
    const int n = std::snprintf(b, sizeof b, "%d p%03x %x\n", tick, unsigned(kBase + offset), unsigned(value));
    if (n > 0) log->append(b, size_t(n));
}

void Card::write(int reg, int value) {
    if (log) {
        char b[48];
        const int n = std::snprintf(b, sizeof b, "%d v%d r%02x %x\n", tick, voice_, unsigned(reg), unsigned(value));
        if (n > 0) log->append(b, size_t(n));
    }
    writes.push_back({now, uint8_t(voice_), uint8_t(reg), uint16_t(value)});
    Volume& v = volume_[voice_];
    if (reg == 0x07) v.low = value << 4;
    if (reg == 0x08) v.high = value << 4;
    if (reg == 0x09) v.now = value >> 4;
    if (reg == 0x0d && !(value & 3)) v.now = value & 0x40 ? v.low : v.high;
}

// ------------------------------------------------------------------------------------------------ the voices

namespace {
// The card's 12-bit logarithmic volume (4-bit exponent, 8-bit mantissa) as a gain; 0xfff is just below 1. Entry 4096
// only serves the interpolation above 4095.
struct GainTable {
    double g[4097];
    GainTable() {
        for (int v = 0; v <= 4096; ++v) g[v] = std::ldexp(double(256 + (v & 255)), (v >> 8) - 24);
    }
};
const GainTable& gainTable() {
    static const GainTable t;
    return t;
}
}  // namespace

Synth::Samples Synth::decode(const std::vector<uint8_t>& memory) {
    auto s = std::make_shared<std::vector<float>>(kMemory, 0.0f);
    for (size_t i = 0; i < std::min(memory.size(), s->size()); ++i) (*s)[i] = float(int8_t(memory[i])) / 128.0f;
    return s;
}

Synth::Synth(Samples samples, double rate) : samples_(std::move(samples)), rate_(rate) { gainTable(); }

void Synth::reset() {
    active_ = 14;
    dac_ = false;
    for (Voice& v : voices_) v = Voice{};
}

void Synth::setSteps(Voice& v) const {
    const double frames = kGf1Clock / active_ / rate_;       // the card's frames per output frame
    v.step = std::llround(double(v.frequency >> 1) * double(int64_t(1) << (kPosFrac - 9)) * frames);
    const int64_t ramp = (int64_t(v.rampRate & 63) << kVolFrac) >> (3 * (v.rampRate >> 6));
    v.rampStep = std::llround(double(ramp) * frames);
}

void Synth::write(const Write& w) {
    Voice& v = voices_[w.voice & 31];
    // address registers: high, 13 bits from address bit 7 on; low, 7 bits of address and 9 of fraction
    constexpr int kSub = kPosFrac - 9;
    constexpr int64_t kLowMask = (int64_t(1) << (16 + kSub)) - 1;
    auto high = [&](int64_t& a) { a = (a & kLowMask) | int64_t(w.value & 0x1fff) << (16 + kSub); };
    auto low = [&](int64_t& a) { a = (a & ~kLowMask) | int64_t(w.value) << kSub; };
    switch (w.reg) {
    case 0x4c:                                     // bit 0 clear: reset; bit 1: the output is on
        if (!(w.value & 1)) reset();
        dac_ = (w.value & 2) != 0;
        break;
    case 0x0e:
        active_ = std::max(14, (w.value & 31) + 1);
        for (Voice& u : voices_) setSteps(u);
        break;
    case 0x00: v.control = w.value & 0x7f; break;
    case 0x01: v.frequency = w.value; setSteps(v); break;
    case 0x02: high(v.start); break;
    case 0x03: low(v.start); break;
    case 0x04: high(v.end); break;
    case 0x05: low(v.end); break;
    case 0x0a: high(v.pos); break;
    case 0x0b: low(v.pos); break;
    case 0x06: v.rampRate = w.value & 0xff; setSteps(v); break;
    case 0x07: v.low = int64_t(w.value & 0xff) << (4 + kVolFrac); break;
    case 0x08: v.high = int64_t(w.value & 0xff) << (4 + kVolFrac); break;
    case 0x09: v.volume = int64_t(w.value >> 4) << kVolFrac; break;
    case 0x0c: v.pan = w.value & 15; break;
    case 0x0d: v.rampControl = w.value & 0x7f; break;
    default: break;
    }
}

// A frame of a voice is its output at (pos, volume), then one step of both. Forward: past the end a loop goes back by
// whole loop lengths and a one-shot stops on its end. Bidirectional: reflected at both loop points, computed on the
// unfolded path of period 2 x loop length. The result of n steps at once is that of n single steps, so a rendering can
// be cut anywhere.
void Synth::movePosition(Voice& v, int64_t n) {
    if (n <= 0 || !v.moving()) return;
    const int64_t length = v.end - v.start;
    if (v.pingPong()) {
        const int64_t period = 2 * length;
        const bool back = (v.control & 0x40) && v.pos >= v.start && v.pos <= v.end;
        const int64_t path = (back ? v.start + period - (v.pos - v.start) : v.pos) + n * v.step;
        const int64_t at = path <= v.end ? path - v.start : (path - v.start) % period;
        v.pos = at > length ? v.start + period - at : v.start + at;
        v.control = (v.control & ~0x40) | (at > length ? 0x40 : 0);
        return;
    }
    v.pos += n * v.step;
    if (v.pos <= v.end) return;
    if (v.loops()) {
        v.pos -= (v.pos - v.end + length - 1) / length * length;
    } else {
        v.pos = v.end;
        v.control |= 1;
    }
}

void Synth::moveVolume(Voice& v, int64_t n) {
    if (n <= 0 || !v.ramping()) return;
    const bool down = v.rampControl & 0x40;
    v.volume += down ? -n * v.rampStep : n * v.rampStep;
    if (down ? v.volume > v.low : v.volume < v.high) return;
    v.volume = down ? v.low : v.high;
    v.rampControl |= 1;
}

void Synth::advance(int64_t n) {
    for (int i = 0; i < active_; ++i) {
        movePosition(voices_[i], n);
        moveVolume(voices_[i], n);
    }
}

double Synth::sample(int64_t pos) const {
    const size_t a = size_t(pos >> kPosFrac) & (kMemory - 1), b = (a + 1) & (kMemory - 1);
    const double f = double(uint32_t(pos)) * (1.0 / 4294967296.0);
    const double here = (*samples_)[a], next = (*samples_)[b];
    return here + (next - here) * f;
}

double Synth::gain(int64_t volume) {
    const int64_t v = std::clamp<int64_t>(volume, 0, (int64_t(4096) << kVolFrac) - 1);
    const double* g = gainTable().g;
    const int i = int(v >> kVolFrac);
    const double f = double(v & ((int64_t(1) << kVolFrac) - 1)) * (1.0 / double(int64_t(1) << kVolFrac));
    return g[i] + (g[i + 1] - g[i]) * f;
}

void Synth::mix(int n, double* left, double* right, double* stepL, double* stepR) {
    if (n <= 0) return;
    if (!dac_) return advance(n);
    for (int i = 0; i < active_; ++i) mixVoice(voices_[i], n, left, right, stepL, stepR);
}

void Synth::mixVoice(Voice& v, int n, double* left, double* right, double* stepL, double* stepR) const {
    const double panL = double(15 - v.pan) / 15.0, panR = double(v.pan) / 15.0;
    int k = 0;
    while (k < n) {
        if (v.ramping()) {                         // at most about 70 frames: one by one
            const double x = sample(v.pos) * gain(v.volume);
            left[k] += x * panL;
            right[k] += x * panR;
            movePosition(v, 1);
            moveVolume(v, 1);
            ++k;
            continue;
        }
        const double g = gain(v.volume);
        if (!v.moving()) {                         // constant from frame k on
            const double x = sample(v.pos) * g;
            stepL[k] += x * panL;
            stepR[k] += x * panR;
            stepL[n] -= x * panL;
            stepR[n] -= x * panR;
            return;
        }
        k += v.pingPong() ? mixPingPong(v, n - k, g * panL, g * panR, left + k, right + k)
                          : mixForward(v, n - k, g * panL, g * panR, left + k, right + k);
    }
}

int Synth::mixPingPong(Voice& v, int n, double gainL, double gainR, double* left, double* right) const {
    const int64_t length = v.end - v.start, period = 2 * length;
    int k = 0;
    while (k < n) {
        // up to the turn (or, below the loop on the way in, up to its end)
        const bool back = (v.control & 0x40) && v.pos >= v.start && v.pos <= v.end;
        const int64_t path = back ? v.start + period - (v.pos - v.start) : v.pos;
        const int64_t stop = back ? v.start + period : v.end;
        const int m = int(std::min<int64_t>(n - k, path > stop ? 1 : (stop - path) / v.step + 1));
        const int64_t step = back ? -v.step : v.step;
        int64_t p = v.pos;
        for (int j = 0; j < m; ++j, p += step) {
            const double x = sample(p);
            left[k + j] += x * gainL;
            right[k + j] += x * gainR;
        }
        movePosition(v, m);
        k += m;
    }
    return n;
}

int Synth::mixForward(Voice& v, int n, double gainL, double gainR, double* left, double* right) const {
    int k = 0;
    while (k < n && v.moving()) {
        const int m = int(std::min<int64_t>(n - k, v.pos > v.end ? 1 : (v.end - v.pos) / v.step + 1));
        int64_t p = v.pos;
        for (int j = 0; j < m; ++j, p += v.step) {
            const double x = sample(p);
            left[k + j] += x * gainL;
            right[k + j] += x * gainR;
        }
        movePosition(v, m);
        k += m;
    }
    return k;
}

}  // namespace gus
