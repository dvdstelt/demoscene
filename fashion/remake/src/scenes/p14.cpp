// Part 14, the round room (overlay file 14, entry 0x28434): the picture of part 13 fades to black, three still pictures of the
// room fade in and out, the camera flies through the room, a white flash, and the picture of the boy in the blue sweater comes
// out of the white. fashion/re/notes-p14-end.md.
//
// The room is one object (0xaf54), drawn from inside: the camera's place is added to the vertices before they are turned.
// 0x27b62 moves it along the path 0x27a24, a table of keys with straight lines between them, 6 / 1024 of a key per timer tick, so
// the flight does not depend on how many refreshes a frame takes.
// The still pictures (0x27cff) stand on keys of the same path, but their angles are added up (a slip of the original's code
// that makes their composition).
#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdexcept>

#include "demo.h"
#include "exe.h"
#include "fashion/engine.h"

namespace {
using namespace fashion;

constexpr uint32_t kObject = 0xaf54, kEnvAxes = 0x273b0, kMaterials = 0xaedc, kCentre = 0x1dfb0;
constexpr uint32_t kPath = 0x27a24, kPathBytes = 0x27af0, kPathStep = 0x27af8;
constexpr int kEnvVertices = 0x43a;                // the vertices before this one are environment-mapped (0x27d57)
constexpr float kNearest = 320;                    // z where the projection's table ends (0x1e2a8), and the nearest face (0x24b92)
constexpr uint32_t kBoy = 0x2885c, kBoyPalette = 0xa2df;
constexpr int kMapW = 256, kMapH = 195;

// The five maps: the word that holds their address, pixels, palette, its first colour and size (0x278d7).
struct Map {
    const char* name;
    uint32_t pointer, pixels, palette;
    int first, colours;
};
constexpr Map kMaps[] = {
    {"p14_metal", 0xa2cb, 0x3cb5c, 0x3c85c, 0x00, 40},
    {"p14_stones", 0xa2cf, 0x4915c, 0x48ed4, 0x28, 8},
    {"p14_wood", 0xa2d3, 0x5575c, 0x554ec, 0x30, 64},
    {"p14_wall", 0xa2d7, 0x61d5c, 0x61bac, 0x70, 80},
    {"p14_dome", 0xa2db, 0x6e35c, 0x6e29c, 0xc0, 64},
};

constexpr double kTicks = 1193182.0 / 0x4295 / kRefreshHz;    // timer interrupts per unit of r: main sets the timer to 70.002 Hz

// Refreshes of the 320x256 mode (800 x 546 clocks) in units of r.
constexpr double kTallRefresh = 546.0 / 449.0;

// The stills: the music position they wait for and their key (0x285fb .. 0x2866b).
constexpr struct { int order, row, key; } kStills[] = {{0x4d, 0x03, 2}, {0x4e, 0x03, 8}, {0x4f, 0x03, 10}};
constexpr double kStillStep = 6.0 / 256.0, kStillUp = 43;     // palFade's level per refresh; refreshes until the full picture

class Room : public Scene {
public:
    void init(Ctx& c) override {
        const ProgramImage& p = c.exe->part(14);
        object_ = readObject(p, kObject);
        axes_ = readEnvAxes(p, kEnvAxes);
        cx_ = p.s16(kCentre);
        cy_ = p.s16(kCentre + 2);
        const uint32_t output = p.u32(kObject + 8);
        for (uint32_t i = kEnvVertices; i < object_.verts.size(); i++)      // u, v in the file, in the output array
            texels_.push_back({float(p.u8(output + i * 8 + 6)), float(p.u8(output + i * 8 + 7))});
        const uint32_t keys = p.u32(kPathBytes) / 12;
        for (uint32_t i = 0; i < keys; i++) {
            const uint32_t a = kPath + i * 12;
            path_.push_back({Vec3(p.s16(a), p.s16(a + 2), p.s16(a + 4)), Vec3(p.s16(a + 6), p.s16(a + 8), p.s16(a + 10))});
        }
        step_ = p.s32(kPathStep) / 1024.0 * kTicks;
        maps(c, p);
        // the drawing is picture 0 of the end part, so its art serves for both
        boy_ = c.pictures->redraw("end_00");
        if (!boy_) boy_ = c.pictures->upscaleTex("end_00", false);
        if (!boy_)
            boy_ = &c.pictures->original("p14_boy", p.bytes(kBoy, 320 * 256), 320, 256, readPalette(p.bytes(kBoyPalette, 768)), false);
    }

    // The program acts at the first vsync after a music position, or draws a picture first; the offsets below are what that
    // comes to on average against the capture's records.
    void render(Ctx& c, double r) override {
        const double out = c.musicAt(0x4b, 0x00) - 0.5;
        const double flight = c.musicAt(0x50, 0x03), white = c.musicAt(0x60, 0x00) - 0.4;
        if (r < out + 64 * kTallRefresh) {
            c.renderScene("p13", std::min(r, c.part->start - 0.01), *c.out);
            darken(c, (r - out) / (64 * kTallRefresh));
        } else if (r < flight) {
            stills(c, r);
        } else if (r < white) {
            room(c, at(std::max(0.0, r - flight - 0.8) * step_), float(std::min(1.0, (r - flight + 1.5) / 64)));
        } else {
            const double level = std::clamp(1.0 - (r - white - kModeSwitch) / (128 * kTallRefresh), 0.0, 1.0);
            setBlend(Blend::None);
            c.drawTexture(boy_->id, 0, 0, 320, 200);
            setBlend(Blend::Alpha);
            c.rect(0, 0, 320, 200, Vec3(1, 1, 1), float(level));
            setBlend(Blend::None);
        }
    }

private:
    struct Key {
        Vec3 angle, place;
    };
    struct Texel {
        float u, v;
    };
    static constexpr double kModeSwitch = 1 + 2 * kTallRefresh;          // from the flash to the first level of the fade

    void maps(Ctx& c, const ProgramImage& p) {
        Palette pal{};
        for (const Map& m : kMaps) {
            const Palette own = readPalette(p.bytes(m.palette, size_t(m.colours) * 3), m.first);
            std::copy_n(own.begin() + m.first, m.colours, pal.begin() + m.first);
        }
        std::vector<const Texture*> tex;
        for (const Map& m : kMaps)
            tex.push_back(&c.pictures->colours(m.name, p.bytes(m.pixels, kMapW * kMapH), kMapW, kMapH, pal, false));
        for (uint32_t a = kMaterials; faceMap_.size() < object_.faces.size(); a += 8) {   // {16 x faces, the map's pointer}
            const uint32_t pointer = p.u32(a + 4);
            const auto m = std::find_if(std::begin(kMaps), std::end(kMaps), [&](const Map& x) { return x.pointer == pointer; });
            if (m == std::end(kMaps)) throw std::runtime_error("part 14: a material without a map");
            faceMap_.insert(faceMap_.end(), p.u32(a) / 16, tex[size_t(m - std::begin(kMaps))]);
        }
    }

    // 0x27b62: the path at a number of keys from its start.
    Key at(double keys) const {
        const Steps s = stepsOf(keys);
        const Key &a = path_[size_t(s.n) % path_.size()], &b = path_[size_t(s.n + 1) % path_.size()];
        const float f = float(s.frac);
        return {a.angle * (1 - f) + b.angle * f, a.place * (1 - f) + b.place * f};
    }

    void darken(Ctx& c, double by) {
        if (by <= 0) return;
        setBlend(Blend::Alpha);
        c.rect(0, 0, 320, 200, Vec3(0, 0, 0), float(std::min(by, 1.0)));
        setBlend(Blend::None);
    }

    // 0x27cff: a picture comes up from black and goes back. It adds the first angle to a register instead of loading it: the
    // register holds the place's z without its low byte; and each angle goes on from the one before.
    void stills(Ctx& c, double r) {
        for (const auto& s : kStills) {
            const double t = r - (c.musicAt(s.order, s.row) + 0.2);
            const double light = t < kStillUp ? t * kStillStep : 1 - (t - kStillUp) * kStillStep;
            if (light <= 0) continue;
            Key k = path_[size_t(s.key)];
            k.angle.x += float(int(k.place.z) & ~0xff);
            k.angle.y += k.angle.x;
            k.angle.z += k.angle.y;
            room(c, k, float(std::min(light, 1.0)));
        }
    }

    void room(Ctx& c, const Key& k, float light) {
        Pose pose;
        pose.angle = k.angle;
        pose.pre = k.place;
        pose.cx = cx_;
        pose.cy = cy_;
        std::vector<Vertex> v;
        transform(object_, 0, int(object_.verts.size()), pose, &axes_, v);
        for (size_t i = 0; i < texels_.size(); i++) {
            v[kEnvVertices + i].u = texels_[i].u;
            v[kEnvVertices + i].v = texels_[i].v;
        }
        for (Vertex& w : v)
            if (w.p.z > kNearest) {                                       // the original's perspective stops growing there
                Vertex n = w;
                n.p.z = kNearest;
                project(n, cx_, cy_);
                w.x = n.x;
                w.y = n.y;
            }
        Culling cull;
        cull.zMax = kNearest;
        std::vector<Corner> tris;
        std::vector<Batch> batches;
        for (int f : visibleFaces(object_.faces, v, cull)) {
            const Texture* tex = faceMap_[size_t(f)];
            if (batches.empty() || batches.back().tex != tex) batches.push_back({tex, kMapW, kMapH, tris.size(), 0});
            addFace(tris, object_.faces[size_t(f)], v);
            batches.back().count += 3;
        }
        Painter::Options o;
        o.tint = Vec3(light, light, light);
        c.shared<Painter>().draw(*c.out, tris, batches, o);
    }

    Object object_;
    EnvAxes axes_;
    float cx_ = 160, cy_ = 100;
    double step_ = 0;                          // keys per unit of r
    std::vector<Key> path_;
    std::vector<Texel> texels_;                // of the vertices from kEnvVertices on
    std::vector<const Texture*> faceMap_;      // per face
    const Texture* boy_ = nullptr;
};
REGISTER_SCENE(Room, "p14");
}  // namespace
