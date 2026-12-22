// Part 03, the logo (overlay file 3, entry 0x16e54): the metal emblem and the pink plate, both environment-mapped, fly in and
// come to rest; then the group's name fades in below them, and all fades to black. fashion/re/notes-p03.md.
//
// One countdown value moves everything: t starts at [0x16dcb], loses [0x16dcf] per timer tick and stops at 0; every angle and
// offset is a constant times t / 2048. The original then shows a picture of the resting objects with the name (0x17554): the
// remake goes on drawing the objects and takes only the name (colours 0xe0 and up) from the picture.
#include <algorithm>
#include <cmath>

#include "demo.h"
#include "exe.h"
#include "fashion/engine.h"

namespace {
using namespace fashion;

constexpr int kEmblem = 0x1ce, kPlate = 0xc;               // vertices of the two objects (0x16f73, 0x16ffc)
constexpr uint32_t kPalette = 0x17254, kTitle = 0x17554, kMetal = 0x27254, kPlateMap = 0x33854;
constexpr int kMapW = 256, kMapH = 195;
constexpr double kFirstPicture = 1.34;                     // refreshes from main's call to the first picture (capture)
constexpr double kFade = 7.0 / 256.0;                      // palFade's level per frame
// the name's place in the title picture
constexpr int kNameX = 48, kNameY = 128, kNameW = 224, kNameH = 64;

class Logo : public Scene {
public:
    void init(Ctx& c) override {
        const ProgramImage& p = c.exe->part(3);
        object_ = readObject(p, 0xa07c);
        axes_ = readEnvAxes(p, 0x166d4);
        pre_ = Vec3(p.s16(0x10e00), p.s16(0x10e02), p.s16(0x10e04));
        cx_ = p.s16(0x10e0c);
        start_ = p.s32(0x16dcb);
        step_ = p.s32(0x16dcf);
        emblemFaces_ = int(p.u32(0x16db3) / 16);
        const Palette pal = readPalette(p.bytes(kPalette, 768));
        metal_ = &c.pictures->colours("p03_metal", p.bytes(kMetal, kMapW * kMapH), kMapW, kMapH, pal, false);
        plate_ = &c.pictures->colours("p03_plate", p.bytes(kPlateMap, kMapW * kMapH), kMapW, kMapH, pal, false);
        name_ = c.pictures->redraw("p03_name");
        if (!name_) {
            std::vector<uint8_t> px;
            for (uint32_t y = 0; y < uint32_t(kNameH); y++)
                for (uint8_t v : p.bytes(kTitle + (uint32_t(kNameY) + y) * 320 + uint32_t(kNameX), kNameW))
                    px.push_back(v >= 0xe0 ? v : 0);
            name_ = &c.pictures->original("p03_name", px, kNameW, kNameH, pal, false);
        }
    }

    void render(Ctx& c, double r) override {
        const double first = c.part->start + kFirstPicture;
        if (r < first) return;
        const double in = std::floor(c.musicAt(0x02, 0x38)) + 1, out = std::floor(c.musicAt(0x03, 0x2a)) + 1;
        const float light = float(std::clamp(1.0 - (r - out) * kFade, 0.0, 1.0));
        if (light <= 0) return;
        objects(c, float(std::max(0.0, start_ - step_ * (r - first))), light);
        const float name = float(std::clamp((r - in) * kFade, 0.0, 1.0)) * light;
        if (name > 0) {
            setBlend(Blend::Max);   // the name stands on black
            c.drawTexture(name_->id, kNameX, kNameY, kNameW, kNameH, 1, 0, 0, 1, 1, Vec3(name, name, name));
            setBlend(Blend::None);
        }
    }

private:
    void objects(Ctx& c, float t, float light) {
        const float k = t / 2048.0f;
        Pose emblem, plate;
        emblem.angle = Vec3(0x1e, 0x1000, 0xbb8) * k;
        emblem.post = Vec3(-0x3ac, 0x254, 0x1b8) * k;
        plate.angle = Vec3(0x960, 0x190, 0x1f4) * k;
        plate.post = Vec3(0x8c0, 0x3d4, -0x500) * k;
        emblem.pre = plate.pre = pre_;
        emblem.cx = plate.cx = cx_;
        emblem.cy = plate.cy = 0x42;
        std::vector<Vertex> v;
        transform(object_, 0, kEmblem, emblem, &axes_, v);
        transform(object_, kEmblem, kPlate, plate, &axes_, v);
        std::vector<Corner> tris;
        std::vector<Batch> batches;
        for (int f : visibleFaces(object_.faces, v)) {
            const Texture* tex = f < emblemFaces_ ? metal_ : plate_;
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
    Vec3 pre_;
    float cx_ = 160;
    int start_ = 0, step_ = 0, emblemFaces_ = 0;
    const Texture *metal_ = nullptr, *plate_ = nullptr, *name_ = nullptr;
};
REGISTER_SCENE(Logo, "p03");
}  // namespace
