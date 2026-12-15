// The second part (0x5e143, robot/re/notes-tunnels.md sections 0 and 1): the twisted elliptical tunnel moving towards
// the viewer, filled with the interference of two families of opposite spirals and a slowly turning angular lobe,
// folded through a triangle into contour bands of 64 levels, tinted by the cycling RGB gains; over its bottom 20 rows
// words from a list of 52 flash up for one music row each. It fades in from the start and out from order 0x1a.
// Ports the set-up 0x5e143 (palette 0x5ce16, the cosine 0x5be04 scaled by 76), the main loop 0x5e239 (the palette with
// its whitened copies, the tables B0, B1, A at 0x5e45b, the planes 0x5e5a5 through the triangle 0x5da16, the caption
// through the printer 0x3a304), the callback 0x5eaa9 (phases, depth counter 0x5db18, the caption steps on the event
// table 0x5db1a, the fade) and main's tunnel table (tunnels_common.h).
//
// Per pixel (notes-tunnels 1.6), with d, u the table coordinates and n the callbacks:
//   i0 = d - dh + u,  i1 = d - dh - u + dl                 (dh = the depth counter, -1 per callback)
//   B0 = (T(ac + 64 i0) + T(b4 + 32 i0) + T(bc + 32 i0)) / 16
//   B1 = (T(ac + 32 i1) + T(b4 + 16 i1) + T(bc + 32 i1)) / 16
//   A  = (T(c4 + 4 u) + T(c8 - 4 u) + T(cc + 4 u) + T(d0 - 4 u)) / 8,   T(φ) = 76 cos(2π φ / 1024)
//   index = the triangle of A + B0 + B1 (0 at 0, 63 at 63 and 64, 0 at 127 and 128, period 128)
// evaluated per output pixel; the triangle is box-filtered over the pixel (so the contour lines stay sharp without
// aliasing), each cosine damped where it is denser than the pixels (near the vanishing point). ac, b4 and bc are
// integer sums the callback steps with floor(T[i] / 32) terms of the integer table: stepped exactly per callback
// (TickStepper) and blended by the fraction; the other phases are linear in n.
//
// Time: record F + n shows the frame drawn after n callbacks (the first, n = 0, is black: the fade is 0), with its own
// palette (the capture's DAC is a frame ahead). The caption is the one after the record's callbacks.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "demo.h"
#include "exe.h"
#include "robot/core.h"
#include "robot/text.h"
#include "scenes/tunnels_common.h"

namespace {

constexpr uint32_t kBasePalette = 0x5ce16;   // entries 0..63: the bluish grey ramp
constexpr uint32_t kCosine = 0x5be04;        // 1024 dwords: the two seeds, the rest built by the set-up
constexpr int kAmp = 0x4c;                   // the set-up's scale (imul eax, eax, 0x4c at 0x5e1c2)
constexpr int kGainK = 0x1e;                 // the palette's gain factor (imul ebx, ebx, 0x1e)
constexpr uint32_t kEvents = 0x5db1a;        // 64 bytes: 1 at the rows that step the caption
constexpr uint32_t kList = 0x5dbda;          // the 52 words, each followed by 1, 1; the printer reads [0xae8] + 1
constexpr uint32_t kLastRow = 0x5ce14;       // word: the row that last stepped the caption
constexpr uint32_t kDepth = 0x5db18;         // byte: the depth counter, -1 per callback (dh = its copy per frame)
constexpr uint32_t kDl = 0x5db16;            // byte: dl (never written)
constexpr uint32_t kBright = 0x5bd9c, kWhite = 0x5bda4, kFade = 0x5bda8;
constexpr uint32_t kAc = 0x5bdac, kB0 = 0x5bdb0, kB4 = 0x5bdb4, kB8 = 0x5bdb8, kBc = 0x5bdbc, kC0 = 0x5bdc0;
constexpr uint32_t kC4 = 0x5bdc4, kC8 = 0x5bdc8, kCc = 0x5bdcc, kD0 = 0x5bdd0;
constexpr uint32_t kColour1[3] = {0x5bde8, 0x5bdec, 0x5bdf0};   // p1 of red, green, blue
constexpr uint32_t kColour2[3] = {0x5bdf4, 0x5bdf8, 0x5bdfc};   // p2
constexpr int kOrderCaptions = 0x12, kOrderFlash = 0x16, kOrderFadeOut = 0x1a;

const char* kPatternFS = R"(
uniform vec2 phB[3];   // cis of the phases ac, b4, bc
uniform vec2 phA[4];   // cis of c4, c8, cc, d0
uniform float dh;      // the depth counter (mod 256)
uniform float dl;

// The triangle 0x5da16 continued between its integers (-0.5 .. 63.5, period 128), box-filtered over a width w of s:
// x = (s + 0.5) / 128 runs through the unit triangle 1 - |2 fract(x) - 1|, whose integral is triI.
float triI(float x) { float f = fract(x); return 0.5 * floor(x) + (f < 0.5 ? f * f : 2.0 * f - f * f - 0.5); }
float triangle(float s, float w) {
    float x = (s + 0.5) / 128.0, h = 0.5 * w / 128.0;
    float t = h < 1e-3 ? 1.0 - abs(2.0 * fract(x) - 1.0) : (triI(x + h) - triI(x - h)) / (2.0 * h);
    return 64.0 * t - 0.5;
}

float shade(float d, float u, vec2 gd, vec2 gu) {
    float i0 = mod(d - dh + u, 256.0), i1 = mod(d - dh - u + dl, 256.0), uu = mod(u, 256.0);
    vec2 g0 = gd + gu, g1 = gd - gu;
    vec2 e32 = cisv(32.0 * kStep * i0), e64 = rot(e32, e32);
    vec2 f16 = cisv(16.0 * kStep * i1), f32 = rot(f16, f16);
    vec2 h4 = cisv(4.0 * kStep * uu), h4n = vec2(h4.x, -h4.y);
    float a64 = damp(64.0, g0), a32 = damp(32.0, g0), b32 = damp(32.0, g1), b16 = damp(16.0, g1), a4 = damp(4.0, gu);
    const float aB = 76.0 / 16.0, aA = 76.0 / 8.0;
    sumStart();
    term(aB, phB[0], e64, 64.0, g0, a64);
    term(aB, phB[1], e32, 32.0, g0, a32);
    term(aB, phB[2], e32, 32.0, g0, a32);
    term(aB, phB[0], f32, 32.0, g1, b32);
    term(aB, phB[1], f16, 16.0, g1, b16);
    term(aB, phB[2], f32, 32.0, g1, b32);
    term(aA, phA[0], h4, 4.0, gu, a4);
    term(aA, phA[1], h4n, -4.0, gu, a4);
    term(aA, phA[2], h4, 4.0, gu, a4);
    term(aA, phA[3], h4n, -4.0, gu, a4);
    return triangle(S, sqrt(sumWidth2()));
}
)";

class TunnelScene : public Scene {
public:
    void init(Ctx& c) override {
        const RobotExe& x = *c.exe;
        T_ = tunnels::cosineTable(x, kCosine, kAmp);
        base_ = robot::palette(x, kBasePalette, 64);
        for (uint32_t i = 0; i < 64; i++) events_[i] = x.u8(kEvents + i);
        init_.ac = x.s32(kAc);
        init_.b4 = x.s32(kB4);
        init_.bc = x.s32(kBc);
        init_.b0 = x.s32(kB0);
        init_.b8 = x.s32(kB8);
        init_.c0 = x.s32(kC0);
        init_.bright = x.s32(kBright);
        init_.white = x.s32(kWhite);
        init_.fade = x.s32(kFade);
        init_.str = 0;   // the set-up clears [0x5bda0]
        init_.last = x.u16(kLastRow);
        const uint32_t phA[4] = {kC4, kC8, kCc, kD0};
        for (int i = 0; i < 4; i++) a0_[i] = x.s32(phA[i]);
        colours_.read(x, kColour1, kColour2);
        dh0_ = x.u8(kDepth);
        dl_ = x.u8(kDl);
        geo_ = tunnels::ringGeometry();
        shader_.build(kImageVS, std::string(tunnels::kTunnelGLSL) + kPatternFS + tunnels::kTunnelMain, "tunnel");
    }

    void render(Ctx& c, double r) override {
        double n = std::max(0.0, c.callbacks(r));
        Steps st = stepsOf(n);
        if (c.start != start_) {
            start_ = c.start;
            stepper_ = TickStepper{};
            stepper_.first = 1;
        }
        // the states after floor(n) and floor(n) + 1 callbacks
        stepper_.advance(n + 1.0, [&] { prev_ = cur_ = init_; }, [&](int k) { prev_ = cur_; step(c, cur_, k); });
        auto blend = [&](double a, double b) { return a + (b - a) * st.frac; };

        // the palette (0x5e239): the colour cycle x bright x fade
        double gain[3];
        colours_.gains(n, kAmp, kGainK, gain);
        double f = blend(prev_.bright, cur_.bright) / 256.0 * blend(prev_.fade, cur_.fade) / 256.0;
        for (double& g : gain) g *= f;
        std::array<float, 64 * 3> pal = tunnels::scaledPalette(base_, gain);

        // the tables' phases: ac, b4, bc stepped; c4 -1, c8 +2, cc -2, d0 +1 per callback
        float phB[6], phA[8];
        tunnels::cisUniform(phB + 0, blend(prev_.ac, cur_.ac));
        tunnels::cisUniform(phB + 2, blend(prev_.b4, cur_.b4));
        tunnels::cisUniform(phB + 4, blend(prev_.bc, cur_.bc));
        static constexpr double kIncA[4] = {-1, 2, -2, 1};
        for (int i = 0; i < 4; i++) tunnels::cisUniform(phA + 2 * i, a0_[i] + kIncA[i] * n);
        double dh = std::fmod(dh0_ - n, 256.0);
        if (dh < 0) dh += 256.0;

        shader_.use();
        gl::Uniform2fv(shader_.loc("phB"), 3, phB);
        gl::Uniform2fv(shader_.loc("phA"), 4, phA);
        shader_.set("dh", float(dh));
        shader_.set("dl", float(dl_));
        tunnels::drawTunnel(c, shader_, geo_, pal);

        // the caption (printer 0x3a304 at [0xaec] = 0x3e80: frame rows 200..219, centred), whitened by `white`
        auto& font = c.shared<robot::Font>();
        std::string s = font.printerString(kList - 1 + uint32_t(prev_.str));
        double white = blend(prev_.white, cur_.white);
        if (!s.empty() && white > 0) font.draw(c, s, 200.0f, float(63.0 / 64.0 * white / 256.0));
    }

private:
    struct State {
        int ac = 0, b4 = 0, bc = 0;   // [0x5bdac], [0x5bdb4], [0x5bdbc] without the & 0x3ff (blended between callbacks)
        int b0 = 0, b8 = 0, c0 = 0;   // [0x5bdb0], [0x5bdb8], [0x5bdc0]: the indices of their speed terms
        int bright = 0, white = 0, fade = 0;
        int str = 0, last = 0;        // the caption's offset in the list, the row that stepped it last
    };

    // The callback 0x5eaa9 (callback k of the part).
    void step(const Ctx& c, State& s, int k) const {
        s.b0 = (s.b0 - 1) & 0x3ff;
        s.b8 = (s.b8 + 3) & 0x3ff;
        s.c0 = (s.c0 + 2) & 0x3ff;
        s.ac += (T_[size_t(s.b0)] >> 5) + 1;   // sar: floor
        s.b4 += (T_[size_t(s.b8)] >> 5) - 2;
        s.bc += (T_[size_t(s.c0)] >> 5) + 3;
        if (s.bright > 0x100) s.bright -= 4;
        int pos = c.positionAtCallback(k);
        int order = pos < 0 ? -1 : pos >> 6, row = pos < 0 ? 0 : pos & 63;
        if (order > kOrderCaptions && row != s.last && events_[size_t(row)]) {
            s.last = row;
            s.str = tunnels::nextCaption(*c.exe, kList, s.str);
            if (events_[size_t((row + 1) & 63)] == 2 && order > kOrderFlash) s.bright = 0x182;   // never: no 2
        }
        if (order < kOrderFadeOut) {
            if (s.fade < 0x100) { s.fade++; s.white++; }
        } else if (s.fade > 0) {
            s.fade--;
            s.white--;
        }
    }

    std::array<int, 1024> T_{};
    std::array<Vec3, 256> base_{};
    std::array<uint8_t, 64> events_{};
    State init_, prev_, cur_;
    TickStepper stepper_;
    double start_ = -1;
    double a0_[4] = {};   // c4, c8, cc, d0 at the start
    tunnels::ColourPhases colours_;
    double dh0_ = 0, dl_ = 0;
    tunnels::RingGeometry geo_;
    Shader shader_;
};

}  // namespace

REGISTER_SCENE(TunnelScene, "tunnel");
