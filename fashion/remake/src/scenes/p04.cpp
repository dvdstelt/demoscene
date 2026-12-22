// Part 04, the credits (overlay file 4, entry 0x14c2c): an environment-mapped object turns and wanders over the screen and
// leaves a trail that blurs (0x14b6f); six names appear on it in turn with the music. fashion/re/notes-p04-p06.md.
//
// The object is drawn into a buffer that is never cleared, but blurred along the rows once per frame, and the screen shows the
// buffer's slow average, (new + 3 old) / 4. All of it is done in palette indices, levels from teal (0) to black (60). The
// centre of the object moves by the frame, its angles by the timer.
//
// The remake steps the same two buffers per frame, in float levels: a Gaussian of the blur's variance instead of its three
// spikes, and the edges anti-aliased. The blur runs along the rows only, so the buffers have few columns and as many rows as the
// picture. After a seek the last kReplay frames are drawn again, which cover all but a few pixels of the screen.
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "fashion/engine.h"
#include "p04_p06_levels.h"

namespace {
using namespace fashion;

constexpr uint32_t kObject = 0x82e8, kAxes = 0x14854, kPalette = 0x349b0, kMap = 0x34cb0;
constexpr int kMapW = 256, kMapH = 195;
constexpr int kColours = 61;                     // the map's levels end at 60
constexpr uint32_t kTextPalette = 0x15280, kTexts = 0x12103;     // 16 colours from index 0xf0; pointers to the names
constexpr int kTextW = 320, kTextH = 50, kTextY = 75;
constexpr float kDistance = -3700, kNearest = 5000;
constexpr double kFirst = 2.08;                  // r from main's call to the first picture (capture)
constexpr double kFirstTicks = 0.93;             // the timer count of the first picture; whole counts are cut off (capture)
constexpr double kTextDelay = 0.75;              // r from a music position to the end of the frame that sees it (capture)
constexpr int kReplay = 240;                     // frames
constexpr int kColumns = 640;
constexpr int kMaxRows = 1920;

struct Credit {
    const char* name;                            // of the picture
    uint32_t pointer;                            // its number in kTexts
    int on, off;                                 // music positions, order << 8 | row
};
// The program keeps one number for the picture and changes it at these positions (0x14c2c).
constexpr std::array<Credit, 6> kCredits = {{{"p04_text_jace", 0, 0x0400, 0x0520},
                                             {"p04_text_balance", 1, 0x0600, 0x0720},
                                             {"p04_text_danny", 2, 0x0800, 0x0920},
                                             {"p04_text_lowlife", 3, 0x0a00, 0x0b20},
                                             {"p04_text_jenkins", 5, 0x0c00, 0x0d00},
                                             {"p04_text_rogue", 4, 0x0d00, 0x0e00}}};

const char* kObjectFS = R"(
in vec2 uv;
in float a;
out vec4 o;
uniform sampler2D tex;
void main() { o = vec4(texture(tex, uv).r, 0.0, 0.0, 1.0); }
)";
// The object over the blurred picture of the frame before.
const char* kOverFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D object, state;
void main() {
    vec4 top = texture(object, uv);
    o = vec4(top.r + (1.0 - top.a) * texture(state, uv).r, 0.0, 0.0, 1.0);
}
)";
// 0x14b6f: D[x] = (D[x - 2] + 2 D[x] + D[x + 2]) >> 2, then A = (D + 3 A) >> 2; red = D, green = A. The buffer is one run
// of bytes, so a row's end is next to the next row's start (the textures repeat). Both shifts round down: by 3/8 on average
// where the values differ, by nothing where they are equal.
const char* kStepFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D drawn, state;
uniform float pixel;                 // of the original, in uv
void main() {
    const float variance = 2.0;      // of the three spikes 1/4, 1/2, 1/4 at -2, 0, 2
    float texel = 1.0 / float(textureSize(drawn, 0).x), size = texel / pixel;
    float sum = texture(drawn, uv).r, weight = 1.0;
    for (float k = 1.0; k < 9.0; k += 2.0) {     // two texels per read
        float g0 = exp(-0.5 * k * k * size * size / variance), g1 = exp(-0.5 * (k + 1.0) * (k + 1.0) * size * size / variance);
        float at = (k + g1 / (g0 + g1)) * texel;
        sum += (g0 + g1) * (texture(drawn, uv + vec2(at, 0.0)).r + texture(drawn, uv - vec2(at, 0.0)).r);
        weight += 2.0 * (g0 + g1);
    }
    float slope = abs(texture(drawn, uv + vec2(2.0 * pixel, 0.0)).r - texture(drawn, uv - vec2(2.0 * pixel, 0.0)).r);
    float d = max(sum / weight - min(0.375, 0.5 * slope), 0.0);
    float a = texture(state, uv).g;
    o = vec4(d, max(mix(a, d, 0.25) - min(0.375, 0.5 * abs(d - a)), 0.0), 0.0, 1.0);
}
)";
const char* kShowFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D older, newer;
uniform float part;
void main() { o = vec4(colourOf(mix(texture(older, uv).g, texture(newer, uv).g, part)), 1.0); }
)";

class Credits : public Scene {
public:
    ~Credits() override {
        ownMap_.destroy();
        ramp_.destroy();
        drawn_.destroy();
        for (Target& t : state_) t.destroy();
        for (Texture& t : ownText_) t.destroy();
    }

    void init(Ctx& c) override {
        const ProgramImage& p = c.exe->part(4);
        object_ = readObject(p, kObject);
        axes_ = readEnvAxes(p, kAxes);
        map_ = &levelMap(c, "p04_map", p.bytes(kMap, kMapW * kMapH), kMapW, kMapH, ownMap_);
        createRamp(ramp_, readPalette(p.bytes(kPalette, 768)), kColours);
        const Palette colours = readPalette(p.bytes(kTextPalette, 48), 0xf0);
        for (size_t i = 0; i < kCredits.size(); i++) {
            text_[i] = c.pictures->redraw(kCredits[i].name);
            if (text_[i]) continue;
            createText(ownText_[i], p.bytes(p.u32(kTexts + 4 * kCredits[i].pointer), kTextW * kTextH), colours);
            text_[i] = &ownText_[i];
        }
        if (!objectShader_.build(painterVS(), kObjectFS, "p04 object") || !over_.build(kFullscreenVS, kOverFS, "p04 over") ||
            !step_.build(kFullscreenVS, kStepFS, "p04 step") ||
            !show_.build(kFullscreenVS, (std::string(kRampGLSL) + kShowFS).c_str(), "p04 show"))
            SDL_Log("p04: a shader failed");
    }

    void render(Ctx& c, double r) override {
        // the picture of frame n is on the screen at x = n; frame 0 is the empty buffer
        const double x = std::max(r - c.part->start - kFirst + 1, 0.0);
        const Steps at = stepsOf(x);
        follow(c, at.n + 1);
        c.out->bind();
        setBlend(Blend::None);
        show_.use();
        show_.set("older", 0);
        show_.set("newer", 1);
        show_.set("ramp", 2);
        show_.set("part", float(at.frac));
        state_[size_t(at.n & 1)].bindTex(0);
        state_[size_t((at.n + 1) & 1)].bindTex(1);
        ramp_.bind(2);
        drawFullscreen();
        for (size_t i = 0; i < kCredits.size(); i++) {
            if (r < seen(c, kCredits[i].on) || r >= seen(c, kCredits[i].off)) continue;
            setBlend(Blend::Alpha);
            c.drawTexture(text_[i]->id, 0, float(kTextY), float(kTextW), float(kTextH));
            setBlend(Blend::None);
        }
    }

private:
    // The first refresh that shows what the part does at a music position.
    static double seen(const Ctx& c, int position) { return std::ceil(c.musicAt(position >> 8, position & 255) + kTextDelay); }

    // The name's pixels; index 0 is transparent, and gets the colour of its neighbours for the filter to mix with.
    static void createText(Texture& t, std::span<const uint8_t> pixels, const Palette& colours) {
        Image im = coloursOf(pixels, kTextW, kTextH, colours);
        const auto solid = [&](int x, int y) {
            return x >= 0 && y >= 0 && x < kTextW && y < kTextH && pixels[size_t(y * kTextW + x)] != 0;
        };
        for (int y = 0; y < kTextH; y++)
            for (int x = 0; x < kTextW; x++) {
                if (solid(x, y)) continue;
                int sum[3] = {}, n = 0;
                for (int v = y - 1; v <= y + 1; v++)
                    for (int u = x - 1; u <= x + 1; u++) {
                        if (!solid(u, v)) continue;
                        for (int k = 0; k < 3; k++) sum[k] += im.rgba[size_t(v * kTextW + u) * 4 + size_t(k)];
                        n++;
                    }
                uint8_t* o = &im.rgba[size_t(y * kTextW + x) * 4];
                for (int k = 0; k < 3; k++) o[k] = uint8_t(n ? sum[k] / n : 0);
                o[3] = 0;
            }
        t.create(im, false, false);
    }

    // Makes state_[n & 1] the buffers after frame n, and the other one those after frame n - 1.
    void follow(Ctx& c, int n) {
        const int rows = std::clamp(c.out->h, 480, kMaxRows);
        if (drawn_.h != rows) {
            createBuffer(drawn_, rows, GL_R16F);
            for (Target& t : state_) createBuffer(t, rows, GL_RG16F);
            done_ = -1;
        }
        if (done_ < 0 || n < done_ || n > done_ + kReplay) {
            for (Target& t : state_) {
                t.bind();
                gl::ClearColor(0, 0, 0, 0);
                gl::Clear(GL_COLOR_BUFFER_BIT);
            }
            done_ = std::max(n - kReplay, 0);
        }
        while (done_ < n) step(c, ++done_);
    }

    static void createBuffer(Target& t, int rows, GLenum format) {
        t.destroy();
        t.create(kColumns, rows, false, format);
        gl::BindTexture(GL_TEXTURE_2D, t.tex);
        gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    }

    void step(Ctx& c, int n) {
        const double ticks = n == 1 ? 0 : (n - 1) * kTicksPerRefresh + kFirstTicks;
        Pose pose;
        pose.angle = Vec3(0, float(std::fmod(2 * ticks, kTurn)), float(std::fmod(4 * ticks, kTurn)));
        pose.post = Vec3(0, 0, kDistance);
        pose.cx = 160 + 64 * float(sine(22 * n));
        pose.cy = 100 + 64 * float(sine(28 * n));
        vertices_.clear();
        corners_.clear();
        transform(object_, 0, int(object_.verts.size()), pose, &axes_, vertices_);
        Culling limits;
        limits.zMax = kNearest;
        for (int f : visibleFaces(object_.faces, vertices_, limits)) addFace(corners_, object_.faces[size_t(f)], vertices_);
        Painter::Options options;
        options.format = GL_RGBA16F;
        options.shader = &objectShader_;
        const Target& object = c.shared<Painter>().layer(
            kColumns, drawn_.h, corners_, {{map_, float(kMapW), float(kMapH), 0, corners_.size()}}, options);

        setBlend(Blend::None);
        const Target& before = state_[size_t((n - 1) & 1)];
        drawn_.bind();
        over_.use();
        over_.set("object", 0);
        over_.set("state", 1);
        object.bindTex(0);
        before.bindTex(1);
        drawFullscreen();
        state_[size_t(n & 1)].bind();
        step_.use();
        step_.set("drawn", 0);
        step_.set("state", 1);
        step_.set("pixel", 1.0f / 320.0f);
        drawn_.bindTex(0);
        before.bindTex(1);
        drawFullscreen();
    }

    Object object_;
    EnvAxes axes_;
    std::vector<Vertex> vertices_;
    std::vector<Corner> corners_;
    const Texture* map_ = nullptr;
    std::array<const Texture*, 6> text_{};
    std::array<Texture, 6> ownText_;
    Texture ownMap_, ramp_;
    Shader objectShader_, over_, step_, show_;
    Target drawn_;                               // the object over the blurred buffer
    std::array<Target, 2> state_;                // of an even and of an odd frame: the blurred buffer, the average
    int done_ = -1;                              // the frame the newer state is of
};
REGISTER_SCENE(Credits, "p04");
}  // namespace
