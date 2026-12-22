// What parts 11 and 12 share (fashion/re/notes-p11-p12.md): both light their object with one environment map whose palette
// indices are light levels, and both look from inside it, where the projection's clamp shows.
#pragma once
#include <algorithm>
#include <span>
#include <string>
#include <vector>

#include "demo.h"
#include "exe.h"
#include "fashion/engine.h"

namespace fashion {

constexpr int kLightW = 256, kLightH = 195;    // the environment maps
constexpr float kNearest = 640;                // project reads its table up to this z: whatever is nearer gets the same scale

// A map of light levels: the upscale, or the original's texels; both read at texel / size.
inline const Texture& lightMap(Ctx& c, const std::string& name, std::span<const uint8_t> texels, Texture& own) {
    if (const Texture* up = c.pictures->upscaleTex(name, false)) return *up;
    const std::vector<float> level(texels.begin(), texels.end());
    own.createRaw(kLightW, kLightH, GL_R32F, GL_RED, GL_FLOAT, level.data(), true, false, true);
    return own;
}

// A palette as a row of 256 colours, read linearly between neighbours: kPaletteGLSL's colourOf.
inline void createPaletteTexture(Texture& t, const Palette& pal) {
    std::vector<float> row;
    for (const Vec3& v : pal) row.insert(row.end(), {v.x, v.y, v.z, 1.0f});
    t.createRaw(256, 1, GL_RGBA16F, GL_RGBA, GL_FLOAT, row.data(), true);
}
inline const char* const kPaletteGLSL = R"(
uniform sampler2D palette;
vec3 colourOf(float level) { return texture(palette, vec2((level + 0.5) / 256.0, 0.5)).rgb; }
)";

// Perspective with the clamp, on top of transform(): the vertices nearer than kNearest are where its last entry puts them,
// and `aspect` is the program's factor for y (7/8 in the shared library).
inline void projectClamped(std::vector<Vertex>& v, float cx, float cy, float aspect) {
    for (Vertex& w : v) {
        const float r = float(kFocal / (kViewer - double(std::min(w.p.z, kNearest))));
        w.x = w.p.x * r + cx;
        w.y = w.p.y * r * aspect + cy;
    }
}

}  // namespace fashion
