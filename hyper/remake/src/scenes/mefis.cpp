// Mefis (37:02 .. 37:58 and 40:00 .. 40:50, records 8636 .. 8821 and 9265 .. 9429): two warped glow textures,
// mefis.png (the same file as forcemap.png) and forcemao.png, combined per 8 x 8 cell by halftone dots whose size
// follows a light spot that moves across the screen and pulses (hyper/re/notes-fx2d.md section 5). Ports the load
// 0x408b60 (the 64 dot masks), the start-ups 0x408c9c and 0x408d0c, the frame 0x408d80 with its grids and cell levels,
// the grid mapper 0x417db4 and the block mixer 0x4094c4.
//
// The halftone is the original's grain and stays: one dot per 8 x 8 cell of original pixels, centred in the cell, its
// level computed at the cell's top-left corner. Evaluated exactly instead of the original's shortcuts: both warps at
// every output pixel (the original evaluates them at the corners of 8 x 8 pixel blocks and interpolates bilinearly);
// filtered texture reads (nearest texels, and mefis.png is minified about 1.3 times); the cell level without truncation
// (q = 63 D / (d^2 + D)); the dots as anti-aliased discs. The masks are discs of whole pixels, so a dot's area changes
// in steps of the mask's pixel count (64, 60, 52, 44, 32, ...); the remake gives each dot the area of the masks around
// its level (interpolated between the counts of mask k and k + 1, centred on the original's truncation) and draws a
// disc of that area clipped to the cell: a full mask covers the whole cell, corners included. Kept: the mapper's
// one-line shift for the textures (fx2d_common.h); the cells are not shifted.
#include <algorithm>
#include <cmath>
#include <vector>

#include "fx2d_common.h"

namespace {

constexpr uint32_t kMefisName = 0x450dcf;      // "mefis.png", passed by the load 0x408b60
constexpr uint32_t kForcemaoName = 0x450dc2;   // "forcemao.png", passed by the load 0x408b60
constexpr uint32_t kForcemapName = 0x450a99;   // "forcemap.png" (forcemap's load 0x406270): the same file as mefis.png
constexpr int kCellsX = 40, kCellsY = 25;
constexpr double kHalf = 4.0;                  // half a cell
constexpr double kPiD = 3.14159265358979323846;

const char* kFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D mef, mefUp, mao, maoUp;
uniform int mefArt, maoArt;
uniform sampler2D cells;   // per cell: the dot's radius (pixels) and 1 for a forcemao dot in mefis, 0 for the reverse
uniform float n;           // [0x45db9c]

void main() {
    vec2 p = fxPicture();
    // the grids' coordinates: grid point (i + 20, j + 13) is pixel (8 (i + 20), 8 (j + 13))
    vec2 g = fxGrid(p);
    float i = g.x / 8.0 - 20.0, j = g.y / 8.0 - 13.0;
    float r = sqrt(i * i + j * j);
    // grid 0, mefis.png (1 texel per unit); V uses cos th twice, so it is not a rotation
    float r2 = r * r;
    float A = i * (sin(r2 * 0.00034) * 2.0 + 10.0), B = j * (cos(r2 * 0.0013) + 5.0);
    float th = sin(0.7 * r + 0.022 * n) * 0.6 + sin(0.3 * r + 0.116 * n) * 0.5;
    vec2 t0 = vec2(A * cos(th) - B * sin(th) - 256.0 * cos(0.006 * n),
                   A * cos(th) - B * cos(th) - 256.0 * sin(0.007 * n));
    // grid 1, forcemao.png
    float A2 = i * (sin(r * i * 0.001) + 6.0), B2 = j * (cos(r * j * 0.002) * 2.0 + 14.0);
    float ph = sin(0.003 * n + 0.3 * r) * 0.3 + sin(0.004 * n + 0.3 * r) * 0.64 + 0.07 * n;
    vec2 t1 = vec2(A2 * cos(-ph) - B2 * sin(-ph) + 256.0 * sin(0.003 * n),
                   A2 * sin(-ph) + B2 * cos(-ph) + 256.0 * sin(0.005 * n));
    vec3 cm = fxTexel(mef, mefUp, mefArt, t0);
    vec3 cf = fxTexel(mao, maoUp, maoArt, t1);
    // the cell's dot, anti-aliased over the output pixel
    ivec2 cell = clamp(ivec2(floor(p / 8.0)), ivec2(0), ivec2(39, 24));
    vec2 cellDot = texelFetch(cells, cell, 0).rg;
    vec2 dv = p - (vec2(cell) * 8.0 + 4.0);
    float d = length(dv);
    vec2 px = vec2(320.0, 200.0) / fxRes;
    float w = d > 1e-4 ? length(dv / d * px) : max(px.x, px.y);
    float inside = clamp((cellDot.x - d) / w + 0.5, 0.0, 1.0);
    o = vec4(mix(cm, cf, cellDot.y > 0.5 ? inside : 1.0 - inside), 1.0);
}
)";

// The area of a disc of radius r centred in a cell, clipped to the cell.
double clippedArea(double r) {
    const double h = kHalf;
    if (r <= 0) return 0;
    if (r >= h * std::sqrt(2.0)) return 4 * h * h;
    double a = kPiD * r * r;
    if (r > h) a -= 4 * (r * r * std::acos(h / r) - h * std::sqrt(r * r - h * h));
    return a;
}

class MefisScene : public Scene {
public:
    void init(Ctx& c) override {
        std::string mefis = c.exe->cstr(kMefisName), forcemap = c.exe->cstr(kForcemapName);
        auto a = c.exe->file(mefis), b = c.exe->file(forcemap);
        bool same = a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin());
        mef_.load(c, mefis, same ? forcemap : mefis);   // one upscale serves both names
        mao_.load(c, c.exe->cstr(kForcemaoName));
        // 0x408b60: mask k (0 .. 31) is 1 (forcemao) where the pixel's centre is closer than (32 - k) x 0.17 to the
        // cell's centre, mask 32 + k its complement; count the forcemao pixels of each
        for (int k = 0; k < 64; k++) {
            int e = 32 - (k & 31);
            double rad = e * 0.03125 * 8 * 0.68;
            int in = 0;
            for (int y = 0; y < 8; y++)
                for (int x = 0; x < 8; x++) in += std::hypot(kHalf - (x + 0.5), kHalf - (y + 0.5)) < rad;
            count_[k] = k < 32 ? in : 64 - in;
        }
        // the radius of a clipped disc by its area, in 1/256 steps of the cell's area
        radius_.resize(kAreaSteps + 1);
        for (int s = 0; s <= kAreaSteps; s++) {
            double target = 64.0 * s / kAreaSteps, lo = 0, hi = kHalf * std::sqrt(2.0);
            for (int it = 0; it < 50; it++) {
                double m = 0.5 * (lo + hi);
                (clippedArea(m) < target ? lo : hi) = m;
            }
            radius_[s] = 0.5 * (lo + hi);
        }
        std::vector<float> zero(kCellsX * kCellsY * 2, 0.0f);
        cells_.createRaw(kCellsX, kCellsY, GL_RG32F, GL_RG, GL_FLOAT, zero.data(), false, false, false);
        shader_.build(kFullscreenVS, std::string(fx2d::kGLSL) + kFS, "mefis");
    }

    void render(Ctx& c, double r) override {
        double n = fx2d::frameN(c, r);
        updateCells(n);
        setBlend(Blend::None);
        shader_.use();
        fx2d::setTarget(c, shader_);
        mef_.bind(shader_, "mef", 0);
        mao_.bind(shader_, "mao", 2);
        cells_.bind(4);
        shader_.set("cells", 4);
        shader_.set("n", float(n));
        drawFullscreen();
    }

private:
    static constexpr int kAreaSteps = 256;

    // The frame's cell levels (0x408d80) and the dots they choose (the mixer 0x4094c4 with the masks).
    void updateCells(double n) {
        double D = std::cos(0.034 * n + 3.01592895) * 15000 + 17000;   // the spot's size, 2000 .. 32000
        double ox = 100 * std::cos(0.11 * n), oy = 90 * std::sin(0.093 * n);
        float data[kCellsX * kCellsY * 2];
        for (int by = 0; by < kCellsY; by++)
            for (int bx = 0; bx < kCellsX; bx++) {
                double dx = (8 * bx - 160) + ox, dy = (8 * by - 100) + oy;   // at the cell's top-left pixel
                double q = 63 * D / (dx * dx + dy * dy + D);                   // 0 .. 63
                // forcemao's pixels in the masks around q: mask k shows from q = k to k + 1
                double qk = std::clamp(q - 0.5, 0.0, 63.0);
                int k = std::min(int(qk), 62);
                double f = count_[k] + (qk - k) * (count_[k + 1] - count_[k]);
                bool forcemaoDot = q < 32;   // masks 0 .. 31: a forcemao dot in mefis; 32 .. 63: the reverse
                double area = forcemaoDot ? f : 64 - f;
                float* o = data + 2 * (by * kCellsX + bx);
                o[0] = float(radiusOf(area));
                o[1] = forcemaoDot ? 1.0f : 0.0f;
            }
        cells_.bind(4);
        gl::TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kCellsX, kCellsY, GL_RG, GL_FLOAT, data);
    }

    // The radius of a disc clipped to the cell with this area (pixels^2); no dot and a full cell are far outside.
    double radiusOf(double area) const {
        if (area <= 1e-6) return -100.0;
        if (area >= 64.0 - 1e-6) return 100.0;
        double s = area / 64.0 * kAreaSteps;
        int i = std::min(int(s), kAreaSteps - 1);
        return radius_[i] + (s - i) * (radius_[i + 1] - radius_[i]);
    }

    fx2d::Map mef_, mao_;
    int count_[64] = {};
    std::vector<double> radius_;
    Texture cells_;
    Shader shader_;
};

}  // namespace

REGISTER_SCENE(MefisScene, "mefis");
