// The fifth part (0x675a5, robot/re/notes-tunnels.md sections 0 and 2): the tunnel of the second part, twice as fast,
// each pixel a lookup of two smooth spiral functions in main's round spot map, which gives broad glossy highlights and
// dark creases twisting around the vanishing point, tinted by the same colour cycle; under it one lyric per pattern,
// fading in over its first half and out over its second. Ports the set-up 0x675a5 (palette 0x6665c, the cosine 0x63500
// scaled by 100), the main loop 0x676be (the palette with its whitened copies, the tables U, V at 0x67906, the planes
// 0x67a99 through the spot map), the callback 0x67e4c (phases, the depth counter 0x6725e, the brightness, the caption
// envelope 0x6661c, the caption steps at rows 0 and 32), main's spot map 0x3a0e7 with its ramp, and main's tunnel table
// (tunnels_common.h).
//
// Per pixel (notes-tunnels 2.6), with d, u the table coordinates and n the callbacks:
//   i0 = d - dh + u,  i1 = d - dh - u + dl         (dh = the depth counter, -2 per callback; dl = T(c8 + d0) / 2)
//   s0 = T(p9c + 8 i0) + T(pa4 + 4 i0) + T(pac + 4 i0),  s1 = T(p9c + 4 i1) + T(pa4 + 8 i1) + T(pac + 4 i1)
//   Y = (s0 mod 256) - 128,  X = ((s1 / 2 + 128) mod 256) - 128,  ρ = sqrt(X² + Y²)       T(φ) = 100 cos(2π φ / 1024)
//   index = E(255.5 - ρ) / 2^24 - 1/2 (0..63),  E(m) = 1500 m (m - 1) + m (m - 1) (m - 2) (m - 3) / 4
// The map holds main's ramp 0x39a0a (forward differences from 0, 0, 3000 and a fourth difference of 6, shifted right
// by 22 and by 2) at 256 - ceil(ρ); the remake evaluates it at the exact distance with the means of the ceil and the
// floors (255.5 - ρ, half a step less), without the map's one-row shift of its left half.
// Where the spirals are denser than the pixels (at the vanishing point) the cosines are damped and the spot fades to
// its mean over the map. p9c, pa4 and pac are integer sums the callback steps with floor(T[i] / 32) terms of the
// integer table: stepped exactly per callback (TickStepper) and blended by the fraction; the other phases are linear.
//
// Time: record F + n shows the frame drawn after n callbacks with its own palette (the first frame the capture shows
// is n = 1; n = 0 is black, its brightness 0). The caption is the one after the record's callbacks; at row 0, where it
// changes, its envelope is 0, so the ninth caption ("auralworks"), stepped to at 33:00 when the part ends, never shows.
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

constexpr uint32_t kBasePalette = 0x6665c;   // entries 0..63: the neutral grey ramp
constexpr uint32_t kCosine = 0x63500;        // 1024 dwords: the two seeds, the rest built by the set-up
constexpr int kAmp = 0x64;                   // the set-up's scale (imul eax, eax, 0x64 at 0x67637)
constexpr int kGainK = 0x15;                 // the palette's gain factor
constexpr uint32_t kEnvelope = 0x6661c;      // 64 bytes: the caption's whitening per row (0, 8, .., 248, 248, .., 0)
constexpr uint32_t kList = 0x67260;          // nine lyrics, each twice, each followed by 1 (printer: [0xae8] + 1)
constexpr uint32_t kStr = 0x64514;           // dword: the caption's offset in the list
constexpr uint32_t kLastRow = 0x64518;       // word: the row that last stepped the caption
constexpr uint32_t kDepth = 0x6725e;         // byte: the depth counter, -2 per callback (dh = its copy per frame)
constexpr uint32_t kBright = 0x63494, kWhite = 0x63498;
constexpr uint32_t kP9c = 0x6349c, kA0 = 0x634a0, kPa4 = 0x634a4, kA8 = 0x634a8, kPac = 0x634ac, kB0 = 0x634b0;
constexpr uint32_t kC8 = 0x634c8, kD0 = 0x634d0;   // dl's phases: +1 and -2 per callback
constexpr uint32_t kColour1[3] = {0x634e0, 0x634e4, 0x634e8};   // p1 of red, green, blue
constexpr uint32_t kColour2[3] = {0x634ec, 0x634f0, 0x634f4};   // p2

// The spot map's index at distance rho from its centre, continuous (as the shader's spot()).
double spotIndex(double rho) {
    double m = 255.5 - rho;
    double e = 1500.0 * m * (m - 1.0) + m * (m - 1.0) * (m - 2.0) * (m - 3.0) / 4.0;
    return std::clamp(e / 16777216.0 - 0.5, 0.0, 63.0);
}

const char* kPatternFS = R"(
uniform vec2 ph[3];       // cis of the phases p9c, pa4, pac
uniform float dh;         // the depth counter (mod 256)
uniform float dl;         // T(c8 + d0) / 2
uniform float meanIndex;  // the spot map's mean

// The map's value at (X, Y) from its centre: ramp[256 - ceil(rho)], ramp[m] = min(255, E(m) >> 22) >> 2, which is
// floor(E(m) / 2^24) up to 63; continuous with the means of the ceil and the floor (255.5 - rho, half a step less) to
// keep the original's brightness (without them and the palette's half step the part is 4.4 levels of 255 brighter on
// average than the capture, 0.6 with them).
float spot(float X, float Y) {
    float m = 255.5 - sqrt(X * X + Y * Y);
    float e = 1500.0 * m * (m - 1.0) + m * (m - 1.0) * (m - 2.0) * (m - 3.0) / 4.0;
    return clamp(e / 16777216.0 - 0.5, 0.0, 63.0);
}

float shade(float d, float u, vec2 gd, vec2 gu) {
    float i0 = mod(d - dh + u, 256.0), i1 = mod(d - dh - u + dl, 256.0);
    vec2 g0 = gd + gu, g1 = gd - gu;
    vec2 e4 = cisv(4.0 * kStep * i0), e8 = rot(e4, e4);
    vec2 f4 = cisv(4.0 * kStep * i1), f8 = rot(f4, f4);
    float a8 = damp(8.0, g0), a4 = damp(4.0, g0), b8 = damp(8.0, g1), b4 = damp(4.0, g1);
    sumStart();
    term(100.0, ph[0], e8, 8.0, g0, a8);
    term(100.0, ph[1], e4, 4.0, g0, a4);
    term(100.0, ph[2], e4, 4.0, g0, a4);
    float s0 = S, w0 = sumWidth2();
    sumStart();
    term(100.0, ph[0], f4, 4.0, g1, b4);
    term(100.0, ph[1], f8, 8.0, g1, b8);
    term(100.0, ph[2], f4, 4.0, g1, b4);
    float s1 = S, w1 = sumWidth2() * 0.25;
    float Y = mod(s0, 256.0) - 128.0, X = mod(0.5 * s1 + 128.0, 256.0) - 128.0;
    // the spread of the map coordinates over the pixel (sigma^2): where it is large the spot fades to its mean
    float var = (w0 + w1) / 12.0;
    return mix(meanIndex, spot(X, Y), exp(-var / (2.0 * 40.0 * 40.0)));
}
)";

class SpotlightScene : public Scene {
public:
    void init(Ctx& c) override {
        const RobotExe& x = *c.exe;
        T_ = tunnels::cosineTable(x, kCosine, kAmp);
        base_ = robot::palette(x, kBasePalette, 64);
        for (uint32_t i = 0; i < 64; i++) envelope_[i] = x.u8(kEnvelope + i);
        init_.p9c = x.s32(kP9c);
        init_.pa4 = x.s32(kPa4);
        init_.pac = x.s32(kPac);
        init_.a0 = x.s32(kA0);
        init_.a8 = x.s32(kA8);
        init_.b0 = x.s32(kB0);
        init_.bright = x.s32(kBright);
        init_.white = x.s32(kWhite);
        init_.str = x.s32(kStr);
        init_.last = x.u16(kLastRow);
        dl0_ = double(x.s32(kC8)) + double(x.s32(kD0));
        colours_.read(x, kColour1, kColour2);
        dh0_ = x.u8(kDepth);
        geo_ = tunnels::ringGeometry();
        // the spot's mean over the map (what it averages to where the spirals are denser than the pixels)
        double sum = 0;
        constexpr int kGrid = 256;
        for (int j = 0; j < kGrid; j++)
            for (int i = 0; i < kGrid; i++) {
                double X = -128.0 + (i + 0.5) * 256.0 / kGrid, Y = -128.0 + (j + 0.5) * 256.0 / kGrid;
                sum += spotIndex(std::sqrt(X * X + Y * Y));
            }
        meanIndex_ = sum / (kGrid * kGrid);
        shader_.build(kImageVS, std::string(tunnels::kTunnelGLSL) + kPatternFS + tunnels::kTunnelMain, "spotlight");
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

        // the palette (0x676cc..): the colour cycle x bright
        double gain[3];
        colours_.gains(n, kAmp, kGainK, gain);
        double f = blend(prev_.bright, cur_.bright) / 256.0;
        for (double& g : gain) g *= f;
        std::array<float, 64 * 3> pal = tunnels::scaledPalette(base_, gain);

        float ph[6];
        tunnels::cisUniform(ph + 0, blend(prev_.p9c, cur_.p9c));
        tunnels::cisUniform(ph + 2, blend(prev_.pa4, cur_.pa4));
        tunnels::cisUniform(ph + 4, blend(prev_.pac, cur_.pac));
        double dh = std::fmod(dh0_ - 2.0 * n, 256.0);
        if (dh < 0) dh += 256.0;
        // dl = (T[(c8 + d0) & 0x3ff] >> 1) & 0xff, c8 + 1 and d0 - 2 per callback
        double dl = kAmp * std::cos(tunnels::kStep * std::fmod(dl0_ - n, 1024.0)) / 2.0;

        shader_.use();
        gl::Uniform2fv(shader_.loc("ph"), 3, ph);
        shader_.set("dh", float(dh));
        shader_.set("dl", float(dl));
        shader_.set("meanIndex", float(meanIndex_));
        tunnels::drawTunnel(c, shader_, geo_, pal);

        // the caption (printer 0x3a304 at [0xaec] = 0x3e80: frame rows 200..219, centred), whitened by the envelope
        auto& font = c.shared<robot::Font>();
        std::string s = font.printerString(kList - 1 + uint32_t(prev_.str));
        double white = blend(prev_.white, cur_.white);
        if (!s.empty() && white > 0) font.draw(c, s, 200.0f, float(63.0 / 64.0 * white / 256.0));
    }

private:
    struct State {
        int p9c = 0, pa4 = 0, pac = 0;   // [0x6349c], [0x634a4], [0x634ac] without the & 0x3ff (blended)
        int a0 = 0, a8 = 0, b0 = 0;      // [0x634a0], [0x634a8], [0x634b0]: the indices of their speed terms
        int bright = 0, white = 0;
        int str = 0, last = 0;           // the caption's offset in the list, the row that stepped it last
    };

    // The callback 0x67e4c (callback k of the part).
    void step(const Ctx& c, State& s, int k) const {
        s.a0 = (s.a0 - 1) & 0x3ff;
        s.a8 = (s.a8 + 3) & 0x3ff;
        s.b0 = (s.b0 + 2) & 0x3ff;
        s.p9c += (T_[size_t(s.a0)] >> 5) + 1;   // sar: floor
        s.pa4 += (T_[size_t(s.a8)] >> 5) - 2;
        s.pac += (T_[size_t(s.b0)] >> 5) + 3;
        int pos = c.positionAtCallback(k);
        int row = pos < 0 ? 0 : pos & 63;
        s.white = envelope_[size_t(row)];
        if (s.bright < 0x100) s.bright += 4;
        if (row != s.last && (row & 0x1f) == 0) {
            s.last = row;
            s.str = tunnels::nextCaption(*c.exe, kList, s.str);
        }
    }

    std::array<int, 1024> T_{};
    std::array<Vec3, 256> base_{};
    std::array<uint8_t, 64> envelope_{};
    State init_, prev_, cur_;
    TickStepper stepper_;
    double start_ = -1;
    tunnels::ColourPhases colours_;
    double dh0_ = 0, dl0_ = 0, meanIndex_ = 0;
    tunnels::RingGeometry geo_;
    Shader shader_;
};

}  // namespace

REGISTER_SCENE(SpotlightScene, "spotlight");
