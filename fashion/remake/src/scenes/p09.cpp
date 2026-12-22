// Part 09, the head (overlay file 9, entry 0x35004): squares grow until they show a purple picture with painted curls of hair
// (0x344ac); an environment-mapped head flies along a path (0x34a08), shakes, and grows and loses long spikes (the morph
// 0x34e56); then it splits into two halves that fly apart while everything fades to white, and the white fades to black.
// fashion/re/notes-p09-p10.md.
//
// Two clocks: the timer's ticks since the reveal ended (the paths, the morph, the fade), and the frames drawn (the shaking),
// one per refresh. The timer runs at 70 Hz, a little slower than the refresh, so the program loses a tick now and then.
#include <algorithm>
#include <cmath>

#include <SDL3/SDL.h>

#include "demo.h"
#include "exe.h"
#include "fashion/engine.h"

namespace {
using namespace fashion;

constexpr uint32_t kBackground = 0x3578c, kPalette = 0x4518c, kFadePalette = 0x3548c, kMap = 0x4548c;
constexpr int kMapW = 256, kMapH = 195;
constexpr uint32_t kSquares = 0x3418c;                     // 160 records: byte countdown, dword screen offset
constexpr int kCols = 16, kRows = 10;                      // of 20x20 pixels; a square grows by 4 pixels per step
constexpr uint32_t kHeadHeader = 0xa16c, kHalvesHeader = 0x217a0;
constexpr int kLeftHalf = 0x1d0, kRightHalf = 0x176;       // vertices of the two halves (0x3532a, 0x35347)
constexpr int kSpikesFrom = 4;                             // the path's key from which the morph runs (0x35144)
constexpr double kShakeStep = 0x16, kShake = 4096 / 32;    // the shaking angle: per frame, and its amplitude

// Refreshes from main's call (capture): the reveal's step 0, a step every 3 refreshes; the head's first picture.
constexpr double kReveal = -0.14, kRevealStep = 3, kHead = 120.86;
// The timer: ticks per refresh, and its phase at the head's first picture (the best fit of the counts in the capture).
constexpr double kTimer = 1193182.0 / 0x4295 / kRefreshHz, kTimerPhase = 0.4;
constexpr double kFade = 4.0 / 256.0;                      // the fade to white, per tick; it starts a tick before the split
constexpr double kWhite = 7, kBlack = 63;                  // refreshes: all white, then its fade to black

const char* kRevealFS = R"(
in vec2 uv;                           // y up
out vec4 o;
uniform sampler2D picture, start;     // start: a square's first step, row 0 at the top
uniform float step;                   // steps, fractional
uniform float pixel;                  // picture pixels per pixel of the target
void main() {
    vec2 p = vec2(uv.x * 320.0, (1.0 - uv.y) * 200.0);
    ivec2 cell = ivec2(p / 20.0);
    float half_ = clamp(2.0 * (step - texelFetch(start, cell, 0).r * 255.0 + 1.0), 0.0, 10.0);
    vec2 d = abs(p - (vec2(cell) + 0.5) * 20.0);
    vec2 inside = clamp((vec2(half_) - d) / vec2(pixel, pixel * 200.0 / 240.0) + 0.5, 0.0, 1.0);
    float k = half_ >= 10.0 ? 1.0 : half_ <= 0.0 ? 0.0 : inside.x * inside.y;
    o = vec4(texture(picture, p / vec2(320.0, 200.0)).rgb * k, 1.0);
}
)";
// The fade uses a second palette, whose darkest colours are lighter.
const char* kLiftedFS = R"(
in vec2 uv;
in float a;
out vec4 o;
uniform sampler2D tex;
uniform vec3 tint, darkest;
void main() { o = vec4(max(texture(tex, uv).rgb, darkest) * tint * a, a); }
)";

// A path: records of six words, three angles and a position; [speed] / 1024 of a key per tick.
struct Path {
    struct Key { Vec3 angle, post; };
    std::vector<Key> keys;
    double speed = 0;

    void read(const ProgramImage& p, uint32_t at, int count, double speedPerTick) {
        auto word = [&](int i) { return float(p.s16(at + uint32_t(i) * 2)); };
        for (int k = 0; k < count; k++)
            keys.push_back({Vec3(word(k * 6), word(k * 6 + 1), word(k * 6 + 2)),
                            Vec3(word(k * 6 + 3), word(k * 6 + 4), word(k * 6 + 5))});
        speed = speedPerTick / 1024.0;
    }
    double ticks() const { return double(keys.size() - 1) / speed; }   // to the last key
    Pose at(double t) const {
        const double x = std::clamp(t * speed, 0.0, double(keys.size() - 1));
        const size_t i = std::min(size_t(x), keys.size() - 2);
        const float f = float(x - double(i));
        Pose pose;
        pose.angle = keys[i].angle * (1 - f) + keys[i + 1].angle * f;
        pose.post = keys[i].post * (1 - f) + keys[i + 1].post * f;
        return pose;
    }
};

struct Shape { std::vector<Vec3> verts, normals; };

class Head : public Scene {
public:
    void init(Ctx& c) override {
        const ProgramImage& p = c.exe->part(9);
        head_ = readObject(p, kHeadHeader);
        halves_ = readObject(p, kHalvesHeader);
        axes_ = readEnvAxes(p, 0x33c40);
        cx_ = p.s16(0x2c2a8);
        cy_ = p.s16(0x2c2aa);
        path_.read(p, 0x34968, p.s32(0x349f8) / 12, p.s32(0x34a00));
        left_.read(p, 0x34b4c, 4, p.s32(0x34bb4));
        right_.read(p, 0x34b80, 4, p.s32(0x34bb4));
        readMorph(p);
        const Palette pal = readPalette(p.bytes(kPalette, 768));
        darkest_ = readPalette(p.bytes(kFadePalette, 3))[0];
        map_ = &c.pictures->colours("p09_head", p.bytes(kMap, kMapW * kMapH), kMapW, kMapH, pal, false);
        background_ = c.pictures->redraw("p09_background");
        if (!background_)
            background_ = &c.pictures->original("p09_background", p.bytes(kBackground, 320 * 200), 320, 200, pal, false);
        std::vector<uint8_t> start;
        for (uint32_t i = 0; i < uint32_t(kCols * kRows); i++) start.push_back(uint8_t(p.u8(kSquares + 5 * i) - 4));
        start_.createRaw(kCols, kRows, GL_R8, GL_RED, GL_UNSIGNED_BYTE, start.data(), false);
        if (!reveal_.build(kFullscreenVS, kRevealFS, "p09 reveal")) SDL_Log("part 09's reveal shader failed");
        if (!lifted_.build(painterVS(), kLiftedFS, "p09 fade")) SDL_Log("part 09's fade shader failed");
    }

    void render(Ctx& c, double r) override {
        const double frame = r - c.part->start - kHead, t = frame * kTimer + kTimerPhase;
        // The path is over at the first whole tick past its last key; the picture of that tick still shows the whole head.
        const double end = std::ceil(path_.ticks()), fade = std::clamp((t - end + 1) * kFade, 0.0, 1.0);
        if (frame < 0) {
            reveal(c, (r - c.part->start - kReveal) / kRevealStep);
        } else if (fade < 1) {
            c.drawTexture(background_->id, 0, 0, 320, 200);
            const float lift = float(std::clamp(t - end + 1, 0.0, 1.0));
            if (t < end + 1) head(c, t, frame + 1, lift);
            else halves(c, t - end, frame + 1, lift);
            setBlend(Blend::Alpha);
            c.rect(0, 0, 320, 200, Vec3(1, 1, 1), float(fade));
            setBlend(Blend::None);
        } else {
            const double white = (end - 1 + 1 / kFade - kTimerPhase) / kTimer;
            const float level = float(std::clamp(1 - (frame - white - kWhite) / kBlack, 0.0, 1.0));
            c.clear(Vec3(level, level, level));
        }
    }

private:
    // The two shapes and the order they follow each other in (0x34e2a: numbers of shapes, -1 = from the start again).
    void readMorph(const ProgramImage& p) {
        for (uint32_t i = 0; i < 2; i++) {
            const uint32_t shape = p.u32(0x34e3e + 4 * i), verts = p.u32(shape), normals = p.u32(shape + 4);
            auto vec = [&](uint32_t a) { return Vec3(p.s16(a), p.s16(a + 2), p.s16(a + 4)); };
            for (uint32_t v = 0; v < uint32_t(head_.verts.size()); v++) {
                shapes_[i].verts.push_back(vec(verts + 6 * v));
                shapes_[i].normals.push_back(vec(normals + 6 * v) * 0.5f);
            }
        }
        for (uint32_t a = 0x34e2a; p.s32(a) >= 0; a += 4) order_.push_back(size_t(p.s32(a)));
        morphSpeed_ = p.s32(0x34e4e) / 512.0;
    }

    void morph(double t) {
        // It takes the next pair of shapes each time its phase wraps, once the path has reached key kSpikesFrom.
        const double released = std::ceil(kSpikesFrom / path_.speed);
        const double x = t * morphSpeed_, stage = std::floor(x), rest = std::floor(released * morphSpeed_);
        const size_t n = order_.size(), i = stage > rest ? size_t(stage - rest) % n : 0;
        const Shape &a = shapes_[order_[i]], &b = shapes_[order_[(i + 1) % n]];
        const float f = float(x - stage);
        for (size_t v = 0; v < head_.verts.size(); v++) {
            head_.verts[v] = a.verts[v] * (1 - f) + b.verts[v] * f;
            head_.normals[v] = a.normals[v] * (1 - f) + b.normals[v] * f;
        }
    }

    // `frame`: frames drawn; the shaking steps with them.
    Pose pose(const Path& path, double t, double frame) const {
        Pose q = path.at(t);
        q.angle.y += float(kShake * std::sin(frame * kShakeStep * 2 * double(kPi) / kTurn));
        q.cx = cx_;
        q.cy = cy_;
        return q;
    }

    void reveal(Ctx& c, double step) {
        setBlend(Blend::None);
        reveal_.use();
        reveal_.set("picture", 0);
        reveal_.set("start", 1);
        reveal_.set("step", float(step));
        reveal_.set("pixel", 320.0f / float(c.out->w));
        background_->bind(0);
        start_.bind(1);
        drawFullscreen();
    }

    // `lift`: how much of the fade's palette is in.
    void head(Ctx& c, double t, double frame, float lift) {
        morph(t);
        std::vector<Vertex> v;
        transform(head_, 0, int(head_.verts.size()), pose(path_, t, frame), &axes_, v);
        draw(c, head_, v, lift);
    }

    void halves(Ctx& c, double t, double frame, float lift) {
        std::vector<Vertex> v;
        transform(halves_, 0, kLeftHalf, pose(left_, t, frame), &axes_, v);
        transform(halves_, kLeftHalf, kRightHalf, pose(right_, t, frame), &axes_, v);
        draw(c, halves_, v, lift);
    }

    void draw(Ctx& c, const Object& object, const std::vector<Vertex>& v, float lift) {
        std::vector<Corner> tris;
        for (int f : visibleFaces(object.faces, v)) addFace(tris, object.faces[size_t(f)], v);
        lifted_.use();
        lifted_.set("darkest", darkest_ * lift);
        Painter::Options o;
        o.shader = &lifted_;
        c.shared<Painter>().draw(*c.out, tris, {{map_, kMapW, kMapH, 0, tris.size()}}, o);
    }

    Object head_, halves_;
    EnvAxes axes_;
    float cx_ = 160, cy_ = 100;
    Path path_, left_, right_;
    Shape shapes_[2];
    std::vector<size_t> order_;
    double morphSpeed_ = 0;
    Vec3 darkest_;
    const Texture *map_ = nullptr, *background_ = nullptr;
    Texture start_;
    Shader reveal_, lifted_;
};
REGISTER_SCENE(Head, "p09");
}  // namespace
