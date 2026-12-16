// Shared pieces of the four 2D parts forcemap, holemap, mulju and mefis (hyper/re/notes-fx2d.md section 1): their
// textures and the GLSL that replaces the 8x8 grid mapper 0x417db4 with per-pixel evaluation. Header only, so that each
// part builds on its own (HYPER_PARTS).
//
// The parts read 256 x 256 palette pictures (loader 0x416114) through wrapping 8.24 fixed-point texel coordinates,
// one nearest texel per pixel, and make colours from the palette through the shade tables 0x417bd4 ("half": level / 128)
// and 0x4179e0 ("full": level / 64 for levels 0 .. 63), or straight from the palette (mefis). Here each texture is the
// original's colours (index -> palette) as a repeating, mipmapped texture, read filtered over the output pixel's
// footprint; with the art on, the 4x upscale (art/tex_<name>.jpg, tools/upscale_art.py) is read instead. The shades
// are linear in the texel's colour, so the colour from the original's texels plus the upscale's detail (the upscale
// minus the original's texels, filtered the same way) times the same shade is the upscale times the shade.
//
// The mapper (0x417db4) evaluates an effect's functions at the corners of 8 x 8 pixel blocks and interpolates them
// bilinearly; it steps a block's left and right edges before drawing each line, so pixel row y shows the functions at
// y + 1, and pixel column x at x. fxGrid() gives that point for a position in picture coordinates (the original pixel
// (x, y) covers [x, x + 1] x [y, y + 1]), so the functions are evaluated at every output pixel where the original
// shows them.
#pragma once
#include <string>

#include "demo.h"
#include "exe.h"
#include "pictures.h"

namespace fx2d {

// GLSL for the parts' fragment shaders (after kCommonGLSL).
inline const char* kGLSL = R"(
uniform vec2 fxRes;   // the target's size in pixels

// This fragment's centre in picture coordinates (x 0..320, y 0..200, y down).
vec2 fxPicture() { return vec2(gl_FragCoord.x, fxRes.y - gl_FragCoord.y) * vec2(320.0, 200.0) / fxRes; }

// The point (in the grid functions' pixel units) at which the mapper evaluates the effect for the picture position p.
vec2 fxGrid(vec2 p) { return p + vec2(-0.5, 0.5); }

// A texel-coordinate difference with whole turns of the 256-texel wrap removed (the seams of angles).
vec2 fxWrap(vec2 d) { return d - 256.0 * floor(d / 256.0 + 0.5); }

// The colour of a 256 x 256 texture at texel coordinates t (texel k covers [k, k + 1), wrapping), filtered over the
// footprint given by the texel coordinates' derivatives dx, dy: the original's colours, or with the art on the
// upscale.
vec3 fxTexelGrad(sampler2D orig, sampler2D up, int art, vec2 t, vec2 dx, vec2 dy) {
    vec2 uv = t / 256.0;
    dx /= 256.0;
    dy /= 256.0;
    return art != 0 ? textureGrad(up, uv, dx, dy).rgb : textureGrad(orig, uv, dx, dy).rgb;
}
// ... over the output pixel's footprint (call in uniform control flow).
vec3 fxTexel(sampler2D orig, sampler2D up, int art, vec2 t) {
    return fxTexelGrad(orig, up, art, t, fxWrap(dFdx(t)), fxWrap(dFdy(t)));
}
)";

// One of the parts' pictures: its colours as a repeating, mipmapped texture, and its upscale (nullptr with
// --original-art or when there is none).
struct Map {
    Texture orig;
    const Texture* up = nullptr;
    Vec3 mean;   // the mean colour of its texels

    // `file`: the Hyper.dat name the part loads; `upscaleFile`: the name whose upscale to use (default `file`).
    void load(Ctx& c, const std::string& file, const std::string& upscaleFile = "") {
        const Picture& pic = c.pictures->picture(file);
        Image im;
        im.w = pic.w;
        im.h = pic.h;
        im.rgba = pic.rgba;
        for (size_t i = 3; i < im.rgba.size(); i += 4) im.rgba[i] = 255;
        orig.create(im, true, true);
        double s[3] = {0, 0, 0};
        for (size_t i = 0; i < im.rgba.size(); i += 4)
            for (int k = 0; k < 3; k++) s[k] += im.rgba[i + k];
        double count = double(im.w) * im.h * 255.0;
        mean = Vec3(float(s[0] / count), float(s[1] / count), float(s[2] / count));
        up = c.pictures->upscaleTex(upscaleFile.empty() ? file : upscaleFile, true);
    }

    // Binds the texture to `unit` and its upscale (or the texture again) to unit + 1 and sets the sampler uniforms
    // `name`, `name`Up and the switch `name`Art.
    void bind(const Shader& s, const std::string& name, int unit) const {
        orig.bind(unit);
        if (up) up->bind(unit + 1);
        else orig.bind(unit + 1);
        s.set(name.c_str(), unit);
        s.set((name + "Up").c_str(), unit + 1);
        s.set((name + "Art").c_str(), up ? 1 : 0);
    }
};

// Sets fxRes for the target being drawn.
inline void setTarget(const Ctx& c, const Shader& s) {
    s.set("fxRes", float(c.out ? c.out->w : c.w), float(c.out ? c.out->h : c.h));
}

// n = [0x45db9c] in the frame shown at record r: the part's counter at the pass's frame-routine call (one less than
// full.ticks' counter of the record when the picture is shown in the record after the call; hyper/re/PARTS.md,
// notes-fx2d.md section 4).
inline double frameN(const Ctx& c, double r) { return c.counter(r); }

}  // namespace fx2d
