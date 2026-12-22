// What parts 04 and 06 share (fashion/re/notes-p04-p06.md): both average the pictures they draw as palette indices, which are
// levels on a smooth ramp, and look the colour up at the end.
#pragma once
#include <algorithm>
#include <cmath>
#include <span>
#include <string>
#include <vector>

#include "demo.h"
#include "exe.h"

namespace fashion {

// The timer interrupt counts at 1193182 / 17045 Hz, a little slower than the screen refreshes.
constexpr double kTicksPerRefresh = 1193182.0 / 17045.0 / kRefreshHz;

// The parts' phases and angles: 2048 = a full turn.
inline double sine(double angle) { return std::sin(angle * (2.0 * 3.14159265358979323846 / 2048.0)); }

// An environment map of levels: the upscale, or the original's texels; both are read at texel / size.
inline const Texture& levelMap(Ctx& c, const std::string& name, std::span<const uint8_t> texels, int w, int h, Texture& own) {
    if (const Texture* up = c.pictures->upscaleTex(name, false)) return *up;
    const std::vector<float> level(texels.begin(), texels.end());
    own.createRaw(w, h, GL_R16F, GL_RED, GL_FLOAT, level.data(), true, false, true);
    return own;
}

// The first `count` colours of a palette as one row, read between neighbours by kRampGLSL. The 6-bit steps of the ramp are
// smoothed over a few entries (a Gaussian of 1.5; the ends stay where they are), or they would show as contour lines.
inline void createRamp(Texture& t, const Palette& pal, int count) {
    std::vector<float> row;
    for (int i = 0; i < count; i++) {
        Vec3 sum;
        float weight = 0;
        const int reach = std::min({4, i, count - 1 - i});   // symmetric, so that a straight ramp stays as it is
        for (int k = -reach; k <= reach; k++) {
            const float w = std::exp(-0.5f * float(k * k) / (1.5f * 1.5f));
            sum = sum + pal[size_t(i + k)] * w;
            weight += w;
        }
        sum = sum * (1.0f / weight);
        row.insert(row.end(), {sum.x, sum.y, sum.z, 1.0f});
    }
    t.createRaw(count, 1, GL_RGBA16F, GL_RGBA, GL_FLOAT, row.data(), true);
}
inline const char* const kRampGLSL = R"(
uniform sampler2D ramp;
vec3 colourOf(float level) { return texture(ramp, vec2((level + 0.5) / float(textureSize(ramp, 0).x), 0.5)).rgb; }
)";

}  // namespace fashion
