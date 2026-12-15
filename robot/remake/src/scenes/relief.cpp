// The seventh and last part (0x6b3a4, robot/re/notes-texts.md sections 10 to 12): the Orange logo as a relief in a
// height field of four phase-modulated cosines, bump-mapped through a 256x256 light map (an environment-map lookup
// offset by the height gradient), in a 248x200 window with black margins, coloured by a grey ramp times three slowly
// drifting channel gains. It fades in; from order 0x3f the picture fades out together with the music, whose master
// volume reaching 0 ends the intro (schedule.cpp). Ports the set-ups 0x6aff0 (the light map [0xbbf8], called by main
// before the music), 0x6afb2 (the cosine table 0x6b8c2) and 0x6b34a (the logo height [0xbbd8]), the main loop
// 0x6b3e8 (palette 0x6b42c, ramp 0x6b597, height field 0x6b205, normals 0x6b2be, render 0x6b5b9) and the callback
// 0x6b67e. robot/re/models/texts/p7_model.py is the reference.
//
// Time: n = c.callbacks(r): record F + n shows the frame drawn after n callbacks, with that frame's palette, one state
// for all terms (the original reads the light position one callback later and draws every second refresh, torn; the
// remake draws every refresh). The callback's phases are linear in n, so everything is a closed form of the
// fractional n except the fade, which follows the music's order and is stepped per callback (TickStepper), blended by
// the fraction.
//
// Evaluated per output pixel instead of the original's tables and integer steps (notes 11.2 to 11.4 and 12):
// - The cosine table becomes the continuous curve T(n) = c0 + a cos(2 pi n / 1024 - phi), fitted (mean and first
//   harmonic) to the table 0x6afb2 builds from the seeds in the file. Its mean c0 (about -1.48, from the floors of the
//   table) stays: the plasma integrates T, so the mean is part of the phase velocities and the clouds' shape.
// - The plasma's per-pixel recurrences become integrals along the row (11.2): b, p and s in closed form; d integrates
//   T of the phase-modulated p, done with the Jacobi-Anger expansion (Bessel functions of the modulation index a / 7,
//   |k| <= 6). The sums of the original become integrals over the same pixels (midpoint rule), so the phases agree with
//   the original's at its pixels apart from the staircase of the table.
// - The logo height (10.3): the logo picture's value (the original mask or a redraw) blurred by a Gaussian of the
//   variance of the three in-place 4-neighbour passes (3 px^2 per axis), times 63 (the mask >> 2), times the relief
//   depth / 256 (the ramp 0x6cd3e).
// - The normals (11.3): signed differences of the height 2 original pixels to each side, without the packed-byte
//   borrows and without the light-map row shift of a negative gx.
// - The light map (10.1): its formula without the rounding, blurred by a Gaussian of the variance of the four diagonal
//   in-place passes (32 texels^2 per axis), at the levels of the original's map: the passes' floors lower it by up to
//   4 of 63 levels (the plateau is 59, the background 2 to 3 levels darker), which is part of the picture's
//   brightness and stays; its 1-level steps go. Sampled bicubic on its 256 x 256 torus.
// - The palette (11.1): grey ramp x gain / 1024 per channel, clamped at 63 (the white core), in floats.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "demo.h"
#include "exe.h"
#include "robot/core.h"

namespace {

// The part's variables: their values in the file are state 0 (notes-texts.md section 2).
constexpr uint32_t kSlope = 0x6b8be;      // the relief depth ([0x6b8be], the ramp's slope)
constexpr uint32_t kLightX = 0x6c8c2;     // the light's phases, x and y
constexpr uint32_t kLightY = 0x6c8c6;
constexpr uint32_t kDepth = 0x6c8d2;      // the relief depth's phase
constexpr uint32_t kPlasma = 0x6c8d6;     // b, d, p, s: the plasma's start phases (4 dwords)
constexpr uint32_t kBright = 0x6b8ba;     // the common brightness phase
constexpr uint32_t kColour = 0x6cc1e;     // 6 dwords: red, green, blue, red, green, blue
constexpr uint32_t kFade = 0x6cc36;
constexpr uint32_t kFadeCount = 0x6cc3a;
constexpr uint32_t kCosTable = 0x6b8c2;   // 0x6afb2's seeds s[0] and k = s[1], then 1024 dwords
constexpr uint32_t kGrey = 0x6ce3e;       // the grey palette: (i, i, i) for i < 64

// The callback 0x6b67e's steps (per callback, & 0xffff).
constexpr double kLightXInc = 0x3f, kLightYInc = 0x48, kDepthInc = 0x1e, kBrightInc = 0xaa;
constexpr double kPlasmaInc[4] = {-1, -2, 2, -1};
constexpr double kColourInc[6] = {0x88, 0x4a, 0x3b, 0x63, 0x73, 0x69};   // by address, 0x6cc1e .. 0x6cc32
constexpr int kFadeOutOrder = 0x3f, kFadeHoldOrder = 0x3d, kFadeMax = 0x200;

// 0x6b205: per row the phases start 5, -6, -8, 4 further and step 7, -5, -6, 8 per pixel (with T added as in 11.2).
// The field is 256 x 216; the screen pixel (36 + c, r) uses its normal at column c + 4, row r + 8 (0x6b5b9), the logo
// height has the picture's columns 32..287 (0x6b34a).
constexpr int kFieldW = 256, kFieldH = 216;
constexpr float kWinX = 36, kWinW = 248;
constexpr int kTerms = 6;   // Bessel terms |k| <= 6: the error is below 0.1 table steps
constexpr uint32_t kCurve0 = 0x61c8c28;   // 0x6aff0: the light curve's start value (its forward differences: 0, 0, 0)

// J_k(x) for k >= 0 by its power series (x is about 1.74 here).
double besselJ(int k, double x) {
    double term = 1.0;
    for (int i = 1; i <= k; i++) term *= 0.5 * x / i;
    double sum = 0.0;
    for (int m = 0; m < 40; m++) {
        sum += term;
        term *= -0.25 * x * x / ((m + 1.0) * (m + 1.0 + k));
    }
    return sum;
}

const char* kPassVS = R"(
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// The logo picture's value at 4x its pixels (original pixels as sharp squares, a redraw filtered).
const char* kLogoFS = R"(
out vec4 o;
uniform sampler2D pic;
uniform vec2 size;
uniform int sharp;
void main() {
    vec2 uv = vec2(gl_FragCoord.x / size.x, 1.0 - gl_FragCoord.y / size.y);
    vec4 c = sharp != 0 ? texSharp(pic, uv) : texture(pic, uv);
    o = vec4(max(c.r, max(c.g, c.b)));
}
)";

// One axis of a Gaussian blur with clamped edges (the logo is black at its borders).
const char* kBlurFS = R"(
out vec4 o;
uniform sampler2D src;
uniform ivec2 dir;
uniform ivec2 size;
uniform float sigma;
uniform int radius;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    float s = 0.0, ws = 0.0;
    for (int i = -radius; i <= radius; i++) {
        ivec2 q = clamp(p + dir * i, ivec2(0), size - 1);
        float w = exp(-0.5 * float(i * i) / (sigma * sigma));
        s += w * texelFetch(src, q, 0).r;
        ws += w;
    }
    o = vec4(s / ws);
}
)";

// The height field of 0x6b205 at the field position (xi, eta) (column, row; integers are the original's samples):
// four cosines of the plasma's phases plus the logo relief. One texel per output pixel over the field's 256 x 216.
const char* kHeightFS = R"(
out vec4 o;
uniform vec2 size;      // the target: the field at the output's pixel density
uniform vec4 ph;        // b, d, p, s at the frame's state (table steps)
uniform vec4 fit;       // T(n) = c0 + a cos(w n - phi): c0, a, phi, w
uniform float beta;     // w (6 + c0)
uniform float gE[7];    // the d integral's Bessel sums: c_0, c_k + c_-k
uniform float gO[7];    //                                     c_-k - c_k
uniform float relief;   // 63 x the relief depth / 256
uniform sampler2D logo; // the blurred logo, 0..1
vec2 cmul(vec2 a, vec2 b) { return vec2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x); }
vec2 cexpi(float x) { return vec2(cos(x), sin(x)); }
// G(psi) = sum_k i J_k / lambda_k e^(-i k psi)
vec2 G(float psi) {
    vec2 q = cexpi(psi), qk = q;
    float re = gE[0], im = 0.0;
    for (int k = 1; k <= 6; k++) {
        re += gE[k] * qk.x;
        im += gO[k] * qk.y;
        qk = cmul(qk, q);
    }
    return vec2(-im, re);
}
float ang(float x) { return fit.w * mod(x, 1024.0) - fit.z; }   // the cosine's argument of a phase
void main() {
    float xi = gl_FragCoord.x * 256.0 / size.x - 0.5;
    float eta = (size.y - gl_FragCoord.y) * 216.0 / size.y - 0.5;
    float c0 = fit.x, a = fit.y, w = fit.w;
    // the row's start phases (0x6b205: + 5, - 6, - 8, + 4 per row)
    float B = ph.x + 5.0 * eta, D = ph.y - 6.0 * eta, P = ph.z - 8.0 * eta, S = ph.w + 4.0 * eta;
    float u = xi;
    // b steps 7 per pixel; s and p step 8 and -6 plus and minus the sum of T(b) over the pixels 1..u
    float th0 = ang(B + 3.5), th = ang(B + 3.5 + 7.0 * u);
    float m = a / (7.0 * w) * (sin(th) - sin(th0));
    float b = B + 7.0 * u;
    float p = P - (6.0 + c0) * u - m;
    float s = S + (8.0 + c0) * u + m;
    // d steps -5 plus T(p - 6) over the pixels 0..u-1: cos(Phi0 - beta v - (a / 7) sin(th0 + 7 w v)) integrated
    // from v = -1/2 to u - 1/2 through the Jacobi-Anger expansion
    float Phi0 = ang(P - 6.0) + a / 7.0 * sin(th0);
    vec2 g1 = cmul(cexpi(-beta * (u - 0.5)), G(ang(b)));
    vec2 g0 = cmul(cexpi(0.5 * beta), G(ang(B)));
    float d = D + (c0 - 5.0) * u + a * cmul(cexpi(Phi0), g1 - g0).x;
    float h = a * (cos(ang(b)) + cos(ang(d)) + cos(ang(p)) + cos(ang(s)));
    // the logo relief: picture column xi + 32, row eta
    h += relief * texture(logo, vec2((xi + 32.5) / 320.0, 1.0 - (eta + 0.5) / 200.0)).r;
    o = vec4(h);
}
)";

// 0x6b2be + 0x6b5b9 + the palette: the light map at the screen position moved by the height gradient, through the
// grey ramp times the channel gains.
const char* kShadeFS = R"(
in vec2 uv;             // VGA coordinates
out vec4 o;
uniform sampler2D hgt;  // the height field (kHeightFS)
uniform sampler2D lmap; // the light map, 256 x 256 texels on a torus (smooth: sampled bicubic)
uniform sampler2D grey; // the grey ramp, 64 entries of 6-bit values
uniform vec2 loff;      // light-map texel = screen position + loff + gradient
uniform vec3 gain;      // the channel gains / 1024
float H(vec2 q) { return texture(hgt, vec2((q.x + 0.5) / 256.0, 1.0 - (q.y + 0.5) / 216.0)).r; }
void main() {
    vec2 q = vec2(uv.x - 32.5, uv.y + 7.5);   // the field position of the screen pixel's normal
    float gx = H(q - vec2(2.0, 0.0)) - H(q + vec2(2.0, 0.0));
    float gy = H(q - vec2(0.0, 2.0)) - H(q + vec2(0.0, 2.0));
    float v = texBicubic(lmap, (uv + loff + vec2(gx, gy)) / 256.0).r;
    vec3 g = texture(grey, vec2((clamp(v, 0.0, 63.0) + 0.5) / 64.0, 0.5)).rgb;
    o = vec4(min(g * gain, vec3(63.0)) / 63.0, 1.0);
}
)";

class ReliefScene : public Scene {
public:
    void init(Ctx& c) override {
        const RobotExe& x = *c.exe;
        auto phase = [&](uint32_t a) { return double(x.u32(a) & 0xffffu); };
        slope0_ = double(x.s32(kSlope));
        lightX0_ = phase(kLightX);
        lightY0_ = phase(kLightY);
        depth0_ = phase(kDepth);
        bright0_ = phase(kBright);
        for (int i = 0; i < 4; i++) plasma0_[size_t(i)] = phase(kPlasma + 4u * uint32_t(i));
        for (int i = 0; i < 6; i++) colour0_[size_t(i)] = phase(kColour + 4u * uint32_t(i));
        fade0_ = {x.s32(kFade), x.s32(kFadeCount)};
        fitCosine(x);

        bool ok = passShader_.build(kPassVS, kLogoFS, "relief logo") &&
                  blurShader_.build(kPassVS, kBlurFS, "relief blur") &&
                  heightShader_.build(kPassVS, kHeightFS, "relief height") &&
                  shadeShader_.build(kImageVS, kShadeFS, "relief shade");
        if (!ok) return;
        setBlend(Blend::None);
        buildGrey(x);
        buildLightMap();
        buildLogo(c);
        ready_ = true;
    }

    void render(Ctx& c, double r) override {
        if (!ready_) return;
        double n = std::max(0.0, c.callbacks(r));
        double fade = fadeAt(c, n);

        // the palette (0x6b42c): three gains from the colour phases and the brightness phase, times the fade
        auto S = [](double p) { return robot::sinS(p); };
        double cc = S(bright0_ + kBrightInc * n) / 64.0 + 0x400;
        float gain[3];
        for (int ch = 0; ch < 3; ch++) {
            double g = (S(colour0_[size_t(ch)] + kColourInc[ch] * n) +
                        S(colour0_[size_t(ch + 3)] + kColourInc[ch + 3] * n)) / 256.0 + 0x1e2;
            gain[ch] = float((g + cc) * 0x15 / 16.0 * fade / 512.0 / 1024.0);
        }
        // the relief depth (the callback, from the phase before its step): 0 at the start
        auto slopeAt = [&](double k) { return (S(depth0_ + kDepthInc * (k - 1.0)) / 64.0 + 0x200) * 0x78 / 256.0; };
        double slope = n >= 1.0 ? slopeAt(n) : slope0_ + (slopeAt(1.0) - slope0_) * n;
        // the light's offset into the light map (0x6b5b9): row (S(c6) >> 10) + 0x30, column (S(c2) >> 12) + 8 + c
        double lx = S(lightX0_ + kLightXInc * n) / 4096.0 + 8.0 - kWinX;
        double ly = S(lightY0_ + kLightYInc * n) / 1024.0 + 0x30;

        // the height field at the output's pixel density
        int fw = std::max(1, int(std::lround(c.w * double(kFieldW) / 320.0)));
        int fh = std::max(1, int(std::lround(c.h * double(kFieldH) / c.vgaH)));
        auto field = c.tempSized(fw, fh, false, GL_R32F);
        field->bind();
        setBlend(Blend::None);
        heightShader_.use();
        heightShader_.set("size", float(fw), float(fh));
        float ph[4];
        for (int i = 0; i < 4; i++) ph[i] = float(std::fmod(plasma0_[size_t(i)] + kPlasmaInc[i] * n, 1024.0));
        heightShader_.set("ph", ph[0], ph[1], ph[2], ph[3]);
        heightShader_.set("fit", float(c0_), float(amp_), float(phi_), float(omega_));
        heightShader_.set("beta", float(beta_));
        gl::Uniform1fv(heightShader_.loc("gE"), kTerms + 1, gE_.data());
        gl::Uniform1fv(heightShader_.loc("gO"), kTerms + 1, gO_.data());
        heightShader_.set("relief", float(63.0 * slope / 256.0));
        logo_.bindTex(0);
        heightShader_.set("logo", 0);
        drawFullscreen();

        // the window: 248 x 200 at x = 36 (the margins stay black)
        c.out->bind();
        shadeShader_.use();
        field->bindTex(0);
        lightMap_.bind(1);
        grey_.bind(2);
        shadeShader_.set("hgt", 0);
        shadeShader_.set("lmap", 1);
        shadeShader_.set("grey", 2);
        shadeShader_.set("loff", float(lx), float(ly));
        shadeShader_.set("gain", gain[0], gain[1], gain[2]);
        shadeShader_.set("vgah", c.vgaH);
        shadeShader_.set("rect", kWinX, 0.0f, kWinW, c.vgaH);
        shadeShader_.set("uvr", kWinX, 0.0f, kWinX + kWinW, c.vgaH);
        drawQuad();
        gl::ActiveTexture(GL_TEXTURE0);
    }

private:
    struct FadeState { int fade = 0, cnt = 0; };

    // 0x6afb2's table (s[n] = low32((s[n-1] k) >> 23) - s[n-2], T = (((s >> 20) * 0x62) >> 8) << 1) and its fit
    // c0 + a cos(w n - phi); then the coefficients of the d integral's expansion.
    void fitCosine(const RobotExe& x) {
        std::vector<int32_t> s = {x.s32(kCosTable), x.s32(kCosTable + 4)};
        const int64_t k = s[1];
        while (s.size() < 1024) {
            int64_t v = ((int64_t(s[s.size() - 1]) * k) >> 23) - int64_t(s[s.size() - 2]);
            s.push_back(int32_t(uint32_t(uint64_t(v))));
        }
        omega_ = 2.0 * robot::kPi / 1024.0;
        double sum = 0, sc = 0, ss = 0;
        for (int i = 0; i < 1024; i++) {
            int32_t v = ((s[size_t(i)] >> 20) * 0x62) >> 8;
            double t = double(v) * 2.0;
            sum += t;
            sc += t * std::cos(omega_ * i);
            ss += t * std::sin(omega_ * i);
        }
        c0_ = sum / 1024.0;
        amp_ = std::hypot(sc, ss) * 2.0 / 1024.0;
        phi_ = std::atan2(ss, sc);
        beta_ = omega_ * (6.0 + c0_);
        // c_k = J_k(a / 7) / lambda_k, lambda_k = beta + 7 k w; J_-k = (-1)^k J_k
        auto ck = [&](int kk) {
            double j = besselJ(std::abs(kk), amp_ / 7.0);
            if (kk < 0 && (-kk) % 2) j = -j;
            return j / (beta_ + 7.0 * kk * omega_);
        };
        gE_[0] = float(ck(0));
        gO_[0] = 0.0f;
        for (int kk = 1; kk <= kTerms; kk++) {
            gE_[size_t(kk)] = float(ck(kk) + ck(-kk));
            gO_[size_t(kk)] = float(ck(-kk) - ck(kk));
        }
    }

    // The grey palette 0x6ce3e, entries 0..63 (6-bit values), filtered by index.
    void buildGrey(const RobotExe& x) {
        std::vector<float> g(64 * 4, 0.0f);
        for (int i = 0; i < 64; i++)
            for (int ch = 0; ch < 3; ch++) g[size_t(4 * i + ch)] = float(x.u8(kGrey + 3u * uint32_t(i) + uint32_t(ch)));
        grey_.createRaw(64, 1, GL_RGBA32F, GL_RGBA, GL_FLOAT, g.data(), true, false, false);
    }

    // One axis of the Gaussian blur on the GPU: src (w x h) into dst.
    void blur(const Target& dst, GLuint src, int w, int h, int dx, int dy, double sigma) {
        dst.bind();
        blurShader_.use();
        gl::ActiveTexture(GL_TEXTURE0);
        gl::BindTexture(GL_TEXTURE_2D, src);
        gl::Uniform2i(blurShader_.loc("dir"), dx, dy);
        gl::Uniform2i(blurShader_.loc("size"), w, h);
        blurShader_.set("src", 0);
        blurShader_.set("sigma", float(sigma));
        blurShader_.set("radius", int(std::ceil(4.0 * sigma)));
        drawFullscreen();
    }

    // 0x6aff0: lm[row][col] = curve[255 - ceil(sqrt(x^2 + 2 y^2))], x = col - 128, y = row - 128 (the 320 x 256
    // map's columns 32..287), then four in-place passes over the 16-bit address space p = 0..0xff4b: lm[p] = (the four
    // diagonal neighbours at (+-2, +-2)) >> 2, of which two are already this pass's (results for p >= 0xfdfe go below
    // the buffer). Their floors lose up to 4 levels (the plateau 63 becomes 59, the background is 2 to 3 levels
    // darker): part of the picture's brightness. So the light map is computed twice: as the original does (i), and from
    // the formula without its rounding, blurred by a Gaussian of the passes' variance, 32 texels^2 per axis (f: no
    // 1-level steps, and none of the texel-scale pattern of the diagonal passes, whose sublattices never mix). The
    // light map is f with the original's levels: lm = f + G(i - f), G a Gaussian of 4 texels; all on the torus.
    void buildLightMap() {
        constexpr int N = 256;
        // the curve 0x6d43e by its forward differences (ebx, edx, ebp, esi; esi += 10)
        std::array<int, 256> curve{};
        uint32_t e0 = kCurve0, e1 = 0, e2 = 0, e3 = 0;
        for (int i = 0; i < 256; i++) {
            curve[size_t(i)] = int(std::min<uint32_t>(255u, e0 >> 22) >> 2);
            e0 += e1;
            e1 += e2;
            e2 += e3;
            e3 += 10;
        }
        // the same curve without the floors: min(255, e0 / 2^22) / 4, e0 = kCurve0 + 5 i (i-1) (i-2) (i-3) / 12
        auto curveF = [](double i) {
            return std::min(255.0, (kCurve0 + 5.0 * i * (i - 1.0) * (i - 2.0) * (i - 3.0) / 12.0) / 4194304.0) / 4.0;
        };
        std::vector<int> li(size_t(N) * N);
        std::vector<double> lf(size_t(N) * N);
        for (int row = 0; row < N; row++) {
            int y = 2 * row - 256, yy = (y * y) >> 1;
            for (int col = 0; col < N; col++) {
                int xx = col + 32 - 160, q = xx * xx + yy;
                int n = std::max(1, int(std::ceil(std::sqrt(double(q)))));
                while (n > 1 && (n - 1) * (n - 1) >= q) n--;   // exact ceil(sqrt(q)), at least 1
                while (n * n < q) n++;
                li[size_t(row * N + col)] = curve[size_t((255 - n) & 0xff)];
                // the formula averaged over the texel (2 x 2 samples)
                double s = 0;
                for (int k = 0; k < 4; k++) {
                    double fx = xx + ((k & 1) ? 0.25 : -0.25), fy = row - 128 + ((k & 2) ? 0.25 : -0.25);
                    s += curveF(255.0 - std::sqrt(fx * fx + 2.0 * fy * fy));
                }
                lf[size_t(row * N + col)] = s / 4.0;
            }
        }
        for (int pass = 0; pass < 4; pass++)
            for (int p = 0; p < 0xff4c; p++) {
                if (p + 0x202 >= 0x10000) continue;   // written below the buffer: the map keeps its value
                auto at = [](int a) { return size_t(a & 0xffff); };
                li[size_t(p)] = ((li[at(p + 0x202)] + li[at(p - 0x202)] + li[at(p + 0x1fe)] + li[at(p - 0x1fe)]) & 0xff) >> 2;
            }
        gaussTorus(lf, N, std::sqrt(32.0));
        std::vector<double> level(lf.size());
        for (size_t i = 0; i < lf.size(); i++) level[i] = li[i] - lf[i];
        gaussTorus(level, N, 4.0);
        std::vector<float> lm(lf.size());
        for (size_t i = 0; i < lf.size(); i++) lm[i] = float(lf[i] + level[i]);
        lightMap_.createRaw(N, N, GL_R32F, GL_RED, GL_FLOAT, lm.data(), true, true, false);
    }

    // A separable Gaussian on an n x n torus (CPU).
    static void gaussTorus(std::vector<double>& a, int n, double sigma) {
        int rad = int(std::ceil(4.0 * sigma));
        std::vector<double> w(size_t(2 * rad + 1));
        double ws = 0;
        for (int i = -rad; i <= rad; i++) ws += w[size_t(i + rad)] = std::exp(-0.5 * i * i / (sigma * sigma));
        for (double& v : w) v /= ws;
        std::vector<double> t(a.size());
        auto wrap = [n](int i) { return ((i % n) + n) % n; };
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                double s = 0;
                for (int i = -rad; i <= rad; i++) s += w[size_t(i + rad)] * a[size_t(y * n + wrap(x + i))];
                t[size_t(y * n + x)] = s;
            }
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                double s = 0;
                for (int i = -rad; i <= rad; i++) s += w[size_t(i + rad)] * t[size_t(wrap(y + i) * n + x)];
                a[size_t(y * n + x)] = s;
            }
    }

    // 0x6b34a: the logo picture >> 2 (0 / 63), three in-place 4-neighbour blurs: the picture's value at 4 x 4
    // samples per pixel blurred by a Gaussian of variance 3 px^2 per axis (0..1; kHeightFS scales it by 63).
    void buildLogo(Ctx& c) {
        constexpr int kSub = 4, W = 320 * kSub, H = 200 * kSub;
        const Picture& pic = c.picture("logo");
        Target a, b;
        a.create(W, H, false, GL_R32F);
        b.create(W, H, false, GL_R32F);
        a.bind();
        gl::ClearColor(0, 0, 0, 0);
        gl::Clear(GL_COLOR_BUFFER_BIT);
        if (pic.tex.id) {
            passShader_.use();
            pic.tex.bind(0);
            passShader_.set("pic", 0);
            passShader_.set("size", float(W), float(H));
            passShader_.set("sharp", pic.redraw ? 0 : 1);
            drawFullscreen();
        }
        double sigma = std::sqrt(3.0) * kSub;
        blur(b, a.tex, W, H, 1, 0, sigma);
        logo_.create(W, H, false, GL_R32F);
        blur(logo_, b.tex, W, H, 0, 1, sigma);
        a.destroy();
        b.destroy();
    }

    // The fade after k callbacks (0x6b67e): +2 per callback up to 512 before order 0x3d; from order 0x3f -1 every
    // second callback (the music's master volume follows it). fadeAt(n) blends the states n and n + 1.
    double fadeAt(Ctx& c, double n) {
        if (stepStart_ != c.start) {
            stepStart_ = c.start;
            stepper_ = TickStepper();
        }
        stepper_.first = 1;
        Steps st = stepsOf(n);
        stepper_.advance(
            double(st.n + 1),
            [&] {
                cur_ = fade0_;
                fadePrev_ = fadeCur_ = fade0_.fade;
            },
            [&](int k) {
                int order = std::max(0, c.positionAtCallback(k)) / 64;
                if (order >= kFadeOutOrder && ++cur_.cnt == 2) {
                    cur_.cnt = 0;
                    if (cur_.fade > 0) cur_.fade--;
                }
                if (order < kFadeHoldOrder && cur_.fade < kFadeMax) cur_.fade += 2;
                fadePrev_ = fadeCur_;
                fadeCur_ = cur_.fade;
            });
        return fadePrev_ + (fadeCur_ - fadePrev_) * st.frac;
    }

    bool ready_ = false;
    Shader passShader_, blurShader_, heightShader_, shadeShader_;
    Texture grey_, lightMap_;
    Target logo_;

    double slope0_ = 0, lightX0_ = 0, lightY0_ = 0, depth0_ = 0, bright0_ = 0;
    std::array<double, 4> plasma0_{};
    std::array<double, 6> colour0_{};
    double c0_ = 0, amp_ = 0, phi_ = 0, omega_ = 0, beta_ = 0;
    std::array<float, kTerms + 1> gE_{}, gO_{};

    FadeState fade0_, cur_;
    int fadePrev_ = 0, fadeCur_ = 0;
    TickStepper stepper_;
    double stepStart_ = -1.0;
};

}  // namespace

REGISTER_SCENE(ReliefScene, "relief");
