// MIDAS 0.7 beta 1's XM loader (xmLoadModule 0x421520, pattern conversion 0x421190) and Generic Module Player (XM
// branch: gmpPlaySong 0x41ec90, gmpPlay 0x41f28c, update 0x41f334, playRow 0x41fa6c, tickCommands 0x4201d4, the
// helpers 0x4202e8..0x420758 and the commands 0x433cd0..0x4348b3) as HYPER.exe has them, routine by routine after
// hyper/re/models/music/midas07.py (which reproduces every register write of hyper/re/full.gus). See xmplay.h;
// hyper/re/notes-music.md sections 3 and 4.
#include "xmplay.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <stdexcept>

#include "exe.h"
#include "gusdev.h"

namespace midas {

namespace {
constexpr uint32_t kXmFx = 0x45a72c;     // 36 bytes: XM effect 0x00..0x23 -> GMP command
constexpr uint32_t kXmEfx = 0x45a750;    // 16 bytes: XM Exy: x -> GMP command
constexpr uint32_t kInfoMem = 0x45a700;  // 34 bytes: 1 = a command with info 0 takes its last non-zero info
constexpr uint32_t kAmiga = 0x459850;    // 96 dwords: 12 notes x 8 finetunes, FT2's Amiga periods
constexpr uint32_t kLinear = 0x459a00;   // 768 dwords: 8363 x 64 x 2^(-k / 768)
constexpr uint32_t kVibSine = 0x45c6f0;  // 32 bytes: half a sine, 0..255
constexpr uint32_t kAutoVibSine = 0x45a600;  // 256 signed bytes: the auto-vibrato sine
constexpr uint32_t kRetrigMul = 0x45c710;    // 16 signed bytes: Rxy volume factor (x 1/16), 0: add instead
constexpr uint32_t kRetrigAdd = 0x45c720;    // 16 signed bytes: Rxy volume change
constexpr uint32_t kRowTable = 0x45c840;     // XM row handlers (34 dwords)
constexpr uint32_t kTickTable = 0x45c8c8;    // XM tick handlers (34 dwords)
constexpr int64_t kMaxPeriod = 0xd600, kMinPeriod = 0x39;  // play handle +0x34 / +0x38 for XM
constexpr int kShift = 2;                // +0x3c: period shift
constexpr int kMaxVolume = 0x40;         // +0x40
constexpr int kCommands = 0x22;          // commands 0..0x21; above: error 0x11

// The handlers of gmpcmds.c by address (the XM tables hold these).
enum : uint32_t {
    hNone = 0x433cd0, hSpeed = 0x433cd4, hTempo = 0x433d34, hSetVol = 0x433d54, hGlobalVol = 0x433d68,
    hSetPan = 0x433d88, hVolSlide = 0x433d9c, hGVolSlide = 0x433ed8, hFineVolUp = 0x433f18, hFineVolDown = 0x433f34,
    hPanSlide = 0x433f50, hPortaUp = 0x433f7c, hPortaDown = 0x433ff4, hFinePortaUp = 0x43406c,
    hFinePortaDown = 0x43408c, hXFineUp = 0x4340ac, hXFineDown = 0x4340c0, hTonePorta = 0x434134,
    hTonePortaRow = 0x434160, hTpVolSlide = 0x4341a8, hVibrato = 0x4341cc, hVibVolSlide = 0x434250,
    hOffset = 0x43425c, hRetrigRow = 0x4342b8, hRetrig = 0x4342c4, hMultiRetrig = 0x434334, hJump = 0x4343d8,
    hBreak = 0x434440, hNoteCut = 0x4344f8, hNoteDelayRow = 0x434524, hNoteDelay = 0x434564, hPatDelay = 0x434598,
    hE8 = 0x4345bc, hArpeggio = 0x434604, hSync = 0x4346c8, hPatLoop = 0x434704,
};

int s8(int x) { return int8_t(uint8_t(x)); }
int s16(int x) { return int16_t(uint16_t(x)); }
int64_t s32(int64_t x) { return int32_t(uint32_t(uint64_t(x))); }
int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

struct Reader {  // little-endian reads of the file, bounds-checked
    std::span<const uint8_t> d;
    void need(size_t at, size_t n) const {
        if (at + n > d.size() || at + n < at) throw std::runtime_error("XM module: truncated");
    }
    uint8_t u8(size_t at) const { need(at, 1); return d[at]; }
    uint16_t u16(size_t at) const { need(at, 2); return uint16_t(d[at] | d[at + 1] << 8); }
    uint32_t u32(size_t at) const { need(at, 4); return uint32_t(d[at] | d[at + 1] << 8 | d[at + 2] << 16 | uint32_t(d[at + 3]) << 24); }
};

// 0x421190: one FT2 packed pattern -> GMP pattern data. used / maxInst: the "instrument used" flags and the highest
// instrument number the patterns name ([0x56a998], [0x56a9b8]).
std::vector<uint8_t> convertPattern(const HyperExe& exe, const Reader& f, size_t at, size_t packed, int rows,
                                    int chans, std::array<uint8_t, 256>& used, int& maxInst) {
    std::vector<uint8_t> out;
    if (!packed) return std::vector<uint8_t>(size_t(rows), 0);  // every row empty
    size_t i = at;
    const size_t end = at + packed;
    auto next = [&] {
        if (i >= end) throw std::runtime_error("XM module: pattern data overrun");
        return int(f.u8(i++));
    };
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < chans; c++) {
            int flag = 0, note = 0xff, inst = 0xff, vol = 0, fx = 0, fp = 0;
            int b = next(), m;
            if (b & 0x80) {
                m = b & 0x7f;
            } else {  // no mask: all five bytes, the first is this one
                m = 0x7f;
                i--;
            }
            if (m & 1) {
                const int n = next();
                if (n > 0x60) {
                    note = 0xfe;  // 97 (key off) and above
                } else {  // C division: note 0 gives 0xff, "no note" (the flag is set all the same)
                    const int k = n - 1, o = k / 12;
                    note = ((o << 4) | (k - o * 12)) & 0xff;
                }
                flag |= 0x20;
            }
            if (m & 2) {
                inst = (next() - 1) & 0xff;  // kept with a key off (0.50a cleared it)
                if (inst != 0xff) {
                    maxInst = std::max(maxInst, inst);
                    used[size_t(inst)] = 1;
                    flag |= 0x20;
                }
            }
            if (m & 4) {
                vol = next();
                if (vol) {
                    if (vol >= 0x10 && vol <= 0x50) vol -= 0x10;
                    flag |= 0x40;
                }
            }
            if (m & 8) fx = next();
            if (m & 0x10) fp = next();
            int cmd = 0;
            if (fx || fp) {
                cmd = exe.u8(kXmFx + uint32_t(fx));  // the raw parameter is kept (0.50a converted x / -y)
                switch (fx) {
                case 0xe:
                    cmd = exe.u8(kXmEfx + uint32_t(fp >> 4));
                    fp &= 0xf;
                    break;
                case 0xf: cmd = fp >= 0x20 ? 0x10 : 0xf; break;
                case 0x14:  // Kxx: key off now (the tick is ignored)
                    flag |= 0x20;
                    note = 0xfe;
                    cmd = 0;
                    break;
                case 0x21:  // X1y / X2y: extra fine portamento
                    cmd = (fp & 0xf0) == 0x10 ? 0x1f : (fp & 0xf0) == 0x20 ? 0x20 : 0;
                    fp &= 0xf;
                    break;
                default: break;
                }
                if (cmd) flag |= 0x80;
            }
            if (flag) {
                out.push_back(uint8_t(flag | c));
                if (flag & 0x20) {
                    out.push_back(uint8_t(note));
                    out.push_back(uint8_t(inst));
                }
                if (flag & 0x40) out.push_back(uint8_t(vol));
                if (flag & 0x80) {
                    out.push_back(uint8_t(cmd));
                    out.push_back(uint8_t(fp));
                }
            }
        }
        out.push_back(0);
    }
    return out;
}

// The GMP envelope: n, sustain (0xff none), loop start, loop end (0xff none), the 12 points as in the file.
Envelope makeEnvelope(const Reader& f, size_t points, int n, int sus, int ls, int le) {
    Envelope e;
    e.n = n;
    e.sus = s8(sus);
    e.ls = s8(ls);
    e.le = s8(le);
    e.raw[0] = uint8_t(n);
    e.raw[1] = uint8_t(sus);
    e.raw[2] = uint8_t(ls);
    e.raw[3] = uint8_t(le);
    for (size_t k = 0; k < 48; k++) e.raw[4 + k] = f.u8(points + k);
    return e;
}
}  // namespace

int Envelope::x(int k) const {
    const int o = 4 + 4 * k;
    return k >= -1 && o + 1 < int(raw.size()) ? s16(raw[size_t(o)] | raw[size_t(o) + 1] << 8) : 0;
}

int Envelope::y(int k) const {
    const int o = 6 + 4 * k;
    return k >= -1 && o + 1 < int(raw.size()) ? s16(raw[size_t(o)] | raw[size_t(o) + 1] << 8) : 0;
}

// ---------------------------------------------------------------------------------------------- the loader

Module loadXM(std::span<const uint8_t> file, const HyperExe& exe, GusDevice& sd) {
    const Reader f{file};
    if (file.size() < 80 || std::string(reinterpret_cast<const char*>(file.data()), 17) != "Extended Module: " ||
        f.u16(58) < 0x104)
        throw std::runtime_error("not an XM module MIDAS loads (error 0xf)");
    Module m;
    m.name.assign(reinterpret_cast<const char*>(file.data()) + 17, 20);
    m.name = m.name.substr(0, m.name.find('\0'));
    const uint32_t headerSize = f.u32(60);
    m.length = f.u16(64);
    m.restart = f.u16(66);
    m.numChans = f.u16(68);
    const int filePatterns = f.u16(70), fileInstruments = f.u16(72);
    m.linear = f.u16(74) & 1;
    m.speed = f.u16(76);
    m.tempo = f.u16(78);
    if (m.length < 1 || m.length > 256 || m.numChans < 1 || m.numChans > 32)
        throw std::runtime_error("XM module: bad header");
    int patterns = filePatterns;
    for (int i = 0; i < m.length; i++) {
        m.orders.push_back(f.u8(80 + size_t(i)));
        patterns = std::max(patterns, m.orders.back() + 1);  // patterns the orders use but the file lacks
    }

    // the patterns, converted; the missing ones get 64 empty rows
    std::array<uint8_t, 256> used{};
    int maxInst = 0;
    size_t p = 60 + size_t(headerSize);
    for (int i = 0; i < patterns; i++) {
        Pattern pt;
        if (i < filePatterns) {
            const uint32_t hl = f.u32(p);
            pt.rows = f.u16(p + 5);
            if (pt.rows > 256 || pt.rows == 0) throw std::runtime_error("XM module: bad pattern (error 0xf)");
            const size_t packed = f.u16(p + 7);
            f.need(p + hl, packed);
            pt.data = convertPattern(exe, f, p + hl, packed, pt.rows, m.numChans, used, maxInst);
            p += hl + packed;
        } else {
            pt.data.assign(64, 0);
        }
        m.patterns.push_back(std::move(pt));
    }

    // the instruments: a used one gets max(keymap) + 1 sample records (at least 1), an unused one none; one the
    // file does not have but a pattern names gets one empty record
    const int instruments = std::max(fileInstruments, maxInst + 1);
    std::vector<std::vector<size_t>> dataAt;  // per instrument: the file offset of each record's sample data
    struct FileSample { uint32_t length, loopStart, loopLength; int volume, finetune, type, panning, relNote; size_t data; };
    for (int i = 0; i < instruments; i++) {
        Instrument in;
        std::vector<FileSample> fs;
        int nfile = 0, nkey = 0;
        if (i < fileInstruments) {
            const uint32_t isize = f.u32(p);
            nfile = f.u16(p + 27);
            if (nfile) {
                const size_t q = p + 29;
                const uint32_t shsize = f.u32(q);
                std::vector<uint8_t> keymap(96);
                for (size_t k = 0; k < 96; k++) {
                    keymap[k] = f.u8(q + 4 + k);
                    nkey = std::max(nkey, keymap[k] + 1);
                }
                if (nkey > 1) in.keymap = keymap;
                // nvol, npan, volsus, volls, volle, pansus, panls, panle, voltype, pantype, vibtype, sweep, depth, rate
                const size_t t = q + 196;
                const int volType = f.u8(t + 8), panType = f.u8(t + 9);
                auto loopOf = [&](int type, size_t ls) {  // a loop whose start equals its end is no loop
                    const int a = f.u8(ls), b = f.u8(ls + 1);
                    return (type & 4) && a != b ? std::pair<int, int>{a, b} : std::pair<int, int>{0xff, 0xff};
                };
                if (volType & 1) {
                    in.hasVolEnv = true;
                    const auto [ls, le] = loopOf(volType, t + 3);
                    in.volEnv = makeEnvelope(f, q + 100, f.u8(t), (volType & 2) ? f.u8(t + 2) : 0xff, ls, le);
                }
                if (panType & 1) {
                    in.hasPanEnv = true;
                    const auto [ls, le] = loopOf(panType, t + 6);
                    in.panEnv = makeEnvelope(f, q + 148, f.u8(t + 1), (panType & 2) ? f.u8(t + 5) : 0xff, ls, le);
                }
                in.vibType = f.u8(t + 10);
                in.vibSweep = f.u8(t + 11);
                in.vibDepth = f.u8(t + 12);
                in.vibRate = f.u8(t + 13);
                in.fadeout = f.u16(q + 210);
                p += isize;
                for (int s = 0; s < nfile; s++) {
                    fs.push_back({f.u32(p), f.u32(p + 4), f.u32(p + 8), f.u8(p + 12), s8(f.u8(p + 13)), f.u8(p + 14),
                                  f.u8(p + 15), s8(f.u8(p + 16)), 0});
                    p += shsize;
                }
                for (FileSample& h : fs) {
                    h.data = p;
                    p += h.length;
                }
            } else {
                p += isize;
            }
        }
        const int n = used[size_t(i)] ? std::max(nkey, 1) : 0;
        in.samples.resize(size_t(n));
        for (int s = 0; s < n && s < nfile; s++) {  // records past the file's samples stay empty (type 0)
            Sample& sm = in.samples[size_t(s)];
            const FileSample& h = fs[size_t(s)];
            sm.length = h.length;
            sm.loopStart = h.loopStart;
            sm.loopEnd = h.loopStart + h.loopLength;
            sm.volume = h.volume;
            sm.panning = h.panning;
            sm.relNote = h.relNote;
            sm.finetune = h.finetune;
            sm.type = (h.type & 0x10) ? 2 : 1;
            const int lt = h.type & 3;
            sm.loop = lt == 1 || lt == 2;
            sm.loopType = sm.loop ? lt : 0;
            if (sm.loopEnd == sm.loopStart) sm.loop = sm.loopType = 0;
        }
        m.instruments.push_back(std::move(in));
        dataAt.emplace_back(size_t(n), 0);
        for (int s = 0; s < n && s < nfile; s++) dataAt.back()[size_t(s)] = fs[size_t(s)].data;
    }

    // the second pass: the sample data decoded as MIDAS keeps it (8-bit unsigned, 16-bit signed words for the GUS)
    // and AddSample, in instrument / sample order; empty records get no handle
    for (size_t i = 0; i < m.instruments.size(); i++) {
        for (size_t s = 0; s < m.instruments[i].samples.size(); s++) {
            Sample& sm = m.instruments[i].samples[s];
            if (sm.type == 0) continue;
            const size_t at = dataAt[i][s];
            if (sm.length == 0) sm.type = 0;
            std::vector<uint8_t> data;
            f.need(at, sm.length);
            if (sm.type == 2) {
                uint16_t acc = 0;
                for (uint32_t k = 0; k < sm.length / 2; k++) {
                    acc = uint16_t(acc + f.u16(at + 2 * k));
                    data.push_back(uint8_t(acc));
                    data.push_back(uint8_t(acc >> 8));
                }
                if (sm.length & 1) data.push_back(file[at + sm.length - 1]);
            } else if (sm.type == 1) {
                uint8_t acc = 0;
                for (uint32_t k = 0; k < sm.length; k++) {
                    acc = uint8_t(acc + file[at + k]);
                    data.push_back(uint8_t(acc + 0x80));
                }
            }
            sm.handle = sd.addSample(data, sm.type, sm.length, sm.loop, sm.loopStart, sm.loopEnd, sm.loopType);
        }
    }
    return m;
}

// ---------------------------------------------------------------------------------------------- the player

Player::Player(Module& m, const HyperExe& exe, GusDevice& sd) : m_(m), exe_(exe), sd_(sd) {
    static constexpr uint32_t kRowHandlers[] = {hNone, hTonePortaRow, hSetPan, hOffset, hJump, hSetVol, hBreak,
                                                hSpeed, hTempo, hFinePortaUp, hFinePortaDown, hPatLoop, hE8,
                                                hRetrigRow, hFineVolUp, hFineVolDown, hNoteCut, hNoteDelayRow,
                                                hPatDelay, hGlobalVol, hSync, hXFineUp, hXFineDown};
    static constexpr uint32_t kTickHandlers[] = {hNone, hArpeggio, hPortaUp, hPortaDown, hTonePorta, hVibrato,
                                                 hTpVolSlide, hVibVolSlide, hVolSlide, hRetrig, hNoteCut,
                                                 hNoteDelay, hGVolSlide, hMultiRetrig, hPanSlide};
    for (int k = 0; k < kCommands; k++) {
        rowTable_[size_t(k)] = exe.u32(kRowTable + 4 * uint32_t(k));
        tickTable_[size_t(k)] = exe.u32(kTickTable + 4 * uint32_t(k));
        memFlags_[size_t(k)] = exe.u8(kInfoMem + uint32_t(k));
        if (std::find(std::begin(kRowHandlers), std::end(kRowHandlers), rowTable_[size_t(k)]) == std::end(kRowHandlers) ||
            std::find(std::begin(kTickHandlers), std::end(kTickHandlers), tickTable_[size_t(k)]) == std::end(kTickHandlers))
            throw std::runtime_error("GMP: a command handler the port does not have");
    }
}

const Instrument& Player::ins(int i) const {
    // instrument -1 (no instrument yet) is only read where its sample is 0xff, so never used (midas07.py reads the
    // last, as Python's index -1 does)
    return i < 0 ? m_.instruments.back() : m_.instruments[size_t(i)];
}

const Sample& Player::sampleOf(const Instrument& in, int s) const {
    static const Sample none;  // out of range: memory MIDAS would read past the records (never in this song)
    return s >= 0 && size_t(s) < in.samples.size() ? in.samples[size_t(s)] : none;
}

int Player::keymapSample(const Instrument& in, int note) const {
    const int k = clampi((note >> 4) * 12 + (note & 0xf), 0, 0x5f);
    return in.keymap.empty() ? 0 : in.keymap[size_t(k)];
}

int Player::infoMem(int cmd) const { return memFlags_[size_t(cmd)]; }

void Player::setTempo(int bpm) {  // 0x4202e8
    if (bpm == 0) return;
    tempo_ = bpm;
    sd_.setUpdRate(bpm * 40);
    tempoChanged_ = true;  // the update-rate callback (tmrSetUpdRate)
}

void Player::playSong() {  // 0x41ec90
    hasData_ = false;
    speed_ = m_.speed;
    tick_ = 0;
    row_ = 0;
    patDelay_ = 0;
    sync_ = -1;
    globalVolume_ = m_.globalVolume;
    tempo_ = m_.tempo;
    setTempo(m_.tempo);
    pos_ = 0;
    loopEnd_ = m_.length - 1;
    restart_ = m_.restart;
    pattern_ = m_.orders[0];
    ch_.assign(size_t(m_.numChans), Channel{});
    for (int i = 0; i < m_.numChans; i++) {
        ch_[size_t(i)].sdch = i;
        cur_ = &ch_[size_t(i)];
        setPanning(0x80);  // the module's panning table: all 0x80, stored (the GMP type is already XM)
    }
    info_ = {pos_, pattern_, row_};
}

// ---- periods and frequencies (0x420334 .. 0x420758)

int64_t Player::notePeriod(int note) const {
    const Channel& c = *cur_;
    const Sample& s = sampleOf(ins(c.inst), c.sample);
    const int n = clampi((note & 0xf) + ((note & 0xf0) >> 4) * 12 + s.relNote, 0, 0x76);
    if (m_.linear) return 0x1e00 - n * 64 - s.finetune / 2;
    int ft = s.finetune;
    const int oct = n / 12, ni = n % 12;
    int f16 = ft / 16;  // the index can leave the table: read what the program reads
    const int64_t p1 = exe_.u32(uint32_t(int64_t(kAmiga) + 4 * (ni * 8 + f16)));
    if (ft < 0) {
        f16--;
        ft = -ft;
    } else {
        f16++;
    }
    const int64_t p2 = exe_.u32(uint32_t(int64_t(kAmiga) + 4 * (f16 + ni * 8)));
    const int fr = ft & 0xf;
    return s32(int64_t(uint32_t(uint64_t(p1 * (16 - fr) + p2 * fr))) * 2) >> oct;
}

uint32_t Player::periodRate(int64_t per) const {  // 0x42059c
    const uint32_t p = uint32_t(uint64_t(per));
    if (p == 0) throw std::runtime_error("GMP: period 0 (error 0x11)");
    if (m_.linear) return exe_.u32(kLinear + 4 * (p % 0x300)) >> ((p / 0x300) & 31);
    return 0xda7790u / p;
}

int64_t Player::clampPeriod(int64_t per) const {
    return std::clamp<int64_t>(int64_t(uint32_t(uint64_t(per))), kMinPeriod, kMaxPeriod);
}

void Player::setPeriod(int64_t per) {  // 0x420624
    if (uint32_t(uint64_t(per)) == 0) return;
    per = clampPeriod(per);
    cur_->period = per;
    cur_->realPeriod = per;
}

void Player::changePeriod(int64_t per) { cur_->realPeriod = clampPeriod(per); }  // 0x42065c

void Player::setVolume(int v) {  // 0x42068c
    v = clampi(v, 0, kMaxVolume);
    cur_->vol = cur_->vol2 = v;
}

void Player::setPanning(int p) { cur_->pan = clampi(p, 0, 0xff); }  // 0x4206dc, XM: stored; update() sends it

void Player::newNote() {  // 0x420758
    Channel& c = *cur_;
    c.vibPos = 0;
    if (c.inst != -1 && c.sample != 0xff) {
        if (c.note == 0xfe) {  // key off: the envelopes go on past their sustain; without a volume envelope: silence
            c.vdone = c.pdone = 0;
            c.keyoff = 1;
            if (!ins(c.inst).hasVolEnv && !(c.flags & 4)) c.vol = c.vol2 = 0;
        } else {
            c.lastNote = c.note;
            c.period = notePeriod(c.note);
            c.realPeriod = c.period;  // 0x420558
            sd_.playSound(c.sdch, periodRate(c.period));
            if (c.offset) sd_.setPosition(c.sdch, uint32_t(uint64_t(c.offset)));
        }
    }
    c.flags &= ~1;
}

// ---- the tick (0x41f28c), the row (0x41fa6c)

void Player::play() {
    rowRead_ = false;
    if (++tick_ >= speed_) {
        tick_ = 0;
        playRow();
    } else {
        tickCommands();
    }
    update();
}

void Player::advanceOrder() {  // the end of playRow and Dxx
    for (;;) {
        if (++pos_ > loopEnd_ || m_.orders[size_t(pos_)] == 0xffff) pos_ = restart_;
        if (m_.orders[size_t(pos_)] != 0xfffe) break;
    }
    pattern_ = m_.orders[size_t(pos_)];
    hasData_ = false;
}

void Player::playRow() {
    rowRead_ = true;
    info_ = {pos_, pattern_, row_};
    if (patDelay_) {  // the row's commands again with their raw info, and the tick commands
        for (Channel& c : ch_) {
            cur_ = &c;
            if (c.flags & 8) {
                if (c.cmd >= kCommands) throw std::runtime_error("GMP: bad command (error 0x11)");
                rowCommand(c.cmd, c.info);
            }
        }
        tickCommands();
        patDelay_--;
        return;
    }
    const std::vector<uint8_t>& pd = m_.patterns[size_t(pattern_)].data;
    auto at = [&](size_t i) -> int {
        if (i >= pd.size()) throw std::runtime_error("GMP: pattern data overrun");
        return pd[i];
    };
    if (!hasData_) {  // the pattern from its start, skipping `row` rows
        size_t i = 0;
        for (int r = 0; r < row_; r++)
            for (;;) {
                const int b = at(i++);
                i += (b & 0x20 ? 2 : 0) + (b & 0x40 ? 1 : 0) + (b & 0x80 ? 2 : 0);
                if (b == 0) break;
            }
        hasData_ = true;
        dataPos_ = i;
    }
    for (Channel& c : ch_) c.flags &= ~0xf;  // 0x10 (delayed note) stays
    size_t i = dataPos_;
    for (;;) {
        const int b = at(i++);
        const int chn = b & 0x1f;
        if (chn >= int(ch_.size())) {
            i += (b & 0x20 ? 2 : 0) + (b & 0x40 ? 1 : 0) + (b & 0x80 ? 2 : 0);
        } else {
            Channel& c = ch_[size_t(chn)];
            if (b & 0x20) {
                const int nt = at(i), inst = at(i + 1);
                i += 2;
                if (nt != 0xff) {
                    c.note = nt;
                    c.flags |= 1;
                }
                if (inst != 0xff) {
                    c.newInst = inst;
                    c.flags |= 4;
                }
            }
            if (b & 0x40) {
                c.volCol = at(i++);
                c.flags |= 2;
            }
            if (b & 0x80) {
                c.cmd = at(i);
                c.info = at(i + 1);
                c.flags |= 8;
                i += 2;
            }
        }
        if (b == 0) break;
    }
    dataPos_ = i;
    for (Channel& c : ch_) {
        cur_ = &c;
        if (c.flags & 4) {  // an instrument byte: the envelopes, fadeout and auto-vibrato restart
            c.vdone = c.ppos = c.pdone = 0;
            c.fade = 0x10000;
            c.avPos = c.avDepth = 0;
            c.keyoff = 0;
            c.vpos = 0;
            if ((c.flags & 1) && c.note < 0xfe && !((c.flags & 8) && c.cmd == 4)) {  // tone porta keeps the old one
                c.inst = c.newInst;
                c.sample = keymapSample(ins(c.inst), c.note);
            }
            if (c.sample != 0xff) {
                const Sample& s = sampleOf(ins(c.inst), c.sample);
                c.vol = c.vol2 = std::min(std::max(s.volume, 0), kMaxVolume);
                setPanning(s.panning);
                c.offset = 0;
                if ((c.flags & 1) && s.handle) sd_.setSample(c.sdch, s.handle);
            }
        }
        if (c.flags & 2) {  // the volume column
            if (c.volCol <= 0x40) c.vol = c.vol2 = std::min(c.volCol, kMaxVolume);
            else volumeRow(c);
        }
        if ((c.flags & 8) && c.cmd) {
            if (c.cmd >= kCommands) throw std::runtime_error("GMP: bad command (error 0x11)");
            int info = c.info;
            if (info) c.mem[size_t(c.cmd)] = info;
            else if (infoMem(c.cmd)) info = c.mem[size_t(c.cmd)];
            rowCommand(c.cmd, info);
        }
        if (c.flags & 1) {  // a note (tone portamento, sample offset and note delay clear it)
            if (c.inst != -1) {
                if (c.note < 0xfe) c.sample = keymapSample(ins(c.inst), c.note);  // the current instrument's keymap
                if (c.sample != 0xff && c.note != 0xfe) {
                    c.offset = 0;
                    c.inst = c.newInst;  // the instrument byte's instrument, also without one in this row
                    const Sample& s = sampleOf(ins(c.inst), c.sample);
                    if (s.handle) sd_.setSample(c.sdch, s.handle);
                }
            }
            newNote();
        } else if (!(((c.flags & 8) && c.cmd == 5) || (c.volCol & 0xf0) == 0xb0)) {
            c.realPeriod = clampPeriod(c.period);  // undoes vibrato / arpeggio (not on a vibrato row, stale Bx too)
        }
    }
    if (hasData_) {  // no jump, break or loop this row
        if (++row_ >= m_.patterns[size_t(pattern_)].rows) {
            row_ = 0;
            advanceOrder();
        }
    }
}

void Player::tickCommands() {  // 0x4201d4
    for (Channel& c : ch_) {
        cur_ = &c;
        if ((c.flags & 2) && c.volCol > 0x40) volumeTick(c);
        if (c.flags & 8) {
            if (c.cmd >= kCommands) throw std::runtime_error("GMP: bad command (error 0x11)");
            int info = c.info;
            if (!info && infoMem(c.cmd)) info = c.mem[size_t(c.cmd)];
            tickCommand(c.cmd, info);
        }
    }
}

// ---- update (0x41f334): volume, fadeout, envelopes, panning, auto-vibrato; the device calls of every tick

// The envelope's value (y << 8) at position pos: the first point at or after pos, interpolated from the point before
// (C division); past the last point the volume envelope takes point n - 1, the panning envelope point n (0x41f61d).
int Player::envValue(const Envelope& e, int pos, bool lastIsNMinus1) {
    int pt = -1;
    for (int k = 0; k < e.n; k++)
        if (e.x(k) >= pos) {
            pt = k;
            break;
        }
    if (pt == -1) pt = lastIsNMinus1 ? e.n - 1 : e.n;
    const int x1 = e.x(pt);
    if (x1 == pos) return e.y(pt) * 256;
    const int x0 = e.x(pt - 1), y0 = e.y(pt - 1), y1 = e.y(pt);
    if (x1 == x0) throw std::runtime_error("GMP: envelope points at the same position (divide error)");
    return y0 * 256 + (y1 - y0) * 256 / (x1 - x0) * (pos - x0);
}

// The sustain / position / loop step (0x41f49d .. 0x41f562).
void Player::envStep(const Envelope& e, int& pos, int& done, int keyoff) {
    if (e.x(e.sus) == pos && !keyoff && e.sus != -1) done = 1;
    if (done) return;
    if (e.x(e.n - 1) > pos) pos++;
    if (e.x(e.le) <= pos && e.le != -1) pos = e.x(e.ls);
    if (e.x(e.sus) == pos && !keyoff && e.sus != -1) done = 1;
}

void Player::update() {
    for (Channel& c : ch_) {
        cur_ = &c;
        int vol = c.vol2;
        if (c.inst != -1) {
            const Instrument& in = ins(c.inst);
            vol = int((int64_t(vol) * c.fade) >> 16);
            if (c.keyoff) c.fade = std::max(c.fade - 2 * in.fadeout, 0);
            if (in.hasVolEnv) {
                const int e = envValue(in.volEnv, c.vpos, true);
                vol = clampi(int((int64_t(e) * vol) >> 14), 0, 0x40);
                envStep(in.volEnv, c.vpos, c.vdone, c.keyoff);
            }
        }
        vol = clampi((vol * globalVolume_) >> 6, 0, 0x40);
        c.finalVol = vol & 0xff;
        sd_.setVolume(c.sdch, uint32_t(vol));
        int pan = c.pan;
        if (c.inst != -1 && ins(c.inst).hasPanEnv) {
            const Instrument& in = ins(c.inst);
            const int d = (envValue(in.panEnv, c.ppos, false) >> 8) - 0x20;
            pan += pan >= 0x80 ? d * (0x80 - (pan - 0x80)) / 32 : d * pan / 32;
            pan = clampi(pan, 0, 0xff);
            envStep(in.panEnv, c.ppos, c.pdone, c.keyoff);
        }
        sd_.setPanning(c.sdch, clampi((pan - 0x80) / 2, -0x40, 0x40));
        if (c.inst == -1) continue;
        const Instrument& in = ins(c.inst);
        if (in.vibDepth == 0) {
            c.finalPeriod = c.realPeriod;
        } else {
            if (in.vibSweep == 0) {
                c.avDepth = in.vibDepth << 8;
            } else if (!c.keyoff) {
                c.avDepth += (in.vibDepth << 8) / in.vibSweep;
                if ((c.avDepth >> 8) > in.vibDepth) c.avDepth = in.vibDepth << 8;
            }
            c.avPos = (c.avPos + in.vibRate) & 0xff;
            int v;
            switch (in.vibType) {  // jump table 0x41f324
            case 1: v = (c.avPos & 0x80) ? 0x40 : -0x40; break;
            case 2: v = ((0x40 + (c.avPos >> 1)) & 0x7f) - 0x40; break;
            case 3: v = ((0x40 - (c.avPos >> 1)) & 0x7f) - 0x40; break;
            default: v = exe_.s8(kAutoVibSine + uint32_t(c.avPos)); break;
            }
            c.finalPeriod = ((int64_t(v) * c.avDepth) >> 14) + c.realPeriod;
            if (s32(c.finalPeriod) < kMinPeriod) c.finalPeriod = kMinPeriod;  // signed compares
            if (s32(c.finalPeriod) > kMaxPeriod) c.finalPeriod = kMaxPeriod;
        }
        if (c.finalPeriod) sd_.setRate(c.sdch, periodRate(c.finalPeriod));
    }
}

// ---- commands (XM row handlers table 0x45c840, tick handlers 0x45c8c8)

void Player::volSlide(int info) {  // 0x433d9c: its own memory (+0x6f); x ? vol + x : vol - y
    Channel& c = *cur_;
    if (info == 0) info = c.volSlideMem;
    else c.volSlideMem = info;
    setVolume((info & 0xf0) ? c.vol + (info >> 4) : c.vol - (info & 0xf));
}

void Player::tonePortaRow() {  // 0x434160 (3xx and 5xy rows, volume column Fx): the target, the note not played
    Channel& c = *cur_;
    if ((c.flags & 1) && c.inst != -1 && c.sample != 0xff && c.note != 0xfe) {
        c.target = notePeriod(c.note);
        c.flags &= ~1;
    }
}

void Player::tonePortaCore(int speed) {  // 0x434144
    Channel& c = *cur_;
    if (c.target == 0) return;
    if (speed) c.portaSpeed = speed;
    if (c.period == c.target) return;
    const int64_t step = int64_t(c.portaSpeed) << kShift;
    if (c.period < c.target) {
        const int64_t p = c.period + step;
        setPeriod(p >= c.target ? c.target : p);
    } else {
        setPeriod(c.period - c.target <= step ? c.target : c.period - step);
    }
}

void Player::vibratoCore(int info) {  // 0x4341dc
    Channel& c = *cur_;
    if (info & 0xf) c.vibDepth = info & 0xf;
    if (info & 0xf0) c.vibSpeed = info >> 4;
    const int d = (exe_.u8(kVibSine + uint32_t(c.vibPos & 0x1f)) * c.vibDepth) >> (7 - kShift);
    changePeriod((c.vibPos & 0x20) ? c.period - d : c.period + d);
    c.vibPos = (c.vibPos + c.vibSpeed) & 0xff;
}

void Player::rowCommand(int cmd, int info) {
    Channel& c = *cur_;
    switch (rowTable_[size_t(cmd)]) {
    case hTonePortaRow: tonePortaRow(); break;                         // 3xx, 5xy
    case hSetPan: setPanning(c.info); break;                           // 8xx
    case hOffset:                                                      // 9xx: the note starts at the offset now
        if (c.info) c.offMem = c.info;
        if (c.flags & 1) {
            c.offset = int64_t(c.offMem) << 8;
            newNote();
        }
        break;
    case hJump:                                                        // Bxx
        pos_ = c.info;
        if (pos_ > loopEnd_) pos_ = restart_;
        pattern_ = m_.orders[size_t(pos_)];
        hasData_ = false;
        row_ = 0;
        break;
    case hSetVol: setVolume(c.info); break;                            // Cxx
    case hBreak: {                                                     // Dxx
        if (hasData_) advanceOrder();
        const int r = c.info;
        row_ = r <= 0x63 ? (r >> 4) * 10 + (r & 0xf) : 0x3f;
        break;
    }
    case hSpeed:                                                       // Fxx < 0x20 (F00: restart the song)
        if (c.info) {
            speed_ = c.info;
        } else {
            pos_ = restart_;
            hasData_ = false;
            row_ = 0;
            pattern_ = m_.orders[size_t(pos_)];
        }
        break;
    case hTempo:                                                       // Fxx >= 0x20
        if (c.info >= 0x20) setTempo(c.info);
        break;
    case hFinePortaUp: setPeriod(c.period - (int64_t(info) << kShift)); break;    // E1y
    case hFinePortaDown: setPeriod(c.period - (info >> kShift)); break;           // E2y: MIDAS 0.7's bug
    case hPatLoop: {                                                   // E6y
        int to = -1;
        if (c.info == 0) {
            c.loopRow = row_ & 0xff;
        } else if (c.loopCount == 0) {
            c.loopCount = c.info;
            to = c.loopRow;
        } else if (--c.loopCount) {
            to = c.loopRow;
        }
        if (to != -1) {
            hasData_ = false;
            row_ = to;
        }
        break;
    }
    case hE8: {                                                        // E8y: 16 positions
        const int x = c.info;
        setPanning(x < 7 ? x << 3 : x > 8 ? 0x80 - (0xf - x) * 8 : 0x40);
        break;
    }
    case hRetrigRow: c.retrig = 1; break;                              // E9y, Rxy
    case hFineVolUp: setVolume(c.vol + info); break;                   // EAy
    case hFineVolDown: setVolume(c.vol - info); break;                 // EBy
    case hNoteCut:                                                     // ECy
        if (c.info == tick_) setVolume(0);
        break;
    case hNoteDelayRow:                                                // EDy
        if (c.info && (c.flags & 1)) c.flags = (c.flags | 0x10) & ~1;
        else c.flags &= ~0x10;
        break;
    case hPatDelay:                                                    // EEy
        if (patDelay_ == 0) patDelay_ = c.info;
        break;
    case hGlobalVol: globalVolume_ = std::min(c.info, 0x40); break;    // Gxx
    case hSync:                                                        // Wxx: handle +0x54, the callback at once
        sync_ = c.info;
        if (onSync) onSync(c.info, pos_, row_);
        break;
    case hXFineUp: setPeriod(c.period - info); break;                  // X1y
    case hXFineDown: setPeriod(c.period + info); break;                // X2y
    default: break;                                                    // hNone
    }
}

void Player::tickCommand(int cmd, int info) {
    Channel& c = *cur_;
    switch (tickTable_[size_t(cmd)]) {
    case hArpeggio: {                                                  // 0xy
        int semi = c.note & 0xf, oct = (c.note >> 4) & 0xf;
        if (c.inst == -1 || c.sample == 0xff || c.note == 0xfe) return;
        const int k = tick_ % 3;
        if (k == 1) semi += (info >> 4) & 0xf;
        else if (k == 2) semi += info & 0xf;
        if (semi > 11) {
            semi -= 12;
            oct++;
        }
        changePeriod(notePeriod((oct << 4) | semi));
        break;
    }
    case hPortaUp: setPeriod(c.period - (int64_t(info) << kShift)); break;      // 1xx
    case hPortaDown: setPeriod(c.period + (int64_t(info) << kShift)); break;    // 2xx
    case hTonePorta: tonePortaCore(c.info); break;                     // 3xx: the raw info
    case hVibrato: vibratoCore(c.info); break;                         // 4xy: the raw info
    case hTpVolSlide:                                                  // 5xy
        volSlide(info);
        tonePortaCore(0);
        break;
    case hVibVolSlide:                                                 // 6xy
        volSlide(info);
        vibratoCore(0);
        break;
    case hVolSlide: volSlide(info); break;                             // Axy
    case hRetrig:                                                      // E9y: restarts the sample at the offset
        if (c.info && c.retrig >= (c.info & 0xf)) {
            sd_.setPosition(c.sdch, uint32_t(uint64_t(c.offset)));
            c.retrig = 0;
        }
        c.retrig = (c.retrig + 1) & 0xff;
        break;
    case hNoteCut:                                                     // ECy
        if (c.info == tick_) setVolume(0);
        break;
    case hNoteDelay:                                                   // EDy
        if (c.info == tick_ && (c.flags & 0x10)) newNote();
        break;
    case hGVolSlide: {                                                 // Hxy
        const int v = (info & 0xf0) ? globalVolume_ + (info >> 4) : globalVolume_ - (info & 0xf);
        globalVolume_ = clampi(v, 0, 0x40);
        break;
    }
    case hMultiRetrig:                                                 // Rxy
        if (c.retrig >= (info & 0xf)) {
            sd_.setPosition(c.sdch, uint32_t(uint64_t(c.offset)));
            const uint32_t x = uint32_t(info >> 4);
            c.retrig = 0;
            if (exe_.u8(kRetrigMul + x) == 0) setVolume(c.vol + exe_.s8(kRetrigAdd + x));
            else setVolume((exe_.s8(kRetrigMul + x) * c.vol) >> 4);
        }
        c.retrig = (c.retrig + 1) & 0xff;
        break;
    case hPanSlide:                                                    // Pxy
        setPanning((info & 0xf0) ? c.pan + (info >> 4) : c.pan - (info & 0xf));
        break;
    default: break;                                                    // hNone
    }
}

void Player::volumeRow(Channel& c) {  // 0x4347a0
    const int x = c.volCol & 0xf;
    switch (c.volCol & 0xf0) {
    case 0x80: setVolume(c.vol - x); break;
    case 0x90: setVolume(c.vol + x); break;
    case 0xa0: c.vibSpeed = x; break;
    case 0xc0: setPanning((x << 4) | x); break;
    case 0xf0: tonePortaRow(); break;
    default: break;
    }
}

void Player::volumeTick(Channel& c) {  // 0x43481c
    const int x = c.volCol & 0xf;
    switch (c.volCol & 0xf0) {
    case 0x60: setVolume(c.vol - x); break;
    case 0x70: setVolume(c.vol + x); break;
    case 0xb0: vibratoCore(x); break;
    case 0xd0: setPanning(c.pan - x); break;
    case 0xe0: setPanning(c.pan + x); break;
    case 0xf0: tonePortaCore(x << 4); break;
    default: break;
    }
}

}  // namespace midas
