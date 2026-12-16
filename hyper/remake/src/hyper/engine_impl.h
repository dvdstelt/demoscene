// Internals shared by the engine's files (engine.h is the parts' interface): the finaliser of the keyframe tracks,
// the renderer's texture cache and the GPU copy of a mesh.
#pragma once
#include <map>
#include <string>

#include "hyper/engine.h"

namespace hyper::eng {

// engine_keys.cpp: 0x41b0c8 (tangents, absolute quaternions, control quaternions).
void finishTracks(Tracks& t);

// A texture as the engine keeps it (0x42cee4: cached by name; 0x42d208 for bump maps).
struct Texture3d {
    std::string file;            // the archive's name
    int w = 0, h = 0;            // the original's size (the coordinate scale is w - 0.2, h - 0.2)
    bool trueColour = false;     // 32-bit texels (format 7) or 8-bit with a palette (format 2)
    Texture colour;              // the original's colours, mipmapped, repeating; alpha: index != 0
    const Texture* upscale = nullptr;   // the 4x upscale (art/tex_<name>), or nullptr (--original-art, none)
    Texture index;               // the indices as R8 (sprites: glow.png, particle.png, lens.png as a mask)
    Texture gradient;            // bump maps: (du, dv) per texel, RG32F, repeating
    GLuint colourId() const { return upscale ? upscale->id : colour.id; }
};

// engine_gl.cpp: the texture of an archive file (the .png fallback of 0x409ecc applied), loaded once.
const Texture3d* loadTexture(Ctx& c, const std::string& name);
const Texture3d* loadBumpMap(Ctx& c, const std::string& name);

// The archive name the file open 0x409ecc finds: the name as it is, else (5 or more characters) the last three
// replaced by "png". Empty if neither exists.
std::string archiveName(Ctx& c, const std::string& name);

}  // namespace hyper::eng
