// Part 7 of Contrast (routine 0x16644, contrast/re/notes-scenes.md section 7): the edges of line3.3dm (a star-shaped
// object, a sphere of rings, beams, a ring tunnel) drawn as light-blue lines into a picture that is zoomed about the
// screen's centre, smeared and darkened by itself once per refresh: glowing edges with trails streaming outward, on
// black, through bump9.gif's blue ramp.
//
// Ports: the set-up 0x16644 .. 0x1682e (the palette, the .3dm, the block and fade tables), the frame loop
// 0x1682e .. 0x16988 (the engine calls 0x1689a .. 0x16951 with sort mode 0), the wireframe 0x1421c, the line drawer
// 0x145f4 and the feedback 0x169b0.
//
// The state: S(1) is black; S(k + 1) = feedback(S(k) with the edges of animation frame k - 1 drawn in), and counter c
// shows S(c). It is stepped once per refresh (the capture draws one frame per refresh all through the part), replayed
// from the part's start after a backwards seek, and blended between S(n) and S(n + 1) by the fraction of a refresh.
//
// Evaluated exactly instead of the original's shortcuts:
//  - a value buffer at the output's resolution (the palette index as a float, 0..127) instead of 320 x 200 indices;
//  - the zoom per pixel: the feedback reads at p + ((150 - x) / 20, (110 - y) / 20) (VGA coordinates; a magnification
//    of 20/19 per step about the screen's centre once the 2-tap average's half-pixel shift is added) instead of whole
//    pixels per 20 x 20 block; both taps (that point and the one 1 pixel right, 1 row up) read filtered; the average
//    minus 5 without the floor;
//  - the edges clipped at the near plane z = 16 and projected in float (engine.h; the original projects a vertex
//    behind the camera as if at z = 64), drawn as anti-aliased strokes as wide as the 5-pixel plus pen (3 pixels
//    along the axes, 2.8 diagonally) instead of integer Bresenham steps;
//  - the value shown through the ramp (entries 0..127) with interpolation between entries.
#include <algorithm>
#include <climits>
#include <cmath>
#include <vector>

#include <SDL3/SDL.h>

#include "contrast/engine.h"
#include "demo.h"
#include "exe.h"

namespace {

constexpr uint32_t kPaletteName = 0x3a438;   // bump9.gif: the palette (set whole, no fade)
constexpr uint32_t kModelName = 0x3a444;     // line3.3dm
constexpr int kSortMode = 0;                 // 0x13c40's EDX (the order does not matter for lines)
constexpr float kColour = 127;               // 0x1421c: the lines' colour 0x7f
constexpr float kFade = 5;                   // 0x169b0's table: both index bytes - 5, clamped at 0
constexpr float kBlock = 20;                 // 0x169b0: 16 x 10 blocks of 20 x 20 pixels, block (bx, by) read from
constexpr float kZoomX = 150, kZoomY = 110;  // (7 - bx, 5 - by) further: per pixel ((150 - x) / 20, (110 - y) / 20)

const char* kLinesVS = R"(
layout(location = 0) in vec2 aPos;     // VGA coordinates
layout(location = 1) in vec4 aLocal;   // along, across (VGA units), half length, half width
out vec4 vLocal;
void main() {
    gl_Position = vec4(aPos.x / 160.0 - 1.0, 1.0 - aPos.y / 100.0, 0.0, 1.0);
    vLocal = aLocal;
}
)";
const char* kLinesFS = R"(
in vec4 vLocal;
uniform float uPx;      // VGA units per output pixel
uniform float uValue;
out vec4 o;
void main() {
    float a = clamp((vLocal.z - abs(vLocal.x)) / uPx + 0.5, 0.0, 1.0);
    float b = clamp((vLocal.w - abs(vLocal.y)) / uPx + 0.5, 0.0, 1.0);
    o = vec4(uValue * a * b, 0.0, 0.0, 1.0);
}
)";
const char* kFeedbackFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D uOld;    // S(k)
uniform sampler2D uLines;  // the edges of the step
uniform vec4 uZoom;        // x0, y0, block, fade
float at(vec2 q) {
    vec2 t = vec2(q.x / 320.0, 1.0 - q.y / 200.0);
    return max(texture(uOld, t).r, texture(uLines, t).r);
}
void main() {
    vec2 p = vec2(uv.x * 320.0, (1.0 - uv.y) * 200.0);
    vec2 q = p + (uZoom.xy - p) / uZoom.z;
    o = vec4(max(0.5 * (at(q) + at(q + vec2(1.0, -1.0))) - uZoom.w, 0.0), 0.0, 0.0, 1.0);
}
)";
const char* kShowFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D uA, uB;  // S(n), S(n + 1)
uniform sampler2D uPal;    // bump9.gif's colours
uniform float uFrac;
void main() {
    vec2 t = vec2(uv.x, uv.y);
    float v = clamp(mix(texture(uA, t).r, texture(uB, t).r, uFrac), 0.0, 254.0);
    int i = int(floor(v));
    vec3 c = mix(texelFetch(uPal, ivec2(i, 0), 0).rgb, texelFetch(uPal, ivec2(i + 1, 0), 0).rgb, v - float(i));
    o = vec4(c, 1.0);
}
)";

class Wireframe : public Scene {
    contrast::Model3D model_;
    contrast::View3D view_;
    Texture pal_;
    Shader lines_, feedback_, show_;
    Target state_[2], edges_;
    int cur_ = 0;            // state_[cur_] = S(done_), state_[1 - cur_] = S(done_ - 1)
    int done_ = INT_MIN;
    unsigned vao_ = 0, vbo_ = 0;
    std::vector<float> verts_;

    // The strokes of the edges of the faces 0x13c40 lists at animation frame F (0x1421c: a-b if flags & 4, c-b if
    // flags & 2, a-c if flags & 1), clipped at the near plane.
    void buildLines(int F) {
        verts_.clear();
        contrast::transform(model_, contrast::pose(model_, F), view_);
        auto stroke = [&](contrast::V3 p, contrast::V3 q) {
            if (p.z < contrast::kNear && q.z < contrast::kNear) return;
            if (p.z < contrast::kNear) std::swap(p, q);
            if (q.z < contrast::kNear) q = p + (q - p) * ((p.z - contrast::kNear) / (p.z - q.z));
            const double x0 = contrast::screenX(p), y0 = contrast::screenY(p);
            const double x1 = contrast::screenX(q), y1 = contrast::screenY(q);
            double dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
            if (len < 1e-6) return;   // a line of length 0 draws nothing
            dx /= len;
            dy /= len;
            const double ac = std::abs(dx), as = std::abs(dy);
            // the plus pen's extent across and along the line: the larger of its two bars' supports
            const double halfW = std::max(1.5 * as + 0.5 * ac, 0.5 * as + 1.5 * ac);
            const double halfL = 0.5 * len + std::max(1.5 * ac + 0.5 * as, 0.5 * ac + 1.5 * as);
            const double grow = 1.0;   // one original pixel around the stroke for the anti-aliased edge
            const double ea = halfL + grow, ew = halfW + grow;
            const double cx = 0.5 * (x0 + x1), cy = 0.5 * (y0 + y1);
            const double corner[4][2] = {{-ea, -ew}, {ea, -ew}, {ea, ew}, {-ea, ew}};
            for (int k : {0, 1, 2, 0, 2, 3}) {
                const double a = corner[k][0], w = corner[k][1];
                const float v[6] = {float(cx + a * dx - w * dy), float(cy + a * dy + w * dx), float(a), float(w),
                                    float(halfL), float(halfW)};
                verts_.insert(verts_.end(), v, v + 6);
            }
        };
        for (const contrast::ListedFace& lf : contrast::faceList(model_, view_, kSortMode)) {
            const contrast::Model3D::Face& f = model_.objs[size_t(lf.obj)].f[size_t(lf.face)];
            const std::vector<contrast::V3>& p = view_.objs[size_t(lf.obj)].p;
            const int flags = f.word & 0xff;
            if (flags & 4) stroke(p[size_t(f.a)], p[size_t(f.b)]);
            if (flags & 2) stroke(p[size_t(f.c)], p[size_t(f.b)]);
            if (flags & 1) stroke(p[size_t(f.a)], p[size_t(f.c)]);
        }
    }

    // One iteration of the loop: S(k + 1) = feedback(S(k) with the edges of frame k - 1).
    void step(int k) {
        buildLines(k - 1);
        edges_.bind();
        gl::ClearColor(0, 0, 0, 0);
        gl::Clear(GL_COLOR_BUFFER_BIT);
        if (!verts_.empty()) {
            setBlend(Blend::Max);
            lines_.use();
            lines_.set("uPx", 320.0f / float(edges_.w));
            lines_.set("uValue", kColour);
            gl::BindVertexArray(vao_);
            gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
            gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(verts_.size() * sizeof(float)), verts_.data(), GL_STREAM_DRAW);
            gl::DrawArrays(GL_TRIANGLES, 0, GLsizei(verts_.size() / 6));
            gl::BindVertexArray(0);
        }
        setBlend(Blend::None);
        Target& src = state_[cur_];
        Target& dst = state_[1 - cur_];
        dst.bind();
        feedback_.use();
        feedback_.set("uOld", 0);
        feedback_.set("uLines", 1);
        feedback_.set("uZoom", kZoomX, kZoomY, kBlock, kFade);
        src.bindTex(0);
        edges_.bindTex(1);
        drawFullscreen();
        gl::ActiveTexture(GL_TEXTURE0);
        cur_ = 1 - cur_;
    }

    // Makes state_[cur_] = S(target) and state_[1 - cur_] = S(target - 1) (target >= 2).
    void advance(Ctx& c, int target) {
        const int w = c.out->w, h = c.out->h;
        if (state_[0].w != w || state_[0].h != h) {
            for (Target& t : state_) t.create(w, h, false, GL_R16F);
            edges_.create(w, h, false, GL_R16F);
            done_ = INT_MIN;
        }
        if (done_ == INT_MIN || target < done_) {   // S(0) = S(1) = the cleared buffer
            for (Target& t : state_) {
                t.bind();
                gl::ClearColor(0, 0, 0, 0);
                gl::Clear(GL_COLOR_BUFFER_BIT);
            }
            done_ = 1;
        }
        while (done_ < target) step(done_++);
        c.out->bind();
    }

public:
    ~Wireframe() override {
        if (vbo_) gl::DeleteBuffers(1, &vbo_);
        if (vao_) gl::DeleteVertexArrays(1, &vao_);
    }

    void init(Ctx& c) override {
        const contrast::Indexed& pic = c.pictures->indexed(c.exe->cstr(kPaletteName));
        pal_ = contrast::uploadPalette(contrast::toColours(pic.pal));
        std::string err;
        if (!model_.load(*c.exe, c.exe->cstr(kModelName), pic.pal, &err)) SDL_Log("wireframe: %s", err.c_str());
        lines_.build(kLinesVS, kLinesFS, "wireframe lines");
        feedback_.build(kFullscreenVS, kFeedbackFS, "wireframe feedback");
        show_.build(kFullscreenVS, kShowFS, "wireframe show");
        gl::GenVertexArrays(1, &vao_);
        gl::GenBuffers(1, &vbo_);
        gl::BindVertexArray(vao_);
        gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
        gl::VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
        gl::VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(2 * sizeof(float)));
        gl::EnableVertexAttribArray(0);
        gl::EnableVertexAttribArray(1);
        gl::BindVertexArray(0);
    }

    void render(Ctx& c, double r) override {
        const double cnt = c.counter(r);
        if (cnt < 1) return;   // the set-up and the sync wait: the cleared buffer, black
        const Steps s = stepsOf(cnt);
        advance(c, s.n + 1);
        setBlend(Blend::None);
        show_.use();
        show_.set("uA", 0);
        show_.set("uB", 1);
        show_.set("uPal", 2);
        show_.set("uFrac", float(s.frac));
        state_[1 - cur_].bindTex(0);
        state_[cur_].bindTex(1);
        pal_.bind(2);
        drawFullscreen();
        gl::ActiveTexture(GL_TEXTURE0);
    }
};

}  // namespace

REGISTER_SCENE(Wireframe, "wireframe");
