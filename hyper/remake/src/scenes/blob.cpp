// Blob (37:58 .. 39:00): blob.png, olive, yellow and pink cells, at most a third of its brightness, streaming into a
// dark, tunnel-like hole around four poles (two pairs, almost on top of each other within a pair); over it the pink,
// bump-mapped spiky star of MORPH2.3DS tumbles and morphs into flatter, rounder shapes and back
// (hyper/re/notes-scenes-b.md section 4). Ports the initialiser 0x408540 (the file names read at 0x450d02 and
// 0x450d0b), the start-up 0x408580 and the frame 0x408ac8 with its grid 0x408738 (the poles of the records at
// 0x455644); the field and the object are drawn by field_common.h.
#include "field_common.h"

namespace {

constexpr uint32_t kTexName = 0x450d02;     // the texture's file name, passed by the initialiser 0x408540
constexpr uint32_t kSceneName = 0x450d0b;   // the scene's
constexpr uint32_t kPoles = 0x455644;       // four pole records; poles 0 and 1 follow record 0's path, 2 and 3 record 2's
constexpr uint32_t kRecord = 0x1c;

// 4.4: level 3145727 / 65536, f = d^2 / 15000, at least 2048 / 65536, the table's levels 0 .. 47 are reached
constexpr field::Shade kShade = {3145727.0 / 65536.0, 0.0, 6.66666667e-05, 2048.0 / 65536.0, 47.0};

class BlobScene : public field::FieldScene {
public:
    BlobScene() : FieldScene("blob", kTexName, kSceneName, kShade) {}

protected:
    void initPoles(Ctx& c) override {
        a_ = field::readPath(*c.exe, kPoles);
        b_ = field::readPath(*c.exe, kPoles + 2 * kRecord);
    }

    // 0x408738: the poles at t
    std::vector<field::Pole> poles(double t) const override {
        constexpr double k24 = 16777216.0 / 65536.0;   // the strength's 2^24 scale, in texels
        double s0 = std::cos((t + 0.82) * 0.043), s1 = std::cos(t * 0.06);
        return {
            {std::cos((t + a_.phx) * a_.kx) * 35.0 + 100.0, std::cos((t + a_.phy) * a_.ky) * 30.0 + 100.0,
             s0 * 130.0 * k24 - 150.0 / 65536.0},
            {std::cos((t + a_.phx - 0.2) * a_.kx) * 35.0 + 140.0, std::cos((t + a_.phy - 0.2) * a_.ky) * 30.0 + 100.0,
             s1 * 100.0 * k24 - 120.0 / 65536.0},
            {std::cos((t + b_.phx) * b_.kx) * 35.0 + 180.0, std::cos((t + b_.phy) * b_.ky) * 30.0 + 100.0,
             s0 * 130.0 * k24 - 140.0 / 65536.0},
            {std::cos((t + b_.phx - 0.2) * b_.kx) * 35.0 + 220.0, std::cos((t + b_.phy - 0.2) * b_.ky) * 30.0 + 100.0,
             s1 * 105.0 * k24 - 120.0 / 65536.0},
        };
    }

private:
    field::Path a_, b_;
};

}  // namespace

REGISTER_SCENE(BlobScene, "blob");
