// Fashion's module player, routine by routine (fashion/re/notes-music.md): the loader 0x3a4a, the upload 0x3d8c and
// 0x424b, the card's set-up 0x4618 and 0x4819, the start 0x6132, the interrupt 0x5e09, the tick 0x64e9 with the row 0x6524,
// the tick effects 0x7010, the envelopes 0x72fa and the card's update 0x7981, and the stop 0x6316.
#include "vrfplay.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "exe.h"
#include "gf1.h"

namespace vrf {
namespace {

// Tables in main.
constexpr uint32_t kSignature = 0x39ea;      // "Een Vaag Roulerende Mod:"
constexpr uint32_t kTimerCounts = 0x6409;    // register 0x47 for 0x20.. beats per minute
constexpr uint32_t kFrequencies = 0x1f370;   // frame rates of 144 half tones x 64 steps
constexpr uint32_t kFrequencyCount = 0x2400;
constexpr uint32_t kFrameRates = 0x6e40;     // the card's frame rate for 0..32 voices
constexpr uint32_t kVolumes = 0x7679;        // 64 volumes -> the card's logarithmic volume (its high 8 bits)
constexpr uint32_t kChannelsOn = 0x0f06;     // 32 bytes, all 1
constexpr uint32_t kPans = 0x4338;           // 32 bytes: 3, 12, 3, 12 ..
constexpr uint32_t kIrqLatch = 0x4320, kDmaLatch = 0x4330;
constexpr int kIrq = 7, kDma = 3;            // ULTRASND=240,3,3,7,7: the capture's card
constexpr int kMidiIrq = 12;                 // 0x484e

constexpr uint16_t kFullFade = 0x8000;
constexpr uint8_t kKeyOff = 0xff;
constexpr uint8_t kGlobalVolume = 0x40;      // [0x6408], never written
constexpr uint8_t kLoudest = 0x3f;

uint8_t clampVolume(int v) { return uint8_t(std::clamp<int>(v, 0, kLoudest)); }

// Reads the file front to back as 0x3a2a does.
class Reader {
public:
    explicit Reader(std::span<const uint8_t> d) : d_(d) {}
    std::span<const uint8_t> take(size_t n) {
        if (n > d_.size() - at_) throw std::runtime_error("music: the module ends too early");
        at_ += n;
        return d_.subspan(at_ - n, n);
    }
    uint8_t u8() { return take(1)[0]; }
    uint16_t u16() { return word(take(2), 0); }
    uint32_t u32() { const uint32_t low = u16(); return low | uint32_t(u16()) << 16; }
    static uint16_t word(std::span<const uint8_t> d, size_t at) { return uint16_t(d[at] | d[at + 1] << 8); }

private:
    std::span<const uint8_t> d_;
    size_t at_ = 0;
};

// The fields of an envelope: its points, and its bytes and flags for the volume (0) or the panning (1).
Envelope readEnvelope(std::span<const uint8_t> d, int which) {
    const size_t points = which ? 0x131 : 0x101;
    Envelope e{};
    for (size_t i = 0; i < size_t(Envelope::kPoints); ++i) {
        e.x[i] = Reader::word(d, points + 4 * i);
        e.y[i] = d[points + 4 * i + 2];
    }
    e.count = d[which ? 0x162 : 0x161];
    e.sustain = d[which ? 0x166 : 0x163];
    e.loopStart = d[which ? 0x167 : 0x164];
    e.loopEnd = d[which ? 0x168 : 0x165];
    const int flags = which ? d[0x169] >> 4 : d[0x169];
    e.on = (flags & 1) != 0;
    e.hasSustain = (flags & 2) != 0;
    e.hasLoop = (flags & 4) != 0;
    if (e.count > Envelope::kPoints || e.loopStart >= Envelope::kPoints) throw std::runtime_error("music: a bad envelope");
    return e;
}

Instrument readInstrument(std::span<const uint8_t> d) {
    Instrument ins{};
    std::copy_n(d.begin() + 1, ins.sampleOf.size(), ins.sampleOf.begin());
    ins.volume = readEnvelope(d, 0);
    ins.panning = readEnvelope(d, 1);
    ins.fadeout = Reader::word(d, 0x16e);
    return ins;
}

Sample readSample(Reader& r) {
    Sample s{};
    s.length = r.u32();
    s.loopStart = r.u32();
    s.loopLength = r.u32();
    s.volume = r.u8();
    s.finetune = int8_t(r.u8());
    s.pan = r.u8();
    s.type = r.u8();
    s.relativeNote = int8_t(r.u8());
    return s;
}

// 0x6e2a: 64 steps per half tone, half a step per finetune unit.
uint32_t periodOf(uint8_t note, int8_t finetune) {
    return note ? uint32_t(note * 64 + (finetune >> 1)) : 0;
}
}  // namespace

// ------------------------------------------------------------------------------------------------ the module

const Event& Module::event(int order, int row, int channel) const {
    const uint16_t track = orderList.at(size_t(order * channels + channel));
    return events.at(tracks.at(size_t(track) * kRows + size_t(row)));
}

Module loadModule(std::span<const uint8_t> file) {
    Reader r(file);
    r.take(0x18);                                  // the signature, which Player checks against the program's
    r.take(0x16);                                  // the song's name
    Module m;
    m.orders = r.u16();
    const int instruments = r.u8();
    m.channels = r.u8() & 0x7f;                    // bit 7 goes to [0x3a29], which nothing reads
    m.restart = r.u16();
    m.speed = r.u8();
    m.tempo = r.u8();
    if (m.orders == 0 || m.channels == 0 || m.channels > 32 || m.tempo < 0x20) throw std::runtime_error("music: a bad module");
    for (int i = 0; i < m.orders * m.channels; ++i) m.orderList.push_back(r.u16());
    m.events.resize(r.u16());
    for (Event& e : m.events) {
        const std::span<const uint8_t> d = r.take(5);
        e = {d[0], d[1], d[2], d[3], d[4]};
    }
    m.tracks.resize(size_t(r.u16()) * kRows);
    for (uint16_t& t : m.tracks) t = r.u16();
    for (int i = 0; i < instruments; ++i) m.instruments.push_back(readInstrument(r.take(0x170)));
    const int samples = r.u16();
    for (int i = 0; i < samples; ++i) m.samples.push_back(readSample(r));
    uint32_t end = 0;                              // [0x1552]
    for (Sample& s : m.samples) {                  // 0x3e0f: every sample starts at the next multiple of 32 after the last
        s.address = ((end >> 5) + 1) << 5;
        s.data = r.take(s.length);
        end = s.address + s.length;
    }
    if (end > gus::kMemory) throw std::runtime_error("music: the samples do not fit on the card");
    return m;
}

// ------------------------------------------------------------------------------------------------ the card

Player::Player(const FashionExe& exe, const Module& module, gus::Card& card) : exe_(exe), module_(module), card_(card) {
    const std::span<const uint8_t> signature = exe.bytes(kSignature, 0x18), file = exe.file(0);
    if (!std::equal(signature.begin(), signature.end(), file.begin())) throw std::runtime_error("music: not a VRF module");
    for (const Sample& s : module.samples) finetunes_.push_back(s.finetune);
}

void Player::setUpCard() {
    card_.write8(0x4c, 0);                         // 0x43ab: is there memory on the card? (it pokes 0xaa and 0x55)
    card_.write8(0x4c, 1);
    card_.write8(0x4c, 0);
    voices_ = 32;
    resetCard();
    programLatches();
    resetCard();
}

void Player::resetCard() {
    card_.write8(0x4c, 0);
    card_.write8(0x4c, 1);
    card_.port(0x100, 3);
    card_.port(0x100, 0);
    card_.write8(0x41, 0);
    card_.write8(0x45, 0);
    card_.write8(0x49, 0);
    card_.write8(0x0e, voices_ - 1);
    for (int v = 0; v < 32; ++v) {
        card_.select(v);
        card_.write8(0x00, 3);
        card_.write8(0x0d, 3);
        card_.write16(0x01, 0x400);
        for (int reg : {0x02, 0x03, 0x04, 0x05, 0x0a, 0x0b}) card_.write16(reg, 0);
        card_.write8(0x06, 0x30);
        card_.write8(0x07, 0x10);
        card_.write8(0x08, 0xe0);
        card_.write16(0x09, 0);
        card_.write16(0x09, 0);
        card_.write8(0x0c, exe_.u8(kPans + uint32_t(v)));
    }
    card_.write8(0x4c, 7);
}

void Player::programLatches() {
    const int irq = exe_.u8(kIrqLatch + kIrq) | exe_.u8(kIrqLatch + kMidiIrq) << 3;
    const int dma = exe_.u8(kDmaLatch + kDma) | 0x40;
    card_.port(0x0f, 5);
    card_.port(0x00, 0x0b);
    card_.port(0x0b, 0);
    card_.port(0x0f, 0);
    card_.port(0x00, 0x0b);
    card_.port(0x0b, dma | 0x80);
    card_.port(0x00, 0x4b);
    card_.port(0x0b, irq);
    card_.port(0x00, 0x0b);
    card_.port(0x0b, dma);
    card_.port(0x00, 0x4b);
    card_.port(0x0b, irq);
    card_.select(0);
    card_.port(0x00, 9);
}

void Player::upload() {
    for (const Sample& s : module_.samples) {
        uint8_t value = 0;                         // [0x4249]
        uint32_t address = s.address;
        for (uint8_t delta : s.data) card_.poke(address++, value = uint8_t(value + delta));
    }
}

void Player::start() {
    position_ = {0, 0, uint8_t(module_.speed), uint8_t(module_.speed)};
    timerCount_ = exe_.u8(kTimerCounts + uint32_t(module_.tempo - 0x20));
    voices_ = std::max(14, module_.channels);
    channels_.assign(size_t(module_.channels), Channel());
    for (size_t i = 0; i < channels_.size(); ++i) {
        channels_[i].on = exe_.u8(kChannelsOn + uint32_t(i)) == 1;
        channels_[i].pan = uint8_t(exe_.u8(kPans + uint32_t(i)) << 4);
    }
    const uint32_t rate = exe_.u32(kFrameRates + 4 * uint32_t(voices_));
    frequencies_.resize(kFrequencyCount);
    for (uint32_t i = 0; i < kFrequencyCount; ++i)
        frequencies_[i] = uint32_t((uint64_t(exe_.u32(kFrequencies + 4 * i)) << 10) / rate);
    card_.write8(0x0e, voices_ - 1);
    card_.write8(0x4c, 7);
    card_.write8(0x47, timerCount_);
    card_.write8(0x45, 0);
    card_.write8(0x45, 8);
    card_.port(8, 4);                              // the timers' control register: timer 2 runs
    card_.port(9, 2);
}

void Player::stop() {
    card_.write8(0x45, 0);
    resetCard();
}

// ------------------------------------------------------------------------------------------------ the tick

void Player::timerInterrupt() {
    card_.write8(0x47, timerCount_);
    card_.write8(0x45, 0);
    card_.write8(0x45, 8);
    tick();
}

void Player::tick() {
    rowRead_ = false;
    if (paused_) return;
    if (started_) envelopes();
    if (int8_t(--position_.ticksLeft) <= 0) readRow();
    else if (started_) tickEffects();
    if (started_) updateCard();
}

// 0x653e: the next order, from the row a pattern break asked for (or 0).
void Player::nextOrder() {
    breakRowSet_ = false;
    uint8_t order = uint8_t(position_.order + 1);
    if (order >= uint8_t(module_.orders)) order = module_.restart == 0xffff ? 0 : uint8_t(module_.restart);
    position_.order = order;
    position_.row = breakRow_;
    breakRow_ = 0;
    loopRow_ = loopCount_ = 0;
}

void Player::readRow() {
    started_ = true;
    position_.ticksLeft = position_.speed;
    if (position_.row >= kRows || breakRowSet_) nextOrder();
    rowRead_ = true;
    playedOrder_ = position_.order;
    playedRow_ = position_.row;
    for (size_t i = 0; i < channels_.size(); ++i)  // (effects B and E6 change the row for the channels after them)
        readEvent(channels_[i], module_.event(position_.order, position_.row, int(i)));
    ++position_.row;
}

void Player::readEvent(Channel& c, const Event& e) {
    c.trigger = 0;
    if (e.note) {
        c.fade = kFullFade;
        c.keyOff = e.note == kKeyOff;
        if (c.keyOff) {
            c.volumeEnvelope.hold = 2;
            c.panEnvelope.hold = 2;
        } else {
            c.trigger |= 1;
            c.note = e.note;
        }
    }
    if (e.instrument) setInstrument(c, e.instrument);
    if (e.note) {
        c.glide = c.period;
        c.period = c.target = periodOf(c.note, c.finetune);
        c.frequency = frequencyOf(c.period);
        if (e.instrument) c.volume = c.sampleVolume;
    }
    c.effect = e.effect;
    if (e.param) c.param = e.param;
    rowVolumeColumn(c, e.volume);
    rowEffect(c, e.effect, e.param);
}

// An instrument number always starts the envelopes; the sample itself starts only with a note. The relative note is
// added to the channel's note, again for every instrument number without a note.
void Player::setInstrument(Channel& c, uint8_t number) {
    const Instrument& ins = module_.instruments.at(size_t(number) - 1);
    c.trigger |= 2;
    c.offset = 0;
    c.instrument = number;
    c.volumeEnvelope = {0, 0, uint16_t(ins.volume.on ? ins.volume.y[0] << 8 : 0x4000), c.volumeEnvelope.step, true, 0};
    c.fade = kFullFade;
    c.keyOff = false;
    c.sample = ins.sampleOf[c.note];
    const Sample& s = module_.samples.at(c.sample);
    c.note = uint8_t(c.note + s.relativeNote);
    c.address = s.address;
    c.last = s.length - 1;
    c.loopStart = s.loopStart;
    c.loopLength = s.loopLength;
    c.sampleVolume = std::min(s.volume, kLoudest);
    if (c.trigger & 1) c.volume = c.sampleVolume;
    c.finetune = finetunes_[c.sample];
    c.pan = s.pan;
    c.type = s.type;
    // the panning envelope's hold stays as it was
    c.panEnvelope = {0, 0, uint16_t(ins.panning.on ? ins.panning.y[0] << 8 : 0x2000), c.panEnvelope.step, true,
                     c.panEnvelope.hold};
}

uint32_t Player::frequencyOf(uint32_t period) const {
    if (period == 0) return 0;
    return frequencies_[std::clamp<uint32_t>(period, 64, kFrequencyCount + 63) - 64];   // the song stays inside the table
}

// ------------------------------------------------------------------------------------------------ the effects of a row

void Player::rowVolumeColumn(Channel& c, uint8_t v) {
    c.volumeColumn = v;
    const uint8_t x = v & 15;
    if (v >= 0x10 && v < 0x60) {
        rowEffect(c, 0xc, uint8_t(v - 0x10));
    } else if (v >= 0x80 && v < 0x90) {
        rowExtended(c, uint8_t(0xb0 | x));
    } else if (v >= 0x90 && v < 0xa0) {
        rowExtended(c, uint8_t(0xa0 | x));
    } else if (v >= 0xc0 && v < 0xd0) {
        c.panEnvelope.changed = true;
        c.pan = uint8_t(x << 4);
    } else if (v >= 0xf0) {
        rowEffect(c, 3, x);
    }
}

void Player::rowEffect(Channel& c, uint8_t effect, uint8_t param) {
    switch (effect) {
    case 0x3:                                      // 0x6a06: slide to the note
        c.trigger = 0;
        c.period = c.glide;
        if (param) c.glideSpeed = uint32_t(param) * 4;
        break;
    case 0x5:                                      // 0x6a29: the same and a volume slide
        c.trigger = 0;
        c.period = c.glide;
        break;
    case 0x9:                                      // 0x6a3d: sample offset
        c.offset = uint32_t(param) << 8;
        break;
    case 0xb:                                      // 0x6a47: jump to an order
        position_.row = 0xff;
        position_.order = param;
        loopRow_ = loopCount_ = 0;
        break;
    case 0xc:                                      // 0x6a62: volume
        c.lastVolume = c.volume;
        c.volume = std::min(param, kLoudest);
        break;
    case 0xd:                                      // 0x6a75: next order (the row in binary)
        breakRow_ = param;
        breakRowSet_ = true;
        break;
    case 0xe:
        rowExtended(c, param);
        break;
    case 0xf:                                      // 0x6ba8: speed or tempo
        if (param < 0x20) position_.speed = position_.ticksLeft = param;
        else timerCount_ = exe_.u8(kTimerCounts + uint32_t(param) - 0x20);
        break;
    default:
        break;
    }
}

void Player::rowExtended(Channel& c, uint8_t param) {
    const uint8_t x = param & 15;
    switch (param >> 4) {
    case 0x1: setPeriod(c, c.period - x); break;   // 0x6a91 (down, and E2 up: the other way round than effects 1 and 2)
    case 0x2: setPeriod(c, c.period + x); break;   // 0x6ac0
    case 0x5: finetunes_.at(c.sample) = int8_t(x << 4); break;     // 0x6aed
    case 0x6:                                      // 0x6b06: a loop inside the pattern (it never ends: 0x6b0c)
        if (x) {
            if (!loopCount_) loopCount_ = x;
            position_.row = loopRow_;
            --loopCount_;
        } else {
            loopRow_ = uint8_t(position_.row - 1);
        }
        break;
    case 0x9:                                      // 0x6b38
    case 0xd:                                      // 0x6b89
        c.countdown = c.countdownFrom = x;
        break;
    case 0xa:                                      // 0x6b47
        c.lastVolume = c.volume;
        c.volume = clampVolume(c.volume + x);
        break;
    case 0xb:                                      // 0x6b65
        c.lastVolume = c.volume;
        c.volume = clampVolume(c.volume - x);
        break;
    case 0xc: c.countdownFrom = x; break;          // 0x6b80 (not the countdown itself)
    case 0xe: position_.ticksLeft = uint8_t(x * position_.speed); break;   // 0x6b98
    default: break;
    }
}

// ------------------------------------------------------------------------------------------------ the effects of a tick

void Player::tickEffects() {
    for (size_t i = 0; i < channels_.size(); ++i) {
        Channel& c = channels_[i];
        card_.select(int(i));
        const uint8_t v = c.volumeColumn, x = v & 15;
        if (v >= 0x60 && v < 0x70) tickEffect(c, 0xa, x);
        else if (v >= 0x70 && v < 0x80) tickEffect(c, 0xa, uint8_t(x << 4));
        else if (v >= 0xf0) tickEffect(c, 3, x);
        tickEffect(c, c.effect, c.param);
    }
}

void Player::tickEffect(Channel& c, uint8_t effect, uint8_t param) {
    switch (effect) {
    case 0x1: setPeriod(c, c.period + uint32_t(param) * 4); break;   // 0x70c5
    case 0x2: setPeriod(c, c.period - uint32_t(param) * 4); break;   // 0x7095
    case 0x3: glideToTarget(c, param); break;      // 0x70f3
    case 0x5:                                      // 0x7172
        slideVolume(c, param);
        glideToTarget(c, 0);
        break;
    case 0xa:                                      // 0x71a2
        slideVolume(c, param);
        c.volumeEnvelope.changed = true;
        break;
    case 0xe: tickExtended(c, param); break;       // 0x71d3
    default: break;
    }
}

void Player::tickExtended(Channel& c, uint8_t param) {
    const int kind = param >> 4;
    if (kind != 0x9 && kind != 0xc && kind != 0xd) return;
    if (--c.countdown) return;
    if (kind == 0x9) {                             // 0x71e5: start the sample again every x ticks
        c.countdown = c.countdownFrom;
        c.trigger = 1;
    } else if (kind == 0xc) {                      // 0x7202: cut
        c.lastVolume = c.volume;
        c.volume = 0;
    } else {                                       // 0x721f: a late note (the note also starts with its row)
        c.trigger = 3;
    }
}

void Player::slideVolume(Channel& c, uint8_t param) {
    c.lastVolume = c.volume;
    c.volume = clampVolume(c.volume + (param >> 4) - (param & 15));
}

// Without a speed of its own it takes the remembered one, which is already x 4: effect 5 slides four times as fast.
void Player::glideToTarget(Channel& c, uint8_t speed) {
    const uint32_t step = (speed ? speed : c.glideSpeed) * 4;
    if (!step || !c.target || !c.period || c.target == c.period) return;
    const bool up = c.target > c.period;
    uint32_t to = up ? c.period + step : c.period - step;
    if (int32_t(up ? c.target - to : to - c.target) < 0) to = c.target;   // not past it
    c.glide = to;
    setPeriod(c, to);
}

void Player::setPeriod(Channel& c, uint32_t period) {
    c.period = period;
    c.frequency = frequencyOf(period);
    card_.write16(0x01, int(c.frequency));         // 0x7ca7
}

// ------------------------------------------------------------------------------------------------ the envelopes

namespace {
// The step from point i to the next one, per tick (0x74b1, 0x760a: a 16-bit idiv).
int16_t envelopeStep(const Envelope& e, size_t i) {
    const int dx = int16_t(uint16_t(e.x[i + 1] - e.x[i]));
    if (dx == 0) throw std::runtime_error("music: an envelope with two points at one tick");
    return int16_t((int(e.y[i + 1]) - int(e.y[i])) * 256 / dx);
}
}  // namespace

void Player::envelopes() {
    for (Channel& c : channels_) {
        if (!c.instrument) continue;
        const Instrument& ins = module_.instruments[size_t(c.instrument) - 1];
        c.volumeEnvelope.changed = false;
        if (c.keyOff) {                            // a fadeout of 0 also ends the note at once: 0x8000 counts as negative
            c.fade = uint16_t(c.fade - ins.fadeout);
            if (int16_t(c.fade) < 0) c.fade = 0;
        }
        volumeEnvelope(c);
        panEnvelope(c);
    }
}

void Player::volumeEnvelope(Channel& c) {
    const Envelope& e = module_.instruments[size_t(c.instrument) - 1].volume;
    EnvelopeState& s = c.volumeEnvelope;
    if (!e.on || s.hold == 1 || s.point >= e.count) return;
    if (s.point && e.x[s.point] != s.tick) {       // between two points
        const uint16_t next = uint16_t(s.value + s.step);
        s.changed = next >> 8 != s.value >> 8;
        s.value = next;
        ++s.tick;
        return;
    }
    if (e.hasLoop && s.point == e.loopEnd) {
        s.point = e.loopStart;
        s.tick = e.x[s.point];
    }
    if (++s.point >= e.count) return;              // the last point: the value stays
    const size_t i = size_t(s.point) - 1;
    if (e.hasSustain && e.sustain == i && s.hold != 2) s.hold = 1;
    s.step = uint16_t(envelopeStep(e, i));
    s.value = uint16_t(e.y[i] << 8);
    if (s.hold != 1) {
        s.value = uint16_t(s.value + s.step);
        ++s.tick;
    }
    s.changed = true;
}

void Player::panEnvelope(Channel& c) {
    const Envelope& e = module_.instruments[size_t(c.instrument) - 1].panning;
    EnvelopeState& s = c.panEnvelope;
    s.changed = false;
    if (!e.on || s.hold == 1 || s.point >= e.count) return;
    if (s.point && e.x[s.point] != s.tick) {
        const uint16_t next = uint16_t(s.value + s.step);
        s.changed = next >> 8 != s.value >> 8;
        s.value = next;
        ++s.tick;
        return;
    }
    if (e.hasLoop && s.point == e.loopEnd) {
        s.point = panEnvelopeLoopPoint(c.instrument);
        s.tick = e.x[e.loopStart];
    }
    if (++s.point >= e.count) return;
    const size_t i = size_t(s.point) - 1;
    if (e.hasSustain) s.hold = e.sustain == i;     // also after a key off, so that ends the hold for one point only
    s.step = uint16_t(envelopeStep(e, i));
    s.value = uint16_t(e.y[i] << 8);
    if (s.hold != 1) {
        s.value = uint16_t(s.value + s.step);
        ++s.tick;
    }
    s.changed = true;
}

// The original's slip at 0x75bc: `mov [edi+0x4ffa], bl` stores the low byte of the instrument's address where the loop's
// start point (in cl) should go. That byte is higher than any point number, so a panning envelope with a loop runs once
// and then stays at the loop's end. The address: the events, the tracks and the instruments follow each other in memory
// from a multiple of 16 on (0x100000 in the capture).
uint8_t Player::panEnvelopeLoopPoint(int instrument) const {
    return uint8_t(module_.events.size() * 5 + module_.tracks.size() * 2 + size_t(instrument - 1) * 0x170);
}

// ------------------------------------------------------------------------------------------------ the card's update

void Player::updateCard() {
    for (size_t i = 0; i < channels_.size(); ++i) {
        Channel& c = channels_[i];
        card_.select(int(i));
        if (c.on) {
            if (c.panEnvelope.changed) updatePan(c);
            if (c.trigger == 1 || c.trigger == 3) {
                startSample(c);
                rampVolume(c);
            } else if (c.volume != c.lastVolume) {
                rampVolume(c);
            } else if (c.keyOff || c.volumeEnvelope.changed || c.refresh) {
                c.refresh = false;
                if (finalVolume(c) != c.volume) rampVolume(c);
            }
        }
        c.lastVolume = c.volume;
        c.trigger = 0;
    }
}

// 0x776f and 0x79bf. The pan moves with the envelope by its distance to the nearer side, in 8-bit arithmetic: for a pan
// of 128 that distance is -128, so there the envelope moves it the other way.
void Player::updatePan(Channel& c) {
    int8_t side = int8_t(uint8_t(c.pan - 0x80));
    if (side >= 0) side = int8_t(-side);
    side = int8_t(uint8_t(side + 0x80));
    const int8_t swing = int8_t(uint8_t((c.panEnvelope.value >> 8) - 0x20));
    const int16_t shift = int16_t(int16_t(side * swing) >> 5);
    const uint8_t pan = uint8_t(shift + c.pan);
    if (pan == c.panRegister) return;
    c.panRegister = pan;
    uint8_t position = pan >> 4;
    if (position == 0 && (uint16_t(shift) >> 8) == 0) position = 15;   // the sum went past 255 (or the pan is far left)
    if (position == c.panRegister) return;
    c.panRegister = position;
    card_.write8(0x0c, position);
}

// The address registers: 13 + 16 bits of address << 9.
void Player::setAddress(int high, uint32_t address) {
    card_.write16(high, int(address >> 7 & 0xffff));
    card_.write16(high + 1, int(address << 9 & 0xffff));
}

// A note without an instrument number keeps the loop registers; one with an instrument sets them.
void Player::startSample(const Channel& c) {
    card_.write8(0x00, 3);
    setAddress(0x0a, c.address + c.offset);
    if (c.trigger == 3) {
        setAddress(0x02, c.address + c.loopStart);
        const uint32_t end = c.type & 1 ? c.loopStart + c.loopLength : c.last;
        setAddress(0x04, c.address + end - 1);
    }
    card_.write16(0x01, int(c.frequency));
    card_.write8(0x00, 3);
    card_.write8(0x00, (c.type << 3 & 0xff) | (c.type & 0x80) >> 5);
}

// The volume a voice gets, 0..63: volume x envelope x fade.
uint32_t Player::finalVolume(const Channel& c) {
    const uint32_t v = uint32_t(kGlobalVolume) * (c.volumeEnvelope.value >> 8) * c.volume;
    return (v >> 11 & 0xffff) * c.fade >> 16;
}

void Player::rampVolume(const Channel& c) {
    card_.write8(0x0d, 3);
    const int from = card_.readVolume() >> 8;
    const int to = exe_.u8(kVolumes + finalVolume(c));
    if (from == to) return;
    card_.write8(0x07, std::min(from, to));
    card_.write8(0x08, std::max(from, to));
    card_.write8(0x06, 0x3f);
    card_.write8(0x0d, from > to ? 0x40 : 0);
}

}  // namespace vrf
