// The intro's text (robot/re/notes-texts.md section 5, notes-tunnels.md 0.4, notes-particles.md 4.6): der piipo's
// font (0x23fa: 55 glyph cells of 32 x 20 pixels, coverage levels 0..3; the glyph table 0xbb3a gives each cell's
// character and width) laid out by the shared printer 0x3a304.
//
// The printer prints the string that starts one byte after its pointer [0xae8] and ends at the byte 1. It lays the
// glyphs out from x0 = (320 - width) >> 1 when centring ([0xaf0] = 1), where width sums the glyph widths and counts 8
// for a character without a glyph (the space); a glyph covers columns 32 k .. 32 k + w - 1 of its cell and the 20 rows
// of the line. Every part shows the text the same way: a pixel of level l (1..3) shows its colour moved towards white
// by (21 l T / 256) / 64, T the part's text fade (0..256): white over the picture with opacity (l / 3) (63 / 64)
// (T / 256). The font is a picture ("font", pictures.h: the 1760 x 20 sheet, white with alpha = level / 3, or its
// redraw).
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "demo.h"

namespace robot {

class Font {
public:
    explicit Font(Ctx& c);

    // The string the printer prints with its pointer [0xae8] = addr: from addr + 1 up to the byte 1.
    std::string printerString(uint32_t addr) const;
    // The printer's width of a string in pixels (glyph widths, 8 for a character without a glyph).
    int width(std::string_view s) const;
    // The left edge of a centred line: (320 - width) >> 1.
    int centredX(std::string_view s) const { return (320 - width(s)) >> 1; }

    // Draws s laid out as the printer does, from x0 (VGA coordinates; centred when x0 < 0), the line's 20 rows from
    // row y, into ctx.out as `color` with opacity coverage x alpha (premultiplied blending). For the original's look:
    // alpha = (63 / 64) (T / 256) and color = white times whatever the part multiplies the whole palette by after
    // the text's blend (part 1's fade F / 1024).
    void draw(Ctx& c, std::string_view s, float y, float alpha, Vec3 color = Vec3(1, 1, 1), float x0 = -1) const;

private:
    struct Glyph {
        uint8_t ch;
        int w;
    };
    const RobotExe* exe_;
    std::vector<Glyph> glyphs_;   // cell k = glyphs_[k]
    Shader shader_;
    int cellOf(uint8_t ch) const;  // the first cell of the character, -1 if none
};

}  // namespace robot
