// Part 07 (overlay file 7, entry 0x15e80): a hairy brown blob, one environment-mapped object, comes in from above, turns,
// and at the end shrinks into the distance while the palette fades to black. fashion/re/notes-p07-p08.md.
//
// Each frame is mixed with the picture on the screen, a quarter new and three quarters old (0xe91f): the noise of the map is
// drawn out along the motion, which makes the hairs. The part's mode shows 133 1/3 lines of three scan lines each, and its
// variant of project (0x10764) makes y 5/8 as high for it.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "demo.h"
#include "exe.h"
#include "fashion/engine.h"
#include "scenes/p07_feedback.h"

namespace {
using namespace fashion;

constexpr uint32_t kHeader = 0x825c, kAxes = 0x15a7c, kPalette = 0x160e0, kMap = 0x163e0;
constexpr int kMapBytes = 256 * 195, kColours = 64;
constexpr float kRows = 400.0f / 3.0f;                       // the lines the mode shows (CRTC register 9 = 2)
constexpr double kTimer = 1193182.0 / 0x4295 / kRefreshHz;   // timer interrupts per refresh (main 0x603d sets the divisor)
// refreshes from the music positions the part waits for to t = 0 and to the start of the end (measured from the capture)
constexpr double kFirst = 1.4, kLeave = 0.2;
constexpr int kSteps = 3;                                    // of the feedback, per refresh
constexpr int kHistory = 60 * kSteps;                        // (3/4)^60 is 3e-8
constexpr int kStateWidth = 1920;                            // pixels of the feedback, at most
constexpr int kLast = 39;                                    // frames of the end: then z is below -0xc00

class Blob : public Scene {
public:
    void init(Ctx& c) override {
        const ProgramImage& p = c.exe->part(7);
        object_ = readObject(p, kHeader);
        axes_ = readEnvAxes(p, kAxes);
        map_ = levelMap(c, "p07_hair", p.bytes(kMap, kMapBytes), ownMap_);
        std::vector<float> rgba;
        for (const Vec3& v : ramp(readPalette(p.bytes(kPalette, kColours * 3)))) rgba.insert(rgba.end(), {v.x, v.y, v.z, 1.0f});
        palette_.createRaw(kColours, 1, GL_RGBA32F, GL_RGBA, GL_FLOAT, rgba.data());
        fade_.build(kFullscreenVS, R"(
out vec4 o;
uniform sampler2D old;
uniform vec3 weights;   // keep, add, loss
void main() { o = vec4(max(weights.x * texelFetch(old, ivec2(gl_FragCoord.xy), 0).r - weights.z, 0.0), 0.0, 0.0, 1.0); }
)", "p07 fade");
        blob_.build(painterVS(), R"(
in vec2 uv;
in float a;
out vec4 o;
uniform sampler2D old, map;
uniform vec3 weights;
void main() {
    float v = weights.x * texelFetch(old, ivec2(gl_FragCoord.xy), 0).r + weights.y * texture(map, uv).r - weights.z;
    o = vec4(max(v, 0.0), 0.0, 0.0, 1.0);
}
)", "p07 blob");
        show_.build(kFullscreenVS, R"(
in vec2 uv;
out vec4 o;
uniform sampler2D older, newer, palette;
uniform float between, light;
void main() {
    float v = mix(texture(older, uv).r, texture(newer, uv).r, between);
    o = vec4(texture(palette, vec2((v + 0.5) / 64.0, 0.5)).rgb * light, 1.0);
}
)", "p07 show");
    }

    void render(Ctx& c, double r) override {
        const double first = c.musicAt(0x13, 0x3a) + kFirst;
        const double leave = c.musicAt(0x17, 0x28) + kLeave;   // the object starts to leave
        const double x = std::min(r, leave + kLast) - first;
        if (x <= 0) return;
        const int w = std::min(c.out->w, kStateWidth);
        trail_.resize(w, c.out->h * w / c.out->w, GL_R32F);
        const float between = trail_.advance(x * kSteps, 1, kHistory, [&](int n, const Target& from, const Target& to) {
            step(c, n, first, leave, from, to);
        });
        c.out->bind();
        setBlend(Blend::None);
        show_.use();
        show_.set("older", 0);
        show_.set("newer", 1);
        show_.set("palette", 2);
        show_.set("between", between);
        show_.set("light", light(r - leave));
        trail_.older().bindTex(0);
        trail_.newer().bindTex(1);
        palette_.bind(2);
        drawFullscreen();
    }

private:
    // The palette is a smooth ramp rounded to 6 bits; the rounding would show as contours of another hue, so each colour is
    // the weighted mean of its neighbours (as many on either side, which leaves the ends and the slope as they are).
    static std::vector<Vec3> ramp(const Palette& pal) {
        std::vector<Vec3> out;
        for (int i = 0; i < kColours; i++) {
            const int reach = std::min({5, i, kColours - 1 - i});
            Vec3 sum;
            float weights = 0;
            for (int d = -reach; d <= reach; d++) {
                const float w = float(reach + 1 - std::abs(d));
                sum = sum + pal[size_t(i + d)] * w;
                weights += w;
            }
            out.push_back(sum * (1 / weights));
        }
        return out;
    }

    // palFade's level is -z / 12 of the frame that is being drawn, which is on the screen a refresh later.
    static float light(double gone) {
        gone = std::min(gone + 1, double(kLast));
        const double level = gone < 1 ? std::max(gone, 0.0) * (0x78 + 75) / 12 : (0x78 + 75 * gone) / 12;
        return float(1.0 - std::min(level, 256.0) / 256);
    }

    void step(Ctx& c, int n, double first, double leave, const Target& from, const Target& to) {
        const double x = double(n) / kSteps, t = x * kTimer, gone = std::max(0.0, first + x - leave);
        Pose pose;
        pose.angle = Vec3(4, 8, 6) * float(t);
        pose.post = Vec3(0, 0, float(-0x78 - 75 * gone));
        pose.cy = 0;
        std::vector<Vertex> v;
        transform(object_, 0, int(object_.verts.size()), pose, &axes_, v);
        const float cy = float(std::min(66.0, -85 + t));
        for (Vertex& w : v) w.y = w.y * (5.0f / 8.0f) / float(kAspect) + cy;
        const Mix m(3, kSteps);
        to.bind();
        setBlend(Blend::None);
        from.bindTex(0);
        map_->bind(1);
        for (const Shader* s : {&fade_, &blob_}) {
            s->use();
            s->set("old", 0);
            s->set("map", 1);
            s->set("weights", m.keep, m.add, m.loss);
            if (s == &fade_) drawFullscreen();
            else c.shared<FaceDrawer>().draw(blob_, to, kRows, n, object_, v);
        }
    }

    Object object_;
    EnvAxes axes_;
    const Texture* map_ = nullptr;
    Texture ownMap_, palette_;
    Shader fade_, blob_, show_;
    Trail trail_;
};
REGISTER_SCENE(Blob, "p07");
}  // namespace
