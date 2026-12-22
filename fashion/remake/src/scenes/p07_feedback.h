// What parts 07 and 08 share: a picture that is mixed with the one before it every frame (the feedback of 07: 0xe91f and of
// 08: 0x10009) in levels, the parts' palette indices 0..63, and the drawing of an object into it.
//
// The original mixes once per refresh, and what is left of the older pictures shows as a stack of ghosts, a few pixels
// apart. At a high resolution those would be visible as steps, so the remake takes several smaller steps per refresh; they
// keep the mean age of the mix (3 refreshes in part 07, 7 in part 08), so the picture trails its object as far as the
// original's does.
#pragma once
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

#include "demo.h"
#include "fashion/engine.h"

namespace fashion {

// The two newest states of the feedback. Steps are numbered; step n makes the state n from the state n - 1, and the picture
// at x is between the states floor(x) and floor(x) + 1. After a seek the feedback is replayed over `history` steps, enough
// for everything older to have faded to nothing: the result does not depend on where the player came from.
class Trail {
public:
    ~Trail() { for (Target& t : state_) t.destroy(); }

    void resize(int w, int h, GLenum format) {
        if (state_[0].w == w && state_[0].h == h) return;
        for (Target& t : state_) t.create(w, h, false, format);
        done_ = INT_MIN;
    }

    // step(n, from, to) draws the state n into `to`; the states before `first` are black. Returns the place of x between
    // older() and newer().
    template <class Step>
    float advance(double x, int first, int history, Step&& step) {
        const int want = std::max(int(std::floor(x)) + 1, first);
        if (done_ == INT_MIN || done_ > want || want - done_ > history) {
            for (Target& t : state_) {
                t.bind();
                gl::ClearColor(0, 0, 0, 0);
                gl::Clear(GL_COLOR_BUFFER_BIT);
            }
            done_ = std::max(first, want - history) - 1;
        }
        while (done_ < want) {
            done_++;
            step(done_, state_[(done_ - 1) & 1], state_[done_ & 1]);
        }
        return float(std::clamp(x - (want - 1), 0.0, 1.0));
    }
    const Target& older() const { return state_[(done_ - 1) & 1]; }
    const Target& newer() const { return state_[done_ & 1]; }

private:
    Target state_[2];
    int done_ = INT_MIN;
};

// The weights of one of `steps` steps per refresh, for a feedback that keeps `age` / (`age` + 1) of the old picture per
// refresh. `loss`: the program drops the remainder of its division by 2^shift, which darkens the settled picture by
// (2^shift - 1) / 2 levels on average.
struct Mix {
    float keep, add, loss;
    Mix(int age, int steps) {
        keep = float(age * steps) / float(age * steps + 1);
        add = 1.0f - keep;
        loss = float(age) * 0.5f * add;
    }
};

// Draws an object's faces, farthest first, straight into a feedback's new state, with the caller's shader (painterVS() and a
// fragment shader that mixes the old state in itself, so that a nearer face replaces what a farther one wrote). There is one
// sample per pixel: the object is moved by a part of a pixel, another one in every step, and the feedback averages the edges.
class FaceDrawer {
public:
    explicit FaceDrawer(Ctx&) {
        gl::GenVertexArrays(1, &vao_);
        gl::BindVertexArray(vao_);
        gl::GenBuffers(1, &vbo_);
        gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
        constexpr GLsizei kStride = sizeof(Corner);
        gl::VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, kStride, reinterpret_cast<void*>(offsetof(Corner, x)));
        gl::VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, kStride, reinterpret_cast<void*>(offsetof(Corner, u)));
        gl::VertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, kStride, reinterpret_cast<void*>(offsetof(Corner, a)));
        for (GLuint i = 0; i < 3; i++) gl::EnableVertexAttribArray(i);
        gl::BindVertexArray(0);
    }
    ~FaceDrawer() {
        gl::DeleteVertexArrays(1, &vao_);
        gl::DeleteBuffers(1, &vbo_);
    }
    FaceDrawer(const FaceDrawer&) = delete;
    FaceDrawer& operator=(const FaceDrawer&) = delete;

    // `shader` is in use and `to` is bound; the picture has 320 x `rows` units.
    void draw(const Shader& shader, const Target& to, float rows, int step, const Object& object, std::vector<Vertex>& v) {
        const float dx = (halton(step, 2) - 0.5f) * 320 / float(to.w), dy = (halton(step, 3) - 0.5f) * rows / float(to.h);
        for (Vertex& w : v) {
            w.x += dx;
            w.y += dy;
        }
        Culling window;
        window.y1 = rows;
        corners_.clear();
        for (int f : visibleFaces(object.faces, v, window)) addFace(corners_, object.faces[size_t(f)], v);
        if (corners_.empty()) return;
        shader.set("rows", rows);
        shader.set("texSize", 256.0f, 195.0f);
        gl::BindVertexArray(vao_);
        gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
        gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(corners_.size() * sizeof(Corner)), corners_.data(), GL_STREAM_DRAW);
        gl::DrawArrays(GL_TRIANGLES, 0, GLsizei(corners_.size()));
        gl::BindVertexArray(0);
    }

private:
    static float halton(int step, int base) {   // 0..1, evenly spread over any run of 16 steps
        float f = 1, v = 0;
        for (int i = (step & 15) + 1; i > 0; i /= base) v += float(i % base) * (f /= float(base));
        return v;
    }
    GLuint vao_ = 0, vbo_ = 0;
    std::vector<Corner> corners_;
};

// The environment map of a part, 256 x 195 levels: its upscale, or the original's bytes.
inline const Texture* levelMap(Ctx& c, const char* name, std::span<const uint8_t> pixels, Texture& own) {
    if (const Texture* up = c.pictures->upscaleTex(name, false)) return up;
    const std::vector<float> level(pixels.begin(), pixels.end());
    own.createRaw(256, int(pixels.size() / 256), GL_R32F, GL_RED, GL_FLOAT, level.data(), true, false, true);
    return &own;
}

}  // namespace fashion
