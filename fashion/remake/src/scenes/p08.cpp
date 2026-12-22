// Part 08 (overlay file 8, entry 0x10448): three soft lights, a red, a green and a blue one, wander over the screen and mix;
// at the end they go out one after the other. fashion/re/notes-p07-p08.md.
//
// Each light is a spiky object with the picture of a glow mapped on it, drawn into a picture of 80 x 128 cells. Every frame a
// light's picture is made from an eighth of the new object and seven eighths of the last picture, which 0x10009 enlarges by
// 8/7 around a wandering centre: the edges stream outwards and fade. The original shows the three pictures in 256 colours by
// giving every third scan line to one light, in another order every frame, so that the eye adds them up. The remake shows
// that sum: the mean of the three lines' light.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "demo.h"
#include "exe.h"
#include "fashion/engine.h"
#include "scenes/p07_feedback.h"

namespace {
using namespace fashion;

constexpr uint32_t kHeader = 0x9ef8, kAxes = 0xf8e0, kMap = 0x10da4;
constexpr int kMapBytes = 256 * 195;
constexpr float kCols = 80, kRows = 128;                   // the cells of a light's picture: 4 pixels by 3 scan lines
constexpr float kTop = 8.5f, kLines = 384;                 // where the 400 scan lines show it
constexpr int kSteps = 3;                                  // of the feedback, per refresh
constexpr int kHistory = 100 * kSteps;                     // (7/8)^100 is 2e-6
constexpr int kStateWidth = 960;                           // pixels of the lights' pictures, at most: they are soft
// refreshes from the music positions the part waits for to the first frame and to the start of the end (measured)
constexpr double kFirst = -0.5, kLeave = 0.1;
constexpr double kFadeStep = 8, kFadeStart = 4, kFadeLength = 32;   // palFade's level per refresh; refreshes between lights

// Everything turns by a constant per frame (0x105eb..0x10730; 2048 is a full turn).
constexpr int kWobble[3] = {0x18, 0xe, 0x16};
struct Light {
    int turn[3];          // the object's own turning, to which 128 sin(wobble) is added
    int x, y;             // the object's centre: 16 sin() around the middle of the screen
    int shiftX, shiftY;   // the feedback's centre
};
constexpr int kX[3] = {0x1c, 0x18, -0x1a}, kY[3] = {0x14, -0x16, 0x1a};
constexpr Light kLights[3] = {
    {{0x14, 0x12, -0x1a}, kX[0], kY[0], kX[1], kY[2]},
    {{0xe, -0x18, 0x14}, kX[1], kY[1], kX[2], kY[0]},
    {{0x1e, -0x16, -0x1c}, kX[2], kY[2], kX[0], kY[1]},
};
float wave(int turn, double n) { return float(std::sin(turn * n * 2.0 * 3.14159265358979323846 / kTurn)); }

class Lights : public Scene {
public:
    void init(Ctx& c) override {
        const ProgramImage& p = c.exe->part(8);
        object_ = readObject(p, kHeader);
        axes_ = readEnvAxes(p, kAxes);
        map_ = levelMap(c, "p08_glow", p.bytes(kMap, kMapBytes), ownMap_);
        // the old pictures where the enlargement puts them; the centre of light i, in uv
        const std::string old = R"(
uniform sampler2D old, map;
uniform vec2 centre0, centre1, centre2, size;
uniform float scale, keep, add, loss;
float at(vec2 centre, int light) { return texture(old, centre + (gl_FragCoord.xy / size - centre) * scale)[light]; }
vec3 kept() { return vec3(at(centre0, 0), at(centre1, 1), at(centre2, 2)) * keep - loss; }
)";
        zoom_.build(kFullscreenVS, old + R"(
out vec4 o;
void main() { o = vec4(max(kept(), 0.0), 1.0); }
)", "p08 zoom");
        object3_.build(painterVS(), old + R"(
in vec2 uv;
in float a;
out vec4 o;
void main() { o = vec4(max(kept() + add * texture(map, uv).r, 0.0), 1.0); }
)", "p08 object");
        show_.build(kFullscreenVS, R"(
in vec2 uv;
out vec4 o;
uniform sampler2D older, newer;
uniform float between, top, lines;
uniform vec3 light;                       // the palette's fade of the three lights
const float kGamma = 2.2;
// 0x10351's palettes: 64 levels of each light, its own colour and some of the other two (display values, here as light)
const vec3 kRed = pow(vec3(0x100, 0x79, 0x8e) / 256.0 / 63.0, vec3(kGamma));
const vec3 kGreen = pow(vec3(0x8e, 0x100, 0x79) / 256.0 / 63.0, vec3(kGamma));
const vec3 kBlue = pow(vec3(0x79, 0x8e, 0x100) / 256.0 / 63.0, vec3(kGamma));
void main() {
    float line = (1.0 - uv.y) * 400.0 - top;
    vec2 at = vec2(uv.x, 1.0 - line / lines);
    // a third of the screen shines in each light's colour: the eye adds light, not display values
    vec3 v = pow(mix(texture(older, at).rgb, texture(newer, at).rgb, between) * light, vec3(kGamma));
    vec3 sum = kRed * v.r + kGreen * v.g + kBlue * v.b;
    float inside = clamp(line + 0.5, 0.0, 1.0) * clamp(lines + 0.5 - line, 0.0, 1.0);
    o = vec4(pow(sum / 3.0 * inside, vec3(1.0 / kGamma)), 1.0);
}
)", "p08 show");
    }

    void render(Ctx& c, double r) override {
        const double first = c.musicAt(0x18, 0) + kFirst, leave = c.musicAt(0x19, 0x2d) + kLeave;
        if (r <= first) return;
        const int w = std::min(c.out->w, kStateWidth);
        trail_.resize(w, int(std::lround(w * 0.75 * kLines / 400)), GL_RGBA32F);
        const float between = trail_.advance((r - first) * kSteps, 1, kHistory, [&](int n, const Target& from, const Target& to) {
            step(c, n, from, to);
        });
        c.out->bind();
        setBlend(Blend::None);
        show_.use();
        show_.set("older", 0);
        show_.set("newer", 1);
        show_.set("between", between);
        show_.set("top", kTop);
        show_.set("lines", kLines);
        show_.set("light", light(r - leave), light(r - leave - kFadeLength), light(r - leave - 2 * kFadeLength));
        trail_.older().bindTex(0);
        trail_.newer().bindTex(1);
        drawFullscreen();
    }

private:
    static float light(double since) { return float(1 - std::clamp(since * kFadeStep + kFadeStart, 0.0, 256.0) / 256); }

    // Step n of the feedback: the old pictures, enlarged, and the three objects on them, each in its light's channel.
    void step(Ctx& c, int n, const Target& from, const Target& to) {
        const double frame = double(n) / kSteps;
        const Mix m(7, kSteps);
        to.bind();
        setBlend(Blend::None);
        from.bindTex(0);
        map_->bind(1);
        for (const Shader* s : {&zoom_, &object3_}) {
            s->use();
            s->set("old", 0);
            s->set("map", 1);
            s->set("size", float(to.w), float(to.h));
            s->set("scale", float(std::pow(7.0 / 8.0, 1.0 / kSteps)));
            s->set("keep", m.keep);
            s->set("add", m.add);
            s->set("loss", m.loss);
            const char* const centre[3] = {"centre0", "centre1", "centre2"};
            for (int i = 0; i < 3; i++)   // the fixed point of x' = 7/8 x + 5 + 4 sin(), and of y' = 7/8 y + 8 + 4 sin()
                s->set(centre[i], (40 + 32 * wave(kLights[i].shiftX, frame)) / kCols,
                       1 - (64 + 32 * wave(kLights[i].shiftY, frame)) / kRows);
            if (s == &zoom_) drawFullscreen();
        }
        for (int i = 0; i < 3; i++) {
            std::vector<Vertex> v = object(frame, kLights[i]);
            gl::ColorMask(i == 0, i == 1, i == 2, GL_FALSE);
            c.shared<FaceDrawer>().draw(object3_, to, kRows, n, object_, v);
        }
        gl::ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }

    std::vector<Vertex> object(double n, const Light& l) const {
        Pose pose;
        float angle[3];
        for (int k = 0; k < 3; k++) angle[k] = float(std::fmod(l.turn[k] * n, kTurn)) + 128 * wave(kWobble[k], n);
        pose.angle = Vec3(angle[0], angle[1], angle[2]);
        pose.cx = 159.5f + 16 * wave(l.x, n);   // half a pixel of the original's: it drops the fractions twice
        pose.cy = 0;
        const float cy = 65.5f + 16 * wave(l.y, n);
        std::vector<Vertex> v;
        transform(object_, 0, int(object_.verts.size()), pose, &axes_, v);
        for (Vertex& q : v) q.y = q.y * (5.0f / 8.0f) / float(kAspect) + cy;   // project's variant 0xbf30
        return v;
    }

    Object object_;
    EnvAxes axes_;
    const Texture* map_ = nullptr;
    Texture ownMap_;
    Shader zoom_, object3_, show_;
    Trail trail_;
};
REGISTER_SCENE(Lights, "p08");
}  // namespace
