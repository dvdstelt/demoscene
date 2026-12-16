// Mulju (35:58 .. 37:02, records 8398 .. 8635): two warped textures added together and shaded, mulju00a.png (green
// pentagonal bands) turned and scaled by a five-lobed, pulsing radial factor and mulju00b.png (red and purple blobs) in
// rippling polar coordinates, under a soft pattern of horizontal and vertical waves (hyper/re/notes-fx2d.md section 3).
// Ports the load 0x404af4, the start-up 0x404b44, the frame 0x404f28 with its grids 0x404c24, the grid mapper 0x417db4
// and the two-layer combiner 0x417d24 / 0x4181ef with the half shade tables 0x417bd4.
//
// Evaluated exactly instead of the original's shortcuts: both warps and the shade at every output pixel (the original
// evaluates them at the corners of 8 x 8 pixel blocks and interpolates bilinearly, which shows as blocks near the
// centre, where the warp changes fast); an exact square root instead of the table square root 0x404d80 (about 12 bits);
// a continuous shade (64 levels, truncated, in the original); filtered texture reads (nearest texels). Kept: the
// mapper's one-line shift (fx2d_common.h), so the warp's centre is at pixel (156, 99).
#include "fx2d_common.h"

namespace {

constexpr uint32_t kNames[2] = {0x45068d, 0x45069a};   // "mulju00a.png", "mulju00b.png", passed by the load 0x404af4

const char* kFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D texA, texAUp, texB, texBUp;
uniform int texAArt, texBArt;
uniform float n;    // [0x45db9c]

void main() {
    // the grid's coordinates: grid point (i + 20, j + 13) is pixel (8 (i + 20), 8 (j + 13)), x = i + 0.5, y = j + 0.5
    vec2 g = fxGrid(fxPicture());
    float x = g.x / 8.0 - 19.5, y = g.y / 8.0 - 12.5;
    float a = n * 0.02, sa = sin(a), ca = cos(a);
    float phi = atan(x, y);                 // 0x417d81: the angle from +y towards +x
    float phi3 = 3.0 * phi;
    float rho = cos(2.0 * phi + 0.04 * n) * 1.5 + sin(0.1 * n + phi3) + 2.5;
    vec2 tA = 5.0 * rho * vec2(x * ca - y * sa, x * sa + y * ca);       // mulju00a: 5 texels per unit
    float r = sqrt(x * x + y * y);
    vec2 tB = 3.0 * vec2(cos(0.03 * n + phi3) * 2.0 * r,                // mulju00b: 3 texels per unit
                         sin(0.3 * r + 0.07 * n) * 4.0 * r + 0.01 * n * rho);
    float L = 0.2 * (cos(0.07 * n + 0.2 * y) + 1.0) + 0.2 * (sin(0.03 * n + 0.1 * x) + 1.0);
    float level = clamp(L * (140.0 - 20.0 * rho), 1.0, 63.0);
    vec3 c = fxTexel(texA, texAUp, texAArt, tA) + fxTexel(texB, texBUp, texBArt, tB);
    o = vec4(c * level / 128.0, 1.0);
}
)";

class MuljuScene : public Scene {
public:
    void init(Ctx& c) override {
        a_.load(c, c.exe->cstr(kNames[0]));
        b_.load(c, c.exe->cstr(kNames[1]));
        shader_.build(kFullscreenVS, std::string(fx2d::kGLSL) + kFS, "mulju");
    }

    void render(Ctx& c, double r) override {
        setBlend(Blend::None);
        shader_.use();
        fx2d::setTarget(c, shader_);
        a_.bind(shader_, "texA", 0);
        b_.bind(shader_, "texB", 2);
        shader_.set("n", float(fx2d::frameN(c, r)));
        drawFullscreen();
    }

private:
    fx2d::Map a_, b_;
    Shader shader_;
};

}  // namespace

REGISTER_SCENE(MuljuScene, "mulju");
