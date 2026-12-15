// The pictures and textures from CONTRAST.BIN, and their redraws.
//
// The original draws every picture as palette indices, and the palette the DAC holds decides the colours (fades
// included), so the scenes draw the original's pictures as indices through a palette texture (contrast/images.h). Where
// a hand-drawn picture has a faithful high-resolution redraw (contrast/remake/art/<name>.png, the default; AGENTS.md
// "Redrawn pictures"), the scene draws the redraw instead and applies what the palette does to the picture's colours
// (each scene's notes say how). `name` is the file's base name without its extension ("oxygene" for
// oxygene.gif). --original-art turns the redraws off.
#pragma once
#include <future>
#include <map>
#include <memory>
#include <string>

#include "render.h"
#include "contrast/images.h"

class ContrastExe;

class PictureStore {
public:
    void init(const ContrastExe* exe, std::string artDir, bool useArt);
    bool useArt() const { return useArt_; }
    const std::string& artDir() const { return artDir_; }

    // The art name of a file: "oxygene.gif" -> "oxygene".
    static std::string artName(const std::string& file);
    // art/<name>.png when art is on and the file exists, else "".
    std::string redrawPath(const std::string& name) const;

    // The original picture's indices and own palette, decoded once (cached; throws std::out_of_range if
    // CONTRAST.BIN has no such file).
    const contrast::Indexed& indexed(const std::string& file);
    // ... uploaded as GL_R8UI (cached; needs the GL context).
    const Texture& indices(const std::string& file);
    // The redraw as an RGBA8 texture, linear and mipmapped (cached; nullptr when art is off or there is none). The
    // art folder's PNGs are decoded on worker threads from init() on, so the first call only uploads.
    const Texture* redraw(const std::string& file);
    void release();

private:
    const ContrastExe* exe_ = nullptr;
    std::string artDir_;
    bool useArt_ = true;
    std::map<std::string, std::unique_ptr<contrast::Indexed>> indexed_;
    std::map<std::string, std::unique_ptr<Texture>> indices_, redraws_;
    std::map<std::string, std::shared_future<Image>> decoding_;   // art name -> the PNG being decoded
};
