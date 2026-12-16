// Demo framework (demo.h): blend modes, the target pool, drawing helpers, the placeholder of a scene that is not
// built, and the frame: the part's run at record r, then the writer's overlay and the end of frame.
#include "demo.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "exe.h"
#include "music.h"

std::map<std::string, SceneFactory>& sceneRegistry() {
    static std::map<std::string, SceneFactory> r;
    return r;
}

void setBlend(Blend b) {
    gl::BlendEquation(GL_FUNC_ADD);
    switch (b) {
        case Blend::None: gl::Disable(GL_BLEND); return;
        case Blend::Alpha:
            gl::BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            break;
        case Blend::Add: gl::BlendFunc(GL_SRC_ALPHA, GL_ONE); break;
        case Blend::Screen: gl::BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR); break;
        case Blend::Premul: gl::BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
        case Blend::Multiply: gl::BlendFunc(GL_DST_COLOR, GL_ZERO); break;
        case Blend::Max: gl::BlendFunc(GL_ONE, GL_ONE); gl::BlendEquation(GL_MAX); break;
        case Blend::Min: gl::BlendFunc(GL_ONE, GL_ONE); gl::BlendEquation(GL_MIN); break;
        case Blend::Subtract: gl::BlendFunc(GL_SRC_ALPHA, GL_ONE); gl::BlendEquation(GL_FUNC_REVERSE_SUBTRACT); break;
    }
    gl::Enable(GL_BLEND);
}

// ---------------------------------------------------------------- target pool
TargetPool::Lease TargetPool::get(int w, int h, bool depth, GLenum fmt) {
    for (auto& e : entries_)
        if (!e->busy && e->t.w == w && e->t.h == h && e->depth == depth && e->fmt == fmt) {
            e->busy = true;
            return Lease(&e->t, &e->busy);
        }
    auto e = std::make_unique<Entry>();
    e->t.create(w, h, depth, fmt);
    e->depth = depth;
    e->fmt = fmt;
    e->busy = true;
    entries_.push_back(std::move(e));
    return Lease(&entries_.back()->t, &entries_.back()->busy);
}

void TargetPool::clear() {
    for (auto& e : entries_) e->t.destroy();
    entries_.clear();
}

// ---------------------------------------------------------------- ctx
TargetPool::Lease Ctx::temp(bool depth, float scale, GLenum fmt) {
    return pool.get(std::max(1, int(std::lround(w * scale))), std::max(1, int(std::lround(h * scale))), depth, fmt);
}

TargetPool::Lease Ctx::tempSized(int tw, int th, bool depth, GLenum fmt) { return pool.get(tw, th, depth, fmt); }

bool Ctx::hasScene(const std::string& name) const { return scenes && scenes->count(name) != 0; }

namespace {
// A scene that is not built: a dim colour derived from its name, the name, the music position, the part's counter
// and the capture's record.
void placeholder(Ctx& c, const std::string& name, double r) {
    unsigned hsh = 2166136261u;
    for (char ch : name) hsh = (hsh ^ uint8_t(ch)) * 16777619u;
    c.clear(Vec3(0.12f + 0.25f * ((hsh >> 0) & 255) / 255.0f, 0.12f + 0.25f * ((hsh >> 8) & 255) / 255.0f,
                 0.12f + 0.25f * ((hsh >> 16) & 255) / 255.0f));
    setBlend(Blend::None);
    char b[160];
    c.text(16, 16, 3, name, Vec3(1, 1, 1));
    std::pair<int, int> pos = c.music ? c.music->positionAt(r) : std::pair<int, int>{0, 0};
    std::snprintf(b, sizeof b, "%d:%02d  RECORD %.1f  COUNTER %.1f", pos.first, pos.second, r, c.counter(r));
    c.text(16, 44, 1.5f, b, Vec3(1, 1, 0.6f));
    if (c.seg) {
        std::snprintf(b, sizeof b, "PART %d  ROUTINE %X  FRAME %X", c.seg->part, unsigned(c.seg->routine),
                      unsigned(c.seg->frame));
        c.text(16, 58, 1.2f, b, Vec3(0.8f, 0.8f, 0.8f));
    }
}
}  // namespace

Ctx::FrameAt Ctx::frameAt(double r) const {
    FrameAt f;
    if (!timeline) return f;
    const std::vector<hyper::Pass>& ps = timeline->passes();
    const double x = iteration(r);
    int j = timeline->passOf(x);
    if (seg) j = std::clamp(j, seg->firstPass, seg->lastPass);
    f.pass = j;
    if ((seg && j >= seg->lastPass) || size_t(j + 1) >= ps.size()) return f;
    f.refreshes = std::clamp(x - ps[size_t(j)].c, 0.0, double(ps[size_t(j + 1)].dt));
    f.frac = f.refreshes / ps[size_t(j + 1)].dt;
    return f;
}

double Ctx::previousFrame(double r, int back) const {
    const std::vector<hyper::Pass>& ps = timeline->passes();
    const double x = iteration(r);
    const int j = timeline->passOf(x);
    const int k = std::max(0, j - back);
    double u = 0;
    if (size_t(j + 1) < ps.size()) u = (x - ps[size_t(j)].c) / ps[size_t(j + 1)].dt;
    const double xk = ps[size_t(k)].c + u * ps[size_t(k + 1)].dt;
    return timeline->recordOf(xk);
}

void Ctx::renderScene(const std::string& name, const hyper::Segment* s, double r, Target& t) {
    Target* saved = out;
    const hyper::Segment* savedSeg = seg;
    out = &t;
    seg = s;
    t.bind();
    auto it = scenes ? scenes->find(name) : decltype(scenes->end()){};
    if (scenes && it != scenes->end()) {
        depth++;
        it->second->render(*this, r);
        depth--;
    } else {
        placeholder(*this, name, r);
    }
    out = saved;
    seg = savedSeg;
    if (out) out->bind();
}

void Ctx::renderFrame(double r, Target& t, int maxDepth) {
    Target* saved = out;
    const hyper::Segment* savedSeg = seg;
    out = &t;
    t.bind();
    setBlend(Blend::None);
    clear();
    if (depth < maxDepth && timeline) {
        if (const hyper::Segment* s = timeline->segmentAt(r)) {
            // after the part's end entry its last picture stays (no frame routine runs)
            double rr = std::min(r, s->stop - 1e-6);
            renderScene(s->scene, s, rr, t);
            out = &t;
            seg = s;
            t.bind();
        }
        if (overlay && drawOverlay) {
            depth++;
            overlay->render(*this, r);
            depth--;
        }
    }
    out = saved;
    seg = savedSeg;
    if (out) out->bind();
}

Mat4 Ctx::pictureProj() const { return Mat4::ortho(0, 320, 200, 0, -1, 1); }

static const char* kImageVS = R"(
uniform vec4 rect;   // x, y, w, h in VGA coordinates
uniform vec4 uvr;    // u0, v0, u1, v1
out vec2 uv;
void main() {
    vec2 c = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
    uv = mix(uvr.xy, uvr.zw, c);
    vec2 p = rect.xy + c * rect.zw;
    gl_Position = vec4(p.x / 160.0 - 1.0, 1.0 - p.y / 100.0, 0.0, 1.0);
}
)";
static const char* kImageFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D tex;
uniform vec4 tint;   // rgb multiplier, alpha
void main() { vec4 c = texture(tex, uv); o = vec4(c.rgb * tint.rgb, c.a * tint.a); }
)";
static const char* kFlatFS = R"(
in vec2 uv;
out vec4 o;
uniform vec4 tint;
void main() { o = tint; }
)";
void Ctx::drawTexture(GLuint tex, float x, float y, float rw, float rh, float alpha, float u0, float v0, float u1,
                      float v1, Vec3 tint) {
    imageShader.use();
    gl::ActiveTexture(GL_TEXTURE0);
    gl::BindTexture(GL_TEXTURE_2D, tex);
    imageShader.set("tex", 0);
    imageShader.set("rect", x, y, rw, rh);
    imageShader.set("uvr", u0, v0, u1, v1);
    imageShader.set("tint", tint.x, tint.y, tint.z, alpha);
    drawQuad();
}

void Ctx::drawTarget(const Target& t, float alpha) { drawTexture(t.tex, 0, 0, 320, 200, alpha, 0, 1, 1, 0); }

void Ctx::rect(float x, float y, float rw, float rh, Vec3 c, float alpha) {
    flatShader.use();
    flatShader.set("rect", x, y, rw, rh);
    flatShader.set("uvr", 0.0f, 0.0f, 1.0f, 1.0f);
    flatShader.set("tint", c.x, c.y, c.z, alpha);
    drawQuad();
}

void Ctx::clear(Vec3 c) {
    gl::ClearColor(c.x, c.y, c.z, 1);
    gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
}

// A 5x7 font: 5 column bytes per character, bit 0 = top row.
static const uint8_t* glyph(char ch) {
    static const struct { char c; uint8_t col[5]; } kFont[] = {
        {'0', {0x3E, 0x51, 0x49, 0x45, 0x3E}}, {'1', {0x00, 0x42, 0x7F, 0x40, 0x00}}, {'2', {0x42, 0x61, 0x51, 0x49, 0x46}},
        {'3', {0x21, 0x41, 0x45, 0x4B, 0x31}}, {'4', {0x18, 0x14, 0x12, 0x7F, 0x10}}, {'5', {0x27, 0x45, 0x45, 0x45, 0x39}},
        {'6', {0x3C, 0x4A, 0x49, 0x49, 0x30}}, {'7', {0x01, 0x71, 0x09, 0x05, 0x03}}, {'8', {0x36, 0x49, 0x49, 0x49, 0x36}},
        {'9', {0x06, 0x49, 0x49, 0x29, 0x1E}}, {'A', {0x7E, 0x11, 0x11, 0x11, 0x7E}}, {'B', {0x7F, 0x49, 0x49, 0x49, 0x36}},
        {'C', {0x3E, 0x41, 0x41, 0x41, 0x22}}, {'D', {0x7F, 0x41, 0x41, 0x22, 0x1C}}, {'E', {0x7F, 0x49, 0x49, 0x49, 0x41}},
        {'F', {0x7F, 0x09, 0x09, 0x09, 0x01}}, {'G', {0x3E, 0x41, 0x49, 0x49, 0x7A}}, {'H', {0x7F, 0x08, 0x08, 0x08, 0x7F}},
        {'I', {0x00, 0x41, 0x7F, 0x41, 0x00}}, {'J', {0x20, 0x40, 0x41, 0x3F, 0x01}}, {'K', {0x7F, 0x08, 0x14, 0x22, 0x41}},
        {'L', {0x7F, 0x40, 0x40, 0x40, 0x40}}, {'M', {0x7F, 0x02, 0x0C, 0x02, 0x7F}}, {'N', {0x7F, 0x04, 0x08, 0x10, 0x7F}},
        {'O', {0x3E, 0x41, 0x41, 0x41, 0x3E}}, {'P', {0x7F, 0x09, 0x09, 0x09, 0x06}}, {'Q', {0x3E, 0x41, 0x51, 0x21, 0x5E}},
        {'R', {0x7F, 0x09, 0x19, 0x29, 0x46}}, {'S', {0x46, 0x49, 0x49, 0x49, 0x31}}, {'T', {0x01, 0x01, 0x7F, 0x01, 0x01}},
        {'U', {0x3F, 0x40, 0x40, 0x40, 0x3F}}, {'V', {0x1F, 0x20, 0x40, 0x20, 0x1F}}, {'W', {0x3F, 0x40, 0x38, 0x40, 0x3F}},
        {'X', {0x63, 0x14, 0x08, 0x14, 0x63}}, {'Y', {0x07, 0x08, 0x70, 0x08, 0x07}}, {'Z', {0x61, 0x51, 0x49, 0x45, 0x43}},
        {':', {0x00, 0x36, 0x36, 0x00, 0x00}}, {'.', {0x00, 0x60, 0x60, 0x00, 0x00}}, {'-', {0x08, 0x08, 0x08, 0x08, 0x08}},
        {'+', {0x08, 0x08, 0x3E, 0x08, 0x08}}, {'(', {0x00, 0x1C, 0x22, 0x41, 0x00}}, {')', {0x00, 0x41, 0x22, 0x1C, 0x00}},
        {'/', {0x20, 0x10, 0x08, 0x04, 0x02}}, {'=', {0x14, 0x14, 0x14, 0x14, 0x14}}, {'_', {0x40, 0x40, 0x40, 0x40, 0x40}},
    };
    if (ch >= 'a' && ch <= 'z') ch = char(ch - 'a' + 'A');
    for (const auto& g : kFont)
        if (g.c == ch) return g.col;
    return nullptr;
}

void Ctx::text(float x, float y, float size, const std::string& s, Vec3 color) {
    for (size_t i = 0; i < s.size(); i++) {
        const uint8_t* g = glyph(s[i]);
        if (!g) continue;
        for (int cx = 0; cx < 5; cx++)
            for (int cy = 0; cy < 7; cy++)
                if (g[cx] >> cy & 1) rect(x + (float(i) * 6 + cx) * size, y + cy * size, size, size, color);
    }
}

// ---------------------------------------------------------------- demo
bool Demo::init(const HyperExe& exe, const Soundtrack& music, int w, int h, const Options& o, std::string* err) {
    opt_ = o;
    ctx.exe = &exe;
    ctx.music = &music;
    ctx.scenes = &scenes_;
    ctx.pictures = &pictures_;
    if (!timeline_.build(exe, music, err)) return false;
    ctx.timeline = &timeline_;
    rands_ = hyper::RandStream{};
    ctx.rands = &rands_;
    if (!ctx.imageShader.build(kImageVS, kImageFS, "image") || !ctx.flatShader.build(kImageVS, kFlatFS, "flat")) {
        if (err) *err = "shader build failed";
        return false;
    }
    pictures_.init(&exe, o.artDir, o.art);
    resize(w, h);
    // every registered scene is created and initialised up front (the original's precalc)
    for (auto& [name, factory] : sceneRegistry()) {
        uint64_t t0 = SDL_GetTicksNS();
        scenes_[name].reset(factory());
        scenes_[name]->init(ctx);
        SDL_Log("scene %-9s init %.0f ms", name.c_str(), (SDL_GetTicksNS() - t0) * 1e-6);
    }
    overlay_ = makeOverlay();
    ctx.overlay = overlay_.get();
    ctx.drawOverlay = o.overlay;
    if (overlay_) overlay_->init(ctx);
    for (const hyper::Segment& s : timeline_.segments())
        if (!scenes_.count(s.scene))
            SDL_Log("scene %-9s is not built: placeholder for records %.0f-%.0f", s.scene.c_str(), s.start, s.end);
    return true;
}

void Demo::resize(int w, int h) {
    ctx.w = w;
    ctx.h = h;
    // 16-bit normalised: every draw clamps to 0..1, as the original's pixels are always 8-bit colours
    frame_.create(w, h, true, GL_RGBA16);
    ctx.pool.clear();
}

void Demo::release() {
    scenes_.clear();
    ctx.scenes = nullptr;
    overlay_.reset();
    ctx.overlay = nullptr;
    ctx.rands = nullptr;
    ctx.shared_.clear();
    ctx.pool.clear();
    pictures_.release();
    frame_.destroy();
}

const Target& Demo::render(double r) {
    gl::Disable(GL_DEPTH_TEST);
    gl::Disable(GL_CULL_FACE);
    gl::Disable(GL_SCISSOR_TEST);
    gl::Disable(GL_STENCIL_TEST);
    ctx.out = nullptr;
    ctx.renderFrame(r, frame_);
    ctx.out = &frame_;
    return frame_;
}
