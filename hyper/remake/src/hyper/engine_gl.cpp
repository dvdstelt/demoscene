// The engine's renderer (hyper/re/notes-raster.md 3, 4; notes-engine.md 8, 9): the textures 0x42cee4 and bump maps
// 0x42d208, the mesh traversal's back-face test, the polygon drop of the bucket insert 0x40dff8, per-vertex lighting
// 0x4293e8 and the sphere map 0x42e178, the polygon fillers by mapping flags (dispatcher 0x425d48: flat 0x437124,
// texture 0x4261a4, environment 0x42658c, texture + environment 0x44177c, the bump-displaced environment 0x44224c,
// the previous frame 0x443e00) with their shading variants (Gouraud 0x43d0f8, fog 0x43f24f, Gouraud + fog 0x43dc8e),
// and the additive sprite blits 0x436563 (mode 3) and 0x4366a0 (mode 4) behind the point z test 0x40e6a8. Everything
// is drawn with OpenGL at the output resolution: perspective-correct, filtered (mipmapped, anisotropic) texels from
// the 4x upscales where there are some, continuous shades and fog, MSAA edges.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

#include "demo.h"
#include "exe.h"
#include "hyper/engine.h"
#include "hyper/engine_impl.h"
#include "pictures.h"

namespace hyper::eng {

struct GpuGeometry {
    const Mesh* owner = nullptr;
    uint64_t version = 0;
    GLuint vao = 0, vbo = 0;
    struct Group {
        int material, first, count;
    };
    std::vector<Group> groups;
};

namespace {

constexpr GLenum kGeometryShader = 0x8DD9;
constexpr uint32_t kGlowFile = 0x450096, kLensFile = 0x45009f, kParticleFile = 0x4500a8;   // file names in HYPER.exe
constexpr int kMaxLights = 32;
constexpr int kZmapW = 640, kZmapH = 400;   // the point z test's depth map (2x the original's z-buffer)

// --------------------------------------------------------------------------------------------------- shaders
const char* kPolyVS = R"(
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aPlane;
layout(location = 4) in vec3 aCentroid;
uniform mat4 uObjToCam;
uniform float uCot, uNear, uFar;
uniform int uLights;
uniform vec3 uLightPos[32];
uniform vec3 uLightCol[32];
uniform vec2 uLightR[32];
uniform vec3 uAmbient;
uniform int uCue;
uniform float uCueA, uCueB;
uniform int uFlat, uLit;
uniform vec3 uMatColour;
out VS { vec3 cam; vec3 light; vec2 uv; vec2 env; vec3 flatc; vec4 plane; } o;

// 0x4293e8: ambient + 2 + the point lights (smooth window between the inner and outer range, Lambert with the
// stored normal, the multiplier folded into the colour)
vec3 lightAt(vec3 p, vec3 n) {
    vec3 col = uAmbient + 2.0;
    for (int i = 0; i < uLights; i++) {
        vec3 d = uLightPos[i] - p;
        float ndl = dot(d, n);
        float r2 = dot(d, d);
        if (ndl <= 0.0 || r2 > uLightR[i].y) continue;
        float f = 1.0;
        if (r2 > uLightR[i].x) {
            float x = (uLightR[i].y - r2) / (uLightR[i].y - uLightR[i].x);
            f = x * x * (3.0 - 2.0 * x);
        }
        col += f * ndl / sqrt(r2) * uLightCol[i];
    }
    return col;
}

void main() {
    vec3 c = (uObjToCam * vec4(aPos, 1.0)).xyz;
    o.cam = c;
    gl_Position = vec4(uCot * c.x, 1.6 * uCot * c.y,
                       (uFar + uNear) / (uFar - uNear) * c.z - 2.0 * uFar * uNear / (uFar - uNear), c.z);
    o.uv = aUV;
    vec3 nc = mat3(uObjToCam) * aNormal;
    o.env = vec2(0.5 + 0.5 * nc.x, 0.5 - 0.5 * nc.y);
    o.plane = aPlane;
    o.light = vec3(0.0);
    o.flatc = vec3(0.0);
    if (uFlat != 0) {
        if (uLit == 0) {
            o.flatc = floor(uMatColour) / 255.0;
        } else {
            vec3 l = min(lightAt(aCentroid, aPlane.xyz) * uMatColour, vec3(250.0));
            if (uCue != 0) l *= clamp(uCueA - aCentroid.z * uCueB, 0.0, 1.0);   // object-space z, as the original
            o.flatc = l / 255.0;
        }
    } else if (uLit != 0) {
        vec3 l = min(lightAt(aPos, aNormal), vec3(250.0));
        if (uCue != 0) l *= clamp(uCueA - c.z * uCueB, 0.0, 1.0);
        o.light = l;
    }
}
)";

// The traversal's back-face test by the polygon's plane (two-sided materials: both sides), the clipper 0x427320
// (Sutherland-Hodgman against the far, near and four side planes of the view volume: the new vertices take their
// attributes linearly along the edge in camera space; the shade is then interpolated linearly on the screen across
// each triangle of the clipped polygon's fan, as the fillers do, where the GPU's own clipping would keep it linear on
// the screen across the whole triangle) and the bucket insert's drop of fan triangles whose nearest point is closer
// than F / 4999.
const char* kPolyGS = R"(
layout(triangles) in;
layout(triangle_strip, max_vertices = 21) out;
in VS { vec3 cam; vec3 light; vec2 uv; vec2 env; vec3 flatc; vec4 plane; } i[];
out FS { vec3 cam; noperspective vec3 light; vec2 uv; vec2 env; flat vec3 flatc; } o;
uniform vec3 uCamObj;
uniform int uTwoSided;
uniform float uDropZ, uNear, uFar, uCot;
struct V { vec3 cam; vec3 light; vec2 uv; vec2 env; };
V mixV(V a, V b, float t) {
    return V(mix(a.cam, b.cam, t), mix(a.light, b.light, t), mix(a.uv, b.uv, t), mix(a.env, b.env, t));
}
void put(V v) {
    vec3 c = v.cam;
    gl_Position = vec4(uCot * c.x, 1.6 * uCot * c.y,
                       (uFar + uNear) / (uFar - uNear) * c.z - 2.0 * uFar * uNear / (uFar - uNear), c.z);
    o.cam = c;
    o.light = v.light;
    o.uv = v.uv;
    o.env = v.env;
    o.flatc = i[0].flatc;
    EmitVertex();
}
void main() {
    vec4 pl = i[0].plane;
    if (uTwoSided == 0 && dot(pl.xyz, uCamObj) - pl.w < 0.0) return;
    float sx = uCot, sy = 1.6 * uCot;
    vec4 planes[6] = vec4[6](vec4(0.0, 0.0, -1.0, uFar), vec4(0.0, 0.0, 1.0, -uNear), vec4(sx, 0.0, 1.0, 0.0),
                             vec4(-sx, 0.0, 1.0, 0.0), vec4(0.0, sy, 1.0, 0.0), vec4(0.0, -sy, 1.0, 0.0));
    V p[9];
    V q[9];
    for (int k = 0; k < 3; k++) p[k] = V(i[k].cam, i[k].light, i[k].uv, i[k].env);
    int n = 3;
    for (int s = 0; s < 6 && n >= 3; s++) {
        int m = 0;
        for (int k = 0; k < n; k++) {
            V a = p[k], b = p[(k + 1) % n];
            float da = dot(planes[s], vec4(a.cam, 1.0)), db = dot(planes[s], vec4(b.cam, 1.0));
            if (da >= 0.0) q[m++] = a;
            if ((da >= 0.0) != (db >= 0.0)) q[m++] = mixV(a, b, da / (da - db));
        }
        for (int k = 0; k < m; k++) p[k] = q[k];
        n = m;
    }
    for (int k = 1; k + 1 < n; k++) {
        if (min(min(p[0].cam.z, p[k].cam.z), p[k + 1].cam.z) < uDropZ) continue;
        put(p[0]);
        put(p[k]);
        put(p[k + 1]);
        EndPrimitive();
    }
}
)";

const char* kPolyFS = R"(
in FS { vec3 cam; noperspective vec3 light; vec2 uv; vec2 env; flat vec3 flatc; } i;
uniform int uFiller, uGouraud, uFog;
uniform sampler2D uTexA, uTexEnv, uBump, uPrev;
uniform vec2 uScaleA, uScaleEnv, uEnvSize;
uniform vec3 uFogColour;
uniform float uFogA, uFogB, uFar;
out vec4 oColour;
void main() {
    vec3 c;
    if (uFiller == 0) {
        c = i.flatc;
    } else if (uFiller == 8) {
        // 0x443e00: the previous frame at (317.5 u + 64, 197.5 v) original pixels, past the row's end on the next row
        // (the footprint from the coordinates before that wrap, so a mipmapped frame is not blurred along the seam)
        vec2 s = vec2(i.uv.x * 317.5 + 64.0, i.uv.y * 197.5);
        vec2 dx = dFdx(s / vec2(320.0, -200.0)), dy = dFdy(s / vec2(320.0, -200.0));
        if (s.x >= 320.0) s += vec2(-320.0, 1.0);
        c = textureGrad(uPrev, vec2(s.x / 320.0, 1.0 - s.y / 200.0), dx, dy).rgb;
    } else {
        vec2 ua = i.uv * uScaleA;
        if (uFiller == 1) c = texture(uTexA, ua).rgb;
        else if (uFiller == 4) c = texture(uTexEnv, i.env * uScaleEnv).rgb;
        else if (uFiller == 5) c = 0.5 * (texture(uTexA, ua).rgb + texture(uTexEnv, i.env * uScaleEnv).rgb);
        else {
            vec2 d = texture(uBump, ua).rg;   // the height gradient at A's texel, in texels of B
            vec2 ub = (i.env * (uEnvSize - 0.2) + d) / uEnvSize;
            c = 0.5 * (texture(uTexA, ua).rgb + texture(uTexEnv, ub).rgb);
        }
        if (uFiller == 1 || uFiller == 4) {
            if (uGouraud != 0) c *= i.light / 256.0;
            if (uFog != 0) c += (uFogColour - c) * (uFogA + (uFogB - uFogA) * clamp(i.cam.z / uFar, 0.0, 1.0));
        }
    }
    oColour = vec4(c, 1.0);
}
)";

const char* kZmapFS = R"(
in FS { vec3 cam; noperspective vec3 light; vec2 uv; vec2 env; flat vec3 flatc; } i;
out vec4 oColour;
void main() { oColour = vec4(i.cam.z); }
)";

// The sprite blit 0x425738 behind the point z test 0x40e6a8: geometry nearer than the point and than F / 2 hides it.
const char* kSpriteVS = R"(
layout(location = 0) in vec2 aCorner;
layout(location = 1) in vec4 aRect;
layout(location = 2) in vec4 aColour;
layout(location = 3) in vec3 aTest;
uniform sampler2D uZmap;
uniform float uZLimit;
uniform vec2 uUVScale;
out vec2 vUV;
flat out vec4 vColour;
void main() {
    bool hidden = aTest.x < -0.5 || aTest.x >= 319.5 || aTest.y < -0.5 || aTest.y >= 199.5;
    if (!hidden) {
        float zg = texture(uZmap, vec2((aTest.x + 0.5) / 320.0, 1.0 - (aTest.y + 0.5) / 200.0)).r;
        hidden = zg < uZLimit && zg <= aTest.z;
    }
    vec2 xy = aRect.xy + (aCorner - 0.5) * aRect.zw;
    gl_Position = hidden ? vec4(2.0, 2.0, 2.0, 1.0) : vec4((xy.x - 159.5) / 160.0, (99.5 - xy.y) / 100.0, 0.0, 1.0);
    vUV = aCorner * uUVScale;
    vColour = aColour;
}
)";

// mode 3 (0x436563): + colour * index / 128; mode 4 (0x4366a0): + colour where the mask is set
const char* kSpriteFS = R"(
in vec2 vUV;
flat in vec4 vColour;
uniform sampler2D uTex;
uniform vec4 uChannel;
uniform float uLevelScale;
out vec4 oColour;
void main() {
    float level = clamp(dot(texture(uTex, vUV), uChannel) * uLevelScale, 0.0, 1.0);
    vec3 add = vColour.a < 3.5 ? vColour.rgb * level * (255.0 / 128.0) : vColour.rgb * level;
    oColour = vec4(add, 1.0);
}
)";

const char* kCopyFS = R"(
in vec2 uv;
uniform sampler2D uTex;
out vec4 oColour;
void main() { oColour = vec4(clamp(texture(uTex, uv).rgb, 0.0, 1.0), 1.0); }
)";

GLuint compileStage(GLenum type, const std::string& src, const char* name) {
    GLuint s = gl::CreateShader(type);
    const char* p = src.c_str();
    gl::ShaderSource(s, 1, &p, nullptr);
    gl::CompileShader(s);
    GLint ok = 0;
    gl::GetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        gl::GetShaderInfoLog(s, sizeof(log), nullptr, log);
        SDL_Log("engine shader %s failed:\n%s", name, log);
        gl::DeleteShader(s);
        return 0;
    }
    return s;
}

struct Program {
    GLuint id = 0;
    std::map<std::string, GLint> locs;
    void build(const char* vs, const char* gs, const char* fs, const char* name) {
        const std::string head = "#version 330 core\n";
        GLuint v = compileStage(GL_VERTEX_SHADER, head + vs, name);
        GLuint g = gs ? compileStage(kGeometryShader, head + gs, name) : 0;
        GLuint f = compileStage(GL_FRAGMENT_SHADER, head + fs, name);
        if (!v || !f || (gs && !g)) throw std::runtime_error(std::string("engine: shader ") + name);
        id = gl::CreateProgram();
        gl::AttachShader(id, v);
        if (g) gl::AttachShader(id, g);
        gl::AttachShader(id, f);
        gl::LinkProgram(id);
        GLint ok = 0;
        gl::GetProgramiv(id, GL_LINK_STATUS, &ok);
        gl::DeleteShader(v);
        if (g) gl::DeleteShader(g);
        gl::DeleteShader(f);
        if (!ok) {
            char log[4096];
            gl::GetProgramInfoLog(id, sizeof(log), nullptr, log);
            SDL_Log("engine program %s link failed:\n%s", name, log);
            throw std::runtime_error(std::string("engine: program ") + name);
        }
    }
    GLint loc(const char* n) {
        auto it = locs.find(n);
        if (it != locs.end()) return it->second;
        return locs[n] = gl::GetUniformLocation(id, n);
    }
    void set(const char* n, int v) { gl::Uniform1i(loc(n), v); }
    void set(const char* n, float v) { gl::Uniform1f(loc(n), v); }
    void set(const char* n, float a, float b) { gl::Uniform2f(loc(n), a, b); }
    void set(const char* n, const Vec3& v) { gl::Uniform3f(loc(n), v.x, v.y, v.z); }
    void set(const char* n, float a, float b, float c, float d) { gl::Uniform4f(loc(n), a, b, c, d); }
};

Mat4 toMat4(const Xform& x) {
    Mat4 m = Mat4::identity();
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) m.m[c * 4 + r] = x.r.m[r][c];
    m.m[12] = x.t.x;
    m.m[13] = x.t.y;
    m.m[14] = x.t.z;
    return m;
}

void anisotropic() {
    gl::TexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, 8.0f);
    gl::GetError();   // optional extension
}

std::string lower(std::string s) {
    for (char& ch : s)
        if (ch >= 'A' && ch <= 'Z') ch = char(ch + 32);
    return s;
}

// ------------------------------------------------------------------------------------------------- textures
struct TextureCache {
    explicit TextureCache(Ctx&) {}
    std::map<std::string, std::unique_ptr<Texture3d>> colour, bump;
};

// A sprite picture (glow.png, lens.png, particle.png): its indices as levels, or its upscale's green channel.
struct SpriteTex {
    Texture index;                 // R8: index / 255 (lens.png: 1 where the index is not 0)
    const Texture* up = nullptr;
    float upScale = 1;             // upscale green -> level
    float uvScale[2] = {1, 1};     // (w - 0.2) / w
    void load(Ctx& c, uint32_t nameAddr, bool mask) {
        std::string file = c.exe->cstr(nameAddr);
        const Picture& p = c.pictures->picture(file);
        if (!p.indexed) throw std::runtime_error("engine: " + file + " is not a palette picture");
        std::vector<uint8_t> lv(p.idx.size());
        int top = 0;
        for (size_t i = 0; i < lv.size(); i++) {
            lv[i] = mask ? (p.idx[i] ? 255 : 0) : p.idx[i];
            top = std::max<int>(top, p.idx[i]);
        }
        index.createRaw(p.w, p.h, GL_R8, GL_RED, GL_UNSIGNED_BYTE, lv.data(), true, false, true);
        up = c.pictures->upscaleTex(file, false);
        if (const PictureStore::Upscale* u = c.pictures->upscale(file); u && u->isLevel()) up = nullptr;
        float g = float((p.palette[size_t(top)] >> 8) & 0xff) / 255.0f;
        float level = mask ? 1.0f : float(top) / 255.0f;
        upScale = g > 0 ? level / g : 1.0f;
        uvScale[0] = (float(p.w) - 0.2f) / float(p.w);
        uvScale[1] = (float(p.h) - 0.2f) / float(p.h);
    }
};

// ------------------------------------------------------------------------------------------------- renderer
struct Renderer {
    Program poly, zmap, sprite;
    Shader copy;
    Texture white, black;
    SpriteTex sprites[3];   // glow, lens, particle
    GLuint spriteVao = 0, spriteVbo = 0;
    // multisampled drawing targets (or plain ones where MSAA is not available), one per frame size, most recently
    // used first: tvfin draws the frames on its screens at smaller sizes within each frame
    struct DrawTarget {
        int w = 0, h = 0;
        GLuint msFbo = 0, msColour = 0, msDepth = 0;
        Target plain, resolve;
        void destroy() {
            if (msFbo) gl::DeleteFramebuffers(1, &msFbo);
            if (msColour) gl::DeleteRenderbuffers(1, &msColour);
            if (msDepth) gl::DeleteRenderbuffers(1, &msDepth);
            msFbo = msColour = msDepth = 0;
            plain.destroy();
            resolve.destroy();
        }
    };
    static constexpr size_t kDrawTargets = 12;
    int maxSamples = -1;
    std::vector<std::unique_ptr<DrawTarget>> drawTargets;
    DrawTarget* cur = nullptr;
    Target zTarget;

    explicit Renderer(Ctx& c) {
        poly.build(kPolyVS, kPolyGS, kPolyFS, "engine polygons");
        zmap.build(kPolyVS, kPolyGS, kZmapFS, "engine z map");
        sprite.build(kSpriteVS, nullptr, kSpriteFS, "engine sprites");
        if (!copy.build(kFullscreenVS, kCopyFS, "engine copy")) throw std::runtime_error("engine: copy shader");
        const uint8_t w4[4] = {255, 255, 255, 255}, b4[4] = {0, 0, 0, 255};
        white.createRaw(1, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, w4, true, true, false);
        black.createRaw(1, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, b4, true, true, false);
        sprites[0].load(c, kGlowFile, false);
        sprites[1].load(c, kLensFile, true);
        sprites[2].load(c, kParticleFile, false);
        gl::GenVertexArrays(1, &spriteVao);
        gl::GenBuffers(1, &spriteVbo);
        gl::BindVertexArray(spriteVao);
        gl::BindBuffer(GL_ARRAY_BUFFER, spriteVbo);
        const GLsizei st = 13 * sizeof(float);
        gl::VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, st, (void*)0);
        gl::VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, st, (void*)(2 * sizeof(float)));
        gl::VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, st, (void*)(6 * sizeof(float)));
        gl::VertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, st, (void*)(10 * sizeof(float)));
        for (GLuint i = 0; i < 4; i++) gl::EnableVertexAttribArray(i);
        gl::BindVertexArray(0);
        zTarget.create(kZmapW, kZmapH, true, GL_R32F);
        gl::BindTexture(GL_TEXTURE_2D, zTarget.tex);
        gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }

    // The drawing target for a w x h frame; binds it. Returns false when drawing into `plain` (no MSAA).
    bool bindTarget(int w, int h) {
        if (maxSamples < 0) {
            GLint m = 0;
            gl::GetIntegerv(GL_MAX_SAMPLES, &m);
            maxSamples = std::min<int>(m, 4);
        }
        auto it = std::find_if(drawTargets.begin(), drawTargets.end(),
                               [&](const std::unique_ptr<DrawTarget>& d) { return d->w == w && d->h == h; });
        if (it == drawTargets.end()) {
            if (drawTargets.size() >= kDrawTargets) {
                drawTargets.back()->destroy();
                drawTargets.pop_back();
            }
            drawTargets.insert(drawTargets.begin(), std::make_unique<DrawTarget>());
            drawTargets.front()->w = w;
            drawTargets.front()->h = h;
        } else {
            std::rotate(drawTargets.begin(), it, it + 1);
        }
        cur = drawTargets.front().get();
        DrawTarget& d = *cur;
        if (maxSamples > 1 && !d.msFbo) {
            gl::GenFramebuffers(1, &d.msFbo);
            gl::GenRenderbuffers(1, &d.msColour);
            gl::GenRenderbuffers(1, &d.msDepth);
            gl::BindRenderbuffer(GL_RENDERBUFFER, d.msColour);
            gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, maxSamples, GL_RGBA16, w, h);
            gl::BindRenderbuffer(GL_RENDERBUFFER, d.msDepth);
            gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, maxSamples, GL_DEPTH24_STENCIL8, w, h);
            gl::BindFramebuffer(GL_FRAMEBUFFER, d.msFbo);
            gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, d.msColour);
            gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, d.msDepth);
            if (gl::CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                SDL_Log("engine: %d-sample target %dx%d incomplete, drawing without MSAA", maxSamples, w, h);
                maxSamples = 0;
            }
        }
        if (d.resolve.w != w || d.resolve.h != h) d.resolve.create(w, h, false, GL_RGBA16);
        if (maxSamples > 1) {
            gl::BindFramebuffer(GL_FRAMEBUFFER, d.msFbo);
            gl::Viewport(0, 0, w, h);
            return true;
        }
        if (d.plain.w != w || d.plain.h != h) d.plain.create(w, h, true, GL_RGBA16);
        d.plain.bind();
        return false;
    }

    GpuGeometry& geometry(const Mesh& m) {
        if (!m.gpu || m.gpu->owner != &m) {
            m.gpu = std::make_shared<GpuGeometry>();
            m.gpu->owner = &m;
        }
        GpuGeometry& g = *m.gpu;
        if (g.version == m.version) return g;
        if (!g.vao) {
            gl::GenVertexArrays(1, &g.vao);
            gl::GenBuffers(1, &g.vbo);
            gl::BindVertexArray(g.vao);
            gl::BindBuffer(GL_ARRAY_BUFFER, g.vbo);
            const GLsizei st = 15 * sizeof(float);
            const int sizes[5] = {3, 3, 2, 4, 3};
            size_t off = 0;
            for (GLuint i = 0; i < 5; i++) {
                gl::VertexAttribPointer(i, sizes[i], GL_FLOAT, GL_FALSE, st, (void*)(off * sizeof(float)));
                gl::EnableVertexAttribArray(i);
                off += size_t(sizes[i]);
            }
            gl::BindVertexArray(0);
        }
        std::vector<int> order(m.faces.size());
        for (size_t i = 0; i < order.size(); i++) order[i] = int(i);
        std::stable_sort(order.begin(), order.end(),
                         [&](int a, int b) { return m.faces[size_t(a)].material < m.faces[size_t(b)].material; });
        std::vector<float> data;
        data.reserve(order.size() * 45);
        g.groups.clear();
        for (int fi : order) {
            const Face& f = m.faces[size_t(fi)];
            if (g.groups.empty() || g.groups.back().material != f.material)
                g.groups.push_back({f.material, int(data.size() / 15), 0});
            g.groups.back().count += 3;
            Vec3 cen = (m.verts[size_t(f.v[0])] + m.verts[size_t(f.v[1])] + m.verts[size_t(f.v[2])]) * (1.0f / 3.0f);
            for (int k = 0; k < 3; k++) {
                const Vec3& p = m.verts[size_t(f.v[k])];
                const Vec3& n = m.normals[size_t(f.v[k])];
                const float v[15] = {p.x, p.y, p.z, n.x, n.y, n.z, f.uv[k][0], f.uv[k][1],
                                     f.n.x, f.n.y, f.n.z, f.d, cen.x, cen.y, cen.z};
                data.insert(data.end(), v, v + 15);
            }
        }
        gl::BindBuffer(GL_ARRAY_BUFFER, g.vbo);
        gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(data.size() * sizeof(float)), data.data(), GL_DYNAMIC_DRAW);
        g.version = m.version;
        return g;
    }
};

}  // namespace

// ------------------------------------------------------------------------------------------- texture loading
std::string archiveName(Ctx& c, const std::string& name) {
    if (name.empty()) return "";
    if (c.exe->has(name)) return name;
    if (name.size() >= 5) {
        std::string alt = name.substr(0, name.size() - 3) + "png";
        if (c.exe->has(alt)) return alt;
    }
    return "";
}

const Texture3d* loadTexture(Ctx& c, const std::string& name) {
    std::string file = archiveName(c, name);
    if (file.empty()) {
        SDL_Log("engine: no texture %s", name.c_str());
        return nullptr;
    }
    auto& cache = c.shared<TextureCache>().colour;
    auto it = cache.find(lower(file));
    if (it != cache.end()) return it->second.get();
    const Picture& p = c.pictures->picture(file);
    auto t = std::make_unique<Texture3d>();
    t->file = file;
    t->w = p.w;
    t->h = p.h;
    t->trueColour = !p.indexed;
    t->colour.createRaw(p.w, p.h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, p.rgba.data(), true, true, true);
    anisotropic();
    const PictureStore::Upscale* u = c.pictures->upscale(file);
    if (u && !u->isLevel()) t->upscale = c.pictures->upscaleTex(file, true);
    const Texture3d* raw = t.get();
    cache[lower(file)] = std::move(t);
    return raw;
}

const Texture3d* loadBumpMap(Ctx& c, const std::string& name) {
    std::string file = archiveName(c, name);
    if (file.empty()) {
        SDL_Log("engine: no bump map %s", name.c_str());
        return nullptr;
    }
    auto& cache = c.shared<TextureCache>().bump;
    auto it = cache.find(lower(file));
    if (it != cache.end()) return it->second.get();
    const Picture& p = c.pictures->picture(file);
    if (!p.indexed) throw std::runtime_error("engine: invalid format for bump map " + file);
    auto t = std::make_unique<Texture3d>();
    t->file = file;
    t->w = p.w;
    t->h = p.h;
    // 0x42d208: du = h(x - 1) - h(x + 1), dv = h(y - 1) - h(y + 1), clamped to -128 .. 127, neighbours wrapped
    std::vector<float> grad(size_t(p.w) * size_t(p.h) * 2);
    auto H = [&](int x, int y) { return int(p.idx[size_t((y + p.h) % p.h) * size_t(p.w) + size_t((x + p.w) % p.w)]); };
    for (int y = 0; y < p.h; y++)
        for (int x = 0; x < p.w; x++) {
            size_t i = (size_t(y) * size_t(p.w) + size_t(x)) * 2;
            grad[i] = float(std::clamp(H(x - 1, y) - H(x + 1, y), -128, 127));
            grad[i + 1] = float(std::clamp(H(x, y - 1) - H(x, y + 1), -128, 127));
        }
    // With the 4x upscale of the heights (art/tex_<name>.png, 16-bit levels): the original's heights plus the upscale's
    // detail (the upscale with each block's mean moved to the original texel's height, the correction interpolated with
    // a cubic B-spline), and the same differences, one original texel to each side, at every texel of the upscale,
    // mipmapped: the displacement changes smoothly instead of in whole levels per texel.
    const PictureStore::Upscale* u = c.pictures->upscale(file);
    if (u && u->isLevel() && u->w >= p.w && u->h >= p.h && u->w % p.w == 0 && u->h % p.h == 0) {
        const int sx = u->w / p.w, sy = u->h / p.h;
        std::vector<float> corr(size_t(p.w) * size_t(p.h), 0.0f), lv(u->level);
        for (int y = 0; y < u->h; y++)
            for (int x = 0; x < u->w; x++)
                corr[size_t(y / sy) * size_t(p.w) + size_t(x / sx)] -= u->level[size_t(y) * size_t(u->w) + size_t(x)];
        for (int y = 0; y < p.h; y++)
            for (int x = 0; x < p.w; x++) {
                float& k = corr[size_t(y) * size_t(p.w) + size_t(x)];
                k = float(H(x, y)) + k / float(sx * sy);
            }
        auto C = [&](int x, int y) { return corr[size_t((y + p.h) % p.h) * size_t(p.w) + size_t((x + p.w) % p.w)]; };
        auto spline = [](float t, float w[4]) {   // cubic B-spline weights: smooth, no texel-sized facets
            w[0] = (1 - t) * (1 - t) * (1 - t) / 6;
            w[1] = (3 * t * t * t - 6 * t * t + 4) / 6;
            w[2] = (-3 * t * t * t + 3 * t * t + 3 * t + 1) / 6;
            w[3] = t * t * t / 6;
        };
        std::vector<float> rows(size_t(u->w) * size_t(p.h));   // the correction along x, then along y
        for (int x = 0; x < u->w; x++) {
            float f = (float(x) + 0.5f) / float(sx) - 0.5f, w[4];
            int x0 = int(std::floor(f));
            spline(f - float(x0), w);
            for (int y = 0; y < p.h; y++) {
                float s = 0;
                for (int i = 0; i < 4; i++) s += w[i] * C(x0 - 1 + i, y);
                rows[size_t(y) * size_t(u->w) + size_t(x)] = s;
            }
        }
        for (int y = 0; y < u->h; y++) {
            float f = (float(y) + 0.5f) / float(sy) - 0.5f, w[4];
            int y0 = int(std::floor(f));
            spline(f - float(y0), w);
            const float* r[4];
            for (int j = 0; j < 4; j++) r[j] = &rows[size_t((y0 - 1 + j + p.h) % p.h) * size_t(u->w)];
            float* out = &lv[size_t(y) * size_t(u->w)];
            for (int x = 0; x < u->w; x++) out[x] += w[0] * r[0][x] + w[1] * r[1][x] + w[2] * r[2][x] + w[3] * r[3][x];
        }
        auto L = [&](int x, int y) { return lv[size_t((y + u->h) % u->h) * size_t(u->w) + size_t((x + u->w) % u->w)]; };
        std::vector<float> fine(size_t(u->w) * size_t(u->h) * 2);
        for (int y = 0; y < u->h; y++)
            for (int x = 0; x < u->w; x++) {
                size_t i = (size_t(y) * size_t(u->w) + size_t(x)) * 2;
                fine[i] = std::clamp(L(x - sx, y) - L(x + sx, y), -128.0f, 127.0f);
                fine[i + 1] = std::clamp(L(x, y - sy) - L(x, y + sy), -128.0f, 127.0f);
            }
        t->gradient.createRaw(u->w, u->h, GL_RG32F, GL_RG, GL_FLOAT, fine.data(), true, true, true);
    } else {
        t->gradient.createRaw(p.w, p.h, GL_RG32F, GL_RG, GL_FLOAT, grad.data(), true, true, false);
    }
    const Texture3d* raw = t.get();
    cache[lower(file)] = std::move(t);
    return raw;
}

// ----------------------------------------------------------------------------------------------------- frame
Frame::Frame(Ctx& c, const View& v, const Environment& e) : env(e), c_(c), view_(v) {}

void Frame::clear(Vec3 colour) {
    clear_ = true;
    clearColour_ = colour;
}

void Frame::scene(const Scene& s) {
    for (const Mesh& m : s.meshes) {
        if (m.hidden) continue;
        Xform w = m.world;
        if (m.lock) w.t = view_.pos;   // 0x42d8e4: lock meshes follow the camera's position
        mesh(m, w, &s);
    }
}

void Frame::mesh(const Mesh& m, const Xform& toWorld, const Scene* lights, const std::vector<Material>* materials) {
    DrawItem it{&m, toWorld, materials, {}, Vec3()};
    if (!it.materials) it.materials = !m.materials.empty() ? &m.materials : (lights ? &lights->materials : nullptr);
    if (lights) {
        for (const Light& L : lights->lights) it.lights.push_back(&L);
        it.ambient = lights->ambient;
    }
    items_.push_back(std::move(it));
}

namespace {

void bindTex(int unit, GLuint id) {
    gl::ActiveTexture(GLenum(GL_TEXTURE0 + unit));
    gl::BindTexture(GL_TEXTURE_2D, id);
}

// The filler a material's polygons use (dispatcher 0x425d48), or -1 for none.
int fillerOf(const Material* m) {
    if (!m) return 0;
    if (m->feedback()) return 8;
    int f = m->maps & 7;
    if (f == 2 || f == 3 || f == 6) return -1;
    if (f == 5 && m->texture && m->texture->trueColour) return -1;   // 0x44177c draws only 8-bit textures
    return f;
}

}  // namespace

void Frame::draw(Target* target) {
    Renderer& R = c_.shared<Renderer>();
    Target& out = target ? *target : *c_.out;
    const int W = out.w, H = out.h;
    const float N = view_.nearZ, F = view_.farZ;

    gl::Disable(GL_BLEND);
    gl::Disable(GL_CULL_FACE);
    gl::Disable(GL_SCISSOR_TEST);

    auto drawItems = [&](Program& P, bool zpass) {
        P.set("uCot", view_.cot);
        P.set("uNear", N);
        P.set("uFar", F);
        P.set("uDropZ", F / 4999.0f);
        if (!zpass) {
            P.set("uTexA", 0);
            P.set("uTexEnv", 1);
            P.set("uBump", 2);
            P.set("uPrev", 3);
            P.set("uFog", env.fog ? 1 : 0);
            P.set("uFogColour", env.fogColour);
            P.set("uFogA", env.fogNear);
            P.set("uFogB", env.fogFar);
            P.set("uCue", env.cue ? 1 : 0);
            P.set("uCueA", 1.0f - env.cueNear);
            P.set("uCueB", (env.cueFar - env.cueNear) / F);
        }
        for (const DrawItem& it : items_) {
            const Mesh& m = *it.mesh;
            if (m.faces.empty()) continue;
            GpuGeometry& g = R.geometry(m);
            Xform objToCam = view_.toCam * it.toWorld;
            Xform inv = it.toWorld.inverse();
            Mat4 mc = toMat4(objToCam);
            gl::UniformMatrix4fv(P.loc("uObjToCam"), 1, GL_FALSE, mc.m);
            P.set("uCamObj", inv * view_.pos);
            if (!zpass) {
                // 0x4292c8: the lights whose outer range reaches the mesh's bounding sphere, in object space. The
                // distance is sqrt(2 x^2 + y^2) (x squared twice, z left out), which leaves out lights that do reach
                // meshes whose vertices lie far from their origin (room3's pillars and walls): kept, as it decides
                // which surfaces are lit.
                float pos[kMaxLights * 3], col[kMaxLights * 3], rr[kMaxLights * 2];
                int n = 0;
                for (const Light* L : it.lights) {
                    if (n == kMaxLights) break;
                    Vec3 lo = inv * L->pos;
                    if (std::sqrt(2.0f * lo.x * lo.x + lo.y * lo.y) - m.radius >= L->outer) continue;
                    Vec3 c = L->colour * L->multiplier;
                    pos[3 * n] = lo.x, pos[3 * n + 1] = lo.y, pos[3 * n + 2] = lo.z;
                    col[3 * n] = c.x, col[3 * n + 1] = c.y, col[3 * n + 2] = c.z;
                    rr[2 * n] = L->inner * L->inner, rr[2 * n + 1] = L->outer * L->outer;
                    n++;
                }
                P.set("uLights", n);
                if (n) {
                    gl::Uniform3fv(P.loc("uLightPos"), n, pos);
                    gl::Uniform3fv(P.loc("uLightCol"), n, col);
                    gl::Uniform2fv(P.loc("uLightR"), n, rr);
                }
                P.set("uAmbient", it.ambient);
            }
            gl::BindVertexArray(g.vao);
            for (const GpuGeometry::Group& gr : g.groups) {
                const Material* mat = nullptr;
                if (it.materials && gr.material >= 0 && gr.material < int(it.materials->size()))
                    mat = &(*it.materials)[size_t(gr.material)];
                int filler = fillerOf(mat);
                if (filler < 0) continue;
                P.set("uTwoSided", mat && mat->twoSided() ? 1 : 0);
                if (!zpass) {
                    int fill = env.lighting && mat ? (mat->shading & 3) : 0;
                    P.set("uFiller", filler);
                    P.set("uFlat", filler == 0 ? 1 : 0);
                    P.set("uLit", fill != 0 ? 1 : 0);
                    P.set("uGouraud", fill == 3 ? 1 : 0);
                    P.set("uMatColour", mat ? mat->ambient : Vec3(1, 1, 1));
                    const Texture3d* a = mat ? mat->texture : nullptr;
                    const Texture3d* e = mat ? mat->env : nullptr;
                    const Texture3d* b = mat ? mat->bump : nullptr;
                    bindTex(0, a ? a->colourId() : R.white.id);
                    bindTex(1, e ? e->colourId() : R.white.id);
                    bindTex(2, b ? b->gradient.id : R.black.id);
                    bindTex(3, feedback_ ? feedback_ : R.black.id);
                    P.set("uScaleA", a ? (float(a->w) - 0.2f) / float(a->w) : 1.0f,
                          a ? (float(a->h) - 0.2f) / float(a->h) : 1.0f);
                    P.set("uScaleEnv", e ? (float(e->w) - 0.2f) / float(e->w) : 1.0f,
                          e ? (float(e->h) - 0.2f) / float(e->h) : 1.0f);
                    P.set("uEnvSize", e ? float(e->w) : 1.0f, e ? float(e->h) : 1.0f);
                }
                gl::DrawArrays(GL_TRIANGLES, gr.first, gr.count);
            }
        }
        gl::BindVertexArray(0);
    };

    // the point z test's depth map: camera z of the nearest polygon
    if (!sprites_.empty()) {
        R.zTarget.bind();
        gl::ClearColor(1e30f, 1e30f, 1e30f, 1e30f);
        gl::ClearDepth(1.0);
        gl::DepthMask(GL_TRUE);
        gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        gl::Enable(GL_DEPTH_TEST);
        gl::DepthFunc(GL_LESS);
        gl::UseProgram(R.zmap.id);
        drawItems(R.zmap, true);
    }

    // polygons
    bool ms = R.bindTarget(W, H);
    gl::Disable(GL_DEPTH_TEST);
    if (clear_) {
        gl::ClearColor(clearColour_.x, clearColour_.y, clearColour_.z, 1.0f);
        gl::Clear(GL_COLOR_BUFFER_BIT);
    } else {
        R.copy.use();
        R.copy.set("uTex", 0);
        bindTex(0, out.tex);
        drawFullscreen();
    }
    gl::DepthMask(GL_TRUE);
    gl::ClearDepth(1.0);
    gl::Clear(GL_DEPTH_BUFFER_BIT);
    gl::Enable(GL_DEPTH_TEST);
    gl::DepthFunc(GL_LESS);
    gl::UseProgram(R.poly.id);
    drawItems(R.poly, false);
    gl::Disable(GL_DEPTH_TEST);

    // sprites: particles, then the flares' glows and lens elements, added
    if (!sprites_.empty()) {
        std::vector<float> data;
        int firsts[3] = {0, 0, 0}, counts[3] = {0, 0, 0};
        static const float corners[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
        for (int t = 0; t < 3; t++) {
            firsts[t] = int(data.size() / 13);
            for (const Sprite& s : sprites_) {
                if (s.texture != t) continue;
                for (const auto& cn : corners) {
                    const float v[13] = {cn[0],          cn[1],          s.x,    s.y,  s.w,  s.h, s.colour.x / 255.0f,
                                         s.colour.y / 255.0f, s.colour.z / 255.0f, float(s.mode), s.px, s.py, s.pz};
                    data.insert(data.end(), v, v + 13);
                }
                counts[t] += 6;
            }
        }
        gl::BindVertexArray(R.spriteVao);
        gl::BindBuffer(GL_ARRAY_BUFFER, R.spriteVbo);
        gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(data.size() * sizeof(float)), data.data(), GL_DYNAMIC_DRAW);
        gl::Enable(GL_BLEND);
        gl::BlendFunc(GL_ONE, GL_ONE);
        gl::UseProgram(R.sprite.id);
        R.sprite.set("uTex", 0);
        R.sprite.set("uZmap", 1);
        R.sprite.set("uZLimit", F * 32768.0f / 64512.0f);
        bindTex(1, R.zTarget.tex);
        for (int t = 0; t < 3; t++) {
            if (!counts[t]) continue;
            const SpriteTex& st = R.sprites[t];
            bindTex(0, st.up ? st.up->id : st.index.id);
            if (st.up) R.sprite.set("uChannel", 0.0f, 1.0f, 0.0f, 0.0f);
            else R.sprite.set("uChannel", 1.0f, 0.0f, 0.0f, 0.0f);
            R.sprite.set("uLevelScale", st.up ? st.upScale : 1.0f);
            R.sprite.set("uUVScale", st.uvScale[0], st.uvScale[1]);
            gl::DrawArrays(GL_TRIANGLES, firsts[t], counts[t]);
        }
        gl::BindVertexArray(0);
        gl::Disable(GL_BLEND);
    }

    // resolve and copy into the frame (clamped: the sprites saturate)
    if (ms) {
        gl::BindFramebuffer(GL_READ_FRAMEBUFFER, R.cur->msFbo);
        gl::BindFramebuffer(GL_DRAW_FRAMEBUFFER, R.cur->resolve.fbo);
        gl::BlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    out.bind();
    R.copy.use();
    R.copy.set("uTex", 0);
    bindTex(0, ms ? R.cur->resolve.tex : R.cur->plain.tex);
    drawFullscreen();
    setBlend(Blend::None);
    if (target) c_.out->bind();
    items_.clear();
    sprites_.clear();
}

}  // namespace hyper::eng
