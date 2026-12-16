// The writer's model (writer.h): the sprite table 0x454dec as 0x405030 loads it, the script commands 0x4052c4, the
// sync handling 0x4007af with writer_param 0x4056d0, the per-frame draw 0x405a48 with its sprite routine 0x405bf8 and
// the fade routines 0x405fa8 / 0x406070, the end of frame 0x40c6fc and the routines 0x4011d0 .. 0x401260, stepped
// pass by pass on the capture's main-loop schedule, with the whole program's rand() sequence (hyper/re/notes-writer.md,
// notes-core.md).
//
// The arithmetic that decides something visible by a threshold is done as the original does it: the sprite's alpha
// with the FPU's 24-bit chopped precision (control word 0x1c7f), so that the 6-bit alpha A = trunc(64 alpha) reaches
// the rows from 64 on (where a card nearly vanishes) in the same frames; rand() is Watcom's LCG.
#include "hyper/writer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "exe.h"
#include "hyper/rand_stream.h"
#include "hyper/timeline.h"
#include "music.h"

namespace hyper::writer {
namespace {

constexpr uint32_t kTable = 0x454dec;          // the sprite table: 43 entries of 36 bytes
constexpr uint32_t kEntrySize = 36;
constexpr uint32_t kFlashDuration = 0x454de4;   // the flash's duration before the first command (data)
constexpr uint32_t kNoiseLevel = 0x454de8;      // the noise level before the first sync (data)
constexpr uint32_t kLevelMax = 0x451527;        // 0x40c6fc's constants (doubles): 255, then 0.1, 0.005, 0.8, 2
constexpr uint32_t kZoomA = 0x451537, kZoomB = 0x45153f, kZoomC = 0x451547, kLevelMin = 0x45154f;
constexpr uint32_t kZoomLimit = 0x40c7a6;       // the immediate of 0x40c6fc's "cmp edi, 0x8c" (the pulse's range)

// The script's routines (code addresses) other than the writer's commands.
constexpr uint32_t kWhiteFlash96 = 0x4011d0;    // engine vtable +0x7c(rate): white flash, rate pushed as an immediate
constexpr uint32_t kWhiteFlash80 = 0x4011e4;
constexpr uint32_t kRateOperand = 10;           // offset of that immediate in both routines (push 0x3f75c28f)
constexpr uint32_t kBlurZoom = 0x401210;        // (n): blur n, zoom pulse n while the zoom is on
constexpr uint32_t kZoomOn = 0x401248;
constexpr uint32_t kZoomOff = 0x401254;
constexpr uint32_t kWobble = 0x401260;          // (n): line jitter n

// The capture's start: time(0) gives this seed (13 June 1998, 12:00:01 local, notes-core.md), and main calls rand()
// once for the loading message before the music starts.
constexpr uint32_t kCaptureSeed = 0x3582a201;
constexpr int kRandBeforeMusic = 1;
// Main tests the sync flag (0x4007af) a few instructions after the position read, and the schedule has the read to a
// tenth of a line: a sync that arrives up to half a tenth of a line after the read is handled in the pass (one in the
// capture: 52 at record 8389.563, 0.02 lines after the read).
constexpr double kSyncTest = 0.05 / 525.0;

// Watcom's rand() (0x40b182).
struct Rand {
    uint32_t seed = 0;
    int next() {
        seed = seed * 0x41c64e6du + 0x3039u;
        return int(seed >> 16 & 0x7fff);
    }
};

// A double rounded toward zero to float precision: the FPU with 24-bit precision and rounding toward zero.
double chop(double x) {
    if (x == 0 || !std::isfinite(x)) return x;
    uint64_t b;
    std::memcpy(&b, &x, 8);
    b &= ~((uint64_t(1) << 29) - 1);
    std::memcpy(&x, &b, 8);
    return x;
}

// A PNG's size from its IHDR (the pictures' sizes resolve the table's -1 / -2 positions).
bool pngSize(std::span<const uint8_t> d, int& w, int& h) {
    if (d.size() < 24 || d[0] != 0x89 || d[1] != 'P' || d[2] != 'N' || d[3] != 'G') return false;
    auto be = [&](size_t o) { return int(uint32_t(d[o]) << 24 | uint32_t(d[o + 1]) << 16 | uint32_t(d[o + 2]) << 8 | d[o + 3]); };
    w = be(16);
    h = be(20);
    return w > 0 && h > 0;
}

struct Task {
    int sprite = 0;
    int count = 0;
    float duration = 0;
    float vx = 0, vy = 0;
    Draw draw = Draw::Sprite;
};

// Everything the original keeps between iterations.
struct State {
    std::vector<Task> tasks;                    // from tail (drawn first) to head (drawn last)
    std::vector<float> x, y;                    // the sprites' centres (the table's x and y, moved by command 13)
    int flashCount = 0, flashMode = 0, flashDuration = 1;
    uint32_t flashColour = 0;
    int noiseRem = 0;
    float noiseLevel = 1;
    int glRem = 0, glTot = 0, glMod = 0;
    int shxRem = 0, shxTot = 0, shxAmp = 0;
    int shyRem = 0, shyTot = 0, shyAmp = 0;
    // the engine (0x40c18c's fields +0x0c .. +0x20) and [0x45db74]
    float decay = 0, level = 0;
    int zoom = 0, blur = 0, wobble = 0;
    bool zoomOn = false;
    Rand rnd;
};

class Stepper {
public:
    Stepper(const HyperExe& exe, std::vector<Sprite>& sprites) : exe_(exe), sp_(sprites) {}
    State s;

    // writer(cmd, a, b): 0x4052c4
    void command(int cmd, int a, int b) {
        bool sprite = a >= 0 && a < kSprites;
        switch (cmd) {
            case 1:   // add a
                if (sprite) {
                    Task t;
                    t.sprite = a;
                    t.draw = sp_[size_t(a)].type == kTypeFull ? Draw::Full : Draw::Sprite;   // 0x10000: unused
                    s.tasks.push_back(t);
                }
                break;
            case 2:   // remove the first task of sprite a from the head
                for (auto it = s.tasks.rbegin(); it != s.tasks.rend(); ++it)
                    if (it->sprite == a) { s.tasks.erase(std::next(it).base()); break; }
                break;
            case 3:   // a to the head
                if (Task* t = task(a)) {
                    Task copy = *t;
                    s.tasks.erase(s.tasks.begin() + (t - s.tasks.data()));
                    s.tasks.push_back(copy);
                }
                break;
            case 4:   // fade in a over b
            case 5:   // fade out
                if (Task* t = task(a)) {
                    t->count = 0;
                    t->duration = float(b);
                    t->draw = cmd == 4 ? Draw::FadeIn : Draw::FadeOut;
                }
                break;
            case 6:   // flash towards colour a over b
            case 7:   // flash from colour a
                s.flashColour = uint32_t(a);
                s.flashDuration = b;
                s.flashCount = 0;
                s.flashMode = cmd;
                break;
            case 8: s.flashMode = 0; break;
            case 9: param(9, a, 0, b); break;    // the script's 9 .. 12 (none in the script) take (a, b) as below
            case 10: s.glRem = b; s.glMod = b; break;
            case 11: s.shxRem = a; s.shxAmp = b; break;
            case 12: s.shyRem = a; s.shyAmp = b; break;
            case 13:  // velocity of a: b pixels per 70 refreshes
                if (Task* t = task(a)) t->vx = float(b);
                break;
            default: break;
        }
    }

    // writer_param(cmd, rem, tot, c): 0x4056d0 (from the sync values)
    void param(int cmd, int rem, int tot, int c) {
        switch (cmd) {
            case 9: s.noiseRem = rem; s.noiseLevel = float(chop((c + 1) * 0.125)); break;
            case 10: s.glRem = rem; s.glTot = tot; s.glMod = c; break;
            case 11: s.shxRem = rem; s.shxTot = tot; s.shxAmp = c; break;
            case 12: s.shyRem = rem; s.shyTot = tot; s.shyAmp = c; break;
            default: break;
        }
    }

    // 0x401210(n): the blur, and the zoom pulse while it is on
    void blurZoom(int n) {
        s.blur = n;
        if (s.zoomOn) s.zoom = n;
    }

    // The sync handling 0x4007af for a value that arrived `late` refreshes before the handling.
    void sync(int v, int late) {
        if (v < 0 || (v >> 4) > 4) return;
        switch (v >> 4) {
            case 0: {
                int d = (v & 8) ? 45 : 20;
                param(9, d - late, d, v & 7);
                break;
            }
            case 1: {
                int n = (v < 0x1a ? 2 * v - 30 : 25 * (v - 26) + 20) * 4 - late;
                if (n > 0) blurZoom(n);   // the handler's second vtable +0x8c(n) sets the same value
                break;
            }
            case 2:
                if (v < 0x2a) param(10, 15 - late, 15, v - 0x1f);
                else param(10, 70 - late, 70, 25 * (v - 0x2a) + 20);
                break;
            case 3: param(11, 50 - late, 50, v - 0x2f); break;
            case 4: param(12, 50 - late, 50, v - 0x3f); break;
            default: break;
        }
    }

    // One script entry (after the iteration's frame).
    void entry(const ScriptEntry& e) {
        if (e.routine == kWriter) command(e.arg[0], e.arg[1], e.arg[2]);
        else if (e.routine == kWhiteFlash96 || e.routine == kWhiteFlash80) whiteFlash(exe_.f32(e.routine + kRateOperand));
        else if (e.routine == kBlurZoom) blurZoom(e.arg[0]);
        else if (e.routine == kZoomOn) s.zoomOn = true;
        else if (e.routine == kZoomOff) s.zoomOn = false;
        else if (e.routine == kWobble) s.wobble = e.arg[0];
    }

    // The per-frame draw 0x405a48: the items it draws, the flash and the noise.
    void draw(std::vector<Item>& items, Frame& f, int dt) {
        // [0x498944] = (float) (dt * 0.0142857143), stored with the chop rounding: the motion's "seconds"
        const float seconds = float(chop(dt * 0.0142857143));
        f.first = uint32_t(items.size());
        for (Task& t : s.tasks) {
            t.count += dt;
            if (t.draw == Draw::Sprite) items.push_back(sprite(t, seconds));
            else items.push_back(full(t));
        }
        f.count = uint32_t(items.size()) - f.first;
        s.flashCount += dt;
        s.shxRem -= dt;
        s.shyRem -= dt;
        s.glRem -= dt;
        s.noiseRem -= dt;
        f.flashMode = s.flashMode;
        f.flashColour = s.flashColour;
        f.flashCount = s.flashCount;
        f.flashDuration = s.flashDuration;
        f.noise = -1;
        if (s.noiseRem > 0) {
            f.noise = s.rnd.next() % kNoiseFrames;
            f.noiseLevel = s.noiseLevel;
        }
    }

    // The end of frame 0x40c6fc.
    void endOfFrame(std::vector<int16_t>& lines, Frame& f, int dt, double levelMax, double levelMin) {
        f.blurRadius = 0;
        if (s.blur > 4) {
            f.blurRadius = s.rnd.next() % (s.blur / 4);
            s.blur -= dt;
        }
        if (dt > 0) s.level = float(s.level * std::pow(double(s.decay), double(dt)));
        s.level = float(std::clamp(double(s.level), -levelMax, levelMax));
        s.zoom -= dt;
        s.wobble -= dt;
        f.zoom = s.zoom;
        f.flashLevel = std::fabs(s.level) > levelMin ? s.level : 0.0f;
        f.flashDecay = s.decay;
        f.wobble = 0;
        f.lines = -1;
        if (s.wobble > 0) {
            f.wobble = s.wobble;
            f.lines = int32_t(lines.size());
            int y0 = -(s.wobble >> 1);
            for (int y = y0; y != y0 + 200; y++)
                lines.push_back(int16_t(std::clamp(y + s.rnd.next() % s.wobble, 0, 199)));
        } else {
            s.wobble = 0;
        }
    }

private:
    Task* task(int a) {
        for (auto it = s.tasks.rbegin(); it != s.tasks.rend(); ++it)
            if (it->sprite == a) return &*it;
        return nullptr;
    }

    // engine vtable +0x7c (0x40d680)
    void whiteFlash(float rate) {
        if (rate < 1.0f) s.decay = rate;
        s.level = 255.0f;
    }

    // 0x405f64 / 0x405fa8 / 0x406070: the full-screen pictures (the alpha evaluated by the drawing)
    Item full(const Task& t) const {
        Item it;
        it.sprite = t.sprite;
        it.draw = t.draw;
        it.alpha = sp_[size_t(t.sprite)].alpha;
        it.count = t.count;
        it.duration = t.duration;
        return it;
    }

    // 0x405bf8: one sprite of type 1 or 2 (`seconds` = [0x498944])
    Item sprite(const Task& t, float seconds) {
        const Sprite& e = sp_[size_t(t.sprite)];
        double v = 0, dx = 0, dy = 0;
        if (s.shxRem > 0 && s.shxTot > 0) {
            int r = s.rnd.next() % (2 * s.shxAmp) - s.shxAmp;
            dx = chop(r * chop(double(s.shxRem) / s.shxTot));
            v = chop(chop(s.shxRem * 0.25) / s.shxTot);
        }
        if (s.shyRem > 0 && s.shyTot > 0) {
            int r = s.rnd.next() % (2 * s.shyAmp) - s.shyAmp;
            dy = chop(r * chop(double(s.shyRem) / s.shyTot));
            v = chop(chop(chop(s.shyRem * 0.25) / s.shyTot) + v);
        }
        double alpha = chop(double(e.alpha) * chop(1.0 - v));
        if (e.jitter) {
            int n = e.jitter;
            dx = chop(chop(s.rnd.next() % n + chop(-n * 0.5)) + dx);
            dy = chop(chop(s.rnd.next() % n + chop(-n * 0.5)) + dy);
            int r3 = s.rnd.next() % 256;
            alpha = chop(chop(chop(chop(r3 * 0.00390625) * 0.2) + 0.9) * alpha);
        }
        // the motion: vx pixels per 70 refreshes, times [0x498944]
        const double perRefresh = 1.0 / 70.0;
        size_t i = size_t(t.sprite);
        s.x[i] = float(chop(s.x[i] + chop(double(t.vx) * seconds)));
        s.y[i] = float(chop(s.y[i] + chop(double(t.vy) * seconds)));
        Item it;
        it.sprite = t.sprite;
        it.draw = Draw::Sprite;
        it.x = float(s.x[i] + dx);
        it.y = float(s.y[i] + dy);
        it.vxRefresh = float(t.vx * perRefresh);
        it.vyRefresh = float(t.vy * perRefresh);
        if (s.glRem > 0 && e.jitter && s.glMod > 0) {
            int r = s.rnd.next() % s.glMod;
            int k = int(chop(chop(double(s.glRem) * r) / (s.glTot + 1)));
            it.blur = std::max(0, std::min(k, e.w / 2 - 1));
        }
        // 0x425738's alpha: A = trunc(64 alpha), M[A][v] = A v >> 6 for A < 64; the rows from 64 on belong to the
        // next table, (A - 64) v >> 5 (notes-writer.md): evaluated continuously within the branch A picks
        int A = int(chop(alpha * 64.0));
        double a64 = alpha * 64.0;
        it.gain = float(A < 64 ? std::min(alpha, 1.0) : std::max(0.0, a64 - 64.0) / 32.0);
        it.alpha = float(alpha);
        return it;
    }

    const HyperExe& exe_;
    std::vector<Sprite>& sp_;
};

}  // namespace

bool Model::build(const HyperExe& exe, const Timeline& timeline, const Soundtrack& music, RandStream& rands,
                  std::string* err) {
    // the sprite table, with the -1 / -2 positions resolved as 0x405030 does
    sprites_.assign(kSprites, Sprite{});
    for (int i = 0; i < kSprites; i++) {
        uint32_t a = kTable + uint32_t(i) * kEntrySize;
        Sprite& e = sprites_[size_t(i)];
        e.file = exe.cstr(exe.u32(a));
        e.x = exe.f32(a + 0x08);
        e.y = exe.f32(a + 0x0c);
        e.type = exe.s32(a + 0x10);
        e.alpha = exe.f32(a + 0x14);
        e.mode = exe.s32(a + 0x18);
        e.freePicture = exe.u8(a + 0x1c) == 1;
        e.jitter = exe.s32(a + 0x20);
        if (!exe.has(e.file) || !pngSize(exe.file(e.file), e.w, e.h)) {
            if (err) *err = "writer: no picture " + e.file;
            return false;
        }
        int hw = e.w / 2, hh = e.h / 2;
        if (e.x == -1.0f) e.x = float(hw);
        else if (e.x == -2.0f) e.x = float(320 - hw);
        if (e.y == -1.0f) e.y = float(hh);
        else if (e.y == -2.0f) e.y = float(200 - hh);
    }
    const double levelMax = exe.f64(kLevelMax), levelMin = exe.f64(kLevelMin);
    zoomC_[0] = exe.f64(kZoomA);
    zoomC_[1] = exe.f64(kZoomB);
    zoomC_[2] = exe.f64(kZoomC);
    zoomC_[3] = exe.u32(kZoomLimit);

    Stepper st(exe, sprites_);
    State& s = st.s;
    s.x.resize(kSprites);
    s.y.resize(kSprites);
    for (int i = 0; i < kSprites; i++) {
        s.x[size_t(i)] = sprites_[size_t(i)].x;
        s.y[size_t(i)] = sprites_[size_t(i)].y;
    }
    s.flashDuration = exe.s32(kFlashDuration);
    s.noiseLevel = exe.f32(kNoiseLevel);
    s.rnd.seed = kCaptureSeed;
    for (int i = 0; i < kRandBeforeMusic; i++) s.rnd.next();

    const auto& script = timeline.script();
    const auto& syncs = music.syncs;
    const auto& passes = timeline.passes();
    const auto& segments = timeline.segments();
    frames_.clear();
    items_.clear();
    lines_.clear();
    rands.seeds.assign(passes.size(), 0);
    size_t nextEntry = 0, nextSync = 0, run = 0;
    Frame prev;
    for (size_t j = 0; j < passes.size(); j++) {
        const Pass& p = passes[j];
        Frame f;
        f.dt = p.dt;
        // the sync value the music callback left since the previous pass's read (the last one), handled at the top of
        // the loop: late = [0x45dba0] - [0x45dbc0], the counters at the handling and at its arrival
        int value = -1;
        double arrived = 0;
        while (nextSync < syncs.size() && syncs[nextSync].at <= p.read + kSyncTest) {
            value = syncs[nextSync].value;
            arrived = syncs[nextSync].at;
            nextSync++;
        }
        if (value >= 0) {
            f.sync = value;
            f.late = int(std::floor(p.read - kReadOffset)) - int(std::floor(arrived - kReadOffset));
            st.sync(value, std::max(0, f.late));
        }
        // the frame: the part's routine (with its own rand() calls) calls the writer, then the end of frame
        while (run < segments.size() && segments[run].lastPass < int(j)) run++;
        const Segment* seg = run < segments.size() && segments[run].firstPass <= int(j) ? &segments[run] : nullptr;
        rands.seeds[j] = s.rnd.seed;
        f.writer = seg != nullptr;
        if (seg) {
            auto it = rands.frames.find(seg->scene);
            if (it != rands.frames.end()) it->second(int(j), s.rnd.seed);
            st.draw(items_, f, p.dt);
        } else {
            f.first = prev.first;
            f.count = prev.count;
            f.flashMode = prev.flashMode;
            f.flashColour = prev.flashColour;
            f.flashCount = prev.flashCount;
            f.flashDuration = prev.flashDuration;
            f.noise = prev.noise;
            f.noiseLevel = prev.noiseLevel;
        }
        st.endOfFrame(lines_, f, p.dt, levelMax, levelMin);
        // the script entries this pass's read has reached (a start-up may call rand())
        while (nextEntry < script.size() && script[nextEntry].pass <= int(j)) {
            const ScriptEntry& e = script[nextEntry++];
            auto it = rands.starts.find(e.routine);
            if (it != rands.starts.end()) it->second(s.rnd.seed);
            st.entry(e);
        }
        frames_.push_back(f);
        prev = f;
    }
    return true;
}

const Frame* Model::frame(int pass) const {
    if (pass < 0 || pass >= int(frames_.size())) return nullptr;
    return &frames_[size_t(pass)];
}

double Model::zoomFactor(int pass, double frac) const {
    const Frame* f = frame(pass);
    const Frame* p = frame(pass - 1);
    if (!f || !p) return 1.0;
    double z = p->zoom - frac * f->dt;
    if (z <= 0 || z >= zoomC_[3]) return 1.0;
    double q = zoomC_[0] * z;
    return 1.0 - q * q * zoomC_[1] * zoomC_[2];
}

}  // namespace hyper::writer
