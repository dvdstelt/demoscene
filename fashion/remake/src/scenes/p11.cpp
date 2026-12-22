// Part 11 (overlay file 11, entry 0x1227c), three pictures one after the other: the painting that main left on the black screen
// ("sys", overlay file 2, 640x480) fades in at music position 28:00 and out at 2e:02; then the inside of an object with 484
// faces that turns, lit through an environment map like light under water, with a trail (0xbc80), until 37:20; then a picture
// of a pair of boots (0x1f010), into which the program zooms at 3a:08 (0x12227). fashion/re/notes-p11-p12.md.
//
// The trail is a feedback of palette indices: each drawn frame the buffer becomes (new picture + 3 * buffer) / 4, rounded
// down. Here the indices are numbers in float targets, the rounding is its mean, and the palette comes last.
#include <algorithm>
#include <cmath>

#include "demo.h"
#include "exe.h"
#include "fashion/engine.h"
#include "p11_p12_levels.h"

namespace {
using namespace fashion;

constexpr uint32_t kPaintingPalette = 0x8263, kLevelPalette = 0x12710, kBootsPalette = 0x1ed10;
constexpr uint32_t kWaves = 0x12a10, kBoots = 0x1f010;

// the painting: 640x512 pixels, of which the 640x480 mode shows the lines 25 .. 504
constexpr int kPaintingW = 640, kPaintingH = 512, kFirstLine = 25, kLines = 480;
constexpr int kMosaic = 32;                                // --censor: 20 x 15 cells on the screen
constexpr double kSvgaFrame = kRefreshHz / kSvgaHz;        // r per refresh of the 640x480 mode
constexpr double kSvgaStart = 6.09;                        // from main's call of "sys" to the mode's first refresh (capture)
constexpr double kFadeOutFrames = 249;                     // level 0 .. 248 of 256 are seen, then the mode changes

// the inside view: 320x133 pixels, each three scan lines high
constexpr float kRows = 400.0f / 3.0f, kCentreX = 160, kCentreY = 66, kAspect133 = 5.0f / 8.0f;
constexpr double kFirstPicture = 3;                        // refreshes from the mode change to the first picture
constexpr double kTurnA = 10, kTurnB = 14, kTurnC = 12, kStartC = 0x400;   // per drawn frame
constexpr float kDepth = -600, kFarthestZ = 1000;          // post z (0xd7ea), and the culling's limit
constexpr float kTopLevel = 63;
constexpr double kDarkFrames = 65;                         // the fade to black: 4 of 256 per refresh, and one frame in black
constexpr int kMemory = 48;                                // frames after which the trail is gone: (3/4)^48 * 63 < 1e-4

// the zoom: towards the pixel (212, 54); the step across the picture falls from 255 / 256 by 3 / 256 per refresh
constexpr int kZoomX = 212, kZoomY = 54;

const char* kTrailFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D picture;    // level / top
uniform sampler2D buffer_;
uniform float top;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    // (s + 3 b) / 4 rounded down: 0, 1/4, 1/2 or 3/4 less, 3/8 in the mean; but levels of 1 and more never give 0
    float level = texelFetch(picture, p, 0).r * top;
    float mixed = (level + 3.0 * texelFetch(buffer_, p, 0).r) * 0.25 - 0.375;
    o = vec4(max(mixed, min(level, 1.0)), 0.0, 0.0, 1.0);
}
)";
const char* kShowFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D now, next;
uniform float part, light;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    o = vec4(colourOf(mix(texelFetch(now, p, 0).r, texelFetch(next, p, 0).r, part)) * light, 1.0);
}
)";

class InsideView : public Scene {
public:
    ~InsideView() override {
        for (Target& t : trail_) t.destroy();
    }

    void init(Ctx& c) override {
        const ProgramImage& p = c.exe->part(11);
        object_ = readObject(p, 0x8564);
        axes_ = readEnvAxes(p, 0x11f0c);
        waves_ = &lightMap(c, "p11_waves", p.bytes(kWaves, kLightW * kLightH), ownWaves_);
        Palette ramp{};
        const auto dac = p.bytes(kLevelPalette, 64 * 3);
        for (size_t i = 0; i < 64; i++) ramp[i] = Vec3(dac[i * 3], dac[i * 3 + 1], dac[i * 3 + 2]) * (1.0f / 63.0f);
        createPaletteTexture(ramp_, ramp);
        // the painting shows nude figures: it has no redraw, only the original's pixels, or their mosaic with --censor
        painting_ = &c.pictures->nude("sys_picture", c.exe->file(2), kPaintingW, kPaintingH,
                                      readPalette(p.bytes(kPaintingPalette, 768)), kMosaic, 0, kMosaic - kFirstLine % kMosaic);
        const auto boots = p.bytes(kBoots, 320 * 200);
        const Palette bootsPalette = readPalette(p.bytes(kBootsPalette, 768));
        boots_ = c.pictures->redraw("p11_boots");
        if (!boots_) boots_ = &c.pictures->original("p11_boots", boots, 320, 200, bootsPalette, false);
        zoomEnd_ = bootsPalette[boots[size_t(kZoomY * 320 + kZoomX)]];
        trailShader_.build(kFullscreenVS, kTrailFS, "p11 trail");
        showShader_.build(kFullscreenVS, (std::string(kPaletteGLSL) + kShowFS).c_str(), "p11 show");
    }

    void render(Ctx& c, double r) override {
        // The program waits for a music position, and then for the retrace: it acts in the refresh that holds the instant.
        const double svga = c.timeline->find("sys")->start + kSvgaStart;
        const double paintingIn = refreshOf(c.musicAt(0x28, 0), svga, kSvgaFrame);
        const double paintingOut = refreshOf(c.musicAt(0x2e, 2), svga, kSvgaFrame);
        const double vga = paintingOut + kFadeOutFrames * kSvgaFrame, inside = vga + kFirstPicture;
        const double dark = refreshOf(c.musicAt(0x37, 0x20), vga, 1), boots = dark + kDarkFrames;
        const double zoom = refreshOf(c.musicAt(0x3a, 8), vga, 1);
        if (r < vga) {
            const double in = (r - paintingIn) / kSvgaFrame * 2, out = (r - paintingOut) / kSvgaFrame;
            painting(c, brightness(256 - in) * brightness(out));
        } else if (r >= inside && r < boots) {
            const double n = r - inside + 1;               // drawn frames
            insideView(c, n, brightness(256 - n) * brightness((r - dark) * 4));
        } else if (r >= boots) {
            const double step = r < zoom ? 1 : (255 - 3 * (r - zoom)) / 256;
            if (step > 0)
                bootsView(c, float(step), brightness(256 - 2 * (r - boots)));
            else
                c.clear(zoomEnd_);                       // the screen is filled with the pixel the zoom ends at
        }
    }

private:
    // The start of the refresh that holds t, in a mode whose refreshes start at `phase` + k * `length`.
    static double refreshOf(double t, double phase, double length) {
        return phase + std::floor((t - phase) / length) * length;
    }
    // palFade towards black at level l of 256
    static float brightness(double l) { return float(std::clamp(1.0 - l / 256.0, 0.0, 1.0)); }

    void painting(Ctx& c, float light) const {
        if (light <= 0) return;
        c.drawTexture(painting_->id, 0, 0, 320, 200, 1, 0, float(kFirstLine) / kPaintingH, 1,
                      float(kFirstLine + kLines) / kPaintingH, Vec3(light, light, light));
    }

    // The picture, `z` pixels of it for one of the screen
    void bootsView(Ctx& c, float z, float light) const {
        const float x0 = (kZoomX + 0.5f) * (1 - z), y0 = (kZoomY + 0.5f) * (1 - z);
        c.drawTexture(boots_->id, 0, 0, 320, 200, 1, x0 / 320, y0 / 200, (x0 + 320 * z) / 320, (y0 + 200 * z) / 200,
                      Vec3(light, light, light));
    }

    void insideView(Ctx& c, double n, float light) {
        if (light <= 0) return;
        const int whole = int(std::floor(n));
        advance(c, whole + 1);
        c.out->bind();
        setBlend(Blend::None);
        showShader_.use();
        showShader_.set("now", 0);
        showShader_.set("next", 1);
        showShader_.set("palette", 2);
        showShader_.set("part", float(n - whole));
        showShader_.set("light", light);
        trail_[whole & 1].bindTex(0);
        trail_[(whole + 1) & 1].bindTex(1);
        ramp_.bind(2);
        drawFullscreen();
    }

    // Makes trail_[n & 1] the buffer after drawn frame n, and the other one the buffer after n - 1.
    void advance(Ctx& c, int n) {
        const int w = c.out->w, h = c.out->h;
        if (trail_[0].w != w || trail_[0].h != h) {
            for (Target& t : trail_) t.create(w, h, false, GL_R32F);
            last_ = 0;
        }
        if (last_ == n) return;
        int first = last_ + 1;
        if (last_ < 1 || n < last_ || n - last_ > kMemory) {
            first = std::max(1, n - kMemory);
            trail_[(first - 1) & 1].bind();
            c.clear();
        }
        for (int k = first; k <= n; k++) step(c, k);
        last_ = n;
    }

    void step(Ctx& c, int n) {
        Pose pose;
        pose.angle = Vec3(float(std::fmod(kTurnA * n, kTurn)), float(std::fmod(kTurnB * n, kTurn)),
                          float(std::fmod(kTurnC * n + kStartC, kTurn)));
        pose.post = Vec3(0, 0, kDepth);
        std::vector<Vertex> v;
        transform(object_, 0, int(object_.verts.size()), pose, &axes_, v);
        projectClamped(v, kCentreX, kCentreY, kAspect133);
        Culling cull;
        cull.zMax = kFarthestZ;
        cull.y1 = kRows;
        std::vector<Corner> tris;
        for (int f : visibleFaces(object_.faces, v, cull)) addFace(tris, object_.faces[size_t(f)], v);
        Painter::Options o;
        o.tint = Vec3(1, 1, 1) * (1.0f / kTopLevel);
        o.rows = o.y1 = kRows;
        const Target& picture = c.shared<Painter>().layer(c.out->w, c.out->h, tris, {{waves_, kLightW, kLightH, 0, tris.size()}}, o);
        trail_[n & 1].bind();
        setBlend(Blend::None);
        trailShader_.use();
        trailShader_.set("picture", 0);
        trailShader_.set("buffer_", 1);
        trailShader_.set("top", kTopLevel);
        picture.bindTex(0);
        trail_[(n - 1) & 1].bindTex(1);
        drawFullscreen();
    }

    Object object_;
    EnvAxes axes_;
    const Texture *waves_ = nullptr, *painting_ = nullptr, *boots_ = nullptr;
    Vec3 zoomEnd_;
    Texture ownWaves_, ramp_;
    Shader trailShader_, showShader_;
    Target trail_[2];
    int last_ = 0;                                          // the newest frame in trail_
};
REGISTER_SCENE(InsideView, "p11");
}  // namespace
