// Part 13, the wasp (overlay file 13, entry 0x2a6c8): a golden, environment-mapped wasp with flapping wings flies on black,
// then in front of a shaft with a turning fan at its end (eight pictures in a loop), while a counter in the corner claims
// 23807 faces; the counter runs down as 68 splinters of a picture fly out of the fan and come together, and after a white
// flash the whole picture stands on the screen in the 320x256 mode. fashion/re/notes-p13.md.
//
// Ported here: the path 0x2a024, the two meshes' blend 0x2a169, the background 0x29d22, the counter 0x2a52e and 0x2a4ed, the
// splinters 0x29c60 with their random numbers 0x28a07 and their loop at 0x2a93a, and the end from 0x2aab5 on. The program
// draws a frame per refresh: x = refreshes since the first picture is its frame count.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "demo.h"
#include "exe.h"
#include "fashion/engine.h"

namespace {
using namespace fashion;

constexpr int kVerts = 0x46d, kFaces = 0x7b6, kBody = 0x429;   // the wasp; vertices from kBody on are the wings
constexpr uint32_t kWaspFaces = 0xdd3c, kWaspOutput = 0xb9d4, kMeshes = 0x2a149;
constexpr uint32_t kPath = 0x29e04, kKeyBytes = 24;
constexpr int kShards = 0x44;
constexpr uint32_t kShardVerts = 0x1f81c, kShardOutput = 0x1fce4, kShardFaces = 0x20344;

constexpr uint32_t kGold = 0x2ae88, kGoldPalette = 0x2ad08, kGlass = 0x37c28, kGlassPalette = 0x373c8;
constexpr uint32_t kPicture = 0x4b788, kPicturePalette = 0x4b488, kShaft = 0x5fa88, kShaftPalette = 0x5f788, kFont = 0xdca88;
constexpr int kMosaic = 16, kGlassX = 32, kGlassY = 6;           // --censor: 20 x 16 cells; where in the picture the glass is
constexpr int kGlassSize = 240, kGlassRows2 = 195;             // the second copy of the glass texture is 195 rows high
constexpr int kFontW = 212, kFontH = 16, kDigitW = 15, kWordW = 62, kWord = 10;
constexpr float kFontPeak = 43.0f / 63.0f;                     // the letters' full colour: less is the edge's coverage

constexpr float kNearest = 640, kFarthest = -11000;            // the limits of a face's sort key (0x25f20)
constexpr int kRest = -1100, kShardStart = -11000;             // the splinters' z at the end and at the start
// 0x2a5c1 mixes the shaft's palette with 20/256 white: (s * 236 >> 8) + (63 * 20 >> 8), with the mean of the truncation
constexpr float kShaftScale = 236.0f / 256.0f, kShaftLift = 3.5f / 63.0f;
// The capture's refreshes in this part begin at r = n + 0.88 (the modes of parts 05 and 08 have moved them), and the part
// acts in the refresh in which the music reaches a position. The timer runs at 1193182 / 0x4295 Hz, a little slower than
// the screen; at the picture x the program has counted floor(x * kTimer - kTimerLag) ticks (capture).
constexpr double kPhase = 0.88, kTimer = 1193182.0 / 0x4295 / kRefreshHz, kTimerLag = 0.276;
constexpr double kPictureHz = 25175000.0 / (800.0 * 546.0);    // the refresh rate of the 320x256 mode (CRTC table 0x836b)

// What a triangle is: the number a of its corners, for the shader.
constexpr float kIsGold = 0, kIsLetter = 1, kIsGlass = 2, kIsGlass2 = 3;
// One shader for all that is drawn over the shaft, so that it goes through one multisampled layer. The letters stand on black
// in their picture: their brightness is their coverage. The splinters are black beyond the picture's 240 x 240 texels, and
// those that read the texture's second copy (kIsGlass2) beyond that copy's rows too.
const char* kFS = R"(
in vec2 uv;
in float a;
out vec4 o;
uniform sampler2D tex;
uniform float peak, scale, lift;    // the letters' brightest value; the shaft palette's mix with white
uniform float rows2;                // of the second copy, / 240
void main() {
    vec3 c = texture(tex, uv).rgb;
    int kind = int(a + 0.5);
    if (kind == 1) {
        float cover = clamp(max(c.r, max(c.g, c.b)) / peak, 0.0, 1.0);
        o = vec4(c * scale + lift * cover, cover);
        return;
    }
    if (kind >= 2 && (uv.x >= 1.0 || uv.y >= (kind == 3 ? rows2 : 1.0))) c = vec3(lift);
    o = vec4(c, 1.0);
}
)";

// The program's random numbers (0x28a07).
struct Random {
    uint32_t a, b, c;   // [0x289fb], [0x289ff], [0x28a03]
    static uint32_t rol(uint32_t v, int n) { return v << n | v >> (32 - n); }
    uint32_t next() {
        const uint64_t p = uint64_t(int64_t(int32_t(a)) * int32_t(b));
        uint32_t high = uint32_t(p >> 32) + c;
        uint32_t low = (uint32_t(p) - high) ^ b;
        high = rol(high, 4) + a;
        low ^= high;
        a = high;
        b = low;
        low = rol(low, 32 - 0x13);
        c = rol(high - low, 7);
        return low;
    }
};

struct Shard {
    Object object;             // three vertices
    std::array<Vec3, 3> uv;
    Vec3 turn;                 // the angles' factors
};

class Wasp : public Scene {
public:
    void init(Ctx& c) override {
        const ProgramImage& p = c.exe->part(13);
        readWasp(p);
        readShards(p);
        axes_ = readEnvAxes(p, 0x28744);
        const Palette shaft = readPalette(p.bytes(kShaftPalette, 128 * 3));
        for (uint32_t i = 0; i < 8; i++)
            shaft_[i] = &c.pictures->colours("p13_shaft" + std::to_string(i), p.bytes(kShaft + i * 64000, 64000), 320, 200,
                                             shaft, false);
        gold_ = &c.pictures->colours("p13_gold", p.bytes(kGold, 256 * 195), 256, 195,
                                     readPalette(p.bytes(kGoldPalette, 64 * 3), 128), false);
        // the picture at the end shows a nude figure, and the splinters' texture is cut from it: always the original's pixels,
        // filtered, or their mosaic with --censor, in the same cells for both
        glass_ = &c.pictures->nude("p13_glass", crop(p, kGlass, 320, kGlassSize, kGlassSize), kGlassSize, kGlassSize,
                                   readPalette(p.bytes(kGlassPalette, 64 * 3), 192), kMosaic, kGlassX, kGlassY);
        picture_ = &c.pictures->nude("p13_picture", p.bytes(kPicture, 320 * 256), 320, 256,
                                     readPalette(p.bytes(kPicturePalette, 768)), kMosaic, 0, 0);
        font_ = c.pictures->redraw("p13_font");
        if (!font_) font_ = &c.pictures->original("p13_font", p.bytes(kFont, kFontW * kFontH), kFontW, kFontH, shaft, false);
        shader_.build(painterVS(), kFS, "p13");
    }

    void render(Ctx& c, double r) override {
        const auto refresh = [](double at) { return std::floor(at - kPhase) + kPhase; };
        const double first = refresh(c.musicAt(0x3f, 0x00)), flash = refresh(c.musicAt(0x46, 0x30));
        if (r < first) return;
        if (r >= flash) return picture(c, r - flash);
        const double x = r - first;
        background(c, x);
        tris_.clear();
        batches_.clear();
        counter(x);
        wasp(x);
        shards(x);
        shader_.use();
        shader_.set("peak", kFontPeak);
        shader_.set("scale", kShaftScale);
        shader_.set("lift", kShaftLift);
        shader_.set("rows2", float(kGlassRows2) / float(kGlassSize));
        Painter::Options o;
        o.shader = &shader_;
        c.shared<Painter>().draw(*c.out, tris_, batches_, o);
    }

private:
    static std::vector<uint8_t> crop(const ProgramImage& p, uint32_t at, uint32_t stride, uint32_t w, uint32_t h) {
        std::vector<uint8_t> out;
        for (uint32_t y = 0; y < h; y++)
            for (uint8_t v : p.bytes(at + y * stride, w)) out.push_back(v);
        return out;
    }

    void readWasp(const ProgramImage& p) {
        const Object shape = readObject(p, kVerts, kFaces, kWaspOutput, kWaspOutput, kWaspFaces, 0);   // for its faces
        wasp_.faces = shape.faces;
        wasp_.verts.resize(size_t(kVerts));
        wasp_.normals.resize(size_t(kVerts));
        for (uint32_t m = 0; m < 2; m++) {
            const uint32_t mesh = p.u32(kMeshes + m * 4), verts = p.u32(mesh), normals = p.u32(mesh + 4);
            for (uint32_t i = 0; i < uint32_t(kVerts) * 6; i += 6) {
                verts_[m].push_back(Vec3(p.s16(verts + i), p.s16(verts + i + 2), p.s16(verts + i + 4)));
                normals_[m].push_back(Vec3(p.s16(normals + i), p.s16(normals + i + 2), p.s16(normals + i + 4)) * 0.5f);
            }
        }
        bodySpeed_ = p.s32(0x2a159);
        wingSpeed_ = p.s32(0x2a165);
        pathSpeed_ = p.s32(0x2a01c) / 1024.0;
        for (uint32_t at = 0; at < p.u32(0x2a014); at += kKeyBytes) {
            const uint32_t k = kPath + at;
            path_.push_back({Vec3(float(p.s32(k)), float(p.s32(k + 4)), float(p.s32(k + 8))),
                             Vec3(float(p.s32(k + 12)), float(p.s32(k + 16)), float(p.s32(k + 20)))});
        }
        // the first frames whose key (the path position's whole part) is at the program's limits (0x29d33, 0x2a8cf, 0x2a8e5)
        const auto frameAt = [&](uint32_t key) {
            const double ticks = std::ceil(double(key / kKeyBytes) / pathSpeed_);
            return std::ceil((ticks + kTimerLag) / kTimer);
        };
        shaftAt_ = frameAt(0x60) + 1;   // the background looks before the path moves on
        countAt_ = frameAt(0x90);
        shardsAt_ = frameAt(0x168);
        faces_ = 0x5cff;
        faceStep_ = p.s32(0x2a4e9);
    }

    void readShards(const ProgramImage& p) {
        const Object all = readObject(p, 3 * kShards, kShards, kShardVerts, kShardOutput, kShardFaces, 0);
        Random random{p.u32(0x289fb), p.u32(0x289ff), p.u32(0x28a03)};
        const auto factor = [&] {
            const uint32_t v = random.next();
            const float f = float((v & 0x7f) | 0x20);
            return v & 0x400000 ? -f : f;
        };
        for (const Face& f : all.faces) {
            Shard s;
            s.object.faces.push_back({0, 1, 2});
            for (size_t k = 0; k < 3; k++) {
                const uint32_t out = kShardOutput + uint32_t(f[k]) * 8 + 6;
                s.object.verts.push_back(all.verts[size_t(f[k])]);
                s.uv[k] = Vec3(p.u8(out), p.u8(out + 1), 0);
            }
            const float a = factor(), b = factor();
            s.turn = Vec3(a, b, factor());
            shards_.push_back(s);
        }
        for (uint32_t i = 0; i <= 0x4280 / 8; i++) perspective_.push_back(p.s16(0x8e4a + i * 2));
        // 0x2a98b: how a splinter comes nearer, a step per frame; all of them do the same, one after another
        for (int z = kShardStart; z < kRest;) {
            shardZ_.push_back(float(z));
            z += 10;
            const int q = z >> 5;
            z += (q >> 2) - q;
        }
        shardZ_.push_back(float(kRest));
    }

    void background(Ctx& c, double x) {
        if (x < shaftAt_) return;
        const float light = float(std::min(1.0, (x - shaftAt_ + 1) * 7 / 256));
        c.clear(Vec3(kShaftLift, kShaftLift, kShaftLift) * light);
        setBlend(Blend::Add);
        const Vec3 tint = Vec3(1, 1, 1) * (kShaftScale * light);
        c.drawTexture(shaft_[size_t(x - shaftAt_ + 1) % 8]->id, 0, 0, 320, 200, 1, 0, 0, 1, 1, tint);
        setBlend(Blend::None);
    }

    // The counter is a joke of the demo: a constant that runs down faster and faster while the splinters fly.
    void counter(double x) {
        if (x < countAt_) return;
        int number = faces_, step = faceStep_;
        for (int i = int(std::floor(x - shardsAt_)); i > 0 && number >= 0; i--) {
            if (step < 0x19b) step += 7;
            number -= step;
        }
        if (number < 0) return;
        const size_t from = tris_.size();
        float left = 16;
        for (int unit = 10000; unit > 0; unit /= 10, left += kDigitW)
            glyph(left, (number / unit % 10 + 9) % 10 * kDigitW, kDigitW);   // the picture has 1..9, 0, then the word
        glyph(left + 8, kWord * kDigitW, kWordW);
        batches_.push_back({font_, float(kFontW), float(kFontH), from, tris_.size() - from});
    }
    void glyph(float x, int u, int w) {
        const float y = 176, fw = float(w), fh = float(kFontH), fu = float(u);
        const Corner a{x, y, fu, 0, kIsLetter}, b{x + fw, y, fu + fw, 0, kIsLetter};
        const Corner d{x, y + fh, fu, fh, kIsLetter}, e{x + fw, y + fh, fu + fw, fh, kIsLetter};
        for (const Corner& k : {a, b, d, d, b, e}) tris_.push_back(k);
    }

    void wasp(double x) {
        blend(0, kBody, bodySpeed_ * (x + 1));
        blend(kBody, kVerts, wingSpeed_ * (x + 1));
        const double ticks = std::max(x * kTimer - kTimerLag - 0.5, 0.0);   // 0.5: the mean of the floor
        const double at = std::min(ticks * pathSpeed_, double(path_.size()) - 1.001);
        const size_t k = size_t(at);
        const float f = float(at - double(k));
        Pose pose;
        pose.angle = path_[k].angle * (1 - f) + path_[k + 1].angle * f;
        pose.post = path_[k].place * (1 - f) + path_[k + 1].place * f;
        std::vector<Vertex> v;
        transform(wasp_, 0, kVerts, pose, &axes_, v);
        std::vector<Corner> tris;
        for (int i : drawnFaces(wasp_.faces, v)) addFace(tris, wasp_.faces[size_t(i)], v, kIsGold);
        // the rim goes below all faces: over them, the rims of small faces would show as steps in the smooth shading
        addWidened(tris, *gold_, 256, 195);
        const size_t from = tris_.size();
        tris_.insert(tris_.end(), tris.begin(), tris.end());
        batches_.push_back({gold_, 256, 195, from, tris.size()});
    }
    // 0x2a169: vertices from .. to - 1 between the two meshes; the phase has 512 steps from one to the other and 512 back.
    void blend(int from, int to, double phase) {
        const double p = std::fmod(phase, 1024.0);
        const float f = float(p < 512 ? p / 512 : 2 - p / 512);
        for (size_t i = size_t(from); i < size_t(to); i++) {
            wasp_.verts[i] = verts_[0][i] * (1 - f) + verts_[1][i] * f;
            wasp_.normals[i] = normals_[0][i] * (1 - f) + normals_[1][i] * f;
        }
    }

    void shards(double x) {
        std::vector<Vertex> v;
        std::vector<Face> faces;
        for (size_t i = 0; i < shards_.size(); i++) {
            const double steps = x - shardsAt_ - double(i) + 1;    // so far: each starts a frame after the one before
            if (steps < 1) break;
            const size_t s = std::min(size_t(steps), shardZ_.size() - 1), next = std::min(s + 1, shardZ_.size() - 1);
            const float z = mix(shardZ_[s], shardZ_[next], float(steps - std::floor(steps))), way = z - float(kRest);
            const Vec3 t = shards_[i].turn;
            Pose pose;
            pose.angle = Vec3(swing(t.x * way / 64), swing(t.y * way / 64), t.z * way / 256);
            pose.post = Vec3(0, 0, z);
            const int first = int(v.size());
            transform(shards_[i].object, 0, 3, pose, nullptr, v);
            for (size_t k = 0; k < 3; k++) {
                v[size_t(first) + k].u = shards_[i].uv[k].x;
                v[size_t(first) + k].v = shards_[i].uv[k].y;
            }
            faces.push_back({first, first + 1, first + 2});
        }
        if (faces.empty()) return;
        std::vector<Corner> tris;
        for (int i : drawnFaces(faces, v)) {
            const Face& f = faces[size_t(i)];
            addFace(tris, f, v, readsSecondCopy(f, v) ? kIsGlass2 : kIsGlass);
        }
        addWidened(tris, *glass_, kGlassSize, kGlassSize);
    }
    // An angle that swings: the sine (4096 = 1) / 32.
    static float swing(float angle) { return 128.0f * std::sin(angle * float(2 * 3.14159265358979 / kTurn)); }

    // Which copy of its texture a face reads (0x26018): the filler adds texel offsets, counted from a row's right end,
    // without a wrap at 64 KB, so a face whose v grows to the right (the offsets are negative) reads the second copy, 64 KB
    // further. Some splinters are at the limit while they lie still, so v is compared as the program does it: in whole texels
    // at the middle vertex, from the vertices' whole pixels (0x20a80, with its table); rotate's truncation takes a unit off a
    // vertex even when it does not turn it.
    bool readsSecondCopy(const Face& f, const std::vector<Vertex>& v) const {
        struct Point {
            int x, y, v;
        };
        std::array<Point, 3> p;
        for (size_t k = 0; k < 3; k++) {
            const Vertex& w = v[size_t(f[k])];
            const int px = int(std::floor(w.p.x)) - 1, py = int(std::floor(w.p.y)) - 1, pz = int(std::floor(w.p.z));
            const int scale = perspective_[size_t(std::clamp(pz + 0x4000, 0, 0x4280) >> 3)];
            const int y = py * scale >> 16;
            p[k] = {px * scale >> 16, y - (y >> 3), int(w.v)};
        }
        std::stable_sort(p.begin(), p.end(), [](const Point& a, const Point& b) { return a.y < b.y; });
        const int height = std::max(p[2].y - p[0].y, 1), upper = p[1].y - p[0].y;
        const int x = p[0].x + ((p[2].x - p[0].x) * 256 / height * upper >> 8);   // the long edge at the middle vertex
        const int along = p[0].v + ((p[2].v - p[0].v) * 256 / height * upper >> 8);
        return (x > p[1].x ? along - p[1].v : p[1].v - along) >= 1;
    }

    // The filler draws the pixels at both ends of a row, so a face is a pixel wider than its corners span. It shows here: in
    // the gaps between the splinters, and in the thin legs and feelers of the wasp. So the edges move half a pixel outwards
    // along the row: a triangle becomes a hexagon with two corners at each of its own.
    void addWidened(const std::vector<Corner>& tris, const Texture& tex, float texW, float texH) {
        const size_t from = tris_.size();
        for (size_t i = 0; i + 2 < tris.size(); i += 3) {
            std::array<Corner, 6> h;
            for (size_t k = 0; k < 3; k++) {
                const Corner &a = tris[i + k], &b = tris[i + (k + 1) % 3];
                const float side = b.y > a.y ? 0.5f : b.y < a.y ? -0.5f : 0.0f;   // clockwise: falling = the right edge
                h[2 * k] = a;
                h[2 * k + 1] = b;
                h[2 * k].x += side;
                h[2 * k + 1].x += side;
            }
            for (size_t k = 1; k < 5; k++)
                for (const Corner& c : {h[0], h[k], h[k + 1]}) tris_.push_back(c);
        }
        batches_.push_back({&tex, texW, texH, from, tris_.size() - from});
    }

    // The faces that are drawn, farthest first (0x25c6c, 0x25f5b). The program's key is z0/2 + z1/4 + (z1/4 + z2)/4: the
    // second vertex counts 5/16 and the sum is 17/16 of z, so with this part's limits an object vanishes at z = -10353.
    static std::vector<int> drawnFaces(const std::vector<Face>& faces, const std::vector<Vertex>& v) {
        std::vector<std::pair<float, int>> keys;
        for (size_t i = faces.size(); i-- > 0;) {
            const Vertex &a = v[size_t(faces[i][0])], &b = v[size_t(faces[i][1])], &c = v[size_t(faces[i][2])];
            if (std::min({a.x, b.x, c.x}) >= 320 || std::max({a.x, b.x, c.x}) <= 0 || std::min({a.y, b.y, c.y}) >= 200 ||
                std::max({a.y, b.y, c.y}) <= 0)
                continue;
            if ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) <= 0) continue;
            const float key = a.p.z * 0.5f + b.p.z * 0.3125f + c.p.z * 0.25f;
            if (key >= kFarthest && key <= kNearest) keys.push_back({key, int(i)});
        }
        std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<int> order;
        for (const auto& k : keys) order.push_back(k.second);
        return order;
    }

    // 0x2aab5: a white screen, the 320x256 mode a refresh later, and from its second refresh on the picture comes out of the
    // white in 64 steps, one per refresh of the new mode. It stays until the next part draws.
    void picture(Ctx& c, double x) {
        const double steps = (x - 1) * kPictureHz / kRefreshHz - 1;
        const float white = float(std::clamp(1 - steps / 64, 0.0, 1.0));
        c.clear(Vec3(white, white, white));
        setBlend(Blend::Add);
        c.drawTexture(picture_->id, 0, 0, 320, 200, 1, 0, 0, 1, 1, Vec3(1, 1, 1) * (1 - white));
        setBlend(Blend::None);
    }

    struct Key {
        Vec3 angle, place;
    };
    Object wasp_;                                        // its faces, and the vertices and normals of the instant drawn
    std::vector<Vec3> verts_[2], normals_[2];            // the two meshes
    std::vector<Key> path_;
    std::vector<Shard> shards_;
    std::vector<float> shardZ_;
    std::vector<int> perspective_;                       // 65536 * 251.79 / the distance, per 8 units of z
    EnvAxes axes_;
    double pathSpeed_ = 0, shaftAt_ = 0, countAt_ = 0, shardsAt_ = 0;
    int bodySpeed_ = 0, wingSpeed_ = 0, faces_ = 0, faceStep_ = 0;
    std::array<const Texture*, 8> shaft_{};
    const Texture *gold_ = nullptr, *glass_ = nullptr, *font_ = nullptr, *picture_ = nullptr;
    Shader shader_;
    std::vector<Corner> tris_;                           // of the instant drawn, in the order drawn
    std::vector<Batch> batches_;
};
REGISTER_SCENE(Wasp, "p13");
}  // namespace
