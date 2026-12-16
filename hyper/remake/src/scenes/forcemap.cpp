// Forcemap (9:00 .. 13:00, records 2236 .. 3082): forcemap.png mapped 1:1 onto the screen, pulled into swirls around
// three invisible points that drift on Lissajous paths and darkened around them (hyper/re/notes-fx2d.md section 4).
// Ports the load 0x406270, the start-up 0x40629c, the frame 0x406528 with its grids 0x406350, the grid mapper 0x417db4
// and the one-layer combiner 0x417d0c / 0x417fb2 with the full shade table 0x4179e0.
//
// Evaluated exactly instead of the original's shortcuts: the displacement and the shade are computed at every output
// pixel (the original computes them at the corners of 8 x 8 pixel blocks and interpolates bilinearly, which makes the
// swirls polygonal near the points); the shade is continuous (the table has 64 levels, the interpolated level is
// truncated, and so is each channel); the texture is read filtered (nearest texels in the original). Kept: the
// mapper's one-line shift (fx2d_common.h). The full table's brightening half (levels 64 .. 127, with its red-complement
// quirk) is never reached: the level is at most 63.99998, so the table only darkens here.
#include <cmath>

#include "fx2d_common.h"

namespace {

constexpr uint32_t kName = 0x450a99;     // "forcemap.png", passed by the load 0x406270
constexpr uint32_t kPoints = 0x45544c;   // 3 points of 0x1c bytes: x, y (written per frame), fx, fy, phase x, phase y, k
constexpr double kPiD = 3.14159265358979323846;

const char* kFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D tex, texUp;
uniform int texArt;
uniform vec3 pts[3];      // the points' x, y (pixels) and strength k / 65536

void main() {
    vec2 g = fxGrid(fxPicture());
    vec2 t = g;                        // texel (u, v): the pixel's own texel plus the displacement
    float shade = 63.99998;            // 0x4a7ffffc / 65536
    for (int e = 0; e < 3; e++) {
        vec2 d = g - pts[e].xy;
        float d2 = dot(d, d) + 500.0;
        t += pts[e].z * d / d2;
        shade *= min((d2 + 5000.0) * 6.66666667e-05, 1.0);
    }
    // the full table's darkening half: colour x level / 64, levels 0 .. 63
    o = vec4(fxTexel(tex, texUp, texArt, t) * min(shade, 63.0) / 64.0, 1.0);
}
)";

struct Point {
    double fx, fy, phx, phy, k;
};

class ForcemapScene : public Scene {
public:
    void init(Ctx& c) override {
        map_.load(c, c.exe->cstr(kName));
        for (int e = 0; e < 3; e++) {
            uint32_t b = kPoints + 0x1c * e;
            pts_[e] = {c.exe->f32(b + 8), c.exe->f32(b + 12), c.exe->f32(b + 16), c.exe->f32(b + 20), c.exe->f32(b + 24)};
        }
        shader_.build(kFullscreenVS, std::string(fx2d::kGLSL) + kFS, "forcemap");
    }

    void render(Ctx& c, double r) override {
        double n = fx2d::frameN(c, r);
        // 0x406350: the points' positions from n (refreshes since 9:00)
        float p[9];
        for (int e = 0; e < 3; e++) {
            const Point& q = pts_[e];
            p[3 * e + 0] = float(std::cos((n + q.phx) * q.fx * kPiD) * 150.0 + 160.0);
            p[3 * e + 1] = float(std::cos((n + q.phy) * q.fy * kPiD) * 90.0 + 100.0);
            p[3 * e + 2] = float(q.k / 65536.0);
        }
        setBlend(Blend::None);
        shader_.use();
        fx2d::setTarget(c, shader_);
        map_.bind(shader_, "tex", 0);
        gl::Uniform3fv(shader_.loc("pts"), 3, p);
        drawFullscreen();
    }

private:
    fx2d::Map map_;
    Point pts_[3] = {};
    Shader shader_;
};

}  // namespace

REGISTER_SCENE(ForcemapScene, "forcemap");
