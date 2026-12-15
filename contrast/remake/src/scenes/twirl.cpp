// Part 1 of Contrast (routine 0x11720, contrast/re/notes-intro.md section 3): the twirl, a tunnel seen head-on
// (rings closing in on the centre with a spiral twist) textured with textdeb5.gif, at x 32..287, turning, flying and
// sliding by the step table at 0x3009c; ten stages from the module's 1-to-0 sync edges, each with its palette fading
// in from black and one of four drawers (0x11fb7 plain, 0x12141 no Y step, 0x122cd texel address added and no X step,
// 0x12459 = 0x1261e address added plus a per-pixel row counter); the OXYGENE logo (oxygene.gif) revealed one letter
// per stage (0x11dee, sizes at 0x300d8), and the fade to black of stage 9.
//
// Ports: the init 0x11720 .. 0x11af2 (files, the fade tables of 0x10f64), the twirl table 0x11864 .. 0x11907, the
// main loop 0x11af2 .. 0x11f89 (palettes 0x11b60 .. 0x11ccf, parameters 0x11cd9 .. 0x11d90, the drawer switch
// 0x11d95 .. 0x11de9, the logo 0x11dee .. 0x11ee3, the stepping 0x11f5d) and the four drawers.
//
// Evaluated exactly instead of the original's shortcuts (notes-intro.md 3.7):
//  - the twirl table is the continuous function of the texel's polar coordinates around (128, 128): row
//    v = 4000 / (r + 10), column u = v / 2 + a / 16 (a in 1/4096 turns), not the stored integer radius, angle and
//    quotient;
//  - every screen pixel gets its own table coordinate from the drawers' linear walk (the original computes one row
//    for two screen rows, and keeps 8 fraction bits of the Y step);
//  - the texture is read filtered in colour (textdeb5.gif's indices through the stage palette, then blended, with
//    mipmaps where the tunnel's eye packs many texels into one pixel), at the fractional offsets U / 256 and V / 256;
//    or, by default, its 4x upscale through the stage palette (art/tex_textdeb5*.jpg, one per palette: the stage
//    palettes recolour each entry on its own, so the detail cannot be carried from one palette to another);
//  - no 16-bit carry of the column into the row at the texture's seam, and no 1/65536 carry of Y into X;
//  - the angle, U and V are blended between refreshes, and the fades are continuous (brightness c / 128 for the
//    counter c instead of 64 steps of 2 refreshes).
// Kept: the four drawer kinds and the addcnt row counter, the scale 256 / 325, the centre (159.5, 99), the rotation
// direction, the palettes and when they change.
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <vector>

#include "demo.h"
#include "exe.h"
#include "scenes/twirl_common.h"

namespace {

// The file names the init passes (string addresses in CONTRAST.EXE).
constexpr uint32_t kTextureName = 0x3a2e0;   // textdeb5.gif: the texture and stage 4's palette
constexpr uint32_t kLogoName = 0x3a2f0;      // oxygene.gif
// The palette of each stage (the fade table 0x11b60 .. 0x11ccf picks), by file name: textdeb.bin, textdeb2.bin,
// textdeb6.bin, textdeb4.bin, textdeb5.gif's own, textdeb3.bin, textdeb7.bin, textdeb.bin, textdeb6.bin, textdeb6.bin
// (stage 9 runs textdeb6's fade backwards).
constexpr uint32_t kStagePalette[10] = {0x3a2b4, 0x3a284, 0x3a2c0, 0x3a2a4, 0x3a2e0,
                                        0x3a294, 0x3a2d0, 0x3a2b4, 0x3a2c0, 0x3a2c0};
// The drawer of each stage (0x11d95 .. 0x11de9).
enum Kind { kPlain = 0, kNoY = 1, kAddNoX = 2, kAddCount = 3 };
constexpr int kStageKind[10] = {kPlain, kAddCount, kNoY, kAddCount, kPlain, kAddNoX, kAddCount, kNoY, kPlain, kPlain};
constexpr uint32_t kLogoSizes = 0x300d8;   // uint16 width, height per stage (stage clamped to 8)
constexpr float kLogoY = 57;               // 0x11dee: the logo's top row
constexpr int kFade = 126;                 // 0x11b60: the fades run while the counter is below 127, 2 refreshes a step

const char* kTwirlFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D uTex;   // textdeb5.gif through the palette of the record (colours, mipmapped, repeating)
uniform vec2 uCS;         // the per-pixel steps (c, s) = 256/325 (cos, sin) of the angle, texels per pixel
uniform vec2 uOff;        // U, V: the texture offset (texels)
uniform int uKind;        // 0 plain, 1 no Y step, 2 address added without X step, 3 address added + row counter
uniform float uBright;    // the fade
uniform float uPx;        // VGA units per output pixel
void main() {
    vec2 p = vec2(uv.x * 320.0, (1.0 - uv.y) * 200.0);   // VGA coordinates
    float j = 287.5 - p.x;                               // the pixel's position from the right end of its row
    float e = p.y - 99.0;                                // 100 - 2k for the row pair k (centred on its two rows)
    float jx = uKind == 2 ? 0.0 : j;                     // add_nox: X stays at the row's right end
    float jy = uKind == 1 ? 0.0 : j;                     // noy: Y stays at the row's right end
    float X = 128.0 + uCS.x * (jx - 128.0) + uCS.y * e;
    float Y = 128.0 + uCS.y * (jy - 128.0) - uCS.x * e;
    vec2 d = vec2(X, Y) - 128.0;
    float v = 4000.0 / (length(d) + 10.0);               // the table: depth -> texture row
    float u = 0.5 * v + atan(d.y, d.x) * (256.0 / (2.0 * PI));   // angle + half the depth -> texture column
    vec2 t = vec2(u, v) + uOff;
    if (uKind >= 2) t += vec2(X, Y);                     // the texel address added to the table value
    if (uKind == 3) t.y += j + 1.0;                      // the row raised by the pixel's count from the right
    vec2 gx = dFdx(t), gy = dFdy(t);                     // footprint, without the jumps of the angle's seam
    gx -= 256.0 * floor(gx / 256.0 + 0.5);
    gy -= 256.0 * floor(gy / 256.0 + 0.5);
    vec3 c = textureGrad(uTex, t / 256.0, gx / 256.0, gy / 256.0).rgb * uBright;
    float cover = clamp(min(p.x - 32.0, 288.0 - p.x) / uPx + 0.5, 0.0, 1.0);   // x 32..287
    o = vec4(c * cover, 1.0);
}
)";

class TwirlScene : public Scene {
public:
    ~TwirlScene() override {
        for (Texture& t : textures_) t.destroy();
    }

    // The texture of a palette: the upscale through it, else the original's indices through it.
    const Texture& texture(size_t k) const { return upscales_[k] ? *upscales_[k] : textures_[k]; }

    void init(Ctx& c) override {
        timing_ = &c.shared<intro::TwirlTiming>();
        lettering_ = &c.shared<intro::Lettering>();
        shader_.build(kFullscreenVS, kTwirlFS, "twirl");
        logoFile_ = c.exe->cstr(kLogoName);

        const std::string texFile = c.exe->cstr(kTextureName);
        const contrast::Indexed& tex = c.pictures->indexed(texFile);
        // one colour texture per palette: the texture's indices looked up in it (filtering and mipmaps then blend
        // colours, never indices)
        std::map<uint32_t, size_t> made;
        for (int s = 0; s < 10; s++) {
            const uint32_t name = kStagePalette[s];
            auto it = made.find(name);
            if (it == made.end()) {
                const std::string file = c.exe->cstr(name);
                const contrast::Pal8 p8 = name == kTextureName ? tex.pal : contrast::loadPal(*c.exe, file);
                contrast::Palette pal = contrast::toColours(p8);
                pal[0] = Vec3(0, 0, 0);
                std::vector<float> rgba(size_t(tex.w) * size_t(tex.h) * 4);
                for (size_t i = 0; i < tex.px.size(); i++) {
                    const Vec3& v = pal[tex.px[i]];
                    rgba[i * 4 + 0] = v.x;
                    rgba[i * 4 + 1] = v.y;
                    rgba[i * 4 + 2] = v.z;
                    rgba[i * 4 + 3] = 1.0f;
                }
                Texture t;
                t.createRaw(tex.w, tex.h, GL_RGBA16F, GL_RGBA, GL_FLOAT, rgba.data(), true, true, true);
                gl::TexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, 8.0f);
                gl::GetError();   // anisotropy is optional
                it = made.emplace(name, textures_.size()).first;
                textures_.push_back(t);
                palettes_.push_back(pal);
                const std::string up = PictureStore::artName(texFile) +
                                       (name == kTextureName ? "" : "_" + PictureStore::artName(file));
                upscales_.push_back(c.pictures->upscaleTex(up, true));
            }
            stageTex_[size_t(s)] = it->second;
        }
        for (int s = 0; s < 9; s++)
            logoSize_[size_t(s)] = {c.exe->u16(kLogoSizes + 4 * uint32_t(s)), c.exe->u16(kLogoSizes + 4 * uint32_t(s) + 2)};
    }

    void render(Ctx& c, double r) override {
        const intro::TwirlTiming& tm = *timing_;
        // record k shows the frame drawn in iteration k - 1 with the palette set in iteration k; the first record of
        // the loop shows the back buffer the init cleared
        const double d = r - 1;
        if (d < tm.first) return;
        const int drawStage = tm.stageOf(std::floor(d));
        const int palStage = tm.stageOf(std::floor(r));

        // the palette of the record: stage palStage's fade at its counter
        const double counter = std::min(r - tm.counterOrigin(palStage), double(kFade));
        const float bright = float(palStage == 9 ? (kFade - counter) / 128.0 : counter / 128.0);

        const intro::TwirlTiming::State st = tm.at(d);
        const double a = st.A * (2.0 * std::numbers::pi / 4096.0);
        const double scale = 32768.0 * 512.0 / 325.0 / 65536.0;   // 0x11cd9: (C << 9) / 325 in 16.16

        setBlend(Blend::None);
        shader_.use();
        texture(stageTex_[size_t(palStage)]).bind(0);
        shader_.set("uTex", 0);
        shader_.set("uCS", float(scale * std::cos(a)), float(scale * std::sin(a)));
        shader_.set("uOff", float(st.U), float(st.V));
        shader_.set("uKind", kStageKind[drawStage]);
        shader_.set("uBright", bright);
        shader_.set("uPx", 320.0f / float(c.w));
        drawFullscreen();

        // the logo over the frame, through the stage palette's grey ramp; at stage 9 the side columns are cleared
        if (drawStage < 9) {
            const auto [w, h] = logoSize_[size_t(std::min(drawStage, 8))];
            c.setPalette(intro::scaled(palettes_[stageTex_[size_t(palStage)]], bright));
            lettering_->draw(c, logoFile_, 0, kLogoY, w, h, c.paletteTex());
        }
    }

private:
    intro::TwirlTiming* timing_ = nullptr;
    intro::Lettering* lettering_ = nullptr;
    Shader shader_;
    std::vector<Texture> textures_;
    std::vector<const Texture*> upscales_;   // per palette: its upscale, or nullptr
    std::vector<contrast::Palette> palettes_;
    std::array<size_t, 10> stageTex_{};
    std::array<std::pair<int, int>, 9> logoSize_{};
    std::string logoFile_;
};

}  // namespace

REGISTER_SCENE(TwirlScene, "twirl");
