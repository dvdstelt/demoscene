// What the fourth part (greetings, 0x61640) and the sixth (credits, 0x6a942) share: part 6 is part 4's code at
// +0x9302 with its own copies of the data (robot/re/notes-texts.md sections 1 to 9). Pages of letter-spaced names in
// der piipo's font over a brown texture that boils in place. Ports the set-up (the texture 0x61682..0x616c7 with the
// in-place blur 0x61511, the accumulator clear 0x616cc, the page layout 0x61538 with the shared printer 0x3a304
// through robot::Font), the main loop (the page switch 0x616fb, the palette 0x61759..0x61857, the warp
// 0x61859..0x618b3, the temporal filter 0x618b5, the swap 0x618fc) and the random state of the callbacks 0x6193d /
// 0x6ac37; the part files give the addresses and the rest of their callbacks.
//
// The texture is a feedback process on the original's grid, and the remake runs it there, laid out as the original
// lays it out in memory: frame A (T + 0x28000, T = the set-up's 0x40000 bytes) and frame B right after it, 65,536
// values each (204.8 rows of 320; rows 0..199 are shown), the 321 static texture values before A, and after B what
// the run has at [0xbbd0] + 0x8000 (never written by these parts: a row of part 1's trail buffer, a texture of mean 13
// in the capture's run; the remake puts the static texture there, 321 values of mean 11.7, as nothing of part 1's
// state is known here). Every draw warps the frame read into the other one in runs of four values, each run moved by
// -1, 0 or +1 in x and y by the warp's generator (seeded per draw with the callback's random state,
// robot::stepRor13), in the original's order, so all the edge rules of notes section 4 hold as they are (the top
// reads the static texture or A's old bottom, the bottom reads the new top or what is after B, x wraps into the
// neighbouring row); then the temporal filter acc = (3 acc + new) / 4 smooths what was written. The values are
// floats instead of bytes:
//   - the set-up's in-place blur runs as it is, in floats. It is a recursive filter (the left and upper neighbours
//     are already blurred) whose impulse response is centred with variance 1 px^2 per axis per pass but far from a
//     Gaussian; a Gaussian of variance 2 px^2 makes the texture smoother and about 10 % flatter than the original's
//     (standard deviation 7.0 against 7.8 after the set-up, 4.9 against 5.3 on screen), the recurrence keeps it;
//   - no truncation and no 8-bit wrap: what the shifts truncate is taken off as its mean instead (3/8 of a level per
//     shift, so 3/4 per in-place pass and 1.5 levels in the filter's steady state), which keeps the texture as
//     dark as the original's (mean 10.2 of 63 on screen; 13.2 without) without its steps.
// The frame is shown through the brown ramp evaluated per output pixel from the bicubically interpolated value, and
// blended between whole draws by the fraction of a callback. The text is the font laid out by the printer's rules
// (the spaces between the letters are in the strings: 8 pixels each), white with opacity coverage x (63 / 64) (T /
// 256) over the background: palette bank L = background colour moved towards white by (21 L T / 256) / 64.
//
// Time: record F + n shows the frame drawn after n callbacks (one draw per refresh, robot/re/PORT.md); that draw
// uses the random state and the fades after callback n and the page the callbacks had chosen by then. The capture
// skips a draw now and then (73 refreshes in part 4, 26 in part 6) and boils a little more slowly; the remake draws
// every refresh.
#pragma once
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "demo.h"
#include "exe.h"
#include "robot/core.h"
#include "robot/text.h"

namespace pages {

// ---- the texture's memory (notes-texts.md sections 2 and 4), in bytes of the original
constexpr int kTexBytes = 0x40000;   // T = [0xbbe4]: cleared, dotted and blurred by the set-up
constexpr int kFrameA = 0x28000;     // frame A = [0xbbcc] - 0x8000 = T + 0x28000 (the first frame read)
constexpr int kFrame = 0x10000;      // one frame: 0x4000 dwords (0x6186b)
constexpr int kDwords = kFrame / 4;
constexpr int kW = 320, kH = 200, kShown = kW * kH;
constexpr int kReach = 0x141;        // the warp's offset bias (0x61892: sub edx, 0x141): reads reach 321 bytes back
constexpr int kMemA = kReach;        // A in Sim::mem, after the static values in front of it
constexpr int kMemB = kReach + kFrame;
constexpr int kMemSize = kReach + 2 * kFrame + kReach + 4;   // reads past B reach 324 bytes beyond it

// ---- what the bytes truncated, taken off as its mean (see the top of the file)
constexpr float kBlurLoss = 1.5f;     // two in-place passes 0x61511: 3/8 per shift plus half the two new neighbours'
constexpr float kFilterLoss = 0.375f; // floor((3 acc + new) / 4): 3/8 per draw (1.5 levels in the steady state)

// ---- the page layout 0x61538
constexpr int kTopRow = 16;           // [0xbbd8] + 0x1400 (0x6156a)
constexpr int kLineStep = 21;         // + 0x1a40 per line (0x615ea)

// The texture of the set-up (0x61682..0x616c7, the same in both parts): T cleared, a 2x2 dot of value
// (ror32(x, 16) & 63) wherever the generator x = ror32(x ^ 0x5cc, 13) + 0x9d has its low three bits clear (x from 0,
// one step per byte, later dots over earlier ones), then the in-place blur 0x61511 twice: T[p] = (T[p - 1] + T[p + 1] +
// T[p - 320] + T[p + 320]) / 4 for p ascending, so T[p - 1] and T[p - 320] are already new (x - 1 of column 0 is the
// last value of the row above). Holds what the draws read: the 321 values in front of A and A itself.
struct BrownTexture {
    std::vector<float> pre, a;

    explicit BrownTexture(Ctx&) {
        constexpr int kPad = 0x400;   // room for the dots past T's end and the rows the blur reads around T
        std::vector<double> t(size_t(kTexBytes + 2 * kPad), 0.0);
        uint32_t x = 0;               // mov eax, 0 (0x61682)
        for (int p = 0; p < kTexBytes; p++) {
            if ((x & 7) == 0) {
                double v = double(robot::ror32(x, 16) & 0x3f);
                size_t q = size_t(kPad + p);
                t[q] = t[q + 1] = t[q + kW] = t[q + kW + 1] = v;
            }
            x = robot::ror32(x ^ 0x5cc, 13) + 0x9d;
        }
        for (int pass = 0; pass < 2; pass++)
            for (size_t p = kPad; p < size_t(kPad + kTexBytes); p++)
                t[p] = (t[p - 1] + t[p + 1] + t[p - kW] + t[p + kW]) * 0.25;
        auto value = [&](int p) { return std::max(0.0f, float(t[size_t(kPad + p)]) - kBlurLoss); };
        for (int i = 0; i < kReach; i++) pre.push_back(value(kFrameA - kReach + i));
        for (int i = 0; i < kFrame; i++) a.push_back(value(kFrameA + i));
    }
};

// The two fades and the page after a callback (state 0 = the values in the file).
struct Fades {
    int text = 0, bg = 0;
    bool page2 = false;   // part 4's [0x60d05] set: the next draw lays out page 2
};
// A part's callback after its random step: the fades from the music position it sees (order = [0x3d986], row =
// the row word [0x3d983]).
using CallbackRule = void (*)(Fades&, int order, int row);

struct PartData {
    uint32_t rnd;        // the callback's random state (file value: the seed)
    uint32_t textFade;   // the text fade T (file value)
    uint32_t bgFade;     // the background fade (file value)
    uint32_t page;       // the page pointer; its file value is page 1
    uint32_t page2;      // the immediate of the page 2 pointer in the main loop (0: one page)
    uint32_t brown;      // the 64-colour brown ramp
    uint32_t rowTab;     // the warp's row table: dwords 320 i
    CallbackRule rule;
};

const char* const kTextureFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D field;   // the filtered frame: texture values 0..63, 320 x 200
uniform vec3 ramp[64];     // the brown ramp
uniform float bg;          // the background fade / 256
void main() {
    float v = clamp(texBicubic(field, uv).r, 0.0, 63.0);
    int i = min(int(v), 62);
    o = vec4(mix(ramp[i], ramp[i + 1], v - float(i)) * bg, 1.0);
}
)";

class PagesScene : public Scene {
public:
    explicit PagesScene(const PartData& d) : d_(d) {}
    ~PagesScene() override { field_.destroy(); }

    void init(Ctx& c) override {
        const RobotExe& x = *c.exe;
        tex0_ = &c.shared<BrownTexture>();
        auto pal = robot::palette(x, d_.brown, 64);
        for (int i = 0; i < 64; i++) {
            ramp_[size_t(3 * i)] = pal[size_t(i)].x;
            ramp_[size_t(3 * i + 1)] = pal[size_t(i)].y;
            ramp_[size_t(3 * i + 2)] = pal[size_t(i)].z;
        }
        for (int k = 0; k < 3; k++) rowTab_[size_t(k)] = std::clamp(int(x.u32(d_.rowTab + 4u * uint32_t(k))), 0, 2 * kW);
        const robot::Font& font = c.shared<robot::Font>();
        pages_[0] = layout(font, x, x.u32(d_.page));
        if (d_.page2) pages_[1] = layout(font, x, x.u32(d_.page2));
        sim_.mem.assign(size_t(kMemSize), 0.0f);
        sim_.acc.assign(size_t(kShown), 0.0f);
        prev_.assign(size_t(kShown), 0.0f);
        shown_.assign(size_t(kShown), 0.0f);
        field_.createRaw(kW, kH, GL_R32F, GL_RED, GL_FLOAT, nullptr, true, false, false);
        shader_.build(kImageVS, kTextureFS, "pages texture");
        stepper_.first = 1;
    }

    void render(Ctx& c, double r) override {
        callbacks(c);
        int last = int(fades_.size()) - 1;
        double n = std::clamp(c.callbacks(r), 0.0, double(last - 1));
        Steps st = stepsOf(n);
        int n0 = st.n, n1 = n0 + 1;
        float f = float(st.frac);
        advance(n1);

        // the background: frame n0 to frame n1, through the ramp at the fade between them
        for (int i = 0; i < kShown; i++) shown_[size_t(i)] = prev_[size_t(i)] + (sim_.acc[size_t(i)] - prev_[size_t(i)]) * f;
        field_.bind(0);
        gl::PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        gl::TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kW, kH, GL_RED, GL_FLOAT, shown_.data());
        const Fades& a = fades_[size_t(n0)];
        const Fades& b = fades_[size_t(n1)];
        setBlend(Blend::None);
        shader_.use();
        shader_.set("field", 0);
        shader_.set("vgah", c.vgaH);
        shader_.set("rect", 0.0f, 0.0f, float(kW), float(kH));
        shader_.set("uvr", 0.0f, 0.0f, 1.0f, 1.0f);
        shader_.set("bg", float((a.bg + (b.bg - a.bg) * st.frac) / 256.0));
        gl::Uniform3fv(shader_.loc("ramp"), 64, ramp_.data());
        drawQuad();

        // the text: each page with its share of the fade (a page switch happens at T = 0)
        constexpr double kWhite = 63.0 / 64.0;
        const auto& p0 = pages_[a.page2 ? 1 : 0];
        const auto& p1 = pages_[b.page2 ? 1 : 0];
        if (&p0 == &p1) {
            drawPage(c, p0, float(kWhite * (a.text + (b.text - a.text) * st.frac) / 256.0));
        } else {
            drawPage(c, p0, float(kWhite * a.text * (1.0 - st.frac) / 256.0));
            drawPage(c, p1, float(kWhite * b.text * st.frac / 256.0));
        }
    }

private:
    struct Line {
        std::string text;
        float y;
    };
    using Page = std::vector<Line>;

    // 0x61538: the strings from the page pointer, one line per string from row 16, 21 rows apart; a string starts
    // one byte after its pointer and ends at the byte 1, which is the next string's pointer; the page ends where the
    // byte two after a terminating 1 is 2.
    static Page layout(const robot::Font& font, const RobotExe& x, uint32_t page) {
        Page lines;
        uint32_t off = 0;
        for (int row = kTopRow; row + 20 <= kH; row += kLineStep) {
            lines.push_back({font.printerString(page + off), float(row)});
            do off++; while (x.u8(page + off) != 1 && off < 0x1000);
            if (x.u8(page + off + 2) == 2) break;
        }
        return lines;
    }

    static void drawPage(Ctx& c, const Page& page, float alpha) {
        if (alpha <= 0.0f) return;
        const robot::Font& font = c.shared<robot::Font>();
        for (const Line& l : page) font.draw(c, l.text, l.y, alpha);
    }

    // The random state and the fades after every callback, from the music positions the callbacks see.
    void callbacks(Ctx& c) {
        if (tabStart_ == c.start && !fades_.empty()) return;
        tabStart_ = c.start;
        const RobotExe& x = *c.exe;
        int count = std::max(2, int(std::ceil(c.end - c.start)) + 2);
        rnd_.assign(size_t(count), x.u32(d_.rnd));
        fades_.assign(size_t(count), Fades{});
        Fades s;
        s.text = x.s32(d_.textFade);
        s.bg = x.s32(d_.bgFade);
        fades_[0] = s;
        for (int k = 1; k < count; k++) {
            rnd_[size_t(k)] = robot::stepRor13(rnd_[size_t(k - 1)]);
            int pos = c.positionAtCallback(k);
            d_.rule(s, pos >> 6, pos & 63);
            fades_[size_t(k)] = s;
        }
        stepper_.done = INT_MIN;
    }

    // ---- the texture's state after a draw
    struct Sim {
        std::vector<float> mem;   // [321 static values before A][A][B][what is after B]
        std::vector<float> acc;   // the temporal filter [0xbbd4]: what the frame shows
        bool srcA = true;         // the frame read next ([0x5eed0]) is A
    };

    void reset() {
        std::fill(sim_.mem.begin(), sim_.mem.end(), 0.0f);
        std::copy(tex0_->pre.begin(), tex0_->pre.end(), sim_.mem.begin());
        std::copy(tex0_->a.begin(), tex0_->a.end(), sim_.mem.begin() + kMemA);
        for (int i = kMemB + kFrame; i < kMemSize; i++)
            sim_.mem[size_t(i)] = tex0_->pre[size_t((i - kMemB - kFrame) % kReach)];
        std::fill(sim_.acc.begin(), sim_.acc.end(), 0.0f);   // 0x616cc
        sim_.srcA = true;
    }

    // One pass of the main loop after the palette: the warp 0x61859 with the random state r, the filter 0x618b5,
    // the swap 0x618fc.
    void draw(uint32_t r) {
        float* m = sim_.mem.data();
        const int src = sim_.srcA ? kMemA : kMemB, dst = sim_.srcA ? kMemB : kMemA;
        for (int i = 0; i < kDwords; i++) {
            int dx = int(((r & 0x1f) * 3) >> 5);            // 0, 1, 2 with 11, 11, 10 chances in 32
            int dy = int((((r >> 16) & 0x1f) * 3) >> 5);
            const float* s = m + src + 4 * i + dx + rowTab_[size_t(dy)] - kReach;
            float* o = m + dst + 4 * i;                     // a dword: never overlaps what it reads
            o[0] = s[0];
            o[1] = s[1];
            o[2] = s[2];
            o[3] = s[3];
            r = robot::ror32(r + 0x9d, 9) ^ 0x9d;
        }
        const float* nw = m + dst;
        float* acc = sim_.acc.data();
        for (int i = 0; i < kShown; i++) acc[i] = std::max(0.0f, (3.0f * acc[i] + nw[i]) * 0.25f - kFilterLoss);
        sim_.srcA = !sim_.srcA;
    }

    // Makes sim_ the frame after `target` callbacks and prev_ the one before it (a backwards seek replays from the
    // part's first draw: about 20 us a draw).
    void advance(int target) {
        stepper_.advance(
            double(target), [&] { reset(); },
            [&](int k) {
                if (k == target) prev_ = sim_.acc;
                draw(rnd_[size_t(k)]);
            });
    }

    PartData d_;
    const BrownTexture* tex0_ = nullptr;
    std::array<float, 64 * 3> ramp_{};
    std::array<int, 3> rowTab_{0, kW, 2 * kW};
    std::array<Page, 2> pages_;
    std::vector<uint32_t> rnd_;
    std::vector<Fades> fades_;
    double tabStart_ = -1.0;
    Sim sim_;
    std::vector<float> prev_, shown_;
    TickStepper stepper_;
    Texture field_;
    Shader shader_;
};

}  // namespace pages
