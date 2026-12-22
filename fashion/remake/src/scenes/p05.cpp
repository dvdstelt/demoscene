// Part 05, the girl (overlay file 5, entry 0x869c): a picture of a girl in a striped hat and a green coat on magenta fades in
// from white in the 320x256 mode. palFade 0x8437, blitPlanar 0x853d, the mode 0x81e0 and 0x82b9. fashion/re/notes-p04-p06.md.
//
// The part sets every colour to white, copies the picture and lowers the level of white by 4 / 256 per frame; its frames
// follow the mode's own refresh, 57.6 Hz. The picture then stays until part 06 wipes it away, which draws this scene again.
#include <algorithm>

#include "demo.h"
#include "exe.h"
#include "fashion/timeline.h"

namespace {
constexpr uint32_t kPalette = 0x8cd8, kPicture = 0x8fd8;
constexpr int kW = 320, kH = 256;
// The mode's CRTC values (0x82f0) make 546 lines of the 31.47 kHz the 320x200 mode has with 449.
constexpr double kFrame = 546.0 / 449.0;             // r per frame
constexpr double kFadeStart = 16.56;                 // r from main's call to the last white frame (capture)
constexpr double kStep = 4.0 / 256.0;                // of the level of white, per frame (0x87f2)

class Girl : public Scene {
public:
    void init(Ctx& c) override {
        const ProgramImage& p = c.exe->part(5);
        picture_ = c.pictures->redraw("p05_girl");
        if (!picture_)
            picture_ = &c.pictures->original("p05_girl", p.bytes(kPicture, size_t(kW * kH)), kW, kH,
                                             readPalette(p.bytes(kPalette, 768)), false);
    }

    void render(Ctx& c, double r) override {
        const double frames = (r - c.part->start - kFadeStart) / kFrame;
        const float white = float(std::clamp(1.0 - frames * kStep, 0.0, 1.0));
        setBlend(Blend::None);
        c.drawTexture(picture_->id, 0, 0, 320, 200);
        if (white <= 0) return;
        setBlend(Blend::Alpha);
        c.rect(0, 0, 320, 200, Vec3(1, 1, 1), white);
        setBlend(Blend::None);
    }

private:
    const Texture* picture_ = nullptr;
};
REGISTER_SCENE(Girl, "p05");
}  // namespace
