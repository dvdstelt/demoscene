// Part 4 of Contrast (contrast/re/notes-2d.md sections 2 and 7): A, ten soft balls added into a black screen, their
// sum an index into greets.gif's palette (blue rims, red middles, white and grey where they overlap), moving on
// Lissajous paths, with greets.gif's group names over them and the palette fading in and out; B, final.gif appearing
// in the order of the grey swirl fond7.gif; the hold while fond3.gif loads; C, the hold and final.gif vanishing to
// black in the order of the grey streaks fond3.gif. Ports the routine 0x184a0 with the ball adder 0x18b38 and the
// pixel-list routines 0x10010 (draw the pixels of one order level) and 0x10064 (clear them).
//
// Time: t = r - seg->first is the refresh since A's first iteration (A's counter 1). The sections start at the
// offsets measured in the capture (notes-2d.md 2.7), which include the loads: B's counter 1 at first + 1751 (A's
// 1,750 frames and one black frame), C's at first + 2120 (B's 256 frames and the 113 refreshes in which fond3.gif is
// loaded and sorted at 100 MIPS); the part ends at first + 2925 (the timeline). The screen at A's counter c shows the
// balls after c - 2 steps of their angles (the frame drawn in the previous iteration) through fades[c] (set before
// the copy); at B's counter b final.gif where fond7 < b - 1; at C's counter c final.gif without the pixels whose
// fond3 value is below c - 551.
//
// Evaluated exactly instead of the original's shortcuts:
//   - the 96 x 96 ball table (the field f(r) truncated to integers, 0x185a3) is f evaluated per output pixel in
//     float, with the constants read from the image; each ball adds f - 1/2 where f > 1/2 (the mean of its
//     truncation), and the float sum is looked up in the palette between two entries;
//   - the ball positions (truncated to whole pixels by >> 16) and the angles (whole 1/4096 turns, one step per
//     refresh) are continuous: centre = (160 + 56 (cos a + cos b), 100 + 26 (sin c + sin d)), angles at fractional
//     steps;
//   - the 64-step fades are continuous: from black to the table's last step (63/64 of the palette per 8-bit
//     component, floored, as 0x10f64 computes it), which A is held at, and back;
//   - the dissolves (one order level per refresh, through sorted pixel lists) are thresholds of the bilinearly
//     filtered order maps at a continuous level, with an edge one grey level (or one output pixel) wide; by default
//     the maps' 4x upscales (art/tex_fond7.png, tex_fond3.png), so the edges follow smooth contours;
//   - greets.gif and final.gif are drawn as sharp-edged texels filtered in colour (each tap through the palette),
//     greets.gif's index 0 transparent; with a redraw (art/greets.png, art/final.png) the redraw instead, under the
//     fades as a scale of its colours (greets.gif's alpha is its transparency).
// Not reproduced: the Space bar's blue colour 0 and Esc ending A early (debug aids, notes-core.md 7).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "demo.h"
#include "exe.h"

namespace {

// ------------------------------------------------------------------------------------------------ the original
// File names, as 0x184a0 passes them to the GIF loader 0x11340 (the instruction that pushes each address).
constexpr uint32_t kGreetsGif = 0x3a4bc;   // 0x1852b: the greetings and the palette of A
constexpr uint32_t kFond7Gif = 0x3a4c8;    // 0x186bc: B's order
constexpr uint32_t kFinalGif = 0x3a4d4;    // 0x186cc: the picture of B and C, with its palette
constexpr uint32_t kFond3Gif = 0x3a4e0;    // 0x18a01: C's order
// The ball paths: 10 x int32 B, A, dB, dA, D, C, dD, dC (notes-2d.md 2.3); the field's float constants 75, 3, 50,
// 47 and 47 / 3 (ballField 0x185a3 .. 0x18659, 2.2).
constexpr uint32_t kBallTable = 0x3028c;
constexpr uint32_t kField75 = 0x3a4ea, kField3 = 0x3a4ee, kField50 = 0x3a4f2, kField47 = 0x3a4f6,
                   kFieldInner = 0x3a4fa;

// Code constants of 0x184a0 / 0x18b38.
constexpr int kBalls = 10;
constexpr int kBallStride = 32;          // bytes per ball in the table
constexpr double kTurn = 4096;           // angles in 1/4096 turn (& 0xfff)
// x = ((COS[A] + COS[B]) * 0x70) >> 16 with COS = 32768 cos: 56 (cos A + cos B); y likewise with 0x34 and SIN
constexpr double kAmpX = 0x70 / 2.0, kAmpY = 0x34 / 2.0;
// 0x18b38 adds the ball with its top-left at (x + 0x70, y + 0x34); the field's centre is its texel (48, 48). The
// centre pixel's middle is half a pixel further, which the mean of the floor of the position takes back.
constexpr double kCentreX = 0x70 + 48, kCentreY = 0x34 + 48;
constexpr float kGreetsX = 96;           // the greetings' column: back + y * 320 + 96, 128 pixels wide
constexpr double kFadeSteps = 64;        // 0x10f64: 64 palettes from black, step s = s / 64 of the palette ...
constexpr double kFadeLast = 63;         // ... up to step 63 (the table never reaches the palette itself)
constexpr double kFadeOut = 1680;        // A: fades[63 - (counter - 1680)] for counter 1680 .. 1743
constexpr double kStepsBehind = 2;       // the screen at counter c shows the balls after c - 2 steps
constexpr double kLastLevelB = 255;      // B draws the levels 0 .. 255; 255 is first shown by C's first copy
constexpr double kHoldC = 551;           // C: clearIndex from counter 551 on, k = counter - 551
// The sections' first iterations, refreshes after A's (measured in the capture, notes-2d.md 2.7; loads included).
constexpr double kStartB = 1751, kStartC = 2120;

// ------------------------------------------------------------------------------------------------ shaders
const char* kHelpersGLSL = R"(
// Sharp-edged texels: p in texel units (texel n covers [n, n + 1)), dp = fwidth(p); the point at which a bilinear
// read gives flat texels whose edges blend over one output pixel.
vec2 sharpTexel(vec2 p, vec2 dp) {
    vec2 s = floor(p + 0.5);
    return s + clamp((p - s) / max(dp, vec2(1e-5)), -0.5, 0.5);
}
// An indexed picture read bilinearly in colour at q (texel units): each tap through the palette, then blended.
vec3 indexedColour(usampler2D tex, sampler2D pal, vec2 q) {
    vec2 b = q - 0.5;
    vec2 i = floor(b);
    vec2 f = b - i;
    ivec2 t = ivec2(i);
    vec3 c00 = palColor(pal, idxClamp(tex, t)), c10 = palColor(pal, idxClamp(tex, t + ivec2(1, 0)));
    vec3 c01 = palColor(pal, idxClamp(tex, t + ivec2(0, 1))), c11 = palColor(pal, idxClamp(tex, t + ivec2(1, 1)));
    return mix(mix(c00, c10, f.x), mix(c01, c11, f.x), f.y);
}
// 1 where the order level v is at or below T - 1, 0 at or above T: the original's "v < T" for whole T and v, with an
// edge one grey level wide (or one output pixel, dv = fwidth(v), where the map is steeper).
float below(float v, float T, float dv) {
    float w = max(dv, 1.0);
    return clamp((T - 0.5 - v) / w + 0.5, 0.0, 1.0);
}
)";

// A: the balls through greets.gif's palette, the greetings over them, the fade.
const char* kBallsFS = R"(
in vec2 uv;
out vec4 o;
uniform vec2 balls[10];      // the centres, VGA coordinates
uniform vec4 field;          // 75, 3, 50, 47
uniform float inner;         // 47 / 3
uniform sampler2D pal;       // greets.gif's palette, index 0 black
uniform usampler2D greets;   // 128 x 200 indices, 0 transparent
uniform sampler2D greetsArt;
uniform int useArt;
uniform float greetsX;
uniform float fade;          // of the held palette
uniform float artGain;       // the redraw under the held palette

// ballField (0x185a3): 50 (1 - 3 d^2) inside r < 47 / 3, 75 (1 - d)^2 up to r = 47, d = r / 47
float ballField(float r) {
    float d = r / field.w;
    if (r < inner) return (1.0 - d * d * field.y) * field.z;
    if (r <= field.w) return (1.0 - d) * field.x * (1.0 - d);
    return 0.0;
}
vec3 ramp(float s) {
    s = clamp(s, 0.0, 254.999);
    float i = floor(s);
    return mix(palColor(pal, uint(i)), palColor(pal, uint(i) + 1u), s - i);
}
vec4 greetsTap(ivec2 t) {
    if (t.x < 0 || t.y < 0 || t.x >= 128 || t.y >= 200) return vec4(0.0);
    uint i = texelFetch(greets, t, 0).r;
    return i == 0u ? vec4(0.0) : vec4(palColor(pal, i), 1.0);
}
void main() {
    vec2 p = vec2(uv.x, 1.0 - uv.y) * vec2(320.0, 200.0);
    vec2 g = p - vec2(greetsX, 0.0);
    vec2 q = sharpTexel(g, fwidth(g));
    float s = 0.0;
    for (int i = 0; i < 10; i++) s += max(ballField(length(p - balls[i])) - 0.5, 0.0);
    vec3 col = ramp(s);
    vec4 over;
    if (useArt != 0) {
        vec2 tc = g / vec2(128.0, 200.0);
        vec4 a = texture(greetsArt, tc);
        over = all(greaterThanEqual(tc, vec2(0.0))) && all(lessThanEqual(tc, vec2(1.0))) ? vec4(a.rgb * a.a * artGain, a.a)
                                                                                          : vec4(0.0);
    } else {
        vec2 b = q - 0.5;
        vec2 i = floor(b);
        vec2 f = b - i;
        ivec2 t = ivec2(i);
        over = mix(mix(greetsTap(t), greetsTap(t + ivec2(1, 0)), f.x),
                   mix(greetsTap(t + ivec2(0, 1)), greetsTap(t + ivec2(1, 1)), f.x), f.y);
    }
    col = over.rgb + col * (1.0 - over.a);
    o = vec4(col * fade, 1.0);
}
)";

// B and C: final.gif where fond7 is below t7 and fond3 is not below t3.
const char* kPictureFS = R"(
in vec2 uv;
out vec4 o;
uniform usampler2D pic;      // final.gif
uniform sampler2D pal;       // its palette, index 0 black
uniform sampler2D art;
uniform int useArt;
uniform sampler2D fond7, fond3;   // the order levels as floats, filtered
uniform float t7, t3;
void main() {
    vec2 p = vec2(uv.x, 1.0 - uv.y) * vec2(320.0, 200.0);
    vec2 tc = p / vec2(320.0, 200.0);
    vec2 q = sharpTexel(p, fwidth(p));
    float v7 = texture(fond7, tc).r, v3 = texture(fond3, tc).r;
    float dv7 = fwidth(v7), dv3 = fwidth(v3);
    vec3 col = useArt != 0 ? texture(art, tc).rgb : indexedColour(pic, pal, q);
    float shown = below(v7, t7, dv7) * (1.0 - below(v3, t3, dv3));
    o = vec4(col * shown, 1.0);
}
)";

struct Ball {
    double B, A, dB, dA, D, C, dD, dC;   // angles in 1/4096 turn and their steps per refresh
};

// An order map (fond7, fond3) as a float texture of its levels, filtered.
Texture orderMap(const contrast::Indexed& p) {
    std::vector<float> v(p.px.begin(), p.px.end());
    Texture t;
    t.createRaw(p.w, p.h, GL_R32F, GL_RED, GL_FLOAT, v.data(), true, false, false);
    return t;
}

// The palette with index 0 black (both loops set DAC entry 0 to black in every frame, 0x10f30); `held`: the fade
// table's last step instead, (63 * (v << 2)) >> 8 per 8-bit component (0x10f64 from black, step 63), which A shows
// from counter 63 to 1680.
Texture paletteOf(const contrast::Indexed& p, bool held) {
    contrast::Pal8 pal = p.pal;
    if (held)
        for (uint8_t& v : pal) v = uint8_t((int(kFadeLast) * (v << 2)) >> 8);
    pal[0] = pal[1] = pal[2] = 0;
    return contrast::uploadPalette(contrast::toColours(pal));
}

class Metaballs : public Scene {
public:
    ~Metaballs() override {
        greetsPal_.destroy();
        finalPal_.destroy();
        fond7_.destroy();
        fond3_.destroy();
    }

    void init(Ctx& c) override {
        const ContrastExe& x = *c.exe;
        greetsName_ = x.cstr(kGreetsGif);
        finalName_ = x.cstr(kFinalGif);
        for (int i = 0; i < kBalls; i++) {
            auto v = [&](int k) { return double(x.s32(kBallTable + uint32_t(i * kBallStride + 4 * k))); };
            balls_[size_t(i)] = {v(0), v(1), v(2), v(3), v(4), v(5), v(6), v(7)};
        }
        field_ = {x.f32(kField75), x.f32(kField3), x.f32(kField50), x.f32(kField47)};
        inner_ = x.f32(kFieldInner);

        greetsPal_ = paletteOf(c.pictures->indexed(greetsName_), true);
        finalPal_ = paletteOf(c.pictures->indexed(finalName_), false);   // B and C set it as it is
        c.pictures->indices(greetsName_);
        c.pictures->indices(finalName_);
        fond7_ = orderMap(contrast::loadPicture(x, x.cstr(kFond7Gif)));
        fond3_ = orderMap(contrast::loadPicture(x, x.cstr(kFond3Gif)));
        fond7Up_ = c.pictures->upscaleTex(PictureStore::artName(x.cstr(kFond7Gif)), false);
        fond3Up_ = c.pictures->upscaleTex(PictureStore::artName(x.cstr(kFond3Gif)), false);

        const std::string head = std::string(contrast::kIndexedGLSL) + kHelpersGLSL;
        if (!ballsShader_.build(kFullscreenVS, head + kBallsFS, "metaballs A") ||
            !pictureShader_.build(kFullscreenVS, head + kPictureFS, "metaballs B/C"))
            throw std::runtime_error("metaballs: shader build failed");
    }

    void render(Ctx& c, double r) override {
        const double t = r - c.seg->first;   // A's counter - 1
        if (t < 0) return;                   // the routine loads: the screen and the DAC are black
        setBlend(Blend::None);
        if (t < kStartB) {
            drawBalls(c, t + 1);
        } else if (t < kStartC) {
            // B's counter b = t - kStartB + 1 shows the levels below b - 1; after B the last level waits for C
            drawPicture(c, std::min(t - kStartB, kLastLevelB), -1e9);
        } else {
            drawPicture(c, 1e9, t - kStartC + 1 - kHoldC);
        }
    }

private:
    // A at counter `cnt` (continuous): the balls after cnt - 2 steps, the palette fades[cnt].
    void drawBalls(Ctx& c, double cnt) {
        const double n = cnt - kStepsBehind;
        const double w = 2.0 * kPi / kTurn;
        std::array<float, 2 * kBalls> centres{};
        for (int i = 0; i < kBalls; i++) {
            const Ball& b = balls_[size_t(i)];
            centres[size_t(2 * i)] =
                float(kCentreX + kAmpX * (std::cos(w * (b.A + n * b.dA)) + std::cos(w * (b.B + n * b.dB))));
            centres[size_t(2 * i + 1)] =
                float(kCentreY + kAmpY * (std::sin(w * (b.C + n * b.dC)) + std::sin(w * (b.D + n * b.dD))));
        }
        // fades[min(cnt, 63)], then fades[63 - (cnt - 1680)] down to fades[0]: black
        const double step = std::clamp(std::min(cnt, kFadeOut + kFadeLast - cnt), 0.0, kFadeLast);
        const float fade = float(step / kFadeLast);   // of the held palette

        const Texture* art = c.pictures->redraw(greetsName_);
        ballsShader_.use();
        gl::Uniform2fv(ballsShader_.loc("balls[0]"), kBalls, centres.data());
        ballsShader_.set("field", field_[0], field_[1], field_[2], field_[3]);
        ballsShader_.set("inner", inner_);
        ballsShader_.set("greetsX", kGreetsX);
        ballsShader_.set("fade", fade);
        ballsShader_.set("artGain", float(kFadeLast / kFadeSteps));   // a redraw's colours are the full palette's
        ballsShader_.set("useArt", art ? 1 : 0);
        greetsPal_.bind(0);
        ballsShader_.set("pal", 0);
        c.pictures->indices(greetsName_).bind(1);
        ballsShader_.set("greets", 1);
        gl::ActiveTexture(GL_TEXTURE2);
        gl::BindTexture(GL_TEXTURE_2D, art ? art->id : 0);
        ballsShader_.set("greetsArt", 2);
        drawFullscreen();
    }

    // B and C: final.gif where fond7 < t7 and not where fond3 < t3 (levels, continuous).
    void drawPicture(Ctx& c, double t7, double t3) {
        const Texture* art = c.pictures->redraw(finalName_);
        pictureShader_.use();
        pictureShader_.set("t7", float(t7));
        pictureShader_.set("t3", float(t3));
        pictureShader_.set("useArt", art ? 1 : 0);
        c.pictures->indices(finalName_).bind(0);
        pictureShader_.set("pic", 0);
        finalPal_.bind(1);
        pictureShader_.set("pal", 1);
        gl::ActiveTexture(GL_TEXTURE2);
        gl::BindTexture(GL_TEXTURE_2D, art ? art->id : 0);
        pictureShader_.set("art", 2);
        (fond7Up_ ? *fond7Up_ : fond7_).bind(3);
        pictureShader_.set("fond7", 3);
        (fond3Up_ ? *fond3Up_ : fond3_).bind(4);
        pictureShader_.set("fond3", 4);
        drawFullscreen();
    }

    std::string greetsName_, finalName_;
    std::array<Ball, kBalls> balls_{};
    std::array<float, 4> field_{};
    float inner_ = 0;
    Texture greetsPal_, finalPal_, fond7_, fond3_;
    const Texture* fond7Up_ = nullptr;   // the order maps' upscales (nullptr: none, or --original-art)
    const Texture* fond3Up_ = nullptr;
    Shader ballsShader_, pictureShader_;
};

}  // namespace

REGISTER_SCENE(Metaballs, "metaballs");
