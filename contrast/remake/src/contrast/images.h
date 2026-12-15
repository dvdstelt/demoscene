// The demo's pictures and palettes as the original reads them, and their upload as indexed textures.
//   - `.gif` (loader 0x11340, notes-core.md): GIF87a, one image the size of the screen, a 256-entry global colour
//     table of 8-bit components, LZW with an 8-bit initial code size, not interlaced. The program writes the colour
//     table to the DAC shifted right by 2 (0x10ee0).
//   - `.bin` palettes (textdeb*.bin, bump3..5.bin): 768 bytes of 8-bit components, written >> 2 the same way.
// The GPU side follows the other remakes: indices as GL_R8UI (texelFetch, no filtering), palettes as 256 x 1
// RGBA32F of display-space colours (6-bit v -> v / 63); the shaders look each index up and filter the colours, never
// the indices (kIndexedGLSL).
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "render.h"

class ContrastExe;

namespace contrast {

using Palette = std::array<Vec3, 256>;   // display-space colours, 6-bit v -> v / 63
using Pal8 = std::array<uint8_t, 768>;   // a palette as the files hold it: 8-bit components

struct Indexed {
    int w = 0, h = 0;
    std::vector<uint8_t> px;     // w * h indices, row 0 first
    Pal8 pal{};                  // the file's own colour table, 8-bit components
    uint8_t at(int x, int y) const { return px[size_t(y) * size_t(w) + size_t(x)]; }
};

// Decodes a GIF's first image. Throws std::runtime_error on a malformed file.
Indexed decodeGif(std::span<const uint8_t> file);
// A picture by CONTRAST.BIN name. Throws std::out_of_range if there is no such file.
Indexed loadPicture(const ContrastExe& exe, const std::string& name);
// A 768-byte palette file (8-bit components).
Pal8 loadPal(const ContrastExe& exe, const std::string& name);
// What the DAC shows for 8-bit components: (v >> 2) / 63.
Palette toColours(const Pal8& p8);
inline float dac(uint8_t v8) { return float(v8 >> 2) / 63.0f; }

Texture uploadIndices(std::span<const uint8_t> px, int w, int h);
Texture uploadIndices(const Indexed& p);
// 256 x 1 RGBA32F; updatePalette() rewrites it in place.
Texture uploadPalette(const Palette& pal);
void updatePalette(Texture& t, const Palette& pal);

// GLSL helpers: vec3 palColor(sampler2D pal, uint index); uint idxAt(usampler2D tex, ivec2 texel) (wrapping);
// uint idxClamp(usampler2D tex, ivec2 texel) (clamped to the edges).
extern const char* kIndexedGLSL;

}  // namespace contrast
