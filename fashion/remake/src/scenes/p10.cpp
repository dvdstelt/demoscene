// Part 10, the rock (overlay file 10, entry 0x15fac): a crumpled, flesh-coloured, environment-mapped ball slides in from the
// left over black, turns about all three axes and sways, and slides out to the right. fashion/re/notes-p09-p10.md.
//
// The angles and the sway step by constants per timer tick from the first picture, which waits for the music at 24:00; from
// 26:30 on the rock leaves.
#include <algorithm>
#include <cmath>

#include "demo.h"
#include "exe.h"
#include "fashion/engine.h"

namespace {
using namespace fashion;

constexpr uint32_t kPalette = 0x161f8, kMap = 0x164f8;
constexpr int kMapW = 256, kMapH = 195;
constexpr double kTurnA = 12, kTurnB = 10, kTurnC = 6;     // per tick (0x160ff)
constexpr double kSwayX = 14, kSwayY = 10, kSway = 4096 / 64;   // phases per tick, and the amplitude in pixels
constexpr double kEnter = 5, kLeave = 0x380 / 256;         // pixels per tick (0x160af, 0x160d8: the fraction is cut off)
constexpr double kGone = 0x136;                            // the part ends when the rock would be this far (0x160e9): the
                                                           // last picture before that is wiped as soon as it is drawn
// The timer: ticks per refresh (it runs at 70 Hz), and its phase at the first picture (the best fit of the capture's counts).
constexpr double kTimer = 1193182.0 / 0x4295 / kRefreshHz, kTimerPhase = -0.2;
// Refreshes from the music position to the first picture that acts on it (capture).
constexpr double kFirstPicture = -0.14, kFirstLeaving = 0.12;

class Rock : public Scene {
public:
    void init(Ctx& c) override {
        const ProgramImage& p = c.exe->part(10);
        rock_ = readObject(p, 0x82e8);
        axes_ = readEnvAxes(p, 0x15c84);
        cx_ = p.s16(0x10698);
        cy_ = p.s16(0x1069a);
        outside_ = p.s16(0x15f60);
        const Palette pal = readPalette(p.bytes(kPalette, 768));
        map_ = &c.pictures->colours("p10_rock", p.bytes(kMap, kMapW * kMapH), kMapW, kMapH, pal, false);
    }

    void render(Ctx& c, double r) override {
        const double frame = r - (c.musicAt(0x24, 0x00) + kFirstPicture), t = frame * kTimer + kTimerPhase;
        const double leaving = std::max(0.0, r - (c.musicAt(0x26, 0x30) + kFirstLeaving) + 1);
        if (frame < 0 || leaving >= std::ceil(kGone / kLeave) - 1) return;
        auto wave = [&](double phase) { return float(kSway * std::sin(phase * t * 2 * double(kPi) / kTurn)); };
        Pose pose;
        pose.angle = Vec3(float(kTurnA * t), float(kTurnB * t), float(kTurnC * t));
        pose.cx = cx_ + wave(kSwayX) + float(std::min(0.0, outside_ + kEnter * t) + kLeave * leaving);
        pose.cy = cy_ + wave(kSwayY);
        std::vector<Vertex> v;
        transform(rock_, 0, int(rock_.verts.size()), pose, &axes_, v);
        std::vector<Corner> tris;
        for (int f : visibleFaces(rock_.faces, v)) addFace(tris, rock_.faces[size_t(f)], v);
        c.shared<Painter>().draw(*c.out, tris, {{map_, kMapW, kMapH, 0, tris.size()}});
    }

private:
    Object rock_;
    EnvAxes axes_;
    float cx_ = 160, cy_ = 100;
    double outside_ = 0;
    const Texture* map_ = nullptr;
};
REGISTER_SCENE(Rock, "p10");
}  // namespace
