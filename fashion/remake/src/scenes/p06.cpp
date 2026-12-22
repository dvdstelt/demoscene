// Part 06, the shards (overlay file 6, entry 0x1079c): black bars wipe part 05's picture away (0x1055c), then 250 loose,
// environment-mapped triangles drift about in a feedback that zooms towards the viewer (0x106a7), in teal on black; near the
// end they disappear one by one. fashion/re/notes-p04-p06.md.
//
// Every frame the original mixes a quarter of the new picture of the shards with three quarters of the last mix, which it
// reads 8/7 times enlarged about a wandering centre. So the picture is a sum of the shards of the last frames, each
// enlarged some more and three quarters as strong as the one after it. The remake draws that sum itself: every older picture
// of the shards as triangles again, moved and enlarged as the feedback would have, so all of them are sharp and no state is
// kept. The integer mix rounds down, which takes 1.5 levels off the sum in the long run.
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "fashion/engine.h"
#include "p04_p06_levels.h"

namespace {
using namespace fashion;

constexpr int kShards = 250;
constexpr int kMapW = 256, kMapH = 195;
constexpr int kColours = 64;
constexpr uint32_t kPalette = 0x10afc, kMap = 0x110fc, kSquares = 0xfa38, kSeeds = 0x1059e;
// The older a layer, the larger and the fainter it is, so the older ones are drawn smaller: three layers per pass, one each in
// the red, green and blue of its buffer, whose size is the frame's divided by 2^kShift (but not below 640 x 480). The layers
// left out after the 15th would add at most half a level.
constexpr int kPasses = 5, kChannels = 3, kLayers = kChannels * kPasses;
constexpr std::array<int, kPasses> kShift = {0, 1, 1, 2, 2};
constexpr double kZoom = 8.0 / 7.0;              // per frame
constexpr float kLoss = 1.5f;                    // what rounding down in every mix adds up to: 3/8 / (1 - 3/4)
constexpr float kFarthest = -0x4000, kNearest = 640.0f * 16 / 17;   // the program's depth of a face with one z is 17/16 z
constexpr double kBarFrame = 546.0 / 449.0;      // r per frame of part 05's mode, in which the bars run
// From a music position to the picture that follows it, in r (capture): the bars, the shards.
constexpr double kBarsDelay = -0.79, kShardsDelay = -0.34;
// The timer count of the first picture; the program sees whole counts, which are between 0.8 behind and 0.2 ahead of this
// clock's frame number in the capture.
constexpr double kFirstTicks = -0.3;

// 0x105aa: the program's random numbers, from three dwords of state.
class Random {
public:
    explicit Random(const ProgramImage& p) : a_(p.u32(kSeeds)), b_(p.u32(kSeeds + 4)), c_(p.u32(kSeeds + 8)) {}
    int32_t operator()() {
        const uint64_t product = uint64_t(int64_t(int32_t(a_)) * int64_t(int32_t(b_)));
        uint32_t high = uint32_t(product >> 32) + c_;
        uint32_t low = (uint32_t(product) - high) ^ b_;
        high = rotate(high, 4) + a_;
        low ^= high;
        a_ = high;
        b_ = low;
        low = rotate(low, 13);
        c_ = rotate(high - low, 7);
        return int32_t(low);
    }

private:
    static uint32_t rotate(uint32_t v, int n) { return v << n | v >> (32 - n); }
    uint32_t a_, b_, c_;
};

struct Shard {
    float angle, spin;                           // about z
    float cx, cy;                                // its place on the screen
    std::array<float, 3> phase, speed, size;     // x, y and z swing on sines
    float z;
};

// A corner of the trapezium around a shard. Its distances to the shard's edges are linear over it, so the fragment shader
// gets them exactly and blends every edge by the part of the pixel it covers.
struct BoxCorner {
    float x, y;                                  // clip coordinates
    float u, v;                                  // texels
    float edge[3];                               // distance to the edges, in pixels of the buffer, inside > 0
    float top, bottom;                           // and to the first and the last row
};

const char* kShardVS = R"(
layout(location = 0) in vec4 posTexel;
layout(location = 1) in vec3 edgesIn;
layout(location = 2) in vec2 rowsIn;
uniform vec2 texSize;
out vec2 uv;
out vec3 edges;
out vec2 rows;
void main() {
    uv = posTexel.zw / texSize;
    edges = edgesIn;
    rows = rowsIn;
    gl_Position = vec4(posTexel.xy, 0.0, 1.0);
}
)";
const char* kShardFS = R"(
in vec2 uv;
in vec3 edges;
in vec2 rows;
out vec4 o;
uniform sampler2D map;
void main() {
    float level = texture(map, uv).r / 63.0;
    float a = clamp(min(min(min(edges.x, edges.y), edges.z), min(rows.x, rows.y)) + 0.5, 0.0, 1.0);
    if (a <= 0.0) discard;
    o = vec4(vec3(level * a), a);     // the colour mask picks the layer's channel
}
)";
const char* kShowFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D layers[5];         // the passes, newest first
uniform float loss;
void main() {
    const vec3 weight = vec3(1.0, 0.75, 0.5625);
    float level = 0.0;
    level = level * 0.421875 + dot(texture(layers[4], uv).rgb, weight);
    level = level * 0.421875 + dot(texture(layers[3], uv).rgb, weight);
    level = level * 0.421875 + dot(texture(layers[2], uv).rgb, weight);
    level = level * 0.421875 + dot(texture(layers[1], uv).rgb, weight);
    level = level * 0.421875 + dot(texture(layers[0], uv).rgb, weight);
    o = vec4(colourOf(max(level * 63.0 * 0.25 - loss, 0.0)), 1.0);
}
)";

class Shards : public Scene {
public:
    ~Shards() override {
        ownMap_.destroy();
        ramp_.destroy();
        if (vao_) gl::DeleteVertexArrays(1, &vao_);
        if (vbo_) gl::DeleteBuffers(1, &vbo_);
    }

    void init(Ctx& c) override {
        const ProgramImage& p = c.exe->part(6);
        const uint32_t verts = p.u32(0x9e84), normals = p.u32(0x9e90);
        for (uint32_t i = 0; i < 3; i++) {
            corner_[i] = Vec3(p.s16(verts + i * 6), p.s16(verts + i * 6 + 2), p.s16(verts + i * 6 + 4));
            reach_ = std::max(reach_, corner_[i].len());
            low_ = std::min(low_, corner_[i].y);
            normal_[i] = Vec3(float(p.s32(normals + i * 12)), float(p.s32(normals + i * 12 + 4)), 0) * 0.5f;
        }
        for (size_t i = 1; i < 3; i++)
            base_ = std::max(base_, std::abs(corner_[i].x - corner_[0].x) * (corner_[0].y - low_) / (corner_[0].y - corner_[i].y));
        // The normals' z, 495, is an odd byte offset into the table of squares, so envMap reads the high byte of one square and
        // the low byte of the next one: a wrong, but constant, number, which decides what part of the map the shards show.
        const uint32_t z = p.u32(normals + 8);
        depthTerm_ = float(p.u16(kSquares - z)) / 256.0f;
        axes_ = readEnvAxes(p, 0x1023c);
        readShards(p);
        map_ = &levelMap(c, "p06_map", p.bytes(kMap, kMapW * kMapH), kMapW, kMapH, ownMap_);
        createRamp(ramp_, readPalette(p.bytes(kPalette, 768)), kColours);
        if (!shard_.build(kShardVS, kShardFS, "p06 shards") ||
            !show_.build(kFullscreenVS, (std::string(kRampGLSL) + kShowFS).c_str(), "p06 show"))
            SDL_Log("p06: a shader failed");
        gl::GenVertexArrays(1, &vao_);
        gl::BindVertexArray(vao_);
        gl::GenBuffers(1, &vbo_);
        gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
        constexpr GLsizei kStride = sizeof(BoxCorner);
        gl::VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, kStride, reinterpret_cast<void*>(offsetof(BoxCorner, x)));
        gl::VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, kStride, reinterpret_cast<void*>(offsetof(BoxCorner, edge)));
        gl::VertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, kStride, reinterpret_cast<void*>(offsetof(BoxCorner, top)));
        for (GLuint i = 0; i < 3; i++) gl::EnableVertexAttribArray(i);
        gl::BindVertexArray(0);
    }

    void render(Ctx& c, double r) override {
        const double first = c.musicAt(0x10, 0) + kShardsDelay;
        if (r < first) bars(c, (r - c.musicAt(0x0f, 0x1c) - kBarsDelay) / kBarFrame + 1);
        else shards(c, r, first);
    }

private:
    // 0x105ea: one table after the other, so all numbers of one kind come before the next kind.
    void readShards(const ProgramImage& p) {
        Random random(p);
        shards_.resize(kShards);
        const auto angles = [&](auto&& set) {   // three per shard
            for (Shard& s : shards_)
                for (size_t k = 0; k < 3; k++) set(s, k, random());
        };
        // only the third angle and its speed are used: the program sets the other two to 0
        angles([](Shard& s, size_t k, int32_t v) { if (k == 2) s.angle = float(v & 0x7fe); });
        angles([](Shard& s, size_t k, int32_t v) { if (k == 2) s.spin = float((v >> 25) * 2); });
        for (Shard& s : shards_) {
            const int32_t x = random() >> 24, y = random() >> 25;
            s.cx = float(160 + x + (x >> 1));
            s.cy = float(100 + y + (y >> 1));
        }
        angles([](Shard& s, size_t k, int32_t v) { s.phase[k] = float(v & 0x7fe); });
        angles([](Shard& s, size_t k, int32_t v) { s.speed[k] = float((v >> 26) * 2); });
        angles([](Shard& s, size_t k, int32_t v) { s.size[k] = float((uint32_t(v) >> 20) + 0x200) / 16.0f; });
        for (Shard& s : shards_) s.z = float(0x1f4 - int(uint32_t(random()) >> 21));
    }

    // 0x1055c: 16 bars of 16 lines grow from their upper edges, a line per frame, each two frames after the one above it.
    void bars(Ctx& c, double lines) const {
        c.renderScene("p05", c.timeline->find("p06")->start, *c.out);
        for (int i = 0; i < 16; i++) {
            const double h = std::clamp(lines - 2 * i, 0.0, 16.0);
            if (h > 0) c.rect(0, float(i * 12.5), 320, float(h * 200 / 256), Vec3(0, 0, 0));
        }
    }

    // How many shards are left: from 12:28 on three fewer per tick. The program compares the order and the row apart, so the
    // rows 0 .. 27 of order 13 do not count and the shards that are left stay until 13:28.
    struct Ending {
        double a, b, c;                           // the positions 12:28, 13:00 and 13:28
        double ticks(double r) const { return std::clamp(r - a, 0.0, std::floor(b - a)) + std::max(r - c, 0.0); }
        double left(double r) const { return kShards - 3 * ticks(r); }
        // nothing is drawn from here on; nine more frames are mixed, then the part ends
        double last() const { return std::ceil(c + kShards / 3.0 - std::floor(b - a)) + 8; }
    };

    void shards(Ctx& c, double r, double first) {
        const Ending ending{c.musicAt(0x12, 0x28) + kShardsDelay, c.musicAt(0x13, 0) + kShardsDelay,
                            c.musicAt(0x13, 0x28) + kShardsDelay};
        r = std::min(r, ending.last());
        // Layer k is the picture of the shards k frames ago, seen through the zooms since then.
        const double frame = r - first + 1;      // the part's frame number, 1 at `first`
        std::array<TargetPool::Lease, kPasses> layers;
        View view;
        int k = 0;
        for (size_t i = 0; i < size_t(kPasses); i++) {
            const int w = std::max(c.out->w >> kShift[i], std::min(c.out->w, 640));
            const int h = std::max(c.out->h >> kShift[i], std::min(c.out->h, 480));
            layers[i] = c.tempSized(w, h, false, GL_RGBA8);
            corners_.clear();
            std::array<size_t, kChannels + 1> start{};       // of each channel's corners
            for (size_t channel = 0; channel < size_t(kChannels); channel++, k++) {
                start[channel + 1] = corners_.size();
                if (frame - k < 1) continue;
                addLayer(r - k, first, ending.left(r - k), view, float(w), float(h));
                start[channel + 1] = corners_.size();
                // 0x106a7: the pixel (x, y) reads (7/8 x + 20 + 16 sin, 7/8 y + 12 + 8 sin) of the mix before
                view.scale *= kZoom;
                view.x -= view.scale * (20 + 16 * sine(34 * (frame - k)));
                view.y -= view.scale * (12 + 8 * sine(42 * (frame - k)));
            }
            draw(*layers[i], start);
        }
        c.out->bind();
        show_.use();
        for (int i = 0; i < kPasses; i++) {
            show_.set(("layers[" + std::to_string(i) + "]").c_str(), i);
            layers[size_t(i)]->bindTex(i);
        }
        show_.set("ramp", kPasses);
        ramp_.bind(kPasses);
        show_.set("loss", kLoss * float(1 - std::pow(0.75, std::floor(frame))));
        drawFullscreen();
    }

    void draw(const Target& to, const std::array<size_t, kChannels + 1>& start) const {
        to.bind();
        gl::ClearColor(0, 0, 0, 0);
        gl::Clear(GL_COLOR_BUFFER_BIT);
        if (corners_.empty()) return;
        setBlend(Blend::Premul);
        shard_.use();
        shard_.set("map", 0);
        shard_.set("texSize", float(kMapW), float(kMapH));
        map_->bind(0);
        gl::BindVertexArray(vao_);
        gl::BindBuffer(GL_ARRAY_BUFFER, vbo_);
        gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(corners_.size() * sizeof(BoxCorner)), corners_.data(), GL_STREAM_DRAW);
        for (size_t i = 0; i < size_t(kChannels); i++) {
            gl::ColorMask(i == 0, i == 1, i == 2, GL_FALSE);
            gl::DrawArrays(GL_TRIANGLES, GLint(start[i]), GLsizei(start[i + 1] - start[i]));
        }
        gl::ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl::BindVertexArray(0);
        setBlend(Blend::None);
    }

    // Where the feedback shows a point of an older picture now: scale * p + (x, y).
    struct View {
        double scale = 1, x = 0, y = 0;
    };

    // The shards as the program draws them at r, farthest first, seen through `view` in a buffer of w x h pixels.
    void addLayer(double r, double first, double left, const View& view, float w, float h) {
        struct Drawn {
            Vec3 at;
            float x, y, scale;                   // its middle in the buffer; pixels per unit across
            int shard;
        };
        std::array<Drawn, kShards> drawn;
        size_t n = 0;
        const double ticks = (r - first) * kTicksPerRefresh + kFirstTicks;
        const float sx = float(view.scale) * w / 320, sy = float(view.scale) * h / 200;   // buffer pixels per pixel of the original
        for (int i = 0; i < kShards && i < left; i++) {
            const Shard& s = shards_[size_t(i)];
            const auto swing = [&](size_t k) { return float(sine(s.phase[k] + s.speed[k] * ticks)) * s.size[k]; };
            Vertex v;
            v.p = Vec3(swing(0), swing(1), 2 * swing(2) + s.z);
            if (v.p.z < kFarthest || v.p.z > kNearest) continue;
            project(v, s.cx, s.cy);
            const float scale = float(kFocal / (kViewer - double(v.p.z)));
            const float x = v.x * sx + float(view.x) * w / 320, y = v.y * sy + float(view.y) * h / 200;
            const float reach = reach_ * scale + 2;
            if (x < -reach * sx || x > w + reach * sx || y < -reach * sy || y > h + reach * sy) continue;
            drawn[n++] = {v.p, x, y, scale, i};
        }
        std::stable_sort(drawn.begin(), drawn.begin() + std::ptrdiff_t(n),
                         [](const Drawn& a, const Drawn& b) { return a.at.z < b.at.z; });
        for (size_t i = 0; i < n; i++) {
            const Drawn& d = drawn[i];
            const Shard& s = shards_[size_t(d.shard)];
            const double turn = s.angle + s.spin * ticks;
            addShard(float(sine(turn)), float(sine(turn + kTurn / 4)), d.x, d.y, d.scale * sx, d.scale * sy * float(kAspect), sx,
                     w, h);
        }
    }

    // One shard, turned by the angle with the sine sn and the cosine cs, about (x, y) in the buffer; kx and ky are pixels per
    // unit, and `pixel` is the width of a pixel of the original.
    void addShard(float sn, float cs, float x, float y, float kx, float ky, float pixel, float w, float h) {
        std::array<Vec3, 3> p;                   // the corners in the buffer
        float top = 1e9f, bottom = -1e9f;
        for (size_t k = 0; k < 3; k++) {
            p[k] = Vec3((corner_[k].x * cs - corner_[k].y * sn) * kx + x, (corner_[k].x * sn + corner_[k].y * cs) * ky + y, 0);
            top = std::min(top, p[k].y);
            bottom = std::max(bottom, p[k].y);
        }
        // The filler draws both ends of every row, with the coordinates cut to integers, so a shard covers a pixel more than its
        // triangle on the left. The shards are only a few pixels wide: without that they are too thin and the picture is too
        // dark. Clockwise on the screen, an edge that goes up is a left one.
        std::array<Vec3, 3> edge;                // distance = x * edge.x + y * edge.y + edge.z
        for (size_t k = 0; k < 3; k++) {
            const Vec3 &a = p[k], &b = p[(k + 1) % 3];
            const float dx = b.x - a.x, dy = b.y - a.y, len = std::max(std::sqrt(dx * dx + dy * dy), 1e-6f);
            edge[k] = Vec3(-dy / len, dx / len, 0);
            edge[k].z = -(edge[k].x * (a.x - (dy < 0 ? pixel : 0)) + edge[k].y * a.y);
        }
        // the environment coordinates of the three corners, as transform() and addFace() have them
        const Matrix m = {{{cs, -sn, 0}, {sn, cs, 0}, {0, 0, 1}}};           // the turns about x and y are 0
        const Vec3 u = m.transposed(axes_.u), v = m.transposed(axes_.v);
        std::array<float, 3> tu, tv;
        for (size_t k = 0; k < 3; k++) {
            const Vec3 a = u - normal_[k], b = v - normal_[k];
            tu[k] = a.dot(a) / 5376.0f + depthTerm_ - 0.375f;
            tv[k] = b.dot(b) / 5376.0f + depthTerm_ - 0.375f;
        }
        // a trapezium about the shard in its own axes, with room for the extra pixel and the blended edge
        const float border = (pixel + 1.5f) / std::min(kx, ky);
        std::array<BoxCorner, 4> box;
        for (size_t k = 0; k < 4; k++) {
            const float half = (k & 2 ? 0 : base_) + 1.1f * border;
            const float ox = corner_[0].x + (k & 1 ? half : -half), oy = k & 2 ? corner_[0].y + border : low_ - border;
            const float px = (ox * cs - oy * sn) * kx + x, py = (ox * sn + oy * cs) * ky + y;
            const Vec3 b = barycentric(ox, oy);
            BoxCorner& o = box[k];
            o.x = px / w * 2 - 1;
            o.y = 1 - py / h * 2;
            o.u = b.x * tu[0] + b.y * tu[1] + b.z * tu[2];
            o.v = b.x * tv[0] + b.y * tv[1] + b.z * tv[2];
            for (size_t e = 0; e < 3; e++) o.edge[e] = px * edge[e].x + py * edge[e].y + edge[e].z;
            o.top = py - top;
            o.bottom = bottom - py;
        }
        for (size_t k : {0, 1, 2, 2, 1, 3}) corners_.push_back(box[k]);
    }

    Vec3 barycentric(float x, float y) const {
        const Vec3 &a = corner_[0], &b = corner_[1], &c = corner_[2];
        const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        const float q = ((x - a.x) * (c.y - a.y) - (c.x - a.x) * (y - a.y)) / area;
        const float t = ((b.x - a.x) * (y - a.y) - (x - a.x) * (b.y - a.y)) / area;
        return {1 - q - t, q, t};
    }

    std::array<Vec3, 3> corner_, normal_;
    float low_ = 0, base_ = 0;                   // the shard points along y with corner 0; its lowest y, half its width there
    float depthTerm_ = 0, reach_ = 0;            // reach_: how far the farthest corner is
    EnvAxes axes_;
    std::vector<Shard> shards_;
    std::vector<BoxCorner> corners_;
    const Texture* map_ = nullptr;
    Texture ownMap_, ramp_;
    Shader shard_, show_;
    GLuint vao_ = 0, vbo_ = 0;
};
REGISTER_SCENE(Shards, "p06");
}  // namespace
