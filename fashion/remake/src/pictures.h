// The original's pictures as colours, and their redraws and upscales.
//
// The pictures, textures and maps are 8-bit indices and 6-bit palettes at fixed addresses in the parts' images
// (fashion/re/pictures.py lists them all). Where a picture that is drawn as it is has a faithful high-resolution redraw
// (fashion/remake/art/<name>.png; AGENTS.md "Redrawn pictures"), the scenes draw the redraw instead. The textures and maps
// that the parts read through the engine have 4x upscales instead (art/tex_<name>.jpg in colour, art/tex_<name>.png as
// 16-bit levels; tools/upscale_art.py), which keep every texel where it is. --original-art turns both off.
// The two pictures with nude figures always have the original's pixels; --censor shows them as a coarse mosaic, for a video
// that is to be published.
#pragma once
#include <array>
#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "render.h"

using Palette = std::array<Vec3, 256>;                                   // display colours, 0..1
Palette readPalette(std::span<const uint8_t> dac, int first = 0);        // 6-bit triples; the first goes to entry `first`
Image coloursOf(std::span<const uint8_t> pixels, int w, int h, const Palette& palette);   // RGBA8, opaque

class PictureStore {
public:
    void init(std::string artDir, bool useArt, bool censor);
    bool useArt() const { return useArt_; }

    // A texture in its colours: the upscale art/tex_<name>.jpg, or the original's pixels through the palette; linear,
    // mipmapped, repeating or clamped. Both cover the same texels, so a shader reads them at the same place (texel / size
    // of the original).
    const Texture& colours(const std::string& name, std::span<const uint8_t> pixels, int w, int h, const Palette& palette,
                           bool repeat);
    // ... always the original's pixels.
    const Texture& original(const std::string& name, std::span<const uint8_t> pixels, int w, int h, const Palette& palette,
                            bool repeat);
    // A picture with nude figures, or a part of one: the original's pixels, or with --censor their mosaic, all over, in cells
    // of `cell` x `cell` pixels. (x0, y0) is where in the grid of cells the first pixel is, so that parts of one picture agree.
    const Texture& nude(const std::string& name, std::span<const uint8_t> pixels, int w, int h, const Palette& palette, int cell,
                        int x0, int y0);
    // The redraw art/<name>.png as an RGBA8 texture, linear and mipmapped (nullptr when art is off or there is none).
    const Texture* redraw(const std::string& name);

    // An upscale: colour as RGBA8, or levels in the original's units (0..255). nullptr when art is off or there is none.
    struct Upscale {
        int w = 0, h = 0;
        std::vector<uint8_t> rgba;   // colour: w * h * 4
        std::vector<float> level;    // levels: w * h
        bool isLevel() const { return !level.empty(); }
    };
    const Upscale* upscale(const std::string& name);
    // ... uploaded: colour as RGBA8, levels as R32F; linear and mipmapped, repeating or clamped.
    const Texture* upscaleTex(const std::string& name, bool repeat);
    void release();

private:
    std::string artDir_;
    bool useArt_ = true, censor_ = false;
    std::map<std::string, std::unique_ptr<Texture>> originals_, redraws_, upscaleTex_;
    std::map<std::string, std::shared_future<Image>> decoding_;    // the PNGs being decoded, from init() on
    std::map<std::string, std::shared_future<Upscale>> upscales_;
};
