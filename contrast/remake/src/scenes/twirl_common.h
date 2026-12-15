// What parts 1 and 2 (the intro, contrast/re/notes-intro.md) share: part 1's stepping, from which part 2 continues its
// angle, and the lettering overlays (the OXYGENE logo of part 1, the credit names of part 2).
//
//  - TwirlTiming: part 1's main loop (0x11af2 .. 0x11f89) as a function of the refresh. Its stage changes come from
//    the module's 1-to-0 sync edges (the check at the start of each iteration, 0x11b46), the steps per refresh from
//    the table at 0x3009c (int16 dA, uint16 dU, uint16 dV per stage), stepped once per refresh from the first
//    iteration on (the "elapsed + 1" loop at 0x11f5d). Part 2 (0x127f0) starts from the angle part 1 leaves in
//    [0x4c784].
//  - Lettering: a picture with index 0 transparent drawn over the frame, as 0x11dee (the logo, with the mask built
//    at 0x11a2c) and 0x12dbf (the names) do, through the palette of the record; or its redraw (art/<name>.png), a
//    coverage mask of the letters in the colour of the record's palette entry 15.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

#include "demo.h"
#include "exe.h"
#include "music.h"

namespace intro {

// ---------------------------------------------------------------- part 1's stepping

struct TwirlTiming {
    static constexpr int kStages = 10;
    static constexpr uint32_t kStepTable = 0x3009c;   // 6 bytes per stage: int16 dA, uint16 dU, uint16 dV

    double first = 0;                    // the first iteration of the main loop (record 47)
    double end = 0;                      // the record after the last iteration
    std::array<double, kStages> start{}; // the iteration in which stage s begins (stage 0: the first iteration)
    std::array<int, kStages> dA{}, dU{}, dV{};   // per refresh: angle (4096 per turn), U and V (8.8 texels, signed;
                                                 // V is decreased by dV)

    explicit TwirlTiming(Ctx& c) {
        const contrast::Segment& seg = c.timeline->part(1);
        first = seg.first;
        end = seg.end;
        start.fill(end);
        start[0] = first;
        // stage s >= 1 begins in the iteration whose sync check (at its start: delay 0) first sees the W00 after a W01
        auto edges = contrast::syncEdges(*c.music, 1, 0, first);
        for (int s = 1; s < kStages && size_t(s - 1) < edges.size(); s++)
            start[size_t(s)] = std::min(end, contrast::seenBy(*edges[size_t(s - 1)], 0));
        for (int s = 0; s < kStages; s++) {
            const uint32_t a = kStepTable + 6 * uint32_t(s);
            dA[size_t(s)] = c.exe->s16(a);
            dU[size_t(s)] = int16_t(c.exe->u16(a + 2));   // 16-bit words: 0xfe00 moves by -2 texels
            dV[size_t(s)] = int16_t(c.exe->u16(a + 4));
        }
    }

    // The stage of iteration k (k counted on the record scale; before the first iteration: 0).
    int stageOf(double k) const {
        int s = 0;
        while (s + 1 < kStages && k >= start[size_t(s + 1)]) s++;
        return s;
    }
    // The iteration at which the counter [0x44e20] of stage s is 0 (stage 0: set to 0 when the init ends, one
    // refresh before the first iteration; later stages: reset in their first iteration, 0x11b2f).
    double counterOrigin(int s) const { return s == 0 ? first - 1 : start[size_t(s)]; }

    // The sum of a per-stage step over the iterations first .. k - 1 (exact, k whole).
    int64_t sum(const std::array<int, kStages>& step, int64_t k) const {
        int64_t total = 0;
        for (int s = 0; s < kStages; s++) {
            const int64_t a = int64_t(start[size_t(s)]);
            const int64_t b = std::min<int64_t>(k, s + 1 < kStages ? int64_t(start[size_t(s + 1)]) : int64_t(end));
            if (b > a) total += step[size_t(s)] * (b - a);
        }
        return total;
    }
    // The angle [0x4c784] at the start of iteration k; after the last iteration (k = end) it is what part 2 starts
    // from (13,114 in the capture).
    int64_t angle(int64_t k) const { return sum(dA, k); }

    // The state iteration d draws with (d fractional: the step of iteration floor(d) blended in by the fraction).
    struct State {
        double A;   // 1/4096 turns, 0 .. 4096
        double U;   // texture column offset, texels 0 .. 256
        double V;   // texture row offset, texels 0 .. 256
    };
    State at(double d) const {
        const double k = std::floor(d), f = d - k;
        const int s = stageOf(k);
        const int64_t ki = int64_t(k);
        auto wrap = [](double v, double m) { return v - m * std::floor(v / m); };
        State st;
        st.A = wrap(double(sum(dA, ki) % 4096) + f * dA[size_t(s)], 4096.0);
        st.U = wrap((double(sum(dU, ki) % 65536) + f * dU[size_t(s)]) / 256.0, 256.0);
        st.V = wrap(-(double(sum(dV, ki) % 65536) + f * dV[size_t(s)]) / 256.0, 256.0);
        return st;
    }
};

// ---------------------------------------------------------------- palettes

inline contrast::Palette scaled(const contrast::Palette& p, float b) {
    contrast::Palette o;
    for (size_t i = 0; i < 256; i++) o[i] = p[i] * b;
    o[0] = Vec3(0, 0, 0);   // 0x10f30: entry 0 is set black every frame
    return o;
}
inline contrast::Palette blended(const contrast::Palette& a, const contrast::Palette& b, float t) {
    contrast::Palette o;
    for (size_t i = 0; i < 256; i++) o[i] = a[i] * (1.0f - t) + b[i] * t;
    o[0] = Vec3(0, 0, 0);
    return o;
}

// ---------------------------------------------------------------- lettering

inline const char* kLetteringVS = R"(
uniform vec4 uRect;   // x, y, w, h in VGA coordinates (one picture pixel per VGA pixel)
out vec2 lp;          // the picture's pixel coordinates
void main() {
    vec2 c = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
    lp = c * uRect.zw;
    vec2 p = uRect.xy + lp;
    gl_Position = vec4(p.x / 160.0 - 1.0, 1.0 - p.y / 100.0, 0.0, 1.0);
}
)";

// The original's indices: flat pixels with edges blended over one output pixel, each tap looked up in the palette
// (index 0 transparent) and the colours blended, premultiplied.
inline const char* kLetteringIndexedFS = R"(
in vec2 lp;
out vec4 o;
uniform usampler2D uIdx;
uniform sampler2D uPal;
uniform vec2 uSize;   // the part of the picture shown (pixels)
vec4 tap(ivec2 t) {
    if (t.x < 0 || t.y < 0 || float(t.x) >= uSize.x || float(t.y) >= uSize.y) return vec4(0.0);
    uint i = idxClamp(uIdx, t);
    return i == 0u ? vec4(0.0) : vec4(palColor(uPal, i), 1.0);
}
void main() {
    vec2 seam = floor(lp + 0.5);
    vec2 d = max(fwidth(lp), vec2(1e-5));
    vec2 q = seam + clamp((lp - seam) / d, -0.5, 0.5) - 0.5;
    ivec2 i0 = ivec2(floor(q));
    vec2 f = q - floor(q);
    o = mix(mix(tap(i0), tap(i0 + ivec2(1, 0)), f.x), mix(tap(i0 + ivec2(0, 1)), tap(i0 + ivec2(1, 1)), f.x), f.y);
}
)";

// A redraw (art/<name>.png): white letters on black, a coverage mask at the redraw's resolution. In the original the
// letters' anti-aliasing against black (indices 1..14) is drawn opaque over the frame, which gives them a thin dark
// outline, and index 15 is the letters' colour. Here the redraw's grey level, relative to the ramp's top, is the
// coverage of index 15's colour in the record's palette (faded with it), and the outline is opaque black within
// kReach original pixels of a letter (the coverage grown by that much, read half an original pixel blurred).
inline const char* kLetteringRedrawFS = R"(
in vec2 lp;
out vec4 o;
uniform sampler2D uArt;
uniform sampler2D uPal;
uniform vec2 uFull;       // the whole picture (pixels)
uniform vec2 uSize;       // the part shown
uniform float uTop;       // the picture's own index 15, as displayed (the redraw's white)
uniform float uLod;       // the redraw's mipmap level of one original pixel
const float kReach = 0.6; // the outline's width (original pixels): an original pixel that touches a letter is opaque
void main() {
    if (lp.x >= uSize.x || lp.y >= uSize.y) discard;
    vec2 tc = lp / uFull;
    float cov = clamp(texture(uArt, tc).r / max(uTop, 1e-6), 0.0, 1.0);
    float near = 0.0;   // the coverage grown by kReach original pixels: the largest of 12 taps on a circle
    for (int k = 0; k < 12; k++) {
        float t = 6.2831853 * float(k) / 12.0;
        near = max(near, textureLod(uArt, tc + kReach * vec2(cos(t), sin(t)) / uFull, max(uLod - 1.0, 0.0)).r);
    }
    float a = max(cov, clamp(near / max(uTop, 1e-6), 0.0, 1.0));
    o = vec4(palColor(uPal, 15u) * cov, a);
}
)";

struct Lettering {
    Shader indexed, redraw;
    explicit Lettering(Ctx&) {
        const std::string fsHead = contrast::kIndexedGLSL;
        indexed.build(kLetteringVS, fsHead + kLetteringIndexedFS, "lettering");
        redraw.build(kLetteringVS, fsHead + kLetteringRedrawFS, "lettering-redraw");
    }

    // Draws the top-left w x h pixels of `file` at VGA (x, y) over the frame, through the palette texture `pal`.
    void draw(Ctx& c, const std::string& file, float x, float y, int w, int h, const Texture& pal) {
        if (w <= 0 || h <= 0) return;
        const contrast::Indexed& pic = c.pictures->indexed(file);
        setBlend(Blend::Premul);
        if (const Texture* art = c.pictures->redraw(file)) {
            redraw.use();
            art->bind(0);
            pal.bind(1);
            redraw.set("uArt", 0);
            redraw.set("uPal", 1);
            redraw.set("uFull", float(pic.w), float(pic.h));
            redraw.set("uSize", float(w), float(h));
            redraw.set("uTop", contrast::dac(pic.pal[15 * 3]));
            redraw.set("uLod", std::log2(std::max(1.0f, float(art->w) / float(pic.w))));
            redraw.set("uRect", x, y, float(w), float(h));
        } else {
            indexed.use();
            c.pictures->indices(file).bind(0);
            pal.bind(1);
            indexed.set("uIdx", 0);
            indexed.set("uPal", 1);
            indexed.set("uSize", float(w), float(h));
            indexed.set("uRect", x, y, float(w), float(h));
        }
        drawQuad();
        setBlend(Blend::None);
    }
};

}  // namespace intro
