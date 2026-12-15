// Fil (34:56 .. 35:58): FIL.PNG, green and white swirls, sucked into and thrown out of two poles that circle the middle
// of the screen, the second 20 refreshes behind the first on the same path, black around them; over it the crumpled,
// chrome-like ball of MORPH.3DS turns and morphs, its texture averaged with a reflection map (hyper/re/notes-scenes-b.md
// section 4). Ports the initialiser 0x408020 (the file names read at 0x450c6e and 0x450c76), the start-up 0x408060
// and the frame 0x4084a8 with its grid 0x40822c (the poles of the records at 0x45560c); the field and the object are
// drawn by field_common.h.
//
// The ball is drawn in every frame: the original loses it in the one frame at keyframe 200 (t = 200, record 8343), a
// morph key whose ease gives NaN (notes-engine.md 6.3; the engine takes u = 1 there).
#include "field_common.h"

namespace {

constexpr uint32_t kTexName = 0x450c6e;     // the texture's file name, passed by the initialiser 0x408020
constexpr uint32_t kSceneName = 0x450c76;   // the scene's
constexpr uint32_t kPoles = 0x45560c;       // two pole records; both poles follow record 0's path

// 4.4: level 0x4a7ffffc / 65536, f = (d^2 + 200) / 14000, the table's levels 0 .. 63
constexpr field::Shade kShade = {4194303.0 / 65536.0, 200.0, 7.14285714e-05, 0.0, 63.0};

class FilScene : public field::FieldScene {
public:
    FilScene() : FieldScene("fil", kTexName, kSceneName, kShade) {}

protected:
    void initPoles(Ctx& c) override { path_ = field::readPath(*c.exe, kPoles); }

    // 0x40822c: the poles at t
    std::vector<field::Pole> poles(double t) const override {
        const field::Path& p = path_;
        constexpr double k24 = 16777216.0 / 65536.0;   // the strength's 2^24 scale, in texels
        return {
            {std::cos((t + p.phx + 40.0) * p.kx) * 40.0 + 160.0, std::cos((t + p.phy + 40.0) * p.ky) * 40.0 + 100.0,
             std::cos((t + 200.0) * 0.02) * 150.0 * k24 - 150.0 / 65536.0},
            {std::cos((t + p.phx + 20.0) * p.kx) * 40.0 + 160.0, std::cos((t + p.phy + 20.0) * p.ky) * 40.0 + 100.0,
             std::cos(t * 0.03) * 180.0 * k24 - 140.0 / 65536.0},
        };
    }

private:
    field::Path path_;
};

}  // namespace

REGISTER_SCENE(FilScene, "fil");
