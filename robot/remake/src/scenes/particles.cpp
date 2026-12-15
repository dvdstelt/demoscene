// The first part (0x5b4bc, set-up 0x5b359; robot/re/notes-particles.md): 5600 particles of a chaos game of four affine
// maps whose coefficients move on sines, blended with points sampled inside the Orange logo and rotated, drawn as soft
// white dots with motion trails over a blurred, magnified crop of the logo ("r" and the "A"); the captions "You am I"
// and "See the Robot inside" in the bottom rows. Ports the set-up's target points (0x5b36b..0x5b420) and background
// (0x5b426..0x5b4bb), the main loop 0x5b526..0x5ba27 (palette 0x5b570, projection 0x5b68e / 0x5b8b5, chaos game
// 0x5b6c2..0x5b8af, the dot 0x5b941, trails and caption 0x5b977..0x5b9e4) and the retrace callback 0x5ba32.
//
// Time: n = c.callbacks(r), the callbacks done before the frame record r shows. The callback's fade F, caption
// brightness f and caption pointer are stepped per callback from the music positions (TickStepper) and blended by the
// fraction. The chaos game is the original's: every whole frame m restarts the generator [0x40008] from 0 and runs the
// 5600 steps in int32 with the original's wrapping multiplies, adds and arithmetic shifts, from the coefficients of m
// callbacks (sine table 0x39e92 read as 0x5b1dc does). Only the projection to the screen is evaluated in floats (blend,
// rotation, 3/4 squash, with the continuous sine), where its int32 arithmetic does not wrap; where it wraps (the
// stretches in which the chain diverges) the dot sits where the original's wrapped integers put it. Between whole
// frames a particle moves linearly; one that jumps (more than 6 pixels, or a wrapped projection) cross-fades instead.
//
// Trails: the original keeps T = (3 T + F) >> 2 per drawn frame, F = the background with the frame's dots ORed in. The
// remake evaluates the same filter in floats without its feedback state: T = sum over the last 20 frames j of
// 1/4 (3/4)^j max(background, dots of frame j) plus the background with the remaining weight (the frames before the
// first count as black, as the cleared buffer). Each trail frame is drawn at r - j with interpolated positions, so the
// trail is a pure function of r. Within a frame the dots combine as the maximum (the OR of the nested masks 0x07, 0x1f
// and 0x3f is the maximum), across frames they add with the filter's weights: the frames are drawn with max blending
// into the four channels of a few scratch targets, and one pass sums them over the background and looks the result up
// in the palette ramp 0x5ac70 with interpolation between entries.
//
// Kept: the chaos game with its map sequence, overflow and stray dots, the target points (the set-up's rejection
// sampling with its generator, duplicates included), the morph and rotation, the dot's size, the trail filter's
// weights, the fade in over 512 callbacks and the fade out to 188/1024, the captions' layout and fades. Dropped: the
// truncations of the projection (the dot centre is the continuous position plus the original's average offset), the
// 4x4 stamp (an anti-aliased round dot with the stamp's level areas: white core, lavender ring, dark fringe), the OR of
// a corner with the background (bg | 7: the maximum instead), the whole-dot clip at x 316 / y 196 (clipped at the
// screen edge), the trail's integer feedback (it never passes 60 and keeps unswept background 3 levels darker for the
// first 20 s), the background's integer blur (three in-place cross blurs on a 6-pixel lattice, 1.2 levels darker on
// average: a Gaussian of the same variance, wrapping across the left and right edge as the original's rows do, of the
// logo picture: the redraw by default, the original's pixels with --original-art), and the 1/64 darkening of the text
// at f = -1.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "demo.h"
#include "exe.h"
#include "robot/core.h"
#include "robot/text.h"

namespace {

// the set-up 0x5b359
constexpr uint32_t kLogo = 0x4b24a;          // 320x200 bytes, 0 or 255
constexpr uint32_t kSeed = 0x40008;          // the generator's state the set-up starts from (0 in the file)
constexpr int kParticles = 0x15e0;           // 5600 target points, 5600 particles
constexpr int kCropX = 70, kCropY = 70, kCropW = 80, kCropH = 50;   // the background's source 0x50a10, 4x magnified
// the part 0x5b4bc and its callback 0x5ba32
constexpr uint32_t kPhases = 0x3fec8, kSpeeds = 0x3ff28;   // the 24 coefficients' phases and steps per callback
constexpr uint32_t kMorph = 0x3fea0, kAngle = 0x3febc, kWeight = 0x3fec0;
constexpr uint32_t kRamp = 0x5ac70;          // the 64-colour ramp; 0..62 are used (63's blue is the blends')
constexpr int kRampN = 63;
constexpr uint32_t kCaption1 = 0x4b22b, kCaption2 = 0x4b234;   // "You am I", "See the Robot inside"
constexpr int kAhead = 0xfe;                 // the part's start steps the phases 254 callbacks ahead
constexpr float kTextRow = 180;              // the printer's line buffer is ORed into rows 180..199

// the remake's own parameters
constexpr int kTrail = 20;                   // trail frames drawn (the rest of the filter's weight, (3/4)^20, is background)
constexpr int kTargets = (kTrail + 3) / 4;   // scratch targets, four frames each
constexpr int kDotBufferMaxW = 1280;         // the newest four trail frames at most 4 pixels per VGA pixel wide,
constexpr int kOldBufferMinW = 640;          // the older ones at half that, at least 2 (they are faint and smooth)
constexpr float kDotRadius = 2.52f;          // VGA pixels: where the dot's profile ends
constexpr int kInstFloats = 8;              // per dot: three centres, weight, channel
constexpr double kJump = 6.0;                // VGA pixels a particle may move between frames and still glide
constexpr int kBgW = 640, kBgH = 400;        // the background's samples (it is blurred with sigma 10.4 px)

inline int32_t w32(int64_t v) { return int32_t(uint32_t(uint64_t(v))); }
inline bool fits(int64_t v) { return v >= INT32_MIN && v <= INT32_MAX; }

struct Callback {
    int F = 0;                  // [0x3fea4]: the fade 0..1024
    int f = 0;                  // [0x3fec4]: the caption's brightness 0..256
    uint32_t text = kCaption1;  // [0xae8]: the caption
};

// 0x5ba32 for the order copy [0x3d986] (1 in order 0: the part sets it, the player writes each new order into it).
Callback stepCallback(Callback s, int order) {
    const int o = std::max(order, 1);
    if (o < 0x12 && s.F < 0x400) s.F += 2;
    if (o >= 0x12 && s.F > 0) s.F -= 4;
    if (0x0b <= o && o < 0x0d && s.f < 0x100) s.f += 1;
    if (0x0d <= o && o < 0x0f && s.f > 0) s.f -= 2;
    if (o == 0x0f) s.text = kCaption2;
    if (0x0f <= o && o < 0x11 && s.f < 0x100) s.f += 1;
    if (o >= 0x11 && s.f > 0) s.f -= 2;
    return s;
}

// A particle's dot centre in VGA coordinates after a whole frame.
struct Dot {
    float x = 0, y = 0;
    bool on = false;      // near enough to the screen to be drawn
    bool exact = false;   // the projection did not wrap: a continuous position
};

// A trail frame's dot is the average of the dot at three times a third of a frame apart (the frame's time and a third
// before and after it): the motion during the frame, so that the copies of a moving dot in the trail join up as the
// original's stamps on whole pixels do instead of showing as separate rings.
const char* kDotVS = R"(
layout(location = 0) in vec4 inA;   // the centres (VGA) at the frame's time - 1/3 and at its time
layout(location = 1) in vec4 inB;   // the centre at its time + 1/3, weight, channel
uniform float vgah;
uniform float radius;
out vec2 p;
flat out vec2 c0, c1, c2;
flat out vec4 sel;
void main() {
    c0 = inA.xy;
    c1 = inA.zw;
    c2 = inB.xy;
    vec2 lo = min(min(c0, c1), c2) - radius, hi = max(max(c0, c1), c2) + radius;
    p = mix(lo, hi, vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)));
    gl_Position = vec4(p.x / 160.0 - 1.0, 1.0 - 2.0 * p.y / vgah, 0.0, 1.0);
    int ch = int(inB.w + 0.5);
    sel = vec4(ch == 0 ? 1.0 : 0.0, ch == 1 ? 1.0 : 0.0, ch == 2 ? 1.0 : 0.0, ch == 3 ? 1.0 : 0.0) * inB.z;
}
)";

// The dot (0x5b941: a 4x4 stamp of 63 in its 2x2 core, 31 on its edges, 7 in its corners): a round dot whose levels
// cover the stamp's areas (63 out to radius 1.13 = 4 px^2, 31 to 2 = 12.6 px^2, 7 to 2.26 = 16 px^2), each step
// smoothed over half a pixel.
const char* kDotFS = R"(
in vec2 p;
flat in vec2 c0, c1, c2;
flat in vec4 sel;
out vec4 o;
float dotAt(vec2 c) {
    float r2 = 2.0 * length(p - c);   // each step a linear ramp over r0 -+ 1/4
    return 32.0 * clamp(2.76 - r2, 0.0, 1.0) + 24.0 * clamp(4.5 - r2, 0.0, 1.0) + 7.0 * clamp(5.02 - r2, 0.0, 1.0);
}
void main() {
    // (a particle that does not move: one evaluation)
    o = sel * (c0 == c2 ? dotAt(c1) : (dotAt(c0) + dotAt(c1) + dotAt(c2)) / 3.0);
}
)";

class ParticlesScene : public Scene {
public:
    void init(Ctx& c) override {
        const RobotExe& x = *c.exe;
        sine_ = &c.shared<robot::Sine>();
        font_ = &c.shared<robot::Font>();
        for (int i = 0; i < 24; i++) {
            phase0_[size_t(i)] = x.u32(kPhases + 4u * uint32_t(i));
            speed_[size_t(i)] = x.u32(kSpeeds + 4u * uint32_t(i));
        }
        morph0_ = x.u16(kMorph);
        angle0_ = x.u32(kAngle);
        weight_ = x.s32(kWeight);
        captions_[0] = font_->printerString(kCaption1);
        captions_[1] = font_->printerString(kCaption2);
        samplePoints(x);
        mapSequence();
        buildBackground(c);

        std::array<Vec3, 256> ramp = robot::palette(x, kRamp, kRampN);
        std::vector<float> rgba(size_t(kRampN) * 4);
        for (int i = 0; i < kRampN; i++) {
            rgba[size_t(i) * 4 + 0] = ramp[size_t(i)].x;
            rgba[size_t(i) * 4 + 1] = ramp[size_t(i)].y;
            rgba[size_t(i) * 4 + 2] = ramp[size_t(i)].z;
            rgba[size_t(i) * 4 + 3] = 1.0f;
        }
        rampTex_.createRaw(kRampN, 1, GL_RGBA32F, GL_RGBA, GL_FLOAT, rgba.data(), true);

        dotShader_.build(kDotVS, kDotFS, "particles dot");
        trailShader_.build(kFullscreenVS, trailSource(), "particles trail");
        rampShader_.build(kFullscreenVS, rampSource(), "particles ramp");
        gl::GenVertexArrays(1, &vao_);
        gl::GenBuffers(1, &vbo_);
        gl::BindVertexArray(vao_);
        gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
        for (GLuint a = 0; a < 2; a++) {
            gl::EnableVertexAttribArray(a);
            gl::VertexAttribDivisor(a, 1);
        }
        gl::BindVertexArray(0);
    }

    void render(Ctx& c, double r) override {
        const double n = std::max(0.0, c.callbacks(r));
        const Steps st = stepsOf(n);
        const Callback a = callbackState(c, st.n), b = callbackState(c, st.n + 1);
        const double fade = (a.F + (b.F - a.F) * st.frac) / 1024.0;
        const double caption = (a.f + (b.f - a.f) * st.frac) / 256.0;

        buildInstances(n);
        drawDots(c);
        // the trail filter over the background, at the resolution of the dots
        const Target& d0 = *targets_[0];
        TargetPool::Lease trail = c.tempSized(d0.w, d0.h, false, GL_R16F);
        trail->bind();
        setBlend(Blend::None);
        trailShader_.use();
        bg_.bindTex(0);
        trailShader_.set("bg", 0);
        for (int t = 0; t < kTargets; t++) {
            targets_[size_t(t)]->bindTex(1 + t);
            const std::string k = std::to_string(t);
            trailShader_.set(("d" + k).c_str(), 1 + t);
            const float* w = &frameWeight_[size_t(4 * t)];
            trailShader_.set(("w" + k).c_str(), w[0], w[1], w[2], w[3]);
        }
        trailShader_.set("tail", float(std::max(0.0, std::pow(0.75, kTrail) - std::pow(0.75, n))));
        drawFullscreen();
        for (auto& t : targets_) t.release();
        // through the ramp, times the fade
        c.out->bind();
        rampShader_.use();
        trail->bindTex(0);
        rampTex_.bind(1);
        rampShader_.set("trail", 0);
        rampShader_.set("ramp", 1);
        rampShader_.set("fade", float(fade));
        drawFullscreen();
        trail.release();

        // the caption: the printer's line, white over the frame with opacity level / 3 * 63 / 64 * f / 256, then the
        // whole palette times the fade
        if (caption > 0.0)
            font_->draw(c, captions_[a.text == kCaption2 ? 1 : 0], kTextRow, float(63.0 / 64.0 * caption),
                        Vec3(1, 1, 1) * float(fade));
    }

private:
    // 0x5b36b..0x5b420: 5600 random logo pixels by rejection sampling (two generator steps per try), centred on
    // (160, 100) and scaled by 194/128; integers, duplicates possible.
    void samplePoints(const RobotExe& x) {
        uint32_t g = x.u32(kSeed);
        pts_.clear();
        while (int(pts_.size()) < kParticles) {
            g = robot::stepRor13(g);
            int row = int(g & 0xffff) / 0x148;
            g = robot::stepRor13(g);
            int col = int(g & 0xffff) / 0xcd;
            if (x.u8(kLogo + uint32_t(row * 320 + col)) != 0)
                pts_.push_back({((col - 0xa0) * 0xc2) >> 7, ((row - 0x64) * 0xc2) >> 7});
        }
    }

    // The generator [0x40008] restarts from 0 every frame (0x5b6e0), so particle i always uses the same map: the low
    // byte u of the state picks map 0 (u < 0x1a), 1 (< 0xdc), 2 (< 0xf6) or 3.
    void mapSequence() {
        uint32_t g = 0;
        for (int i = 0; i < kParticles; i++) {
            g = robot::stepRor13(g);
            uint32_t u = g & 0xff;
            seq_[size_t(i)] = uint8_t(u < 0x1a ? 0 : u < 0xdc ? 1 : u < 0xf6 ? 2 : 3);
        }
    }

    // 0x5b426..0x5b4bb: the 80x50 crop at (70, 70) of the logo, each byte >> 3 (255 -> 31), as 4x4 blocks; three
    // in-place cross blurs (taps +-6 pixels and +-6 rows: sigma 6 per pass, 6 sqrt 3 after three); times 170/256. Here:
    // the crop of the logo picture (the redraw, or the original's blocks with --original-art) at 31 for white, blurred
    // with the Gaussian of that variance, in index units of the ramp; zero above and below the screen, and wrapping
    // from the right edge to the left as the blur's taps run on along the rows of the 320-byte buffer.
    void buildBackground(Ctx& c) {
        const Picture& logo = c.picture("logo");
        Shader crop, blur;
        crop.build(kFullscreenVS, R"(
in vec2 uv;
out vec4 o;
uniform sampler2D tex;
uniform int sharp;
uniform vec4 win;   // the crop in the picture's pixels: x, y, w, h; the picture is 320 x 200
uniform float scale;
void main() {
    vec2 q = (win.xy + vec2(uv.x, 1.0 - uv.y) * win.zw) / vec2(320.0, 200.0);
    o = vec4((sharp != 0 ? texSharp(tex, q) : texture(tex, q)).r * scale, 0.0, 0.0, 1.0);
}
)", "particles background crop");
        blur.build(kFullscreenVS, R"(
in vec2 uv;
out vec4 o;
uniform sampler2D src;
uniform ivec2 dir;      // (1, 0): along the rows, wrapping; (0, 1): across them, zero outside
uniform float sigma;    // in texels
void main() {
    ivec2 size = textureSize(src, 0), p = ivec2(gl_FragCoord.xy);
    int R = int(ceil(3.5 * sigma));
    float sum = 0.0, total = 0.0;
    for (int k = -R; k <= R; k++) {
        float w = exp(-0.5 * float(k * k) / (sigma * sigma));
        total += w;
        ivec2 q = p + k * dir;
        q.x += q.x < 0 ? size.x : (q.x >= size.x ? -size.x : 0);
        if (q.y < 0 || q.y >= size.y) continue;
        sum += w * texelFetch(src, q, 0).r;
    }
    o = vec4(sum / total, 0.0, 0.0, 1.0);
}
)", "particles background blur");
        Target a, b;
        a.create(kBgW, kBgH, false, GL_R32F);
        b.create(kBgW, kBgH, false, GL_R32F);
        bg_.create(kBgW, kBgH, false, GL_R32F);
        setBlend(Blend::None);
        a.bind();
        crop.use();
        logo.tex.bind(0);
        crop.set("tex", 0);
        crop.set("sharp", logo.redraw ? 0 : 1);
        crop.set("win", float(kCropX), float(kCropY), float(kCropW), float(kCropH));
        crop.set("scale", float((255 >> 3) * 170.0 / 256.0));
        drawFullscreen();
        const float sigma = float(6.0 * std::sqrt(3.0));   // VGA pixels, and rows
        blur.use();
        blur.set("src", 0);
        b.bind();
        a.bindTex(0);
        gl::Uniform2i(blur.loc("dir"), 1, 0);
        blur.set("sigma", sigma * kBgW / 320.0f);
        drawFullscreen();
        bg_.bind();
        b.bindTex(0);
        gl::Uniform2i(blur.loc("dir"), 0, 1);
        blur.set("sigma", sigma * kBgH / 200.0f);
        drawFullscreen();
        a.destroy();
        b.destroy();
        gl::DeleteProgram(crop.id());
        gl::DeleteProgram(blur.id());
    }

    // The callback state after k callbacks (k = 0: the part's start), stepped once per callback.
    Callback callbackState(Ctx& c, int k) {
        if (c.start != cbStart_) {
            cbStart_ = c.start;
            stepper_ = TickStepper{};
            stepper_.first = 1;
        }
        k = std::max(k, 0);
        if (k > stepper_.done)
            stepper_.advance(k, [&] { states_.assign(1, Callback{}); },
                             [&](int i) { states_.push_back(stepCallback(states_.back(), c.positionAtCallback(i) / 64)); });
        return states_[size_t(k)];
    }

    // The dots of whole frame m (m >= 1): the coefficients after m callbacks patched into the four maps (0x5b6c2), the
    // chain from (0, 0) with the generator from 0 (0x5b6e0..0x5b8af), and the projection (0x5b8b5..0x5b915).
    const std::vector<Dot>& frame(int m) {
        auto it = frames_.find(m);
        if (it != frames_.end()) return it->second;
        std::vector<Dot>& out = frames_[m];
        out.resize(size_t(kParticles));
        const robot::Sine& S = *sine_;
        std::array<int32_t, 24> k{};
        for (size_t i = 0; i < 24; i++) k[i] = S.S(phase0_[i] + speed_[i] * uint32_t(kAhead + m)) >> 7;
        // the projection's constants: the original's integers (for the wrapped case) and the continuous curve
        const uint32_t morph = uint32_t(morph0_ + 0x14 * m), angle = angle0_ + uint32_t(0x13 * m);
        const int64_t K1 = (S.S(morph) >> 7) + 0x100, K2 = (0x202 - K1) * weight_;
        const int64_t SN = S.S(angle) >> 5, CS = S.S(angle + 0x4000) >> 5;
        const double k1 = robot::sinS(double(morph0_) + 20.0 * m) / 128.0 + 256.0, k2 = (514.0 - k1) * weight_;
        const double sn = robot::sinS(double(angle0_) + 19.0 * m) / 32.0;
        const double cs = robot::sinS(double(angle0_) + 19.0 * m + 16384.0) / 32.0;
        int32_t x = 0, y = 0;
        for (size_t i = 0; i < size_t(kParticles); i++) {
            const int32_t* q = &k[6 * size_t(seq_[i])];   // a, b, c, d, e, f of the particle's map
            int32_t nx = w32(int64_t(w32(int64_t(q[0]) * x)) + w32(int64_t(q[1]) * y)) >> 8;
            int32_t ny = w32(int64_t(w32(int64_t(q[2]) * x)) + w32(int64_t(q[3]) * y)) >> 8;
            x = w32(int64_t(nx) + q[4]);
            y = w32(int64_t(ny) + q[5]);
            const int64_t px = pts_[i][0], py = pts_[i][1];
            // the original's int32 projection, noting whether any product or sum wraps
            bool wrap = false;
            auto chk = [&](int64_t v) { wrap |= !fits(v); return w32(v); };
            int32_t x0 = chk(int64_t(chk(x * K2) >> 5) + px * K1) >> 9;
            int32_t y0 = chk(int64_t(chk(y * K2) >> 6) + py * K1) >> 9;
            int32_t X = (chk(int64_t(chk(x0 * CS)) - chk(SN * y0)) >> 10) + 0xa0;
            int32_t Y = (chk(3 * int64_t(chk(int64_t(chk(y0 * CS)) + chk(SN * x0)))) >> 12) + 0x64;
            Dot& d = out[i];
            d.exact = !wrap;
            if (wrap) {
                // the 4x4 stamp's top-left corner is (X, Y): its centre (X + 2, Y + 2)
                d.x = float(X) + 2.0f;
                d.y = float(Y) + 2.0f;
            } else {
                // the same without truncation; the shifts' floors move the original's dots by half a pixel on
                // average (x0, y0 before the rotation, X and Y after it), which the centre keeps
                double fx0 = (double(x) * k2 / 32.0 + double(px) * k1) / 512.0 - 0.5;
                double fy0 = (double(y) * k2 / 64.0 + double(py) * k1) / 512.0 - 0.5;
                d.x = float((fx0 * cs - fy0 * sn) / 1024.0 + 160.0 + 1.5);
                d.y = float(3.0 * (fy0 * cs + fx0 * sn) / 4096.0 + 100.0 + 1.5);
            }
            d.on = visible(d.x, d.y);
        }
        return out;
    }

    static bool visible(float x, float y) {
        return x > -kDotRadius && x < 320.0f + kDotRadius && y > -kDotRadius && y < 200.0f + kDotRadius;
    }
    // A particle glides from one whole frame to the next unless its projection wraps or it jumps.
    static bool glides(const Dot& p, const Dot& q) {
        const float dx = q.x - p.x, dy = q.y - p.y;
        return p.exact && q.exact && dx * dx + dy * dy < float(kJump * kJump);
    }

    // One dot of a trail frame: its centres a third of a frame before, at and after the frame's time.
    void push(std::array<float, 6> c, float w, int ch) {
        if (w <= 0.0f || !(visible(c[0], c[1]) || visible(c[2], c[3]) || visible(c[4], c[5]))) return;
        // a dot that moves less than a fifth of a pixel in those two thirds of a frame: one centre (the shader
        // evaluates it once)
        const float dx = c[4] - c[0], dy = c[5] - c[1];
        if (dx * dx + dy * dy < 0.04f) c = {c[2], c[3], c[2], c[3], c[2], c[3]};
        float* q = &inst_[used_];
        for (size_t i = 0; i < 6; i++) q[i] = c[i];
        q[6] = w;
        q[7] = float(ch);
        used_ += kInstFloats;
    }
    void push(const Dot& d, float w, int ch) {
        if (d.on) push({d.x, d.y, d.x, d.y, d.x, d.y}, w, ch);
    }

    // The instances of the trail frames j = 0..kTrail-1, frame j at time n - j, grouped by scratch target.
    void buildInstances(double n) {
        // (at most two dots per particle and trail frame)
        inst_.resize(size_t(2 * kTrail * kParticles * kInstFloats));
        used_ = 0;
        const int newest = int(std::floor(n)) + 1;
        for (auto it = frames_.begin(); it != frames_.end();)
            it = (it->first < newest - kTrail - 1 || it->first > newest + 2) ? frames_.erase(it) : std::next(it);
        for (int t = 0; t < kTargets; t++) {
            first_[size_t(t)] = int(used_ / kInstFloats);
            for (int ch = 0; ch < 4; ch++) {
                const int j = 4 * t + ch;
                const double tj = n - j;
                frameWeight_[size_t(j)] = 0.0f;
                if (j >= kTrail || tj <= 0.0) continue;
                // the filter's weight 1/4 (3/4)^j; a frame before the first is the cleared buffer (black)
                frameWeight_[size_t(j)] = float(0.25 * std::pow(0.75, j) * std::min(tj, 1.0));
                if (tj < 1.0) {
                    for (const Dot& d : frame(1)) push(d, 1.0f, ch);
                    continue;
                }
                // frames m - 1 .. m + 2 around the time tj = m + f
                const Steps s = stepsOf(tj);
                const std::vector<Dot>& P = frame(std::max(s.n - 1, 1));
                const std::vector<Dot>& A = frame(s.n);
                const std::vector<Dot>& B = frame(s.n + 1);
                const std::vector<Dot>& N = frame(s.n + 2);
                const bool hasP = s.n > 1;
                const float f = float(s.frac);
                const float fb = float(std::clamp((s.frac - 0.25) * 2.0, 0.0, 1.0));
                const float cross = fb * fb * (3.0f - 2.0f * fb);   // the cross-fade of a jump
                for (size_t i = 0; i < size_t(kParticles); i++) {
                    const Dot &a = A[i], &b = B[i];
                    if (!glides(a, b)) {
                        if (f == 0.0f) push(a, 1.0f, ch);
                        else {
                            push(a, 1.0f - cross, ch);
                            push(b, cross, ch);
                        }
                        continue;
                    }
                    if (!a.on && !b.on && !P[i].on && !N[i].on) continue;
                    // a third of a frame either way, into the neighbouring interval if the particle glides there
                    std::array<float, 6> c{};
                    for (int k = 0; k < 3; k++) {
                        const float g = f + float(k - 1) / 3.0f;
                        const Dot *u = &a, *v = &b;
                        float h = g;
                        if (g < 0.0f) {
                            u = &P[i];
                            v = &a;
                            h = g + 1.0f;
                            if (!hasP || !glides(*u, *v)) u = v;
                        } else if (g > 1.0f) {
                            u = &b;
                            v = &N[i];
                            h = g - 1.0f;
                            if (!glides(*u, *v)) v = u;
                        }
                        c[size_t(2 * k)] = u->x + (v->x - u->x) * h;
                        c[size_t(2 * k + 1)] = u->y + (v->y - u->y) * h;
                    }
                    push(c, 1.0f, ch);
                }
            }
            count_[size_t(t)] = int(used_ / kInstFloats) - first_[size_t(t)];
        }
    }

    // Each trail frame's dots, combined as the maximum, into one channel of a scratch target.
    void drawDots(Ctx& c) {
        const int dw = std::min(c.w, kDotBufferMaxW), dh = std::max(1, int(std::lround(double(dw) * c.h / c.w)));
        targets_.clear();
        const int hw = std::max(std::min(dw, kOldBufferMinW), dw / 2), hh = std::max(1, int(std::lround(double(hw) * c.h / c.w)));
        for (int t = 0; t < kTargets; t++) targets_.push_back(t == 0 ? c.tempSized(dw, dh, false, GL_RGBA16F) : c.tempSized(hw, hh, false, GL_RGBA16F));
        gl::BindVertexArray(vao_);
        gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
        gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(used_ * sizeof(float)), inst_.data(), GL_STREAM_DRAW);
        dotShader_.use();
        dotShader_.set("vgah", c.vgaH);
        dotShader_.set("radius", kDotRadius);
        setBlend(Blend::Max);
        for (int t = 0; t < kTargets; t++) {
            targets_[size_t(t)]->bind();
            gl::ClearColor(0, 0, 0, 0);
            gl::Clear(GL_COLOR_BUFFER_BIT);
            if (count_[size_t(t)] == 0) continue;
            const uintptr_t at = uintptr_t(first_[size_t(t)]) * kInstFloats * sizeof(float);
            gl::VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, kInstFloats * sizeof(float), reinterpret_cast<const void*>(at));
            gl::VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, kInstFloats * sizeof(float),
                                    reinterpret_cast<const void*>(at + 4 * sizeof(float)));
            gl::DrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, count_[size_t(t)]);
        }
        gl::BindVertexArray(0);
        setBlend(Blend::None);
    }

    // T = tail b + sum over the trail frames of weight max(b, dots), b the background (index units).
    static std::string trailSource() {
        std::string s = "in vec2 uv;\nout vec4 o;\nuniform sampler2D bg;\nuniform float tail;\n";
        for (int t = 0; t < kTargets; t++)
            s += "uniform sampler2D d" + std::to_string(t) + ";\nuniform vec4 w" + std::to_string(t) + ";\n";
        s += "void main() {\n    float b = texture(bg, uv).r;\n    float T = tail * b;\n";
        for (int t = 0; t < kTargets; t++)
            s += "    T += dot(w" + std::to_string(t) + ", max(vec4(b), texture(d" + std::to_string(t) + ", uv)));\n";
        s += "    o = vec4(T, 0.0, 0.0, 1.0);\n}\n";
        return s;
    }

    // The index on the ramp 0x5ac70 with interpolation between entries, times the fade.
    static std::string rampSource() {
        return "in vec2 uv;\nout vec4 o;\nuniform sampler2D trail;\nuniform sampler2D ramp;\nuniform float fade;\n"
               "void main() {\n    float T = clamp(texture(trail, uv).r, 0.0, " + std::to_string(kRampN - 1) + ".0);\n"
               "    vec3 c = texture(ramp, vec2((T + 0.5) / " + std::to_string(kRampN) + ".0, 0.5)).rgb;\n"
               "    o = vec4(c * fade, 1.0);\n}\n";
    }

    const robot::Sine* sine_ = nullptr;
    const robot::Font* font_ = nullptr;
    std::array<uint32_t, 24> phase0_{}, speed_{};
    uint32_t morph0_ = 0, angle0_ = 0;
    int32_t weight_ = 0;
    std::array<std::string, 2> captions_;
    std::vector<std::array<int32_t, 2>> pts_;
    std::array<uint8_t, kParticles> seq_{};

    TickStepper stepper_;
    double cbStart_ = -1;
    std::vector<Callback> states_;

    std::map<int, std::vector<Dot>> frames_;
    std::vector<float> inst_;
    size_t used_ = 0;
    std::array<int, kTargets> first_{}, count_{};
    std::array<float, 4 * kTargets> frameWeight_{};
    std::vector<TargetPool::Lease> targets_;

    Shader dotShader_, trailShader_, rampShader_;
    Texture rampTex_;
    Target bg_;   // the background in index units
    GLuint vao_ = 0, vbo_ = 0;
};

}  // namespace

REGISTER_SCENE(ParticlesScene, "particles");
