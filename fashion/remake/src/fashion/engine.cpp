// The parts' 3D engine (engine.h): the program's integer maths in floats, and the painter: triangles in the program's order
// into a multisampled layer, so that edges are anti-aliased and faces that share an edge leave no seam.
#include "fashion/engine.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "demo.h"
#include "exe.h"

namespace fashion {

Object readObject(const ProgramImage& p, uint32_t header) {
    return readObject(p, p.u16(header), p.u16(header + 2), p.u32(header + 4), p.u32(header + 8), p.u32(header + 12),
                      p.u32(header + 16));
}

Object readObject(const ProgramImage& p, int verts, int faces, uint32_t vertsAt, uint32_t outputAt, uint32_t facesAt,
                  uint32_t normalsAt) {
    Object o;
    for (uint32_t i = 0; i < uint32_t(verts); i++) {
        const uint32_t a = vertsAt + i * 6, n = normalsAt + i * 12;
        o.verts.push_back(Vec3(p.s16(a), p.s16(a + 2), p.s16(a + 4)));
        if (normalsAt) o.normals.push_back(Vec3(float(p.s32(n)), float(p.s32(n + 4)), float(p.s32(n + 8))) * 0.5f);
    }
    for (uint32_t i = 0; i < uint32_t(faces); i++) {
        Face f;
        for (uint32_t k = 0; k < 3; k++) {
            f[k] = int((p.u32(facesAt + i * 16 + k * 4) - outputAt) / 8);   // 8 bytes per vertex in the output array
            if (f[k] < 0 || f[k] >= verts) throw std::runtime_error("a face points outside its object");
        }
        o.faces.push_back(f);
    }
    return o;
}

EnvAxes readEnvAxes(const ProgramImage& p, uint32_t at) {
    return {Vec3(p.s16(at), p.s16(at + 2), p.s16(at + 4)), Vec3(p.s16(at + 6), p.s16(at + 8), p.s16(at + 10))};
}

Vec3 Matrix::operator*(const Vec3& v) const {
    return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
}

Vec3 Matrix::transposed(const Vec3& v) const {
    return {m[0][0] * v.x + m[1][0] * v.y + m[2][0] * v.z, m[0][1] * v.x + m[1][1] * v.y + m[2][1] * v.z,
            m[0][2] * v.x + m[1][2] * v.y + m[2][2] * v.z};
}

Matrix rotation(const Vec3& angle) {
    const double k = 2.0 * 3.14159265358979323846 / kTurn;
    const double sa = std::sin(angle.x * k), ca = std::cos(angle.x * k), sb = std::sin(angle.y * k),
                 cb = std::cos(angle.y * k), sc = std::sin(angle.z * k), cc = std::cos(angle.z * k);
    return {{{float(cb * cc), float(sa * sb * cc - ca * sc), float(ca * sb * cc + sa * sc)},
             {float(cb * sc), float(sa * sb * sc + ca * cc), float(ca * sb * sc - sa * cc)},
             {float(-sb), float(sa * cb), float(ca * cb)}}};
}

void project(Vertex& v, float cx, float cy) {
    const float r = float(kFocal / std::max(kViewer - double(v.p.z), 1.0));
    v.x = v.p.x * r + cx;
    v.y = v.p.y * r * float(kAspect) + cy;
}

void transform(const Object& o, int first, int count, const Pose& pose, const EnvAxes* axes, std::vector<Vertex>& out) {
    const Matrix m = rotation(pose.angle);
    const Vec3 u = axes ? m.transposed(axes->u) : Vec3(), v = axes ? m.transposed(axes->v) : Vec3();
    for (size_t i = size_t(first); i < size_t(first + count); i++) {
        Vertex w;
        w.p = m * (o.verts[i] + pose.pre) + pose.post;
        project(w, pose.cx, pose.cy);
        if (axes) {
            // the squared distance between the normal's and the axis's ends, / 21 / 256, less half a texel (truncation)
            const Vec3 a = u - o.normals[i], b = v - o.normals[i];
            w.u = a.dot(a) / 5376.0f - 0.5f;
            w.v = b.dot(b) / 5376.0f - 0.5f;
        }
        out.push_back(w);
    }
}

std::vector<int> visibleFaces(const std::vector<Face>& faces, const std::vector<Vertex>& v, const Culling& cull) {
    struct Key {
        float z;
        int face;
    };
    std::vector<Key> keys;
    keys.reserve(faces.size());
    for (size_t i = faces.size(); i-- > 0;) {
        const Vertex &a = v[size_t(faces[i][0])], &b = v[size_t(faces[i][1])], &c = v[size_t(faces[i][2])];
        if (std::min({a.x, b.x, c.x}) >= cull.x1 || std::max({a.x, b.x, c.x}) <= cull.x0 ||
            std::min({a.y, b.y, c.y}) >= cull.y1 || std::max({a.y, b.y, c.y}) <= cull.y0)
            continue;
        if ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) <= 0) continue;   // turns the other way: a back face
        const float z = a.p.z * 0.5f + b.p.z * 0.3125f + c.p.z * 0.25f;   // not a mean: z1 / 4 is in the last term too
        if (z < cull.zMin || z > cull.zMax) continue;
        keys.push_back({z, int(i)});
    }
    std::stable_sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.z < b.z; });
    std::vector<int> order;
    order.reserve(keys.size());
    for (const Key& k : keys) order.push_back(k.face);
    return order;
}

void addFace(std::vector<Corner>& out, const Face& f, const std::vector<Vertex>& v, float a) {
    for (int k : f) {
        const Vertex& w = v[size_t(k)];
        out.push_back({w.x, w.y, w.u + 0.125f, w.v + 0.125f, a});
    }
}

// ---------------------------------------------------------------- the painter
struct Painter::Buffers {
    int w = 0, h = 0;
    GLenum format = 0;
    GLuint fbo = 0, colour = 0;
    Target resolved;
    ~Buffers() {
        if (fbo) gl::DeleteFramebuffers(1, &fbo);
        if (colour) gl::DeleteRenderbuffers(1, &colour);
        resolved.destroy();
    }
};

const char* painterVS() {
    return R"(
layout(location = 0) in vec2 pos;     // picture coordinates
layout(location = 1) in vec2 texel;
layout(location = 2) in float extra;
uniform vec2 texSize;                 // in the program's texels
uniform float rows;                   // lines of the mode
out vec2 uv;
out float a;
void main() {
    uv = texel / texSize;
    a = extra;
    gl_Position = vec4(pos.x / 160.0 - 1.0, 1.0 - pos.y * 2.0 / rows, 0.0, 1.0);
}
)";
}

static const char* kPainterFS = R"(
in vec2 uv;
in float a;
out vec4 o;
uniform sampler2D tex;
uniform vec3 tint;
void main() { o = vec4(texture(tex, uv).rgb * tint * a, a); }
)";
static const char* kComposeFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D layer;
void main() { o = texture(layer, uv); }
)";

Painter::Painter(Ctx&) {
    if (!shader_.build(painterVS(), kPainterFS, "painter")) SDL_Log("the painter's shader failed");
    if (!compose_.build(kFullscreenVS, kComposeFS, "painter compose")) SDL_Log("the painter's compose shader failed");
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

Painter::~Painter() {
    for (Buffers* b : buffers_) delete b;
    if (vao_) gl::DeleteVertexArrays(1, &vao_);
    if (vbo_) gl::DeleteBuffers(1, &vbo_);
}

Painter::Buffers& Painter::buffers(int w, int h, GLenum format) {
    for (Buffers* b : buffers_)
        if (b->w == w && b->h == h && b->format == format) return *b;
    if (buffers_.size() >= 6) {   // a set per size and format in use; a resize drops the oldest
        delete buffers_.front();
        buffers_.erase(buffers_.begin());
    }
    GLint most = 0;
    gl::GetIntegerv(GL_MAX_SAMPLES, &most);
    auto* b = new Buffers;
    b->w = w;
    b->h = h;
    b->format = format;
    gl::GenRenderbuffers(1, &b->colour);
    gl::BindRenderbuffer(GL_RENDERBUFFER, b->colour);
    gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, std::min(4, int(most)), format, w, h);
    gl::GenFramebuffers(1, &b->fbo);
    gl::BindFramebuffer(GL_FRAMEBUFFER, b->fbo);
    gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, b->colour);
    if (gl::CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        SDL_Log("painter: %dx%d multisampled framebuffer incomplete", w, h);
    b->resolved.create(w, h, false, format);
    buffers_.push_back(b);
    return *b;
}

const Target& Painter::layer(int w, int h, const std::vector<Corner>& tris, const std::vector<Batch>& batches,
                             const Options& o) {
    Buffers& b = buffers(w, h, o.format);
    gl::BindFramebuffer(GL_FRAMEBUFFER, b.fbo);
    gl::Viewport(0, 0, w, h);
    gl::Disable(GL_SCISSOR_TEST);
    gl::Disable(GL_DEPTH_TEST);
    gl::Disable(GL_CULL_FACE);
    gl::Enable(GL_MULTISAMPLE);
    gl::ClearColor(0, 0, 0, 0);
    gl::Clear(GL_COLOR_BUFFER_BIT);
    if (!tris.empty()) {
        const bool window = o.x0 > 0 || o.y0 > 0 || o.x1 < 320 || o.y1 < o.rows;
        if (window) {
            const int x0 = int(std::lround(o.x0 / 320 * float(w))), x1 = int(std::lround(o.x1 / 320 * float(w)));
            const int y0 = int(std::lround((1 - o.y1 / o.rows) * float(h))), y1 = int(std::lround((1 - o.y0 / o.rows) * float(h)));
            gl::Enable(GL_SCISSOR_TEST);
            gl::Scissor(x0, y0, x1 - x0, y1 - y0);
        }
        setBlend(Blend::Premul);
        const Shader& s = o.shader ? *o.shader : shader_;
        s.use();
        s.set("tex", 0);
        s.set("tint", o.tint);
        s.set("rows", o.rows);
        gl::BindVertexArray(vao_);
        gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
        gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(tris.size() * sizeof(Corner)), tris.data(), GL_STREAM_DRAW);
        for (const Batch& t : batches) {
            if (t.tex) t.tex->bind(0);
            s.set("texSize", t.w, t.h);
            gl::DrawArrays(GL_TRIANGLES, GLint(t.first), GLsizei(t.count));
        }
        gl::BindVertexArray(0);
        gl::Disable(GL_SCISSOR_TEST);
    }
    gl::BindFramebuffer(GL_READ_FRAMEBUFFER, b.fbo);
    gl::BindFramebuffer(GL_DRAW_FRAMEBUFFER, b.resolved.fbo);
    gl::BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
    return b.resolved;
}

void Painter::draw(Target& out, const std::vector<Corner>& tris, const std::vector<Batch>& batches, const Options& o) {
    const Target& t = layer(out.w, out.h, tris, batches, o);
    out.bind();
    setBlend(Blend::Premul);
    compose_.use();
    compose_.set("layer", 0);
    t.bindTex(0);
    drawFullscreen();
    setBlend(Blend::None);
}

}  // namespace fashion
