// The intro's text (text.h): the glyph table 0xbb3a, the shared printer 0x3a304's strings and layout, and der piipo's
// font drawn from the "font" picture (the original sheet 0x23fa or its redraw) as white over the picture.
#include "robot/text.h"

#include <algorithm>

#include "exe.h"

namespace robot {

namespace {
constexpr uint32_t kGlyphTable = 0xbb3a;   // pairs (character, width), 0 ends it
constexpr int kSheetW = 1760, kCell = 32, kRows = 20, kNoGlyph = 8;

// The glyph's columns only (a cell may hold ink beyond the width, which the printer never draws): the sample is
// clamped half a texel inside them.
const char* kGlyphFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D tex;
uniform int sharp;
uniform int fromBlack;
uniform vec2 ux;      // the glyph's columns in u
uniform vec4 color;   // rgb, opacity
void main() {
    float h = 0.5 / float(textureSize(tex, 0).x);
    vec2 p = vec2(clamp(uv.x, ux.x + h, ux.y - h), uv.y);
    vec4 t = sharp != 0 ? texSharp(tex, p) : texture(tex, p);
    float a = (fromBlack != 0 ? max(t.r, max(t.g, t.b)) : t.a) * color.a;
    o = vec4(color.rgb * a, a);
}
)";
}  // namespace

Font::Font(Ctx& c) : exe_(c.exe) {
    for (uint32_t a = kGlyphTable; exe_->u8(a) != 0 && glyphs_.size() < size_t(kSheetW / kCell); a += 2)
        glyphs_.push_back({exe_->u8(a), int(exe_->u8(a + 1))});
    shader_.build(kImageVS, kGlyphFS, "robot glyph");
}

int Font::cellOf(uint8_t ch) const {
    for (size_t k = 0; k < glyphs_.size(); k++)
        if (glyphs_[k].ch == ch) return int(k);
    return -1;
}

std::string Font::printerString(uint32_t addr) const {
    std::string s;
    for (uint32_t a = addr + 1; exe_->u8(a) != 1 && s.size() < 320; a++) s += char(exe_->u8(a));
    return s;
}

int Font::width(std::string_view s) const {
    int w = 0;
    for (char ch : s) {
        int k = cellOf(uint8_t(ch));
        w += k < 0 ? kNoGlyph : glyphs_[size_t(k)].w;
    }
    return w;
}

void Font::draw(Ctx& c, std::string_view s, float y, float alpha, Vec3 color, float x0) const {
    const Picture& font = c.picture("font");
    if (!font.tex.id || alpha <= 0.0f) return;
    setBlend(Blend::Premul);
    shader_.use();
    font.tex.bind(0);
    shader_.set("tex", 0);
    shader_.set("sharp", font.redraw ? 0 : 1);
    shader_.set("fromBlack", 0);   // the store already turned a redraw's brightness into alpha (alphaFromBlack)
    shader_.set("vgah", c.vgaH);
    shader_.set("color", color.x, color.y, color.z, std::min(alpha, 1.0f));
    float x = x0 < 0 ? float(centredX(s)) : x0;
    for (char ch : s) {
        int k = cellOf(uint8_t(ch));
        if (k < 0) {
            x += kNoGlyph;
            continue;
        }
        int w = glyphs_[size_t(k)].w;
        float u0 = float(k * kCell) / kSheetW, u1 = float(k * kCell + w) / kSheetW;
        shader_.set("rect", x, y, float(w), float(kRows));
        shader_.set("uvr", u0, 0.0f, u1, 1.0f);
        shader_.set("ux", u0, u1);
        drawQuad();
        x += float(w);
    }
    setBlend(Blend::None);
}

}  // namespace robot
