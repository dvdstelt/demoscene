// Part 6 of Contrast (contrast/re/notes-2d.md sections 3 to 7): three objects made of shaded ball sprites, each
// point of a point list rotated, projected and drawn as a fixed-size sprite whose dome height goes into a depth test,
// so that neighbouring balls intersect like spheres. Phase 1: over boite21.gif, the 773 balls of debut.3dm slide
// down into the centre turning in the screen plane and morph into debut2.3dm (a sea urchin), then dissolve away in
// rip3.gif's order. Phase 2: the 200 balls of fleur.3dm rise from below turning about the vertical axis and open as a
// flower (fleur2.3dm, then fleur3.3dm); then the whole screen dissolves to black in rip3.gif's order. Phase 3: on
// black, the 586 balls of final.3dm (four ball kinds) tumble about three axes, with the palette fading in and out.
// Ports the routine 0x18ba0 with the morph 0x194a0, the point-file reader 0x19654, the dissolves 0x19718 / 0x19768,
// the transform and projection 0x197c2 and the ball drawer 0x19c45 (its sprites: bobz.bin, notes 5.5).
//
// Time: t = r - seg->first is the refresh since phase 1's first iteration (its counter 1). Phases 2 and 3 start at
// the offsets measured in the capture (notes-2d.md 4.4 and section 9), which include the loads between them:
// first + 1099 and first + 2617; the part ends at first + 4367 (the timeline). Every variable steps once per refresh
// (the catch-up loop), so the frame drawn at counter c is a closed form of c (notes 4.4), and the screen at counter c
// shows the frame drawn at c - 1 through the palette set at c. A phase's first record shows the buffer as it was
// before the loop: no balls (phase 2: boite21; phases 1 and 3 are black under fades[1]).
//
// Evaluated exactly instead of the original's shortcuts:
//   - the morph frames (8.8 fixed point, stepped every second refresh in phase 1) are a float lerp at the continuous
//     counter, ending where the original's last frame ends (63/64 or 127/128 of the way);
//   - the rotation (512-scaled word tables, a 16-bit matrix) and the perspective (truncating divisions) are float,
//     and the balls' screen positions continuous;
//   - the depth buffer (a byte: (Z >> 1) + the sprite's height, ties to the larger colour index) is a float depth
//     Z / 2 + h, h the sprite's dome height filtered over its pixels: each ball is drawn as a dome mesh over its
//     outline (an ellipse of the sprite's size and area), so the curves where balls intersect are anti-aliased by
//     MSAA as the outlines are;
//   - the sprites' colours are read bilinearly in colour from their pixels (one texel per original sprite pixel:
//     the marbled grain stays), each tap through boite21's palette; by default from their 4x upscale through that
//     palette (art/tex_bobz.jpg, one 128 x 128 tile per sprite) under the held palette's scale;
//   - the dissolves are thresholds of the bilinearly filtered rip3.gif at a continuous level (one grey level per
//     refresh), with an edge one grey level (or one output pixel) wide; by default of its 4x upscale
//     (art/tex_rip3.png);
//   - the fades are continuous: from black to the table's last step (63/64 of the palette per 8-bit component,
//     floored, as 0x10f64 computes it), which the phases are held at (phase 2 keeps phase 1's), and back;
//   - boite21.gif is drawn as sharp-edged texels filtered in colour, or its redraw (art/boite21.png) under the fade
//     as a scale of its colours; the balls keep boite21's palette either way.
// Kept: the sprites' fixed size (they do not scale with distance), their dome heights and grain, the paths (the
// eased slide, the constant turns), the jump of 1/128 of the first morph when the second starts (phase 2, counter
// 980). Dropped: the tear of the screen copy 0x19bda / 0x19b85 (the capture's records show the copy in progress),
// the frame rate's effect on what is drawn (one frame per two refreshes in phase 3 at 100 MIPS), the Space bar's
// blue colour 0.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "demo.h"
#include "exe.h"

namespace {

// ------------------------------------------------------------------------------------------------ the original
// File names, as 0x18ba0 passes them (the instruction that pushes each address).
constexpr uint32_t kBoiteGif = 0x3a500;    // 0x18cba: the background and the palette of the balls
constexpr uint32_t kRipGif = 0x3a50c;      // 0x18d37: the dissolve order
constexpr uint32_t kBobzBin = 0x3a51c;     // 0x18e44: the ball sprites
constexpr uint32_t kDebut = 0x3a528, kDebut2 = 0x3a534;                       // 0x18e67, 0x18e77
constexpr uint32_t kFleur = 0x3a540, kFleur2 = 0x3a54c, kFleur3 = 0x3a558;    // 0x190a0, 0x190b0, 0x190c0
constexpr uint32_t kFinal3dm = 0x3a564;                                        // 0x192fe
constexpr uint32_t kAngles = 0x303cc;      // int16 a1, a2, a3: phase 1 starts from a3's value

// Code constants of 0x18ba0 / 0x197c2 / 0x19c45 (notes 4.1 .. 4.4, 5.2, 5.5).
constexpr double kTurn = 4096;             // angles in 1/4096 turn
constexpr double kMargin = 32;             // the frame buffer's screen starts at row 32, column 32
constexpr double kCx = 0xc0;               // the screen centre's buffer column
constexpr double kCy1 = 0x84, kCy2 = 0xa4, kCy3 = 0x84;   // the object's buffer row: phase 1 ends at, 2 ends at, 3
constexpr double kD1 = 400, kD2 = 300, kD3 = 300;         // q = 2 Z - D
constexpr double kProj = 512;              // the matrix's scale: sx = 512 X' / q
constexpr double kAmp = 256;               // the slide: amp 256 .. 0, phase += 4 per step, from counter 64
constexpr double kAmpPhaseStep = 4, kAmpFrom = 64;
constexpr double kPhase1Turn = 2;          // a3 += 2 per refresh
constexpr double kPhase2Tilt = 4, kPhase2A3 = 0x400;      // a1 += 4; a3 = 0x400 (90 degrees)
constexpr double kPhase3A1 = -3, kPhase3A2 = -1, kPhase3A3 = 2;
constexpr double kMorph1From = 140, kMorph1Steps = 64, kMorph1Rate = 2;   // f = (c - 140) >> 1 of 64
constexpr double kMorph2From = 420, kMorph3From = 980, kMorph23Steps = 128;
constexpr double kDissolve1 = 842, kDissolve2 = 1262;     // k = c - 842 (counter > 840: k++ from k = -1)
constexpr double kFadeSteps = 64, kFadeOut = 1680;        // fades[c]; phase 3: fades[63 - (c - 1680)]
constexpr double kFadeLast = 63;           // 0x10f64's last step: 63/64 of the palette
// The phases' first iterations, refreshes after phase 1's (measured in the capture, notes-2d.md section 9).
constexpr double kStart2 = 1099, kStart3 = 2617;
// bobz.bin: 8 sprites of 2,048 bytes (uint16 hotspot, uint8 rows, then rows x (count, start byte, count words))
constexpr int kSprites = 8, kSpriteBytes = 2048, kTile = 32;

// ------------------------------------------------------------------------------------------------ shaders
const char* kHelpersGLSL = R"(
vec2 sharpTexel(vec2 p, vec2 dp) {   // sharp-edged texels: the point at which a bilinear read gives flat texels
    vec2 s = floor(p + 0.5);
    return s + clamp((p - s) / max(dp, vec2(1e-5)), -0.5, 0.5);
}
vec3 indexedColour(usampler2D tex, sampler2D pal, vec2 q) {   // bilinear in colour at q (texel units)
    vec2 b = q - 0.5;
    vec2 i = floor(b);
    vec2 f = b - i;
    ivec2 t = ivec2(i);
    vec3 c00 = palColor(pal, idxClamp(tex, t)), c10 = palColor(pal, idxClamp(tex, t + ivec2(1, 0)));
    vec3 c01 = palColor(pal, idxClamp(tex, t + ivec2(0, 1))), c11 = palColor(pal, idxClamp(tex, t + ivec2(1, 1)));
    return mix(mix(c00, c10, f.x), mix(c01, c11, f.x), f.y);
}
// 1 where the level v is at or below T - 1, 0 at or above T, an edge one level (or one output pixel) wide
float below(float v, float T, float dv) {
    float w = max(dv, 1.0);
    return clamp((T - 0.5 - v) / w + 0.5, 0.0, 1.0);
}
)";

// A ball: the dome mesh of its sprite placed at the projected point.
const char* kBallVS = R"(
layout(location = 0) in vec3 vtx;    // the sprite's texel position (x, y) and its dome height there
layout(location = 1) in vec3 ball;   // the projected point (sx, sy) in VGA coordinates, and Z / 2
uniform vec4 tile;                   // the sprite in the atlas: x0, y0, width, rows
uniform float hot;                   // its hotspot: the top-left is drawn at (sx - hot, sy - hot)
uniform float depthScale;
centroid out vec2 st;
void main() {
    vec2 p = ball.xy - hot + vtx.xy;
    float depth = ball.z + vtx.z;    // larger is nearer
    st = vtx.xy;
    gl_Position = vec4(p.x / 160.0 - 1.0, 1.0 - p.y / 100.0, -depth * depthScale, 1.0);
}
)";
const char* kBallFS = R"(
centroid in vec2 st;
out vec4 o;
uniform usampler2D atlas;
uniform sampler2D pal;
uniform vec4 tile;
uniform sampler2D up;      // the upscaled atlas (4 texels per sprite pixel), if useUp
uniform int useUp;
uniform float upGain;      // the held palette's scale of boite21's colours
uint tap(ivec2 t) {
    ivec4 ti = ivec4(tile);
    return texelFetch(atlas, ti.xy + clamp(t, ivec2(0), ti.zw - 1), 0).r;
}
void main() {
    if (useUp == 1) {
        vec2 q = tile.xy + clamp(st, vec2(0.5), tile.zw - 0.5);   // within the sprite's tile
        o = vec4(texture(up, q / vec2(textureSize(atlas, 0))).rgb * upGain, 1.0);
        return;
    }
    vec2 b = st - 0.5;
    vec2 i = floor(b);
    vec2 f = b - i;
    ivec2 t = ivec2(i);
    vec3 c = mix(mix(palColor(pal, tap(t)), palColor(pal, tap(t + ivec2(1, 0))), f.x),
                 mix(palColor(pal, tap(t + ivec2(0, 1))), palColor(pal, tap(t + ivec2(1, 1))), f.x), f.y);
    o = vec4(c, 1.0);
}
)";

// The screen: the background, the balls over it, the dissolves, the fade.
const char* kScreenFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D balls;     // resolved: premultiplied colour, coverage
uniform usampler2D bg;       // boite21.gif
uniform sampler2D pal;       // its palette, index 0 black
uniform sampler2D art;
uniform int bgMode;          // 0 black, 1 boite21.gif, 2 its redraw
uniform sampler2D rip;       // rip3.gif's levels, filtered
uniform float hideK, blackK; // phase 1: the balls go where rip3 <= hideK; phase 2: black where rip3 <= blackK
uniform float fade;          // of the held palette
uniform float artGain;       // the redraw under the held palette
void main() {
    vec2 p = vec2(uv.x, 1.0 - uv.y) * vec2(320.0, 200.0);
    vec2 tc = p / vec2(320.0, 200.0);
    vec2 q = sharpTexel(p, fwidth(p));
    float v = texture(rip, tc).r;
    float dv = fwidth(v);
    vec4 b = texture(balls, uv);
    vec3 back = vec3(0.0);
    if (bgMode == 1) back = indexedColour(bg, pal, q);
    else if (bgMode == 2) back = texture(art, tc).rgb * artGain;
    vec3 col = mix(b.rgb + back * (1.0 - b.a), back, below(v, hideK + 1.0, dv));
    col *= 1.0 - below(v, blackK + 1.0, dv);
    o = vec4(col * fade, 1.0);
}
)";

using P3 = std::array<double, 3>;

// A point list (0x19654): int16 n, then n x (int16 x, y, z, sprite).
struct Points {
    std::vector<P3> p;
    std::vector<int> sprite;
};

Points load3dm(const ContrastExe& x, uint32_t name) {
    std::span<const uint8_t> f = x.file(x.cstr(name));
    auto s16 = [&](size_t i) {
        if (2 * i + 2 > f.size()) throw std::runtime_error("bobs: point list too short");
        return int16_t(uint16_t(f[2 * i] | f[2 * i + 1] << 8));
    };
    Points pts;
    const int n = s16(0);
    for (int i = 0; i < n; i++) {
        const size_t b = 1 + 4 * size_t(i);
        pts.p.push_back({double(s16(b)), double(s16(b + 1)), double(s16(b + 2))});
        pts.sprite.push_back(s16(b + 3));
    }
    return pts;
}

// A ball sprite of bobz.bin (notes 5.5): colour indices and dome heights, extended past the ball's edge with the
// nearest pixel's values (so that filtered reads at the outline see the rim).
struct Sprite {
    int hot = 0, w = 0, rows = 0, pixels = 0;
    std::vector<uint8_t> colour;   // rows x w
    std::vector<float> height;
    float heightAt(double x, double y) const {   // bilinear at (x, y) in texel units
        const double bx = std::clamp(x - 0.5, 0.0, double(w - 1)), by = std::clamp(y - 0.5, 0.0, double(rows - 1));
        const int x0 = std::min(int(bx), w - 1), y0 = std::min(int(by), rows - 1);
        const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, rows - 1);
        const double fx = bx - x0, fy = by - y0;
        auto h = [&](int xx, int yy) { return double(height[size_t(yy * w + xx)]); };
        return float((h(x0, y0) * (1 - fx) + h(x1, y0) * fx) * (1 - fy) + (h(x0, y1) * (1 - fx) + h(x1, y1) * fx) * fy);
    }
};

Sprite parseSprite(std::span<const uint8_t> f) {
    auto byte = [&](size_t i) {
        if (i >= f.size()) throw std::runtime_error("bobs: sprite past its 2,048 bytes");
        return f[i];
    };
    Sprite s;
    s.hot = byte(0) | byte(1) << 8;
    s.rows = byte(2);
    struct Run { int x0; std::vector<uint16_t> words; };
    std::vector<Run> runs;
    size_t p = 4;
    for (int r = 0; r < s.rows; r++) {
        Run run;
        const int cnt = byte(p);
        run.x0 = byte(p + 1) / 2;   // a byte offset into the word row
        p += 2;
        for (int j = 0; j < cnt; j++, p += 2) run.words.push_back(uint16_t(byte(p) | byte(p + 1) << 8));
        s.w = std::max(s.w, run.x0 + cnt);
        runs.push_back(std::move(run));
    }
    if (s.w == 0) return s;
    if (s.w > kTile || s.rows > kTile) throw std::runtime_error("bobs: sprite larger than its atlas tile");
    std::vector<int> owner(size_t(s.w * s.rows), -1);
    s.colour.assign(owner.size(), 0);
    s.height.assign(owner.size(), 0.0f);
    for (int r = 0; r < s.rows; r++)
        for (size_t j = 0; j < runs[size_t(r)].words.size(); j++) {
            const size_t i = size_t(r * s.w + runs[size_t(r)].x0) + j;
            const uint16_t word = runs[size_t(r)].words[j];
            s.colour[i] = uint8_t(word & 0xff);
            s.height[i] = float(word >> 8);
            owner[i] = int(i);
            s.pixels++;
        }
    for (int y = 0; y < s.rows; y++)   // the rest: the nearest pixel's values
        for (int x = 0; x < s.w; x++) {
            const size_t i = size_t(y * s.w + x);
            if (owner[i] >= 0) continue;
            int best = -1, bestD = 1 << 30;
            for (int yy = 0; yy < s.rows; yy++)
                for (int xx = 0; xx < s.w; xx++) {
                    const int j = yy * s.w + xx;
                    const int d = (xx - x) * (xx - x) + (yy - y) * (yy - y);
                    if (owner[size_t(j)] == j && d < bestD) { bestD = d; best = j; }
                }
            if (best >= 0) {
                s.colour[i] = s.colour[size_t(best)];
                s.height[i] = s.height[size_t(best)];
            }
        }
    return s;
}

// The dome mesh of a sprite: a radial grid over its outline (an ellipse of the sprite's proportions whose area is
// its pixel count), each vertex at its texel position with the filtered height there.
struct Dome {
    GLuint vao = 0, vbo = 0, ibo = 0;
    int count = 0;
    void create(const Sprite& s, GLuint instances) {
        const int rings = (std::max(s.w, s.rows) + 1) / 2, segs = 4 * rings;
        const double cx = s.w / 2.0, cy = s.rows / 2.0;
        const double k = std::sqrt(s.pixels / (kPi * s.w * s.rows / 4.0));
        std::vector<float> v;
        auto add = [&](double x, double y) {
            v.push_back(float(x));
            v.push_back(float(y));
            v.push_back(s.heightAt(x, y));
        };
        add(cx, cy);
        for (int i = 1; i <= rings; i++)
            for (int j = 0; j < segs; j++) {
                const double a = 2.0 * kPi * j / segs, rho = double(i) / rings;
                add(cx + cx * k * rho * std::cos(a), cy + cy * k * rho * std::sin(a));
            }
        std::vector<uint32_t> idx;
        for (int j = 0; j < segs; j++) idx.insert(idx.end(), {0u, uint32_t(1 + j), uint32_t(1 + (j + 1) % segs)});
        for (int i = 1; i < rings; i++)
            for (int j = 0; j < segs; j++) {
                const uint32_t a = uint32_t(1 + (i - 1) * segs + j), b = uint32_t(1 + (i - 1) * segs + (j + 1) % segs);
                const uint32_t c = a + uint32_t(segs), d = b + uint32_t(segs);
                idx.insert(idx.end(), {a, c, b, b, c, d});
            }
        count = int(idx.size());
        gl::GenVertexArrays(1, &vao);
        gl::BindVertexArray(vao);
        gl::GenBuffers(1, &vbo);
        gl::BindBuffer(GL_ARRAY_BUFFER, vbo);
        gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
        gl::VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
        gl::EnableVertexAttribArray(0);
        gl::BindBuffer(GL_ARRAY_BUFFER, instances);
        gl::VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
        gl::VertexAttribDivisor(1, 1);
        gl::EnableVertexAttribArray(1);
        gl::GenBuffers(1, &ibo);
        gl::BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
        gl::BufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(idx.size() * 4), idx.data(), GL_STATIC_DRAW);
        gl::BindVertexArray(0);
    }
    void destroy() {
        if (ibo) gl::DeleteBuffers(1, &ibo);
        if (vbo) gl::DeleteBuffers(1, &vbo);
        if (vao) gl::DeleteVertexArrays(1, &vao);
        vao = vbo = ibo = 0;
    }
};

// The multisampled colour and depth the balls are drawn into, and their resolve.
struct BallTarget {
    GLuint fbo = 0, colour = 0, depth = 0;
    int w = 0, h = 0;
    Target resolved;
    void ensure(int tw, int th) {
        if (fbo && tw == w && th == h) return;
        destroy();
        w = tw;
        h = th;
        GLint maxS = 1;
        gl::GetIntegerv(GL_MAX_SAMPLES, &maxS);
        const GLsizei ns = std::clamp(GLsizei(maxS), 1, 4);
        gl::GenRenderbuffers(1, &colour);
        gl::BindRenderbuffer(GL_RENDERBUFFER, colour);
        gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, ns, GL_RGBA8, w, h);
        gl::GenRenderbuffers(1, &depth);
        gl::BindRenderbuffer(GL_RENDERBUFFER, depth);
        gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, ns, GL_DEPTH24_STENCIL8, w, h);
        gl::GenFramebuffers(1, &fbo);
        gl::BindFramebuffer(GL_FRAMEBUFFER, fbo);
        gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour);
        gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
        if (gl::CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("bobs: the multisampled target is incomplete");
        resolved.create(w, h, false, GL_RGBA8);   // the resolve blit needs the same format
    }
    void destroy() {
        if (fbo) gl::DeleteFramebuffers(1, &fbo);
        if (colour) gl::DeleteRenderbuffers(1, &colour);
        if (depth) gl::DeleteRenderbuffers(1, &depth);
        fbo = colour = depth = 0;
        resolved.destroy();
    }
};

// The balls of one point list grouped by sprite (drawn one sprite kind at a time).
struct Groups {
    std::vector<int> order;                      // point indices, sprite by sprite
    std::vector<std::array<int, 3>> runs;        // sprite, first, count (in `order`)
};

Groups groupBySprite(const Points& pts) {
    Groups g;
    for (int s = 0; s < kSprites; s++) {
        const int first = int(g.order.size());
        for (size_t i = 0; i < pts.sprite.size(); i++)
            if (pts.sprite[i] == s) g.order.push_back(int(i));
        if (int(g.order.size()) > first) g.runs.push_back({s, first, int(g.order.size()) - first});
    }
    if (g.order.size() != pts.sprite.size()) throw std::runtime_error("bobs: a point with an unknown sprite");
    return g;
}

// What the frame drawn at a counter shows (notes 4.4).
struct View {
    std::vector<P3> pts;          // the (morphed) points
    const Groups* groups = nullptr;
    double a1 = 0, a2 = 0, a3 = 0;   // 1/4096 turns
    double D = 0, cy = 0;            // cy: the object's buffer row
    bool balls = true;
};

std::vector<P3> lerp(const Points& a, const Points& b, double f) {
    std::vector<P3> out(a.p.size());
    for (size_t i = 0; i < a.p.size(); i++)
        for (int k = 0; k < 3; k++) out[i][size_t(k)] = a.p[i][size_t(k)] + f * (b.p[i][size_t(k)] - a.p[i][size_t(k)]);
    return out;
}

// The slide (phases 1 and 2): m steps of amp (256 .. 0) and phase (+4 each) from counter 64 on; the offset of the
// object's row is (amp * COS[phase]) >> 15 of the 32768 cos table: amp cos(phase).
double slide(double c) {
    const double m = std::clamp(c - kAmpFrom, 0.0, kAmp);
    return (kAmp - m) * std::cos(2.0 * kPi * kAmpPhaseStep * m / kTurn);
}

class Bobs : public Scene {
public:
    ~Bobs() override {
        for (Dome& d : domes_) d.destroy();
        if (instances_) gl::DeleteBuffers(1, &instances_);
        target_.destroy();
        pal_.destroy();
        rip_.destroy();
        atlas_.destroy();
    }

    void init(Ctx& c) override {
        const ContrastExe& x = *c.exe;
        boiteName_ = x.cstr(kBoiteGif);
        const contrast::Indexed& boite = c.pictures->indexed(boiteName_);
        contrast::Pal8 pal = boite.pal;
        for (uint8_t& v : pal) v = uint8_t((int(kFadeLast) * (v << 2)) >> 8);   // the fade table's last step (0x10f64)
        pal[0] = pal[1] = pal[2] = 0;   // every frame sets DAC entry 0 to black (0x10f30)
        pal_ = contrast::uploadPalette(contrast::toColours(pal));
        c.pictures->indices(boiteName_);
        const contrast::Indexed rip = contrast::loadPicture(x, x.cstr(kRipGif));
        std::vector<float> levels(rip.px.begin(), rip.px.end());
        rip_.createRaw(rip.w, rip.h, GL_R32F, GL_RED, GL_FLOAT, levels.data(), true, false, false);

        debut_ = load3dm(x, kDebut);
        debut2_ = load3dm(x, kDebut2);
        fleur_ = load3dm(x, kFleur);
        fleur2_ = load3dm(x, kFleur2);
        fleur3_ = load3dm(x, kFleur3);
        final_ = load3dm(x, kFinal3dm);
        if (debut2_.p.size() < debut_.p.size() || fleur2_.p.size() < fleur_.p.size() ||
            fleur3_.p.size() < fleur2_.p.size())
            throw std::runtime_error("bobs: a morph target has fewer points");
        a3Start_ = x.s16(kAngles + 4);
        groupsDebut_ = groupBySprite(debut_);
        groupsFleur_ = groupBySprite(fleur_);
        groupsFleur2_ = groupBySprite(fleur2_);
        groupsFinal_ = groupBySprite(final_);

        const std::span<const uint8_t> bobz = x.file(x.cstr(kBobzBin));
        if (bobz.size() < size_t(kSprites * kSpriteBytes)) throw std::runtime_error("bobs: bobz.bin too short");
        const size_t most = std::max({debut_.p.size(), fleur_.p.size(), final_.p.size()});
        gl::GenBuffers(1, &instances_);
        gl::BindBuffer(GL_ARRAY_BUFFER, instances_);
        gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(most * 3 * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);
        std::vector<uint8_t> atlas(size_t(kTile * kTile * kSprites), 0);
        for (int s = 0; s < kSprites; s++) {
            sprites_[size_t(s)] = parseSprite(bobz.subspan(size_t(s * kSpriteBytes), size_t(kSpriteBytes)));
            const Sprite& sp = sprites_[size_t(s)];
            if (sp.pixels == 0) continue;
            for (int y = 0; y < sp.rows; y++)
                for (int xx = 0; xx < sp.w; xx++)
                    atlas[size_t((s * kTile + y) * kTile + xx)] = sp.colour[size_t(y * sp.w + xx)];
            domes_[size_t(s)].create(sp, instances_);
        }
        for (const Points* p : {&debut_, &fleur_, &fleur2_, &final_})
            for (int s : p->sprite)
                if (sprites_[size_t(s)].pixels == 0) throw std::runtime_error("bobs: a point uses an empty sprite");
        atlas_ = contrast::uploadIndices(atlas, kTile, kTile * kSprites);
        const PictureStore::Upscale* up = c.pictures->upscale(PictureStore::artName(x.cstr(kBobzBin)));
        if (up && !up->isLevel() && up->w == 4 * kTile && up->h == 4 * kTile * kSprites) {
            atlasUp_ = c.pictures->upscaleTex(PictureStore::artName(x.cstr(kBobzBin)), false);
            atlasUp_->bind(0);
            gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 2);   // mipmaps within the 128 x 128 tiles
        }
        ripUp_ = c.pictures->upscaleTex(PictureStore::artName(x.cstr(kRipGif)), false);

        const std::string head = std::string(contrast::kIndexedGLSL) + kHelpersGLSL;
        if (!ballShader_.build(kBallVS, std::string(contrast::kIndexedGLSL) + kBallFS, "bobs balls") ||
            !screenShader_.build(kFullscreenVS, head + kScreenFS, "bobs screen"))
            throw std::runtime_error("bobs: shader build failed");
    }

    void render(Ctx& c, double r) override {
        const double t = r - c.seg->first;   // phase 1's counter - 1
        if (t < 0) return;                   // the routine loads: the DAC is black
        if (t < kStart2) phase1(c, t + 1);
        else if (t < kStart3) phase2(c, t - kStart2 + 1);
        else phase3(c, t - kStart3 + 1);
    }

private:
    // The screen at the record counter `cnt`: the frame drawn at c = cnt - 1, the palette set at cnt.
    void phase1(Ctx& c, double cnt) {
        const double cd = cnt - 1;
        View v;
        const double f = cd <= kMorph1From ? 0.0
                                           : std::min((cd - kMorph1From) / (kMorph1Rate * kMorph1Steps),
                                                      (kMorph1Steps - 1) / kMorph1Steps);
        v.pts = lerp(debut_, debut2_, f);
        v.groups = &groupsDebut_;
        v.a3 = a3Start_ + kPhase1Turn * (cd - 1);
        v.D = kD1;
        v.cy = kCy1 - slide(cd);
        v.balls = cnt >= 2;
        drawScreen(c, v, 1, cd - kDissolve1, -1e9, std::clamp(cnt, 0.0, kFadeLast) / kFadeLast);
    }

    void phase2(Ctx& c, double cnt) {
        const double cd = cnt - 1;
        View v;
        if (cd < kMorph3From) {
            v.pts = lerp(fleur_, fleur2_, std::clamp((cd - kMorph2From) / kMorph23Steps, 0.0,
                                                     (kMorph23Steps - 1) / kMorph23Steps));
            v.groups = &groupsFleur_;
        } else {
            v.pts = lerp(fleur2_, fleur3_, std::min((cd - kMorph3From) / kMorph23Steps,
                                                    (kMorph23Steps - 1) / kMorph23Steps));
            v.groups = &groupsFleur2_;
        }
        v.a1 = kPhase2Tilt * (cd - 1);
        v.a3 = kPhase2A3;
        v.D = kD2;
        v.cy = kCy2 + slide(cd);
        v.balls = cnt >= 2;
        drawScreen(c, v, 1, -1e9, cd - kDissolve2, 1.0);   // the DAC keeps phase 1's fades[63]
    }

    void phase3(Ctx& c, double cnt) {
        const double cd = cnt - 1;
        View v;
        v.pts = final_.p;
        v.groups = &groupsFinal_;
        v.a1 = kPhase3A1 * (cd - 1);
        v.a2 = kPhase3A2 * (cd - 1);
        v.a3 = kPhase3A3 * (cd - 1);
        v.D = kD3;
        v.cy = kCy3;
        v.balls = cnt >= 2;
        const double step = std::clamp(std::min(cnt, kFadeOut + kFadeLast - cnt), 0.0, kFadeLast);
        drawScreen(c, v, 0, -1e9, -1e9, step / kFadeLast);
    }

    // 0x197c2 in float: M = Rz(a3) Rx(a1) Ry(a2); per point X' = M p, sx = cx + 512 X' / (2 Z' - D) (and sy with
    // cy), depth Z' / 2. Writes (sx, sy, Z / 2) in VGA coordinates, sprite by sprite.
    void project(const View& v, std::vector<float>& out) const {
        const double w = 2.0 * kPi / kTurn;
        const double c1 = std::cos(w * v.a1), s1 = std::sin(w * v.a1), c2 = std::cos(w * v.a2), s2 = std::sin(w * v.a2);
        const double c3 = std::cos(w * v.a3), s3 = std::sin(w * v.a3);
        const double m[9] = {c2 * c3 - s1 * s2 * s3, -c1 * s3, s2 * c3 + s1 * c2 * s3,
                             c2 * s3 + s1 * s2 * c3, c1 * c3,  s2 * s3 - s1 * c2 * c3,
                             -c1 * s2,               s1,       c1 * c2};
        out.clear();
        for (int i : v.groups->order) {
            const P3& p = v.pts[size_t(i)];
            const double X = m[0] * p[0] + m[1] * p[1] + m[2] * p[2];
            const double Y = m[3] * p[0] + m[4] * p[1] + m[5] * p[2];
            const double Z = m[6] * p[0] + m[7] * p[1] + m[8] * p[2];
            const double q = 2.0 * Z - v.D;
            out.push_back(float(kCx - kMargin + kProj * X / q));
            out.push_back(float(v.cy - kMargin + kProj * Y / q));
            out.push_back(float(Z / 2.0));
        }
    }

    void drawBalls(Ctx& c, const View& v) {
        target_.ensure(c.out->w, c.out->h);
        gl::BindFramebuffer(GL_FRAMEBUFFER, target_.fbo);
        gl::Viewport(0, 0, target_.w, target_.h);
        gl::ClearColor(0, 0, 0, 0);
        gl::ClearDepth(1.0);
        gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        if (v.balls) {
            project(v, inst_);
            gl::BindBuffer(GL_ARRAY_BUFFER, instances_);
            gl::BufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(inst_.size() * sizeof(float)), inst_.data());
            setBlend(Blend::None);
            gl::Enable(GL_DEPTH_TEST);
            gl::DepthFunc(GL_LESS);
            gl::DepthMask(GL_TRUE);
            ballShader_.use();
            atlas_.bind(0);
            ballShader_.set("atlas", 0);
            pal_.bind(1);
            ballShader_.set("pal", 1);
            ballShader_.set("depthScale", 1.0f / 128.0f);   // depths stay within -86 .. 101
            ballShader_.set("useUp", atlasUp_ ? 1 : 0);
            ballShader_.set("upGain", float(kFadeLast / kFadeSteps));
            if (atlasUp_) atlasUp_->bind(2);
            ballShader_.set("up", 2);
            for (const auto& [s, first, count] : v.groups->runs) {
                const Sprite& sp = sprites_[size_t(s)];
                const Dome& d = domes_[size_t(s)];
                ballShader_.set("tile", 0.0f, float(s * kTile), float(sp.w), float(sp.rows));
                ballShader_.set("hot", float(sp.hot));
                gl::BindVertexArray(d.vao);
                gl::BindBuffer(GL_ARRAY_BUFFER, instances_);
                gl::VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 12,
                                        reinterpret_cast<const void*>(size_t(first) * 3 * sizeof(float)));
                gl::DrawElementsInstanced(GL_TRIANGLES, d.count, GL_UNSIGNED_INT, nullptr, count);
            }
            gl::BindVertexArray(0);
            gl::Disable(GL_DEPTH_TEST);
        }
        gl::BindFramebuffer(GL_READ_FRAMEBUFFER, target_.fbo);
        gl::BindFramebuffer(GL_DRAW_FRAMEBUFFER, target_.resolved.fbo);
        gl::BlitFramebuffer(0, 0, target_.w, target_.h, 0, 0, target_.w, target_.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        c.out->bind();
    }

    // bgMode 0: black, 1: boite21.gif; hideK, blackK: the dissolves' levels; fade: the scale of the held palette.
    void drawScreen(Ctx& c, const View& v, int bgMode, double hideK, double blackK, double fade) {
        drawBalls(c, v);
        const Texture* art = bgMode ? c.pictures->redraw(boiteName_) : nullptr;
        setBlend(Blend::None);
        screenShader_.use();
        screenShader_.set("bgMode", art ? 2 : bgMode);
        screenShader_.set("hideK", float(hideK));
        screenShader_.set("blackK", float(blackK));
        screenShader_.set("fade", float(fade));
        screenShader_.set("artGain", float(kFadeLast / kFadeSteps));
        target_.resolved.bindTex(0);
        screenShader_.set("balls", 0);
        c.pictures->indices(boiteName_).bind(1);
        screenShader_.set("bg", 1);
        pal_.bind(2);
        screenShader_.set("pal", 2);
        gl::ActiveTexture(GL_TEXTURE3);
        gl::BindTexture(GL_TEXTURE_2D, art ? art->id : 0);
        screenShader_.set("art", 3);
        (ripUp_ ? *ripUp_ : rip_).bind(4);
        screenShader_.set("rip", 4);
        drawFullscreen();
    }

    std::string boiteName_;
    Points debut_, debut2_, fleur_, fleur2_, fleur3_, final_;
    Groups groupsDebut_, groupsFleur_, groupsFleur2_, groupsFinal_;
    double a3Start_ = 0;
    std::array<Sprite, kSprites> sprites_{};
    std::array<Dome, kSprites> domes_{};
    GLuint instances_ = 0;
    std::vector<float> inst_;
    BallTarget target_;
    Texture pal_, rip_, atlas_;
    const Texture* atlasUp_ = nullptr;   // the sprites' upscale (nullptr: none, or --original-art)
    const Texture* ripUp_ = nullptr;     // rip3.gif's upscale
    Shader ballShader_, screenShader_;
};

}  // namespace

REGISTER_SCENE(Bobs, "bobs");
