// Part 12 (overlay file 12, entry 0x23098): a flight through a long tube whose shape morphs between five others all the time
// (0x22e60). Its own filler (0x1f654) adds the texels of two textures; the object has no texture coordinates of its own, so
// one of them only adds a constant and the other one, a round glow read as an environment map, gives the purple rays.
// fashion/re/notes-p11-p12.md.
#include <algorithm>
#include <cmath>

#include "demo.h"
#include "exe.h"
#include "fashion/engine.h"
#include "p11_p12_levels.h"

namespace {
using namespace fashion;

constexpr uint32_t kPalette = 0x23330, kGlow = 0x2fc30, kClouds = 0x23630;
constexpr uint32_t kOrder = 0x22e10, kShapes = 0x22e40;    // the order of the shapes, ended by -1; pointers to {vertices, normals}
constexpr double kFirstPicture = 1.04;                     // refreshes from main's call to the first picture (capture)
constexpr double kMorphStep = 51.0 / 512.0;                // shapes per drawn frame
constexpr double kStartZ = -2500, kSpeed = 18;             // the flight, per timer tick
constexpr float kTopLevel = 31;                            // two texels of 0 .. 15 are 30 at most

const char* kShowFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D layer;      // the glow's level / top, and the coverage
uniform float top, base;      // base: the first texel of the other texture
void main() {
    vec4 l = texture(layer, uv);
    o = vec4(colourOf(l.r * top + l.a * base), 1.0);
}
)";

class Rays : public Scene {
public:
    void init(Ctx& c) override {
        const ProgramImage& p = c.exe->part(12);
        const int verts = p.u16(0xa080), faces = p.u16(0xa082);
        object_ = readObject(p, verts, faces, p.u32(0xa084), p.u32(0xa088), p.u32(0xa08c), 0);
        object_.normals.resize(size_t(verts));
        axes_ = readEnvAxes(p, 0x228b4);
        for (uint32_t a = kOrder; p.s32(a) >= 0; a += 4) order_.push_back(p.u32(a));
        const uint32_t shapes = *std::max_element(order_.begin(), order_.end()) + 1;
        for (uint32_t i = 0; i < shapes; i++) {
            const uint32_t at = p.u32(kShapes + i * 4);
            shapes_.push_back({vectors(p, p.u32(at), verts, 1.0f), vectors(p, p.u32(at + 4), verts, 0.5f)});
        }
        base_ = p.u8(kClouds);
        glow_ = &lightMap(c, "p12_light", p.bytes(kGlow, kLightW * kLightH), ownGlow_);
        const Palette pal = readPalette(p.bytes(kPalette, 768));
        background_ = pal[0];
        createPaletteTexture(ramp_, pal);
        show_.build(kFullscreenVS, (std::string(kPaletteGLSL) + kShowFS).c_str(), "p12 show");
    }

    void render(Ctx& c, double r) override {
        const double first = c.part->start + kFirstPicture;
        if (r < first - 1) return;                           // the program sets its palette one refresh earlier
        c.clear(background_);
        // The part goes on until music position 3e:28, but the tube is behind the viewer after 574 frames.
        if (r >= first) tube(c, r - first + 1);
    }

private:
    struct Shape {
        std::vector<Vec3> verts, normals;
    };
    static std::vector<Vec3> vectors(const ProgramImage& p, uint32_t at, int n, float scale) {
        std::vector<Vec3> v;
        for (uint32_t i = 0; i < uint32_t(n); i++, at += 6)
            v.push_back(Vec3(p.s16(at), p.s16(at + 2), p.s16(at + 4)) * scale);
        return v;
    }
    // the program's sine at an angle that grows by `step` (of 2048) per frame
    static float wave(double step, double n) { return float(std::sin(std::fmod(step * n, kTurn) * 2 * 3.14159265358979 / kTurn)); }

    void morph(double n) {
        const Steps s = stepsOf(n * kMorphStep);
        const Shape& a = shapes_[order_[size_t(s.n) % order_.size()]];
        const Shape& b = shapes_[order_[size_t(s.n + 1) % order_.size()]];
        const float w = float(s.frac);
        for (size_t i = 0; i < object_.verts.size(); i++) {
            object_.verts[i] = a.verts[i] * (1 - w) + b.verts[i] * w;
            object_.normals[i] = a.normals[i] * (1 - w) + b.normals[i] * w;
        }
    }

    void tube(Ctx& c, double n) {
        morph(n);
        Pose pose;
        pose.angle = Vec3(wave(0x14, n), wave(0xe, n), wave(0x10, n)) * 256.0f;
        pose.pre = Vec3(512 * wave(0x22, n), 256 * wave(0x1e, n), 1280 * wave(0x1c, n) + float(kStartZ + kSpeed * (n - 1)));
        std::vector<Vertex> v;
        transform(object_, 0, int(object_.verts.size()), pose, &axes_, v);
        projectClamped(v, pose.cx, pose.cy, float(kAspect));
        std::vector<Corner> tris;
        for (int f : visibleFaces(object_.faces, v)) addFace(tris, object_.faces[size_t(f)], v);
        if (tris.empty()) return;
        Painter::Options o;
        o.tint = Vec3(1, 1, 1) * (1.0f / kTopLevel);
        const Target& layer = c.shared<Painter>().layer(c.out->w, c.out->h, tris, {{glow_, kLightW, kLightH, 0, tris.size()}}, o);
        c.out->bind();
        setBlend(Blend::None);
        show_.use();
        show_.set("layer", 0);
        show_.set("palette", 1);
        show_.set("top", kTopLevel);
        show_.set("base", base_);
        layer.bindTex(0);
        ramp_.bind(1);
        drawFullscreen();
    }

    Object object_;                                         // the shape of the instant, with the file's faces
    EnvAxes axes_;
    std::vector<uint32_t> order_;
    std::vector<Shape> shapes_;
    float base_ = 0;
    Vec3 background_;
    const Texture* glow_ = nullptr;
    Texture ownGlow_, ramp_;
    Shader show_;
};
REGISTER_SCENE(Rays, "p12");
}  // namespace
