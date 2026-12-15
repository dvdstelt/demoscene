// Part 2 of Contrast (routine 0x127f0, contrast/re/notes-intro.md section 4): a bump-mapped plane in perspective at
// x 32..287, the rendered water ripples of bump2.gif turning and sliding, lit by a highlight (the light cone of
// bumpecla.gif) that two circles move around and the ripples' slopes push about; cpalcred.bin brightens each texel's
// colour by the light level. The palette fades in from black, cross-fades bump2 -> bump3 -> bump4 -> bump5 with the
// credit names OXBAB, SPIRAL, MON, CLAWZ (bottom right), and fades to black.
//
// Ports: the init 0x127f0 .. 0x12c89 (files, the fade tables of 0x10f64, the luminance table, the bump table
// 0x12b0b .. 0x12c48), the main loop 0x12c89 .. 0x12f2a (palettes, the sync checks after the draw, the names
// 0x12dbf .. 0x12e8a, the stepping), the per-frame set-up 0x12f58 and the drawer 0x13047.
//
// Evaluated exactly instead of the original's shortcuts (notes-intro.md 4.6):
//  - the plane's depth z is continuous (the original takes the integer part of 120 - k 30000 / 65536, so the scale
//    changes in bands): z = 120 - k 30000 / 65536 - 0.5 runs through the middle of the bands, and the row centre's
//    drift is the integral of 5760 / z^2 over the rows (the original's sum to within 0.2 texels);
//  - one texture sample per screen pixel (the original samples one texel per pair of pixels), without the 8-bit
//    fraction of the Y step and the 1/65536 carry;
//  - the texture is read filtered in colour: bump2's four texels around the point, each through cpalcred at the
//    pixel's light level and the palette, blended; the light level is interpolated between cpalcred's levels;
//  - the light: bumpecla.gif read filtered at the continuous coordinate (Lx + 287 - x + b0, Ly + 199 - y + b1), with
//    Lx, Ly continuous and the bump bytes b0, b1 from the filtered height field (bump2's palette luminance) with the
//    original's 4-texel differences and sine weights; no pairwise swap of the light columns, no carry of the light
//    column into the light row, and the horizontal difference wraps within its row;
//  - the motion is blended between refreshes and the fades are continuous;
//  - by default the 4x upscales add their detail (art/tex_bump2.jpg, tex_bumpecla.png; art/README.md): the height
//    field is the upscale's luminance and the light its continuous level; the colour is still computed from bump2's
//    indices through cpalcred and the palette, plus G (U - O), where U - O is the upscale minus bump2's own colours
//    with the same taps, and G the colour gain that cpalcred and the record's palette give a change of bump2's own
//    colour at the light level: the least-squares linear fit of palette[cpalcred[level][i]] to bump2's colour i over
//    the texture's texels, per level and per record.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>

#include "demo.h"
#include "exe.h"
#include "scenes/twirl_common.h"

namespace {

// The file names the init passes (string addresses in CONTRAST.EXE).
constexpr uint32_t kNameFiles[4] = {0x3a2fc, 0x3a308, 0x3a314, 0x3a31c};   // oxbab, spiral, mon, clawz.gif
constexpr uint32_t kLightName = 0x3a328;                                   // bumpecla.gif
constexpr uint32_t kBumpName = 0x3a338;                                    // bump2.gif
constexpr uint32_t kCpalName = 0x3a348;                                    // cpalcred.bin
constexpr uint32_t kPalNames[3] = {0x3a358, 0x3a364, 0x3a370};             // bump3.bin, bump4.bin, bump5.bin

// Part 2 polls the sync value after its draw: the same delay as the running order's (src/contrast/timeline.cpp,
// kPart2Poll), so the names and the palettes change at the capture's records.
constexpr double kPoll = 0.33;
constexpr int kStages = 5;          // the five 2-to-0 edges: OXBAB, SPIRAL, MON, CLAWZ, the fade out
constexpr int kFadeSteps = 63;      // the fade tables' last step (64 steps, never reaching the target)
constexpr int kFadeOut = 252;       // stage 4: 4 refreshes a step while the counter is below 253
constexpr float kNameX = 160, kNameY = 168;   // 0x12dbf: where the names go
constexpr int kLightLevels = 64;    // cpalcred.bin: 64 light levels x 256 indices

const char* kBumpFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D uHeight;   // bump2's height field: the luminance R^2 + G^2 + B^2 of its colours / 768 (repeating)
uniform sampler2D uLight;    // bumpecla.gif: light levels 0..63 (repeating)
uniform usampler2D uBump;    // bump2.gif's indices
uniform usampler2D uCpal;    // cpalcred.bin: 256 x 64, [level][index] -> index
uniform sampler2D uPal;      // the palette of the record
uniform vec2 uDir;           // cos, sin of the plane's angle
uniform vec2 uCentre;        // (P, Q): the bottom row's centre (texels)
uniform vec2 uLxy;           // Lx, Ly: the light picture's offset
uniform float uPx;           // VGA units per output pixel
uniform int uDetail;         // 1: add the upscale's detail
uniform sampler2D uUp;       // bump2's upscale, in its own 8-bit colours / 255
uniform sampler2D uOwn;      // bump2's own 8-bit colours / 255
uniform sampler2D uGain;     // 3 x 64: per light level the rows of the colour gain G
// z per row: 0x780000 at the bottom, 0x7530 less per row (16.16). The original divides by its integer part; the
// remake's z runs through the middle of those integer bands (half a unit below), so that the scale and the rows'
// drift keep the original's (drift within 0.2 texels of it, scale within the bands' steps).
const float kZ0 = 7864320.0 / 65536.0 - 0.5;
const float kDz = 30000.0 / 65536.0;
const float kW = 11520.0 * 32768.0 / 65536.0;   // 0x12f58: 11520 x the 32768 of the cosine table, 16.16
float zAt(float k) { return kZ0 - kDz * k; }
vec3 lit(uint i, int l0, int l1, float f) {
    vec3 a = palColor(uPal, texelFetch(uCpal, ivec2(int(i), l0), 0).r);
    vec3 b = palColor(uPal, texelFetch(uCpal, ivec2(int(i), l1), 0).r);
    return mix(a, b, f);
}
void main() {
    vec2 p = vec2(uv.x * 320.0, (1.0 - uv.y) * 200.0);     // VGA coordinates
    float k = 199.5 - p.y;                                 // the row, from the bottom
    float z = zAt(k);
    float drift = (1.0 / zAt(k - 0.5) - 1.0 / zAt(-0.5)) / kDz;   // the sum of 1 / z^2 over the rows below
    float pair = (287.0 - p.x) * 0.5;                      // the texel step along the row, from its right end
    vec2 T = uCentre + kW * drift * vec2(-uDir.y, uDir.x) + (kW / z) * (pair / 64.0 - 1.0) * uDir;

    // the bump bytes: 4-texel differences of the height field, weighted by sines of period 64 texels (0x12b0b)
    float h0 = texture(uHeight, T / 256.0).r;
    float hy = texture(uHeight, (T + vec2(0.0, 4.0)) / 256.0).r;
    float hx = texture(uHeight, (T + vec2(4.0, 0.0)) / 256.0).r;
    float b0 = (h0 - hy) * 2.0 * sin(2.0 * PI * (T.y + 0.5) / 64.0) + 176.0;
    float b1 = (h0 - hx) * 2.0 * sin(2.0 * PI * (T.x - 0.5) / 64.0) + 176.0;
    // the light picture, mirrored to the screen and pushed by the bump bytes
    float l = texture(uLight, vec2(uLxy.x + 287.5 - p.x + b0, uLxy.y + k + b1) / 256.0).r;
    l = clamp(l, 0.0, 63.0);
    int l0 = int(floor(l));
    int l1 = min(l0 + 1, 63);
    float lf = l - float(l0);

    // bump2's four texels around T, each lit and looked up, blended in colour
    vec2 b = T - 0.5;
    ivec2 i0 = ivec2(floor(b));
    vec2 f = b - floor(b);
    vec3 c00 = lit(idxAt(uBump, i0), l0, l1, lf);
    vec3 c10 = lit(idxAt(uBump, i0 + ivec2(1, 0)), l0, l1, lf);
    vec3 c01 = lit(idxAt(uBump, i0 + ivec2(0, 1)), l0, l1, lf);
    vec3 c11 = lit(idxAt(uBump, i0 + ivec2(1, 1)), l0, l1, lf);
    vec3 c = mix(mix(c00, c10, f.x), mix(c01, c11, f.x), f.y);
    if (uDetail == 1) {
        vec3 o00 = palColor(uOwn, idxAt(uBump, i0)), o10 = palColor(uOwn, idxAt(uBump, i0 + ivec2(1, 0)));
        vec3 o01 = palColor(uOwn, idxAt(uBump, i0 + ivec2(0, 1))), o11 = palColor(uOwn, idxAt(uBump, i0 + ivec2(1, 1)));
        vec3 d = texture(uUp, T / 256.0).rgb - mix(mix(o00, o10, f.x), mix(o01, o11, f.x), f.y);
        vec3 g = vec3(0.0);
        for (int j = 0; j < 3; j++)
            g[j] = dot(mix(texelFetch(uGain, ivec2(j, l0), 0).rgb, texelFetch(uGain, ivec2(j, l1), 0).rgb, lf), d);
        c = max(c + g, 0.0);
    }
    float cover = clamp(min(p.x - 32.0, 288.0 - p.x) / uPx + 0.5, 0.0, 1.0);   // x 32..287
    o = vec4(c * cover, 1.0);
}
)";

class BumpScene : public Scene {
public:
    ~BumpScene() override {
        height_.destroy();
        light_.destroy();
        bump_.destroy();
        cpal_.destroy();
        own_.destroy();
        gain_.destroy();
    }

    void init(Ctx& c) override {
        lettering_ = &c.shared<intro::Lettering>();
        shader_.build(kFullscreenVS, std::string(contrast::kIndexedGLSL) + kBumpFS, "bump");

        // the events: the iterations whose sync check (after the draw) sees a 2-to-0 edge (next stage, name shown)
        // or a 3-to-0 edge (name hidden)
        const contrast::Segment& seg = c.timeline->part(2);
        first_ = seg.first;
        for (const Soundtrack::Row* row : contrast::syncEdges(*c.music, 2, 0, first_))
            if (changes_.size() < size_t(kStages)) changes_.push_back(contrast::seenBy(*row, kPoll));
        for (const Soundtrack::Row* row : contrast::syncEdges(*c.music, 3, 0, first_))
            if (row->at < seg.end) hides_.push_back(contrast::seenBy(*row, kPoll));
        // the angle continues from part 1's last value ([0x4c784])
        const intro::TwirlTiming& part1 = c.shared<intro::TwirlTiming>();
        angle0_ = double(part1.angle(int64_t(part1.end)) % 4096);

        for (int i = 0; i < 4; i++) names_[size_t(i)] = c.exe->cstr(kNameFiles[i]);
        const contrast::Indexed& bump = c.pictures->indexed(c.exe->cstr(kBumpName));
        const contrast::Indexed& light = c.pictures->indexed(c.exe->cstr(kLightName));

        // the height field: the luminance of bump2's own colours (8-bit components), in the bump table's units; from
        // the upscale (in the same 8-bit colours) when there is one
        const std::string bumpArt = PictureStore::artName(c.exe->cstr(kBumpName));
        const std::string lightArt = PictureStore::artName(c.exe->cstr(kLightName));
        const PictureStore::Upscale* upBump = c.pictures->upscale(bumpArt);
        const PictureStore::Upscale* upLight = c.pictures->upscale(lightArt);
        if (upBump && upBump->isLevel()) upBump = nullptr;
        if (upLight && !upLight->isLevel()) upLight = nullptr;
        auto lum = [](float r, float g, float b) { return (r * r + g * g + b * b) / 768.0f; };
        if (upBump) {
            std::vector<float> h(size_t(upBump->w) * size_t(upBump->h));
            for (size_t i = 0; i < h.size(); i++)
                h[i] = lum(upBump->rgba[i * 4], upBump->rgba[i * 4 + 1], upBump->rgba[i * 4 + 2]);
            height_.createRaw(upBump->w, upBump->h, GL_R32F, GL_RED, GL_FLOAT, h.data(), true, true, true);
        } else {
            std::vector<float> h(bump.px.size());
            for (size_t i = 0; i < bump.px.size(); i++) {
                const size_t e = size_t(bump.px[i]) * 3;
                h[i] = lum(bump.pal[e], bump.pal[e + 1], bump.pal[e + 2]);
            }
            height_.createRaw(bump.w, bump.h, GL_R32F, GL_RED, GL_FLOAT, h.data(), true, true, false);
        }
        if (upLight) {
            light_.createRaw(upLight->w, upLight->h, GL_R32F, GL_RED, GL_FLOAT, upLight->level.data(), true, true, true);
        } else {
            std::vector<float> l(light.px.begin(), light.px.end());
            light_.createRaw(light.w, light.h, GL_R32F, GL_RED, GL_FLOAT, l.data(), true, true, false);
        }
        bump_ = contrast::uploadIndices(bump);
        std::span<const uint8_t> cp = c.exe->file(c.exe->cstr(kCpalName));
        cpal_ = contrast::uploadIndices(cp.first(size_t(256 * kLightLevels)), 256, kLightLevels);
        std::copy_n(cp.begin(), cpalIdx_.size(), cpalIdx_.begin());

        // the colour detail: the upscale, bump2's own colours, and the normal matrix of the gain's fit (each index's
        // own colour and 1, weighted by how many texels have it)
        if (upBump) {
            up_ = c.pictures->upscaleTex(bumpArt, true);
            contrast::Palette own;
            for (size_t i = 0; i < 256; i++)
                own[i] = Vec3(bump.pal[i * 3] / 255.0f, bump.pal[i * 3 + 1] / 255.0f, bump.pal[i * 3 + 2] / 255.0f);
            own_ = contrast::uploadPalette(own);
            for (uint8_t v : bump.px) count_[v]++;
            std::array<std::array<double, 4>, 4> a{};
            for (size_t i = 0; i < 256; i++) {
                x_[i] = {own[i].x, own[i].y, own[i].z, 1.0};
                for (int r = 0; r < 4; r++)
                    for (int s = 0; s < 4; s++) a[size_t(r)][size_t(s)] += count_[i] * x_[i][size_t(r)] * x_[i][size_t(s)];
            }
            ainv_ = invert4(a);
            std::vector<float> zero(size_t(3 * kLightLevels) * 4, 0.0f);
            gain_.createRaw(3, kLightLevels, GL_RGBA32F, GL_RGBA, GL_FLOAT, zero.data(), false, false, false);
        }

        pal_[0] = contrast::toColours(bump.pal);
        for (int i = 0; i < 3; i++) pal_[size_t(i + 1)] = contrast::toColours(contrast::loadPal(*c.exe, c.exe->cstr(kPalNames[i])));
    }

    void render(Ctx& c, double r) override {
        // record k shows the frame drawn in iteration k - 1 with the palette set in iteration k; the first record of
        // the loop shows the back buffer the init cleared
        const double d = r - 1;
        if (d < first_) return;
        const contrast::Palette pal = paletteAt(r);
        c.setPalette(pal);
        if (up_) updateGain(pal);

        // the per-refresh state of the frame drawn in iteration d (0x12e8c: A + 3, Q + 0x8000, P + 0x4000, B1 + 14,
        // B2 + 18 per refresh; P and Q start at 0x800000, left by part 1)
        const double n = d - first_;
        const double tau = 2.0 * std::numbers::pi / 4096.0;
        const double A = angle0_ + 3.0 * n;
        const double P = std::fmod(128.0 + n * (16384.0 / 65536.0), 256.0);
        const double Q = std::fmod(128.0 + n * (32768.0 / 65536.0), 256.0);
        const double b1 = 14.0 * n * tau, b2 = 18.0 * n * tau;
        // 0x12f58: the light picture's offset, 64 + 32 (cos b1 + cos b2) and 96 + 32 (sin b1 + sin b2)
        const double lx = (64.0 * 32768.0 * (std::cos(b1) + std::cos(b2)) + 0x400000) / 65536.0;
        const double ly = (64.0 * 32768.0 * (std::sin(b1) + std::sin(b2)) + 0x600000) / 65536.0;

        setBlend(Blend::None);
        shader_.use();
        height_.bind(0);
        light_.bind(1);
        bump_.bind(2);
        cpal_.bind(3);
        c.paletteTex().bind(4);
        shader_.set("uHeight", 0);
        shader_.set("uLight", 1);
        shader_.set("uBump", 2);
        shader_.set("uCpal", 3);
        shader_.set("uPal", 4);
        shader_.set("uDir", float(std::cos(A * tau)), float(std::sin(A * tau)));
        shader_.set("uCentre", float(P), float(Q));
        shader_.set("uLxy", float(std::fmod(lx, 256.0)), float(std::fmod(ly, 256.0)));
        shader_.set("uPx", 320.0f / float(c.w));
        shader_.set("uDetail", up_ ? 1 : 0);
        if (up_) {
            up_->bind(5);
            own_.bind(6);
            gain_.bind(7);
            shader_.set("uUp", 5);
            shader_.set("uOwn", 6);
            shader_.set("uGain", 7);
        }
        drawFullscreen();

        // the name of the stage (shown from the iteration that sees the stage's sync edge until the one that sees
        // the hide edge); none in stage 4
        const double k = std::floor(d);
        const int stage = changesUpTo(k) - 1;
        if (shown(k) && stage >= 0 && stage < 4) {
            const std::string& file = names_[size_t(stage)];
            const contrast::Indexed& pic = c.pictures->indexed(file);
            lettering_->draw(c, file, kNameX, kNameY, pic.w, pic.h, c.paletteTex());
        }
    }

private:
    // The colour gain G per light level l: the least-squares fit pal[cpalcred[l][i]] ~ G own[i] + o over bump2's
    // texels, uploaded as the three rows of G.
    void updateGain(const contrast::Palette& pal) {
        std::vector<float> rows(size_t(3 * kLightLevels) * 4, 0.0f);
        for (int l = 0; l < kLightLevels; l++) {
            std::array<std::array<double, 3>, 4> b{};   // X^T W Y
            for (size_t i = 0; i < 256; i++) {
                if (!count_[i]) continue;
                const Vec3& y = pal[cpalIdx_[size_t(l) * 256 + i]];
                for (int r = 0; r < 4; r++) {
                    const double w = count_[i] * x_[i][size_t(r)];
                    b[size_t(r)][0] += w * y.x;
                    b[size_t(r)][1] += w * y.y;
                    b[size_t(r)][2] += w * y.z;
                }
            }
            for (int j = 0; j < 3; j++)           // row j of G: the output channel j's weights of own r, g, b
                for (int k = 0; k < 3; k++) {
                    double g = 0;
                    for (int r = 0; r < 4; r++) g += ainv_[size_t(k)][size_t(r)] * b[size_t(r)][size_t(j)];
                    rows[(size_t(l) * 3 + size_t(j)) * 4 + size_t(k)] = float(g);
                }
        }
        gl::BindTexture(GL_TEXTURE_2D, gain_.id);
        gl::TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 3, kLightLevels, GL_RGBA, GL_FLOAT, rows.data());
    }

    static std::array<std::array<double, 4>, 4> invert4(std::array<std::array<double, 4>, 4> a) {
        std::array<std::array<double, 4>, 4> inv{};
        for (int i = 0; i < 4; i++) inv[size_t(i)][size_t(i)] = 1;
        for (int col = 0; col < 4; col++) {   // Gauss-Jordan with partial pivoting
            int piv = col;
            for (int r = col + 1; r < 4; r++)
                if (std::abs(a[size_t(r)][size_t(col)]) > std::abs(a[size_t(piv)][size_t(col)])) piv = r;
            std::swap(a[size_t(col)], a[size_t(piv)]);
            std::swap(inv[size_t(col)], inv[size_t(piv)]);
            const double d = a[size_t(col)][size_t(col)];
            if (std::abs(d) < 1e-12) return {};
            for (int s = 0; s < 4; s++) {
                a[size_t(col)][size_t(s)] /= d;
                inv[size_t(col)][size_t(s)] /= d;
            }
            for (int r = 0; r < 4; r++) {
                if (r == col) continue;
                const double f = a[size_t(r)][size_t(col)];
                for (int s = 0; s < 4; s++) {
                    a[size_t(r)][size_t(s)] -= f * a[size_t(col)][size_t(s)];
                    inv[size_t(r)][size_t(s)] -= f * inv[size_t(col)][size_t(s)];
                }
            }
        }
        return inv;
    }

    int changesUpTo(double k) const {
        return int(std::upper_bound(changes_.begin(), changes_.end(), k) - changes_.begin());
    }
    bool shown(double k) const {
        const int n = changesUpTo(k);
        if (n == 0) return false;
        const double changed = changes_[size_t(n - 1)];
        for (double h : hides_)
            if (h > changed && h <= k) return false;
        return true;
    }

    // The palette set in iteration floor(r), at the counter of its stage (0x12c9d .. 0x12d50): fade-in from black
    // (one step per refresh), held through stage 0, the cross-fades bump2 -> bump3 -> bump4 -> bump5, the fade out
    // (4 refreshes a step). Each fade stops at 63/64 of the way, like the tables.
    contrast::Palette paletteAt(double r) const {
        const double k = std::floor(r);
        const int stage = changesUpTo(k - 1) - 1;   // as the previous iteration's check left it
        const double origin = stage < 0 ? first_ - 1 : changes_[size_t(stage)];
        const double counter = r - origin;
        switch (stage) {
        case -1: return intro::scaled(pal_[0], float(std::min(counter, double(kFadeSteps)) / 64.0));
        case 0: return intro::scaled(pal_[0], float(std::min(changes_[0] - first_ + 1, double(kFadeSteps)) / 64.0));
        case 1:
        case 2:
        case 3:
            return intro::blended(pal_[size_t(stage - 1)], pal_[size_t(stage)],
                                  float(std::min(counter, double(kFadeSteps)) / 64.0));
        default: return intro::scaled(pal_[3], float(1.0 - std::min(counter, double(kFadeOut)) / 256.0));
        }
    }

    intro::Lettering* lettering_ = nullptr;
    Shader shader_;
    Texture height_, light_, bump_, cpal_;
    const Texture* up_ = nullptr;            // bump2's upscale (nullptr: none, or --original-art)
    Texture own_, gain_;                     // bump2's own colours; the gain G per light level
    std::array<uint8_t, 256 * kLightLevels> cpalIdx_{};
    std::array<double, 256> count_{};        // texels per index of bump2
    std::array<std::array<double, 4>, 256> x_{};   // own colour, 1
    std::array<std::array<double, 4>, 4> ainv_{};
    std::array<contrast::Palette, 4> pal_;   // bump2.gif's own, bump3.bin, bump4.bin, bump5.bin
    std::array<std::string, 4> names_;
    double first_ = 0, angle0_ = 0;
    std::vector<double> changes_, hides_;
};

}  // namespace

REGISTER_SCENE(BumpScene, "bump");
