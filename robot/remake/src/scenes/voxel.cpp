// The third part (0x63069 with its set-up 0x62fad, robot/re/notes-voxel.md): a voxel landscape flown over at low
// height, brown and grey rocky mountains rising from flat plains, coloured by a mirrored 64x64 rock texture shaded by
// the slope, in the 320x200 window of the 240-line screen. The camera weaves left and right, looking in 3/4 of its
// direction of travel; the palette fades in over the first 128 callbacks and out from order 0x22, and the part is cut
// at 22:21 during the fade-out.
// Ports the set-up 0x62fad (its projection table 3.1 as the formula, the shade table 0x629dc 3.2, the terrain
// 0x62e44: midpoint displacement 0x6268e, the clamp, the smoothing 0x62992, the power curve and the light 3.3-3.4),
// the main loop 0x63069 (its palette fade), the frame set-up 0x62b07 (the eye height filter and the view), the column
// caster 0x62d35 and the retrace callback 0x631b4 (with its sine 0x62535).
//
// Time: record F + n shows the frame drawn after n callbacks (n = 0: the file's initial state, black through the
// fade). The callback's state (five angles, speed, heading, target, camera, fade) is integer state stepped exactly
// as the original (TickStepper, replayed from the part's start after a backwards seek; 32-bit wrap-around included),
// and so is the eye height filter, which the original steps once per drawn frame and the remake once per callback
// (notes 9). The frame between two callback counts blends the two states by the fraction.
//
// Evaluated exactly instead of the original's shortcuts (notes 10):
//   - the height map is generated as the original does (the generator from its seed, the clamp, two smoothings in
//     memory order, the power curve: equal to the original's in every byte), then interpolated: Catmull-Rom through
//     the cells' centres, resampled at 4 points per cell into a float map that the renderer reads (filtered);
//   - the 160 rays of 2 pixels and their 199 nearest-cell samples become a depth-tested mesh of that surface (patches
//     of 1/4-cell quads around the camera, culled to the view, drawn with 4x multisampling), projected with the
//     caster's own law: a point f cells ahead (along the view) and l cells to the right is drawn at
//     x = 161 + 160 (199 / 222) l / f and y = 7.5 + (70 / 4) (h + row0 - 148) / (f + 0.5) (VGA rows of the 240-line
//     screen: window row 0 is screen row 20; sample k lies k / 2 cells ahead and is projected at the distance k + 1,
//     and the rows trunc(..) - 13 that the y buffer fills from below put the edge half a row below the formula),
//     cut at the caster's last sample (99 cells ahead: the sky beyond), so the horizon stays above the window. The
//     y buffer becomes the depth test, which shows the same thing for a height field seen without pitch;
//   - the integer rows, the eye height row0 = v >> 2 and the sine table with >> 7 of the view are floats (v / 4,
//     sin with amplitude 256);
//   - the colour map C = S[light >> 1][tex] is looked up per pixel at a continuous light: the shade table is built at
//     init exactly as 0x629dc builds it (equal to the original's in every byte), so its hue shifts are kept (dark
//     colours go to entry 0, others to grey-green and pink entries: a third of the colour variation). The texture
//     0x38708 through every row of it is a texture layer (filtered, mirrored as main 0x3a51a doubles it); the light
//     128 + 2 (H(p) - H(p + (2, 4))) of the interpolated map gives the row light / 2, read between the two nearest
//     layers linearly. Black (index 255) comes from each texel's first lit row instead of the layers, so the black
//     spots' edges are sharp and anti-aliased at any resolution;
//   - the texture's 4x upscale (the picture tex_rock, by default; not with --original-art) adds its detail to that
//     colour: + g (upscale - the upscale at the original's resolution), g = the row's least-squares gain per channel
//     (what the shade table passes on of a change in the texel's colour), read with the same mirrored mapping;
//   - the fade (pal * fade) >> 9 is a continuous brightness fade / 512.
// Kept: the 3/4 view heading and the 0x4064 of the motion's cosine, the camera's lag behind its target and its sweep
// at the start, the asymmetric eye filter (it climbs faster than it sinks), the projection centre one pixel right of
// the middle (x = 161), the horizon above the window, the far cut, the index-0 sky, bands and window row 0, the cut
// at 22:21 during the fade-out. Dropped: the 16-bit wrap of the light's offset across the map's last two columns
// (the remake wraps rows and columns separately), the nearest-cell blocks, the rows' truncation and clamp, the
// sine's -0.5 bias in the view, the colour steps between the shade table's rows, the tearing and the frames the
// capture misses.
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <SDL3/SDL.h>

#include "demo.h"
#include "exe.h"
#include "robot/core.h"

namespace {

constexpr uint32_t kPalette = 0x3970a;      // 256 colours, 0..142 browns and greys, 143..255 black
constexpr uint32_t kTexture = 0x38708;      // the 64x64 rock texture: palette indices 0..141
constexpr uint32_t kShadeK = 0x61c74;       // the shade table's factor, 0 in the file
constexpr uint32_t kSeed = 0x61c3c;         // the terrain generator's state
constexpr uint32_t kProjection = 0x61ef4;   // 70: the projection table's constant
constexpr uint32_t kAngles = 0x61c48;       // the callback's five angles
constexpr uint32_t kHeading = 0x61eec, kHeadingRest = 0x61ee8;
constexpr uint32_t kTarget = 0x61eb0;       // tx, ty (16.16 cells)
constexpr uint32_t kCamera = 0x61ebc;       // px, py (16.16 cells)
constexpr uint32_t kFade = 0x61c44;
constexpr uint32_t kEye = 0x61c68;          // the eye height filter v

constexpr int kAngleStep[5] = {0x71, 0x3b, 0x35, 0x11f, 0x86};
constexpr int kFadeOrder = 0x22;            // the callback fades out from this order on
constexpr int kRows = 128;                  // the shade table's rows (light >> 1)
constexpr int kTex = 64;                    // the texture's side
constexpr int kMap = 256;                   // the height map: 256 x 256 cells, wraps
constexpr int kUp = 4;                      // samples per cell of the interpolated map
constexpr int kFine = kMap * kUp;
constexpr int kPatch = 16;                  // cells per side of a mesh patch
constexpr int kQuads = kPatch * kUp;        // quads per side of a patch (one per sample of the fine map)
constexpr float kFar = 99.0f;               // the caster's last sample: k = 198, half a cell per sample
constexpr float kNear = 0.05f;
constexpr float kWindowTop = 21.0f, kWindowBottom = 220.0f;   // the rows the caster writes (window rows 1..199)

// ---------------------------------------------------------------- the terrain (0x62e44)
// 0x6268e: recursive midpoint displacement on a 256 x 256 byte map that wraps both ways ("0 = not set yet"; every
// displacement is downwards: the map is a depth), then the clamp at 200, the smoothing 0x62992 twice (in place, in
// memory order, the right neighbour counted twice) and the power curve h^4 / 2^23: the depths 0..175 the part reads.
class Terrain {
public:
    explicit Terrain(uint32_t seed) : s_(seed) {
        subdivide(0, 0x100, 0, 0x10000);
        for (uint8_t& v : m_) v = std::min<uint8_t>(v, 200);
        smooth();
        smooth();
        for (uint8_t& v : m_) {
            int a = (v * v) >> 8;
            v = uint8_t((a * a) >> 7);
        }
    }
    int at(int row, int col) const { return m_[size_t(((row & 0xff) << 8) | (col & 0xff))]; }

private:
    uint32_t rnd() { return s_ = robot::stepRor11(s_); }
    uint8_t& m(int row, int col) { return m_[size_t(((row & 0xff) << 8) | (col & 0xff))]; }
    uint8_t mid(int a, int b, int size) {
        int d = ((int(rnd() & 0x1ff) + 0x88) * size) >> 9;
        int v = ((a + b) >> 1) + d;
        return uint8_t(v <= 1 ? 1 : v >= 255 ? 255 : v);
    }
    // x0, x1 columns; y0, y1 rows times 256, as the program keeps them
    void subdivide(int x0, int x1, int y0, int y1) {
        int size = x1 - x0, h = size >> 1;
        if (h == 0) return;
        int xm = x0 + h, ym = y0 + ((y1 - y0) >> 1);
        int r0 = y0 >> 8, r1 = y1 >> 8, rm = ym >> 8;
        int c00 = m(r0, x0), c10 = m(r0, x1), c11 = m(r1, x1), c01 = m(r1, x0);
        if (m(rm, x0) == 0) m(rm, x0) = mid(c00, c01, size);
        if (m(rm, x1) == 0) m(rm, x1) = mid(c10, c11, size);
        if (m(r0, xm) == 0) m(r0, xm) = mid(c00, c10, size);
        if (m(r1, xm) == 0) m(r1, xm) = mid(c01, c11, size);
        m(rm, xm) = uint8_t((c00 + c10 + c01 + c11) >> 2);
        subdivide(x0, xm, y0, ym);
        subdivide(x0, xm, ym, y1);
        subdivide(xm, x1, ym, y1);
        subdivide(xm, x1, y0, ym);
    }
    void smooth() {
        for (int i = 0; i < 0x10000; i++) {
            // the right neighbour is read once more as the high byte of a word: past the last cell that is the first
            // byte of the colour map, still 0
            int right = i < 0xffff ? m_[size_t(i + 1)] : 0;
            int s = m_[size_t(i)] + right + m_[size_t((i - 1) & 0xffff)] + m_[size_t((i + 1) & 0xffff)] +
                    m_[size_t((i - 256) & 0xffff)];
            m_[size_t(i)] = uint8_t((s * 0x33) >> 8);
        }
    }

    std::array<uint8_t, 0x10000> m_{};
    uint32_t s_;
};

// The height map through the cells' centres, Catmull-Rom (wrapping), sampled at kUp points per cell: sample j of a
// row lies at (j + 0.5) / kUp cells, cell i's centre at i + 0.5.
std::vector<float> interpolate(const Terrain& t) {
    std::array<std::array<float, 4>, kUp> w{};
    std::array<int, kUp> base{};
    for (int j = 0; j < kUp; j++) {
        double x = (j + 0.5) / kUp - 0.5, i0 = std::floor(x), f = x - i0;
        base[size_t(j)] = int(i0) - 1;
        w[size_t(j)] = {float((-f * f * f + 2 * f * f - f) / 2), float((3 * f * f * f - 5 * f * f + 2) / 2),
                        float((-3 * f * f * f + 4 * f * f + f) / 2), float((f * f * f - f * f) / 2)};
    }
    std::vector<float> rows(size_t(kFine) * kMap), out(size_t(kFine) * kFine);
    for (int r = 0; r < kMap; r++)
        for (int x = 0; x < kFine; x++) {
            int c = x / kUp, j = x % kUp;
            float s = 0;
            for (int k = 0; k < 4; k++) s += w[size_t(j)][size_t(k)] * float(t.at(r, c + base[size_t(j)] + k));
            rows[size_t(r) * kFine + size_t(x)] = s;
        }
    for (int y = 0; y < kFine; y++) {
        int r = y / kUp, j = y % kUp;
        for (int x = 0; x < kFine; x++) {
            float s = 0;
            for (int k = 0; k < 4; k++)
                s += w[size_t(j)][size_t(k)] * rows[size_t((r + base[size_t(j)] + k) & (kMap - 1)) * kFine + size_t(x)];
            out[size_t(y) * kFine + size_t(x)] = s;
        }
    }
    return out;
}

// ---------------------------------------------------------------- the shade table (0x629dc)
// Row r (0..127) of [0xbbe8], column c: the palette entry nearest to palette colour c scaled by K / 65536 (each
// 6-bit channel truncated, at most 63; squared distance; ties to the highest entry), K = [0x61c74] + 0x328 r.
std::vector<uint8_t> shadeTable(const RobotExe& exe) {
    std::array<std::array<int, 3>, 256> p{};
    for (int i = 0; i < 256; i++)
        for (int k = 0; k < 3; k++) p[size_t(i)][size_t(k)] = exe.u8(kPalette + uint32_t(3 * i + k));
    // the search: an entry whose colour comes again later never wins (ties go to the highest entry)
    std::vector<int> cand;
    for (int j = 0; j < 256; j++) {
        bool later = false;
        for (int k = j + 1; k < 256 && !later; k++) later = p[size_t(k)] == p[size_t(j)];
        if (!later) cand.push_back(j);
    }
    std::vector<uint8_t> S(size_t(kRows) * 256);
    uint32_t K = exe.u32(kShadeK);
    for (int r = 0; r < kRows; r++, K += 0x328)
        for (int c = 0; c < 256; c++) {
            int t[3];
            for (int k = 0; k < 3; k++) t[k] = int(std::min<uint32_t>((uint32_t(p[size_t(c)][size_t(k)]) * K) >> 16, 63));
            int best = INT_MAX, bi = 0;
            for (int j : cand) {
                const auto& q = p[size_t(j)];
                int d = (q[0] - t[0]) * (q[0] - t[0]) + (q[1] - t[1]) * (q[1] - t[1]) + (q[2] - t[2]) * (q[2] - t[2]);
                if (d <= best) {
                    best = d;
                    bi = j;
                }
            }
            S[size_t(r) * 256 + size_t(c)] = uint8_t(bi);
        }
    return S;
}

// The rock texture's indices (0x38708; main 0x3a51a doubles and mirrors it into the 256 x 256 map).
std::vector<uint8_t> rockIndices(const RobotExe& exe) {
    std::span<const uint8_t> t = exe.span(kTexture, size_t(kTex) * kTex);
    return {t.begin(), t.end()};
}

// ---------------------------------------------------------------- the flight (callback 0x631b4, frame 0x62b07)
struct Flight {
    int32_t a[5];                  // [0x61c48..0x61c58]
    int32_t heading, rest;         // [0x61eec], [0x61ee8]
    int32_t tx, ty, px, py;        // target and camera, 16.16 cells
    int32_t fade;                  // [0x61c44], 0..512
    int32_t v;                     // the eye height filter [0x61c68]
};

inline int32_t wrap(int64_t x) { return int32_t(uint32_t(uint64_t(x))); }

// ---------------------------------------------------------------- shaders
const char* kTerrainVS = R"(
layout(location = 0) in vec2 aGrid;    // the vertex in the patch: samples of the fine map
layout(location = 1) in vec2 aPatch;   // the patch's first sample (unwrapped)
uniform sampler2D hmap;                // the interpolated depths, kUp samples per cell
uniform float up;                      // samples per cell
uniform vec2 cam;                      // the camera, cells
uniform vec2 fwd, rgt;                 // the view: forward (sin, -cos), right (cos, sin)
uniform float eye;                     // row0 - 148: the depth difference is h + eye
uniform vec4 proj;                     // y scale (70 / 4), y offset, x centre, x scale (160 * 199 / 222)
uniform vec2 zab;                      // depth: z = zab.x * f + zab.y
uniform float vgah;
uniform float fnear;
out vec2 wpos;
void main() {
    vec2 t = aPatch + aGrid;
    ivec2 sz = textureSize(hmap, 0);
    float h = texelFetch(hmap, ivec2(t) & (sz - 1), 0).r;
    vec2 q = (t + 0.5) / up;
    vec2 d = q - cam;
    float f = dot(d, fwd), l = dot(d, rgt);
    float w = f + 0.5;                                   // the caster's distance k + 1, in half cells
    float x = proj.z + proj.w * l / max(f, fnear);
    gl_Position = vec4(w * (x / 160.0 - 1.0), w - (proj.y * w + proj.x * (h + eye)) / (0.5 * vgah), zab.x * f + zab.y, w);
    wpos = q;
}
)";

const char* kTerrainFS = R"(
in vec2 wpos;
out vec4 o;
uniform sampler2D hmap;         // the interpolated depths (filtered, repeat)
uniform sampler2DArray shade;   // layer r: the texture through shade row r (mirrored repeat: 128 cells per copy)
uniform sampler2D thr;          // per texel: the first shade row that is not black
uniform sampler2D gain;         // per shade row: how much of a change in a texel's colour the row passes on
uniform sampler2D det;          // the texture's 4x upscale (the picture tex_rock: clamped, mirrored here), if useDet
uniform int useDet;
uniform float detTexel;         // the upscale's texels per original texel (4)
uniform float mapCells;         // 256
uniform vec2 lightOff;          // (2, 4): the light's second cell
uniform vec2 lightK;            // flat ground (128), gain (2)
uniform float rows;             // 128
uniform float fade;
void main() {
    float h0 = texture(hmap, wpos / mapCells).r;
    float h1 = texture(hmap, (wpos + lightOff) / mapCells).r;
    float light = clamp(lightK.x + lightK.y * (h0 - h1), 0.0, 255.0);
    float row = min(light * 0.5, rows - 1.0);          // light >> 1, continuous
    float r0 = floor(row);
    vec2 tuv = wpos / (mapCells * 0.5);
    vec3 col = mix(texture(shade, vec3(tuv, r0)).rgb, texture(shade, vec3(tuv, min(r0 + 1.0, rows - 1.0))).rgb, row - r0);
    // black (the table's index 255) below the texels' first lit row (the original's rows are whole: r <= first - 1;
    // the edge at first keeps the most of the cells' black area on the smooth surface)
    float m = row - texture(thr, tuv).r;
    float lit = clamp(m / max(fwidth(m), 1e-4) + 0.5, 0.0, 1.0);
    if (useDet != 0) {
        // the detail is the upscale less itself at the original's texel size (the same read with its footprint
        // widened to at least one original texel: 0 where the pixel is already that wide)
        vec2 mi = 1.0 - abs(fract(tuv * 0.5) * 2.0 - 1.0);   // GL_MIRRORED_REPEAT
        vec2 gx = dFdx(tuv), gy = dFdy(tuv);
        float lx = length(gx), ly = length(gy);
        float foot = max(min(lx, ly), max(lx, ly) / 8.0) * float(textureSize(det, 0).x);   // 8x anisotropic
        float k = max(1.0, detTexel / max(foot, 1e-6));
        vec3 u = textureGrad(det, mi, gx, gy).rgb;
        vec3 u0 = textureGrad(det, mi, gx * k, gy * k).rgb;
        vec3 g = texture(gain, vec2((row + 0.5) / rows, 0.5)).rgb;
        col = max(col + g * (u - u0), 0.0);
    }
    o = vec4(col * (lit * fade), 1.0);
}
)";

// ---------------------------------------------------------------- the part
class VoxelScene : public Scene {
public:
    ~VoxelScene() override { release(); }

    void init(Ctx& c) override {
        const RobotExe& x = *c.exe;
        sine_ = std::make_unique<robot::Sine>(c);
        pal_ = robot::palette(x, kPalette);
        proj_ = float(x.s32(kProjection));
        for (int i = 0; i < 5; i++) start_.a[i] = x.s32(kAngles + 4 * uint32_t(i));
        start_.heading = x.s32(kHeading);
        start_.rest = x.s32(kHeadingRest);
        start_.tx = x.s32(kTarget);
        start_.ty = x.s32(kTarget + 4);
        start_.px = x.s32(kCamera);
        start_.py = x.s32(kCamera + 4);
        start_.fade = x.s32(kFade);
        start_.v = x.s32(kEye);
        terrain_ = std::make_unique<Terrain>(x.u32(kSeed));

        std::vector<float> fine = interpolate(*terrain_);
        hmap_.createRaw(kFine, kFine, GL_R32F, GL_RED, GL_FLOAT, fine.data(), true, true, true);
        hmap_.bind(0);
        gl::TexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, 8.0f);
        gl::GetError();   // anisotropy is optional
        shadeTextures(x);

        const Picture& pic = c.picture("tex_rock");
        detail_ = pic.redraw && pic.tex.id ? &pic : nullptr;
        shader_.build(kTerrainVS, kTerrainFS, "voxel terrain");
        buildPatch();
        stepper_.first = 1;
    }

    void render(Ctx& c, double r) override {
        const double n = std::max(0.0, c.callbacks(r));
        if (c.start != cueStart_) {
            cueStart_ = c.start;
            stepper_.done = INT_MIN;
        }
        // the state after floor(n) callbacks (prev_) and after one more (cur_)
        stepper_.advance(
            std::floor(n) + 1.0,
            [&] {
                cur_ = start_;
                frame(cur_);
                prev_ = cur_;
            },
            [&](int k) {
                prev_ = cur_;
                callback(cur_, c.positionAtCallback(k) / 64);
                frame(cur_);
            });
        const double fr = n - std::floor(n);
        const auto mixd = [fr](double a, double b) { return a + (b - a) * fr; };

        const float fade = float(mixd(prev_.fade, cur_.fade) / 512.0);
        const Vec3 sky = pal_[0] * fade;   // index 0: the sky, window row 0 and the bands
        if (fade <= 0.0f) {
            c.clear(sky);
            return;
        }

        // the camera (16.16 cells, modulo the map: the 32-bit wrap of 31 p is a multiple of 2048 cells)
        auto cell = [&](int32_t p0, int32_t p1) {
            double a = double(uint32_t(p0) & 0xffffffu);
            int32_t d = int32_t((uint32_t(p1) - uint32_t(p0)) << 8) >> 8;
            return (a + fr * d) / 65536.0;
        };
        const double camX = cell(prev_.px, cur_.px), camY = cell(prev_.py, cur_.py);
        const double theta = 2.0 * robot::kPi * mixd(prev_.heading, cur_.heading) / 65536.0;
        const float sn = float(std::sin(theta)), cs = float(std::cos(theta));
        const float eye = float(mixd(prev_.v, cur_.v) / 4.0 - 148.0);

        ensureTargets(c.out->w, c.out->h);
        gl::BindFramebuffer(GL_FRAMEBUFFER, msFbo_);
        gl::Viewport(0, 0, c.out->w, c.out->h);
        gl::ClearColor(sky.x, sky.y, sky.z, 1.0f);
        gl::ClearDepth(1.0);
        gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        setBlend(Blend::None);
        gl::Enable(GL_DEPTH_TEST);
        gl::DepthFunc(GL_LESS);
        gl::DepthMask(GL_TRUE);
        gl::Enable(GL_SCISSOR_TEST);
        {
            // window rows 1..199 (screen rows 21..219), the rows the caster writes
            float k = float(c.out->h) / c.vgaH;
            int y0 = int(std::lround(kWindowTop * k)), y1 = int(std::lround(kWindowBottom * k));
            gl::Scissor(0, c.out->h - y1, c.out->w, y1 - y0);
        }

        cull(camX, camY, sn, cs);
        if (!instances_.empty()) {
            shader_.use();
            hmap_.bind(0);
            gl::ActiveTexture(GL_TEXTURE2);
            gl::BindTexture(GL_TEXTURE_2D_ARRAY, shade_);
            thr_.bind(3);
            gain_.bind(4);
            shader_.set("hmap", 0);
            shader_.set("shade", 2);
            shader_.set("thr", 3);
            shader_.set("gain", 4);
            shader_.set("det", 5);
            shader_.set("useDet", detail_ ? 1 : 0);
            if (detail_) detail_->tex.bind(5);
            shader_.set("detTexel", detail_ ? float(detail_->tex.w) / float(kTex) : 1.0f);
            shader_.set("up", float(kUp));
            shader_.set("cam", float(camX), float(camY));
            shader_.set("fwd", sn, -cs);
            shader_.set("rgt", cs, sn);
            shader_.set("eye", eye);
            // 3.1: rows trunc(70 dh / (2 (k + 1))) - 13 of the window (screen row 20), half a row lower as an edge;
            // 7.2/6: the rays u = -1 + i / 80 at screen x = 2 i + 1, l / f = (222 / 199) u
            shader_.set("proj", proj_ / 4.0f, 20.0f - 13.0f + 0.5f, 161.0f, 160.0f * 199.0f / 222.0f);
            const float za = (kFar + kNear + 1.0f) / (kFar - kNear), zb = -kNear - 0.5f - za * kNear;
            shader_.set("zab", za, zb);
            shader_.set("vgah", c.vgaH);
            shader_.set("fnear", kNear);
            shader_.set("mapCells", float(kMap));
            shader_.set("lightOff", 2.0f, 4.0f);
            shader_.set("lightK", 128.0f, 2.0f);
            shader_.set("rows", float(kRows));
            shader_.set("fade", fade);
            gl::BindVertexArray(vao_);
            gl::BindBuffer(GL_ARRAY_BUFFER, instVbo_);
            gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(instances_.size() * sizeof(float)), instances_.data(),
                           GL_STREAM_DRAW);
            gl::DrawElementsInstanced(GL_TRIANGLES, indexCount_, GL_UNSIGNED_SHORT, nullptr,
                                      GLsizei(instances_.size() / 2));
            gl::BindVertexArray(0);
        }
        gl::Disable(GL_SCISSOR_TEST);
        gl::Disable(GL_DEPTH_TEST);

        // resolve the samples, then into the frame
        gl::BindFramebuffer(GL_READ_FRAMEBUFFER, msFbo_);
        gl::BindFramebuffer(GL_DRAW_FRAMEBUFFER, resolved_.fbo);
        gl::BlitFramebuffer(0, 0, msW_, msH_, 0, 0, msW_, msH_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        c.out->bind();
        setBlend(Blend::None);
        c.drawTarget(resolved_);
    }

private:
    // The colour map C = S[light >> 1][tex] as textures: the texture through every shade row (a layer per row, its
    // black entries replaced by the column's first lit row: the shader draws black below it), the first lit row of
    // each texel, and each row's least-squares gain per channel (its colours against the texels' palette colours over
    // the 4096 texels, black results left out) for the upscale's detail.
    void shadeTextures(const RobotExe& x) {
        const std::vector<uint8_t> S = shadeTable(x);
        const std::vector<uint8_t> tex = rockIndices(x);
        auto rgb = [&](int e, int k) { return x.u8(kPalette + uint32_t(3 * e + k)); };
        auto black = [&](int e) { return rgb(e, 0) == 0 && rgb(e, 1) == 0 && rgb(e, 2) == 0; };
        auto byte = [](int v) { return uint8_t((std::min(v, 63) * 255 + 31) / 63); };
        std::array<int, 256> first{};
        for (int c = 0; c < 256; c++) {
            first[size_t(c)] = kRows;
            for (int r = kRows - 1; r >= 0 && !black(S[size_t(r) * 256 + size_t(c)]); r--) first[size_t(c)] = r;
        }
        const size_t n = tex.size();
        std::vector<uint8_t> layers(size_t(kRows) * n * 4);
        std::vector<float> thr(n);
        for (size_t i = 0; i < n; i++) {
            int c = tex[i];
            thr[i] = float(first[size_t(c)]);
            for (int r = 0; r < kRows; r++) {
                int e = S[size_t(std::max(r, std::min(first[size_t(c)], kRows - 1))) * 256 + size_t(c)];
                uint8_t* q = &layers[(size_t(r) * n + i) * 4];
                for (int k = 0; k < 3; k++) q[k] = byte(rgb(e, k));
                q[3] = 255;
            }
        }
        std::vector<float> gain(size_t(kRows) * 4, 0.0f);
        for (int r = 0; r < kRows; r++)
            for (int k = 0; k < 3; k++) {
                double sw = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
                for (size_t i = 0; i < n; i++) {
                    int e = S[size_t(r) * 256 + tex[i]];
                    if (black(e)) continue;
                    double a = rgb(tex[i], k) / 63.0, b = rgb(e, k) / 63.0;
                    sw += 1;
                    sx += a;
                    sy += b;
                    sxx += a * a;
                    sxy += a * b;
                }
                double var = sw * sxx - sx * sx;
                if (sw > 1 && var > 1e-12) gain[size_t(r) * 4 + size_t(k)] = float((sw * sxy - sx * sy) / var);
            }

        auto mirrored = [](GLenum target) {
            gl::TexParameteri(target, GL_TEXTURE_WRAP_S, GL_MIRRORED_REPEAT);
            gl::TexParameteri(target, GL_TEXTURE_WRAP_T, GL_MIRRORED_REPEAT);
            gl::TexParameterf(target, GL_TEXTURE_MAX_ANISOTROPY, 8.0f);
            gl::GetError();   // anisotropy is optional
        };
        gl::GenTextures(1, &shade_);
        gl::BindTexture(GL_TEXTURE_2D_ARRAY, shade_);
        gl::PixelStorei(GL_UNPACK_ALIGNMENT, 1);
        gl::TexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, kTex, kTex, kRows, 0, GL_RGBA, GL_UNSIGNED_BYTE, layers.data());
        gl::GenerateMipmap(GL_TEXTURE_2D_ARRAY);
        gl::TexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        gl::TexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        mirrored(GL_TEXTURE_2D_ARRAY);
        thr_.createRaw(kTex, kTex, GL_R16F, GL_RED, GL_FLOAT, thr.data(), true, false, true);
        mirrored(GL_TEXTURE_2D);
        gain_.createRaw(kRows, 1, GL_RGBA16F, GL_RGBA, GL_FLOAT, gain.data(), true, false, false);
    }

    // 0x631b4: one retrace callback; `order` is the music order it sees.
    void callback(Flight& s, int order) const {
        auto S = [&](int32_t a) { return sine_->S(uint32_t(a)) >> 7; };   // 0x62535: about 256 sin, -256..255
        int32_t speed = wrap(int64_t(S(s.a[0]) + S(s.a[1]) + 0xaa5) * 0x35);
        s.heading = wrap(int64_t(s.heading) + (S(s.a[2]) + S(s.a[3]) + S(s.a[4])) * 10);
        s.tx = wrap(int64_t(s.tx) + (wrap(int64_t(S(s.heading)) * speed) >> 9));
        s.ty = wrap(int64_t(s.ty) - (wrap(int64_t(S(s.heading + 0x4064)) * speed) >> 9));
        s.py = wrap(int64_t(wrap(int64_t(s.py) * 31)) + s.ty) >> 5;
        s.px = wrap(int64_t(wrap(int64_t(s.px) * 31)) + s.tx) >> 5;
        s.heading = wrap(int64_t(wrap(int64_t(s.heading) * 3)) + s.rest) >> 2;
        for (int i = 0; i < 5; i++) s.a[i] = wrap(int64_t(s.a[i]) + kAngleStep[i]);
        if (order < kFadeOrder && s.fade < 0x200) s.fade += 4;
        if (order >= kFadeOrder && s.fade > 0) s.fade -= 4;
    }

    // 0x62b07: the eye height filter follows the altitude of the camera's cell (up by 1/16, down by 1/32).
    void frame(Flight& s) const {
        int g = 0x100 - terrain_->at((s.py >> 16) & 0xff, (s.px >> 16) & 0xff);
        g = std::clamp(g, 0, 255) << 2;
        s.v = g >= s.v ? (s.v * 15 + g) >> 4 : (s.v * 31 + g) >> 5;
    }

    // The patches around the camera that meet the view (f -1..100 cells, |l| <= 1.13 f + 1.5), nearest first.
    void cull(double camX, double camY, float sn, float cs) {
        struct P { float f; int x, y; };
        std::vector<P> vis;
        const double reach = 160.0;
        int x0 = int(std::floor((camX - reach) / kPatch)), x1 = int(std::floor((camX + reach) / kPatch));
        int y0 = int(std::floor((camY - reach) / kPatch)), y1 = int(std::floor((camY + reach) / kPatch));
        for (int py = y0; py <= y1; py++)
            for (int px = x0; px <= x1; px++) {
                int out[4] = {0, 0, 0, 0};
                float fmin = 1e9f;
                for (int k = 0; k < 4; k++) {
                    float dx = float(px * kPatch + (k & 1) * kPatch - camX);
                    float dy = float(py * kPatch + (k >> 1) * kPatch - camY);
                    float f = dx * sn - dy * cs, l = dx * cs + dy * sn;
                    fmin = std::min(fmin, f);
                    out[0] += f < -1.0f;
                    out[1] += f > kFar + 1.0f;
                    out[2] += l - 1.13f * f > 1.5f;
                    out[3] += -l - 1.13f * f > 1.5f;
                }
                if (out[0] == 4 || out[1] == 4 || out[2] == 4 || out[3] == 4) continue;
                vis.push_back({fmin, px, py});
            }
        std::sort(vis.begin(), vis.end(), [](const P& a, const P& b) { return a.f < b.f; });
        instances_.clear();
        for (const P& p : vis) {
            instances_.push_back(float(p.x * kQuads));
            instances_.push_back(float(p.y * kQuads));
        }
    }

    void buildPatch() {
        std::vector<float> grid;
        for (int j = 0; j <= kQuads; j++)
            for (int i = 0; i <= kQuads; i++) {
                grid.push_back(float(i));
                grid.push_back(float(j));
            }
        std::vector<uint16_t> idx;
        for (int j = 0; j < kQuads; j++)
            for (int i = 0; i < kQuads; i++) {
                uint16_t a = uint16_t(j * (kQuads + 1) + i), b = uint16_t(a + 1), d = uint16_t(a + kQuads + 1),
                         e = uint16_t(d + 1);
                idx.insert(idx.end(), {a, b, e, a, e, d});
            }
        indexCount_ = GLsizei(idx.size());
        gl::GenVertexArrays(1, &vao_);
        gl::BindVertexArray(vao_);
        gl::GenBuffers(1, &gridVbo_);
        gl::BindBuffer(GL_ARRAY_BUFFER, gridVbo_);
        gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(grid.size() * sizeof(float)), grid.data(), GL_STATIC_DRAW);
        gl::VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
        gl::EnableVertexAttribArray(0);
        gl::GenBuffers(1, &instVbo_);
        gl::BindBuffer(GL_ARRAY_BUFFER, instVbo_);
        gl::BufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_STREAM_DRAW);
        gl::VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
        gl::VertexAttribDivisor(1, 1);
        gl::EnableVertexAttribArray(1);
        gl::GenBuffers(1, &ibo_);
        gl::BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
        gl::BufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(idx.size() * sizeof(uint16_t)), idx.data(), GL_STATIC_DRAW);
        gl::BindVertexArray(0);
    }

    void ensureTargets(int w, int h) {
        if (w == msW_ && h == msH_ && msFbo_) return;
        releaseTargets();
        GLint maxS = 1;
        gl::GetIntegerv(GL_MAX_SAMPLES, &maxS);
        GLsizei ns = std::clamp(int(maxS), 1, 4);
        msW_ = w;
        msH_ = h;
        gl::GenRenderbuffers(1, &msColour_);
        gl::BindRenderbuffer(GL_RENDERBUFFER, msColour_);
        gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, ns, GL_RGBA8, w, h);
        gl::GenRenderbuffers(1, &msDepth_);
        gl::BindRenderbuffer(GL_RENDERBUFFER, msDepth_);
        gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, ns, GL_DEPTH24_STENCIL8, w, h);
        gl::GenFramebuffers(1, &msFbo_);
        gl::BindFramebuffer(GL_FRAMEBUFFER, msFbo_);
        gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msColour_);
        gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, msDepth_);
        if (gl::CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            SDL_Log("voxel: %dx%d framebuffer with %d samples incomplete", w, h, int(ns));
        resolved_.create(w, h, false, GL_RGBA8);
    }

    void releaseTargets() {
        if (msFbo_) gl::DeleteFramebuffers(1, &msFbo_);
        if (msColour_) gl::DeleteRenderbuffers(1, &msColour_);
        if (msDepth_) gl::DeleteRenderbuffers(1, &msDepth_);
        msFbo_ = msColour_ = msDepth_ = 0;
        msW_ = msH_ = 0;
        resolved_.destroy();
    }

    void release() {
        releaseTargets();
        if (vao_) gl::DeleteVertexArrays(1, &vao_);
        if (gridVbo_) gl::DeleteBuffers(1, &gridVbo_);
        if (instVbo_) gl::DeleteBuffers(1, &instVbo_);
        if (ibo_) gl::DeleteBuffers(1, &ibo_);
        vao_ = gridVbo_ = instVbo_ = ibo_ = 0;
        hmap_.destroy();
        thr_.destroy();
        gain_.destroy();
        if (shade_) gl::DeleteTextures(1, &shade_);
        shade_ = 0;
    }

    std::unique_ptr<robot::Sine> sine_;
    std::array<Vec3, 256> pal_{};
    float proj_ = 70.0f;
    std::unique_ptr<Terrain> terrain_;
    Texture hmap_, thr_, gain_;
    GLuint shade_ = 0;
    const Picture* detail_ = nullptr;
    Shader shader_;
    GLuint vao_ = 0, gridVbo_ = 0, instVbo_ = 0, ibo_ = 0;
    GLsizei indexCount_ = 0;
    std::vector<float> instances_;
    GLuint msFbo_ = 0, msColour_ = 0, msDepth_ = 0;
    int msW_ = 0, msH_ = 0;
    Target resolved_;

    Flight start_{}, prev_{}, cur_{};
    TickStepper stepper_;
    double cueStart_ = -1;
};

}  // namespace

REGISTER_SCENE(VoxelScene, "voxel");
