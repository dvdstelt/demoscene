// The pictures and textures from Hyper.dat, and their redraws and upscales.
//
// Hyper.dat's pictures are PNG (8-bit palette or 24-bit RGB) and one BMP (lens.png); image.h decodes them as the
// original's loader 0x416114 does, keeping a palette picture's indices (the writer draws the lyric cards, names and
// titles by index as grey levels; hyper/re/notes-writer.md). Where a picture drawn as it is has a faithful
// high-resolution redraw (hyper/remake/art/<name>.png, the default; AGENTS.md "Redrawn pictures"), the scenes draw
// the redraw instead. `name` is the file's base name in lower case without its extension ("lasit" for LASIT.PNG). The
// textures the parts read through the engine or as maps have 4x upscales instead (art/tex_<name>.jpg in colour,
// art/tex_<name>.png as 16-bit levels; tools/upscale_art.py), which keep every texel where it is. --original-art
// turns the redraws and the upscales off.
#pragma once
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "image.h"
#include "render.h"

class HyperExe;

class PictureStore {
public:
    void init(const HyperExe* exe, std::string artDir, bool useArt);
    bool useArt() const { return useArt_; }
    const std::string& artDir() const { return artDir_; }

    // The art name of a file: "LASIT.PNG" -> "lasit".
    static std::string artName(const std::string& file);
    // art/<name>.png when art is on and the file exists, else "".
    std::string redrawPath(const std::string& name) const;

    // The original picture as the original decodes it (cached; throws std::out_of_range if Hyper.dat has no such
    // file, std::runtime_error if it does not decode).
    const Picture& picture(const std::string& file);
    // ... its colours as an RGBA8 texture (alpha 255), linear, repeating or clamped, no mipmaps (cached).
    const Texture& texture(const std::string& file, bool repeat = false);
    // ... a palette picture's indices as an R8 texture (index / 255), linear, clamped (cached). The writer's grey
    // modes use the index as the brightness.
    const Texture& indexTexture(const std::string& file);
    // The redraw as an RGBA8 texture, linear and mipmapped (cached; nullptr when art is off or there is none). The
    // art folder's PNGs are decoded on worker threads from init() on, so the first call only uploads.
    const Texture* redraw(const std::string& file);

    // An upscale (art/tex_<name>.jpg or .png): colour as RGBA8, or levels in the file's own units (0..255). Decoded
    // on worker threads from init() on; nullptr when art is off or there is none.
    struct Upscale {
        int w = 0, h = 0;
        std::vector<uint8_t> rgba;   // colour: w * h * 4
        std::vector<float> level;    // levels: w * h
        bool isLevel() const { return !level.empty(); }
    };
    const Upscale* upscale(const std::string& file);
    // ... uploaded (cached): colour as RGBA8, levels as R32F; linear and mipmapped, repeating or clamped.
    const Texture* upscaleTex(const std::string& file, bool repeat);
    void release();

private:
    const HyperExe* exe_ = nullptr;
    std::string artDir_;
    bool useArt_ = true;
    std::map<std::string, std::unique_ptr<Picture>> pictures_;
    std::map<std::string, std::unique_ptr<Texture>> textures_, indexTextures_, redraws_, upscaleTex_;
    std::map<std::string, std::shared_future<Image>> decoding_;   // art name -> the PNG being decoded
    std::map<std::string, std::shared_future<Upscale>> upscales_;  // upscale name -> its file being decoded
};
