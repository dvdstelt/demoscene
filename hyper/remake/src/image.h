// Decodes Hyper.dat's pictures: PNG (palette or true colour) and the one BMP (lens.png), keeping a palette picture's
// indices, since some parts read pictures by index ("layermask must be indexed map of 256-colors";
// hyper/re/notes-core.md has the original's own decoder). The inflate is stb_image's zlib; the PNG chunks, filters and
// the BMP are read here.
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

struct Picture {
    int w = 0, h = 0;
    bool indexed = false;               // a palette picture: idx and palette are set
    std::vector<uint8_t> idx;           // w * h indices, top row first
    std::vector<uint32_t> palette;      // 0xAARRGGBB per index (alpha from tRNS, else 255); 256 entries
    std::vector<uint8_t> rgba;          // w * h * 4, top row first: the colours (a palette picture's through palette)
    uint32_t at(int x, int y) const;    // 0xAARRGGBB of pixel (x, y)
};

// PNG (colour types 0, 2, 3, 4, 6 at 8 bits, palette pictures at 1, 2, 4 or 8 bits, no interlace) or an
// uncompressed 8-bit or 24-bit BMP. Throws std::runtime_error with `name` on anything else.
Picture decodePicture(std::span<const uint8_t> data, const std::string& name);
