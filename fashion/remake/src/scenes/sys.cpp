// The picture between parts 10 and 11 (main 0x18390 with esi = 1: 0x1898c loads overlay file 02, 0x1803c sets VESA mode
// 0x101, 0x17fdc and 0x17f0e copy the picture). Main sets all 256 colours to black before it copies, so nothing is seen while
// it loads files 02, 12 and 11: the screen stays as black as part 10 left it. Part 11 has the picture's palette; it fades the
// picture in and out before its own effect, so p11.cpp draws it. fashion/re/notes-p11-p12.md.
#include "demo.h"

namespace {

class BlackPicture : public Scene {
public:
    void render(Ctx&, double) override {}   // ctx.out is cleared to black
};
REGISTER_SCENE(BlackPicture, "sys");

}  // namespace
