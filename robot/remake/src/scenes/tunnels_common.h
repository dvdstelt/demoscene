// What the second part (tunnel.cpp, 0x5e143) and the fifth part (spotlight.cpp, 0x675a5) share
// (robot/re/notes-tunnels.md section 0): main's tunnel table [0xbbc4] (0x3a259, 0x3a18f, 0x3a5d7) evaluated per output
// pixel from its continuous form, the parts' 1024-entry cosine recurrence (0x5e185, 0x675dd) for the state they step
// per callback, the caption list stepping (0x5ec72 and part 5's copy), the colour cycle of the palette (section 0.5),
// and the GLSL both pattern shaders build on: the tunnel coordinates with their gradients, the palette lookup, the
// cover of the edge of the inner disc, and the box filter terms of the sums of cosines.
//
// Per output point (x, y) in tunnel coordinates (the 320x200 picture at frame rows 20..219), notes-tunnels 0.1:
//   a = 2 (x - 160), b = 4 (y - 100), e = the drift of main's ring sine (0.0125), f = 1 + e, q = f^2 - 2 e^2
//   R = (-e (a - b) + sqrt(e^2 (a - b)^2 + q (a^2 + b^2))) / q          the ring (the ellipse 2:1, R/2 across)
//   θ = atan2(a - e R, b + e R) mod 2π                                   0 straight down, clockwise
//   θ' = θ - δ(θ) cos²θ                                                  the ring plotter's parameter 2 k w
//   u = θ' / (16 w) + R / 256                                            the angle byte (R / 256 + k / 8)
//   d = (15360 / (R + 37) mod 256) / 2                                   the depth byte after part 2's halving
// w is the step of main's ring sine (cos w = c1 / c0 of its recurrence): its 4096 entries span 4096 w = 2π + 0.0414,
// so the angle byte's 256 units take a little more than a turn of the parameter. The plotter reads y at the index 2k
// and x at (2k + 0x400) & 0xfff, so x runs at the angle θ' + δ with δ = 1024 w - π/2 = +0.0103 before that index wraps
// (θ' < 3072 w, the left of the screen) and δ - (4096 w - 2π) = -0.0310 after it: the x index's wrap closes the turn.
// Where x decides the direction (top and bottom) the plotted angle is θ' + δ, where y does (left and right) it is θ',
// hence the correction δ cos²θ. With it the angle is continuous straight down (the end of the sweep, angle 256 - 0.4,
// meets its start, angle -0.4, mod 256); the notes' form without δ puts a seam of 1.7 units there that the original's
// table does not have (checked against the exact table: mean error -0.03, standard deviation 0.21 of an angle unit,
// against 0.47 without δ, and +1.15 / -0.46 left and right of straight down). Inside R = 23 the depth wraps
// (15360 / (R + 37) passes 256): the small inner disc with its own pattern, kept.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "demo.h"
#include "exe.h"
#include "robot/core.h"

namespace tunnels {

// main's ring sine 0x3a259: the recurrence c[n] = (c1 c[n-1] >> 23) - c[n-2] from the immediates c0 = 2^24 (0x3a27a)
// and c1 = 2^24 - 20 (0x3a280). Each step's floor adds -1/2 on average, which settles at the offset -e c0.
struct RingGeometry {
    double e = 0;           // the drift: c[n] = c0 ((1 + e) cos(n w) - e)
    double angleScale = 0;  // angle units per radian of θ': 1 / (16 w) (the angle byte is R / 256 + k / 8, θ' = 2 k w)
    double delta1 = 0, delta2 = 0, thetaWrap = 0;   // x's angle offset before and after its index wraps, and where
};
inline RingGeometry ringGeometry() {
    constexpr double c0 = 16777216.0, c1 = 16777216.0 - 20.0;
    double w = std::acos(c1 / c0);
    RingGeometry g;
    g.e = 0.5 / (2.0 * (c0 - c1));
    g.angleScale = 1.0 / (16.0 * w);
    g.delta1 = 1024.0 * w - robot::kPi / 2.0;
    g.delta2 = g.delta1 - (4096.0 * w - 2.0 * robot::kPi);
    g.thetaWrap = 3072.0 * w;
    return g;
}

// A part's cosine table (notes-tunnels 0.2): 1024 dwords from the two seed dwords at `addr` by the same recurrence,
// then scaled in place, T[n] = ((c[n] >> 16) * amp) >> 8 (about amp cos(2 pi n / 1024)). The integer values drive
// the phases the callbacks step (their floor(T / 32) speed terms); everything drawn uses amp cos(2 pi p / 1024).
inline std::array<int, 1024> cosineTable(const RobotExe& x, uint32_t addr, int amp) {
    std::array<int32_t, 1024> c{};
    c[0] = x.s32(addr);
    c[1] = x.s32(addr + 4);
    for (size_t n = 2; n < c.size(); n++) {
        int64_t v = ((int64_t(c[1]) * c[n - 1]) >> 23) - c[n - 2];   // imul, shrd eax,edx,0x17, sub: 32 bits
        c[n] = int32_t(uint32_t(uint64_t(v)));
    }
    std::array<int, 1024> t{};
    for (size_t n = 0; n < c.size(); n++) t[n] = ((c[n] >> 16) * amp) >> 8;
    return t;
}

// The caption list's next entry (0x5ec72; part 5's callback has its own copy): past the next byte 1; back to the list's
// start where the byte after that 1 is 2 (or at a 2). Strings are followed by one or two 1s, so a step may land on an
// empty string.
inline int nextCaption(const RobotExe& x, uint32_t list, int i) {
    for (int guard = 0; guard < 4096; guard++) {
        uint8_t b = x.u8(list + uint32_t(i++));
        if (b == 1) return x.u8(list + uint32_t(i)) == 2 ? 0 : i;
        if (b == 2) return 0;
    }
    return 0;
}

// One unit of the parts' cosine tables in radians.
constexpr double kStep = 2.0 * robot::kPi / 1024.0;

// cos and sin of a phase in table units (for the shaders' angle sums).
inline void cisUniform(float* out, double phase) {
    double a = std::fmod(phase, 1024.0) * kStep;
    out[0] = float(std::cos(a));
    out[1] = float(std::sin(a));
}

// The palette of a frame (section 0.5): entry c = base[c] x gain, clamped to white, per channel. gain[ch] = the
// original's g[ch] / 1024 (g = (T[p1] + T[p2] + 712) K / 16 x the part's brightness factors), here as floats. The
// original floors each entry to 6 bits ((base g) >> 10), which makes its colours half a step darker on average than
// the exact product: the continuous entry keeps that mean (half a step of 63 less), so the remake has the original's
// brightness (without it both parts are 2 levels of 255 brighter on average than the capture).
inline std::array<float, 64 * 3> scaledPalette(const std::array<Vec3, 256>& base, const double gain[3]) {
    std::array<float, 64 * 3> p{};
    auto entry = [](double v) { return float(std::clamp(v - 0.5 / 63.0, 0.0, 1.0)); };
    for (size_t i = 0; i < 64; i++) {
        p[3 * i + 0] = entry(base[i].x * gain[0]);
        p[3 * i + 1] = entry(base[i].y * gain[1]);
        p[3 * i + 2] = entry(base[i].z * gain[2]);
    }
    return p;
}

// The colour cycle's phases (section 0.5): p1, p2 of red, green and blue, one step per callback, initial values in the
// file. Both parts step them the same way: red +3 / -2, green +4 / -1, blue -1 / +2.
struct ColourPhases {
    double p1[3] = {}, p2[3] = {};
    void read(const RobotExe& x, const uint32_t a1[3], const uint32_t a2[3]) {
        for (int ch = 0; ch < 3; ch++) {
            p1[ch] = x.s32(a1[ch]);
            p2[ch] = x.s32(a2[ch]);
        }
    }
    // (712 + amp cos(2 pi p1 / 1024) + amp cos(2 pi p2 / 1024)) K / 16 / 1024 after n callbacks (fractional)
    void gains(double n, double amp, double k, double out[3]) const {
        static constexpr double kInc1[3] = {3, 4, -1}, kInc2[3] = {-2, -1, 2};
        for (int ch = 0; ch < 3; ch++) {
            double t = amp * std::cos(kStep * std::fmod(p1[ch] + kInc1[ch] * n, 1024.0)) +
                       amp * std::cos(kStep * std::fmod(p2[ch] + kInc2[ch] * n, 1024.0));
            out[ch] = (t + 712.0) * k / 16.0 / 1024.0;   // 712 = 0x2c8 (part 2: add ebx, 0x2c8 at 0x5e253)
        }
    }
};

// The vertex stage: kImageVS with rect = (0, 20, 320, 200) and uvr = (0, 0, 320, 200), so uv = tunnel coordinates.
// The fragment shader of a part = kTunnelGLSL + its `float shade(float d, float u, vec2 gd, vec2 gu)` (the palette
// index at table coordinates d, u with their gradients per output pixel) + kTunnelMain.
inline const char* kTunnelGLSL = R"(
in vec2 uv;                // tunnel coordinates: x 0..320, y 0..200 (frame rows 20..220)
out vec4 o;
uniform float geoE;        // the drift e of main's ring sine
uniform float angScale;    // angle units per radian of theta'
uniform vec3 geoDelta;     // delta before and after x's index wraps, the theta where it wraps
uniform vec2 px;           // VGA units per output pixel (x, y)
uniform vec3 pal[64];      // the frame's palette, entries 0..63

const float kTau = 6.28318530718;
const float kStep = kTau / 1024.0;   // one unit of the parts' cosine tables

vec2 rot(vec2 p, vec2 b) { return vec2(p.x * b.x - p.y * b.y, p.y * b.x + p.x * b.y); }   // cis(phi + alpha)
vec2 cisv(float a) { return vec2(cos(a), sin(a)); }

// The palette at a continuous index: entries interpolated.
vec3 colour(float idx) {
    float x = clamp(idx, 0.0, 63.0);
    int i = int(x);
    return mix(pal[i], pal[min(i + 1, 63)], x - float(i));
}

// The box filter of one output pixel applied to a sum of cosines amp cos(phi + m kStep v): each term is damped by its
// response to the pixel (a Gaussian of the box's variance, 1/12 pixel^2 per axis), the variance the damping removes
// goes into W2 (as 12 sigma^2, the squared width of a box of the same variance), the gradient of what is left into G.
float S, W2;
vec2 G;
float damp(float m, vec2 gv) { vec2 dp = m * kStep * gv; return exp(-dot(dp, dp) / 24.0); }
void term(float amp, vec2 ph, vec2 base, float m, vec2 gv, float att) {
    vec2 cs = rot(ph, base);
    S += amp * att * cs.x;
    G -= amp * att * cs.y * m * kStep * gv;
    W2 += 6.0 * amp * amp * (1.0 - att * att);
}
void sumStart() { S = 0.0; W2 = 0.0; G = vec2(0.0); }
float sumWidth2() { return dot(G, G) + W2; }   // 12 sigma^2 of the sum over the pixel

// The tunnel table's coordinates at tunnel point p: the ring R, the depth d (0..128), the angle u (mod 256), their
// gradients per output pixel (of the symmetric ellipse: the drift and delta change them by 2.5% at most) and the signed
// distance from the edge of the inner disc (R = 23) in pixels.
struct Tunnel { float R, d, u; vec2 gR, gd, gu; float disc; };

Tunnel tunnelAt(vec2 p) {
    Tunnel t;
    float a = 2.0 * (p.x - 160.0), b = 4.0 * (p.y - 100.0);
    float e = geoE, f = 1.0 + e, q = f * f - 2.0 * e * e, amb = a - b;
    t.R = (-e * amb + sqrt(e * e * amb * amb + q * (a * a + b * b))) / q;
    float x = a - e * t.R, y = b + e * t.R;
    float th = atan(x, y);
    if (th < 0.0) th += kTau;
    float c = cos(th);
    th -= (th < geoDelta.z ? geoDelta.x : geoDelta.y) * c * c;
    t.u = mod(th * angScale + t.R / 256.0, 256.0);
    float v = 15360.0 / (t.R + 37.0);
    t.d = mod(v, 256.0) * 0.5;
    float r2 = max(a * a + b * b, 1e-6);
    t.gR = t.R / r2 * vec2(2.0 * a, 4.0 * b) * px;
    t.gu = angScale * vec2(2.0 * b, -4.0 * a) / r2 * px + t.gR / 256.0;
    t.gd = -0.5 * v / (t.R + 37.0) * t.gR;
    t.disc = (t.R - 23.0) / max(length(t.gR), 1e-6);
    return t;
}
)";

// main(): the pixel's colour, the edge of the inner disc covered by the share of the pixel on each side.
inline const char* kTunnelMain = R"(
void main() {
    Tunnel t = tunnelAt(uv);
    vec3 c = colour(shade(t.d, t.u, t.gd, t.gu));
    if (abs(t.disc) < 0.5) {
        // across R = 23 the depth jumps by half its period (128): the other side's pattern
        c = mix(colour(shade(t.d + 128.0, t.u, t.gd, t.gu)), c, 0.5 + abs(t.disc));
    }
    o = vec4(c, 1.0);
}
)";

// Sets the shared uniforms and draws the tunnel picture (frame rows 20..219) with a part's shader already in use.
inline void drawTunnel(Ctx& c, const Shader& sh, const RingGeometry& geo, const std::array<float, 64 * 3>& pal) {
    sh.set("geoE", float(geo.e));
    sh.set("angScale", float(geo.angleScale));
    sh.set("geoDelta", float(geo.delta1), float(geo.delta2), float(geo.thetaWrap));
    sh.set("px", 320.0f / float(c.w), c.vgaH / float(c.h));
    gl::Uniform3fv(sh.loc("pal"), 64, pal.data());
    sh.set("vgah", c.vgaH);
    sh.set("rect", 0.0f, 20.0f, 320.0f, 200.0f);
    sh.set("uvr", 0.0f, 0.0f, 320.0f, 200.0f);
    setBlend(Blend::None);
    drawQuad();
}

}  // namespace tunnels
