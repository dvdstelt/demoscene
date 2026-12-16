// The field warp that fil and blob share (hyper/re/notes-scenes-b.md section 4): a 256 x 256 texture lying 1:1 under
// the screen, pushed radially by two or four moving poles and darkened near them, then a morphing 3D Studio object over
// it. Ports the parts' common frame (fil 0x4084a8, blob 0x408ac8): the grids (fil 0x40822c, blob 0x408738), the grid
// mapper 0x417db4 and the one-layer combiner 0x417d0c / 0x417fb2 with the half shade table 0x417bd4, then the camera
// 0x415128, the scene update 0x414148 and the polygons (flush 0x40de88) at keyframe t. Header only, so that each part
// builds on its own (HYPER_PARTS); fil.cpp and blob.cpp give the poles and the shade.
//
// Evaluated exactly instead of the original's shortcuts: the displacement and the shade are computed at every output
// pixel (the original computes them at the corners of 8 x 8 pixel blocks, 41 x 26 points, and interpolates the texel
// coordinates and the shade bilinearly, which makes the swirls polygonal near the poles); the shade is continuous (the
// table has 64 levels, the interpolated level is truncated, and so is each channel: the remake takes the level minus
// half a step, the mean of the truncation, capped at the table's top level); the texture is read filtered over the
// output pixel's footprint (nearest texels in the original; near the poles, where the displacement changes by tens of
// texels from one pixel to the next and the original shows noise, the footprint takes the texture's mean colour, at a
// shade close to black); the poles and the object move at the fractional t of each refresh instead of whole
// refreshes. Kept: the mapper's one-line shift (fx2d_common.h) and the texel under each pixel at rest (texel k shows
// at pixel k, the truncation's texel, so the filtered read is half a texel on).
#pragma once
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

#include "fx2d_common.h"
#include "hyper/engine.h"

namespace field {

namespace eng = hyper::eng;

constexpr double kPiD = 3.14159265358979323846;

// A pole of the field: position in picture pixels, strength in texels times pixels (the original's 16.16 strength,
// s / 65536): the pole moves the texture under the pixel at distance d by s d / (|d|^2 + 500) texels.
struct Pole {
    double x = 0, y = 0, s = 0;
};

// A pole record's path (0x1c bytes: x, y, fx, fy, phase x, phase y, s; x, y and s are written per frame): the
// frequencies times pi as the grid routines keep them, and the phases in refreshes.
struct Path {
    double kx = 0, ky = 0, phx = 0, phy = 0;
};
inline Path readPath(const HyperExe& exe, uint32_t record) {
    return {exe.f32(record + 8) * kPiD, exe.f32(record + 12) * kPiD, exe.f32(record + 16), exe.f32(record + 20)};
}

// The shade of 4.4: level w / 65536 starts at `top`, every pole with f = (d^2 + 500 + add) * mul < 1 multiplies it by
// f, the level is at least `floor`; the table gives colour * level / 128 for whole levels 0 .. `cap`.
struct Shade {
    double top, add, mul, floor, cap;
};

inline const char* kFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D tex, texUp;
uniform int texArt;
uniform int nPoles;
uniform vec3 poles[4];     // x, y (picture pixels), strength (texels x pixels)
uniform vec4 shade;        // top level, add, mul, floor
uniform float cap;

void main() {
    vec2 g = fxGrid(fxPicture());
    vec2 t = g;            // texel coordinates: the pixel's own texel plus the displacement
    float level = shade.x;
    for (int k = 0; k < nPoles; k++) {
        vec2 d = g - poles[k].xy;
        float d2 = dot(d, d) + 500.0;
        t += poles[k].z * d / d2;
        level *= min((d2 + shade.y) * shade.z, 1.0);
    }
    level = max(level, shade.w);
    // the original reads the texel the coordinate falls in (truncation): its centre is half a texel on
    vec3 c = fxTexelGrad(tex, texUp, texArt, t + 0.5, dFdx(t), dFdy(t));
    o = vec4(c * clamp(level - 0.5, 0.0, cap) / 128.0, 1.0);
}
)";

// A part of the field effect: the texture, the scene, and per frame the poles and the object at keyframe t.
class FieldScene : public Scene {
public:
    // `texName`, `sceneName`: the addresses of the file names the part's initialiser passes.
    FieldScene(const char* name, uint32_t texName, uint32_t sceneName, const Shade& shade)
        : name_(name), texName_(texName), sceneName_(sceneName), shade_(shade) {}

    void init(Ctx& c) override {
        map_.load(c, c.exe->cstr(texName_));
        scene_ = eng::load3ds(c, c.exe->cstr(sceneName_));
        if (scene_.cameras.empty()) throw std::runtime_error(std::string(name_) + ": the scene has no camera");
        if (!shader_.build(kFullscreenVS, std::string(fx2d::kGLSL) + kFS, name_))
            throw std::runtime_error(std::string(name_) + ": field shader");
        initPoles(c);
    }

    void render(Ctx& c, double r) override {
        // t = [0x45db9c] of the frame record r shows (both parts read it once per frame, for the field and the object)
        double t = c.counter(r);
        drawField(c, poles(t));
        eng::View view = eng::cameraView(scene_.cameras[0], t, c.overlay->zoom(c, r));
        scene_.update(t);
        eng::Frame fr(c, view, eng::environment(scene_));   // no clear: the engine's frame begin clears only z
        fr.scene(scene_);
        fr.draw();
    }

protected:
    virtual void initPoles(Ctx& c) = 0;
    virtual std::vector<Pole> poles(double t) const = 0;

private:
    void drawField(Ctx& c, const std::vector<Pole>& ps) const {
        float p[12] = {};
        int n = int(ps.size() < 4 ? ps.size() : 4);
        for (int k = 0; k < n; k++) {
            p[3 * k] = float(ps[size_t(k)].x);
            p[3 * k + 1] = float(ps[size_t(k)].y);
            p[3 * k + 2] = float(ps[size_t(k)].s);
        }
        setBlend(Blend::None);
        shader_.use();
        fx2d::setTarget(c, shader_);
        map_.bind(shader_, "tex", 0);
        shader_.set("nPoles", n);
        gl::Uniform3fv(shader_.loc("poles"), 4, p);
        shader_.set("shade", float(shade_.top), float(shade_.add), float(shade_.mul), float(shade_.floor));
        shader_.set("cap", float(shade_.cap));
        drawFullscreen();
    }

    const char* name_;
    uint32_t texName_, sceneName_;
    Shade shade_;
    fx2d::Map map_;
    Shader shader_;
    eng::Scene scene_;
};

}  // namespace field
