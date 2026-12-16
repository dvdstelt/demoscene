// Drawing the writer's layer and the end of frame (writer_draw.h), evaluated at the output's resolution:
//
// - Photographs (0x405f64, fades 0x405fa8 / 0x406070): lerp(frame, picture, alpha * fade), the fade continuous
//   instead of in 8-bit steps of the alpha byte; the redraw where there is one, else the original's pixels filtered.
// - Sprites (0x405bf8 through 0x425738): the picture over the rectangle the renderer's 16.16 stepping covers: texel k
//   of a w-texel row at x0 + 0.5 + (k + 0.5) w / (w - 0.5), so the picture sits about half a pixel right of and below
//   its nominal place, as in the original. Type 2 adds (mode 4) or subtracts (mode 12) the index as a grey level, or
//   adds the palette colour (mode 0), times the 6-bit alpha evaluated continuously (writer.cpp); type 1 is opaque where
//   the original's pixel is not pure black (its colour key), also when the redraw is drawn.
// - The song-lyric pictures have no redraw: they are drawn from their own pixels, sharp at any size: a Catmull-Rom
//   interpolation of the levels, sharpened across strong edges to the output's pixel around the local mid level (the
//   0.5 coverage line of an anti-aliased edge, as a distance field is read), soft where the contrast is low (streaks).
// - The glitch blur (0x4191c4): the average of the brightness along the row over the box of radius k original pixels,
//   clipped to the row as the original's window is, from sums along the rows (exact for any radius).
// - Colour flashes, noise: lerp(colour, frame, f), lerp(frame, noise, level); the noise frames one cell per original
//   pixel (the original's grain).
// - End of frame: the horizontal box blur of radius r as a Gaussian of the same variance (r (r + 1) / 3 original
//   pixels squared), renormalised at the picture's sides as the clipped box is; the white level added and saturated,
//   decaying continuously (level * decay^refreshes); the line jitter by bands of one original line.
// Counts and motion go on between two passes by the refreshes since the pass (count + refreshes, x + vx refreshes / 70).
#include "hyper/writer_draw.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

#include "demo.h"
#include "stb_image.h"   // compiled in image.cpp

namespace hyper::writer {
namespace {

// The song-lyric pictures (notes-writer.md's table): sprite numbers, never redrawn.
constexpr int kCards[] = {14, 15, 19, 20, 21, 22, 23, 24, 25, 26, 27, 42};
bool isCard(int i) { return std::find(std::begin(kCards), std::end(kCards), i) != std::end(kCards); }

// The blur's and the line jitter's copies of the frame: 10 bits per channel (GL_RGB10_A2).
constexpr GLenum kTempFormat = 0x8059;
constexpr int kMaxPairs = 16;

const char* kRectVS = R"(
uniform vec4 rect;   // x0, y0, x1, y1 in picture coordinates
out vec2 P;
void main() {
    vec2 c = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
    P = mix(rect.xy, rect.zw, c);
    gl_Position = vec4(P.x / 160.0 - 1.0, 1.0 - P.y / 100.0, 0.0, 1.0);
}
)";

// A picture over a rectangle: the source read one of five ways, written additively, alpha-blended or colour-keyed.
const char* kPictureFS = R"(
in vec2 P;
out vec4 o;
uniform sampler2D tex;      // the source
uniform sampler2D pre;      // kBox: sums along the rows
uniform sampler2D mask;     // keyed: the original's colour key
uniform vec2 org;           // picture position of the original picture's texel (0, 0) corner
uniform vec2 stepT;         // the original picture's texels per picture unit
uniform vec2 picSize;       // the original picture's size
uniform vec2 preSize;       // kBox: the size of the summed picture
uniform int source;         // 0 redraw, 1 smooth from the levels, 2 original pixels, 3 box along the rows, 4 bicubic
uniform int boxSharp;       // kBox: rows as they are (original pixels) instead of interpolated
uniform float rad;          // kBox: half-width of the box in texels of the summed picture
uniform int outMode;        // 0 additive (brightness or colour times gain), 1 alpha blended (gain = alpha), 2 keyed
uniform int grey;           // additive: the brightness, not the colour
uniform int lum;            // the brightness is the luma of a colour source (else its first channel)
uniform float gain;

vec4 fetchT(ivec2 i) { return texelFetch(tex, clamp(i, ivec2(0), textureSize(tex, 0) - 1), 0); }
vec4 crw(float f) {
    return vec4(f * (-0.5 + f * (1.0 - 0.5 * f)), 1.0 + f * f * (-2.5 + 1.5 * f), f * (0.5 + f * (2.0 - 1.5 * f)),
                f * f * (-0.5 + 0.5 * f));
}
// A scanned picture of cut-out letters at any size from its own pixels (p in texels).
vec4 smoothLevels(vec2 p) {
    vec2 q = p - 0.5;
    vec2 fl = floor(q);
    vec2 f = q - fl;
    ivec2 b = ivec2(fl) - 1;
    vec4 t[16];
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++) t[y * 4 + x] = fetchT(b + ivec2(x, y));
    vec4 wx = crw(f.x), wy = crw(f.y);
    vec4 v = vec4(0.0);
    for (int y = 0; y < 4; y++)
        v += (t[y * 4] * wx.x + t[y * 4 + 1] * wx.y + t[y * 4 + 2] * wx.z + t[y * 4 + 3] * wx.w) * wy[y];
    // the extremes around each of the four nearest texels, interpolated: the local mid level and contrast
    vec4 lo[4], hi[4];
    for (int k = 0; k < 4; k++) {
        int cx = 1 + (k & 1), cy = 1 + (k >> 1);
        vec4 mn = vec4(1.0), mx = vec4(0.0);
        for (int y = -1; y <= 1; y++)
            for (int x = -1; x <= 1; x++) {
                vec4 s = t[(cy + y) * 4 + cx + x];
                mn = min(mn, s);
                mx = max(mx, s);
            }
        lo[k] = mn;
        hi[k] = mx;
    }
    vec4 in0 = min(min(t[5], t[6]), min(t[9], t[10])), in1 = max(max(t[5], t[6]), max(t[9], t[10]));
    v = clamp(v, in0, in1);
    vec4 l = mix(mix(lo[0], lo[1], f.x), mix(lo[2], lo[3], f.x), f.y);
    vec4 h = mix(mix(hi[0], hi[1], f.x), mix(hi[2], hi[3], f.x), f.y);
    vec4 mid = 0.5 * (l + h), range = h - l;
    vec4 s = clamp((v - mid) / max(fwidth(v), vec4(1e-4)) + 0.5, 0.0, 1.0);
    vec4 sharp = l + range * s;
    return mix(v, sharp, smoothstep(vec4(0.18), vec4(0.42), range));
}
// The integral of row `row` of the summed picture from 0 to x (texels).
float rowSum(float x, int row) {
    x = clamp(x, 0.0, preSize.x);
    float i = min(floor(x), preSize.x - 1.0);
    float a = texelFetch(pre, ivec2(int(i), row), 0).r;
    float b = texelFetch(pre, ivec2(int(i) + 1, row), 0).r;
    return mix(a, b, x - i);
}
float rowBox(float x, int row) {
    row = clamp(row, 0, int(preSize.y) - 1);
    float a = clamp(x - rad, 0.0, preSize.x), b = clamp(x + rad, 0.0, preSize.x);
    return b > a ? (rowSum(b, row) - rowSum(a, row)) / (b - a) : 0.0;
}
float boxed(vec2 p) {
    if (boxSharp != 0) return rowBox(p.x, int(floor(p.y)));
    float q = p.y - 0.5, r = floor(q);
    return mix(rowBox(p.x, int(r)), rowBox(p.x, int(r) + 1), q - r);
}
void main() {
    vec2 p = (P - org) * stepT;
    vec2 uv = p / picSize;
    vec4 c;
    if (source == 0) c = texture(tex, uv);
    else if (source == 1) c = smoothLevels(uv * vec2(textureSize(tex, 0)));
    else if (source == 2) c = texSharp(tex, uv);
    else if (source == 3) c = vec4(boxed(uv * preSize));
    else c = texBicubic(tex, uv);
    c = clamp(c, 0.0, 1.0);
    if (outMode == 2) {
        float m;
        if (source == 2) {
            m = texSharp(mask, uv).r;
        } else {
            float mm = texture(mask, uv).r;
            m = clamp((mm - 0.5) / max(fwidth(mm), 1e-4) + 0.5, 0.0, 1.0);
        }
        o = vec4(c.rgb, m);
    } else if (outMode == 1) {
        o = vec4(c.rgb, gain);
    } else {
        vec3 v = grey != 0 ? vec3(lum != 0 ? luma(c.rgb) : c.r) : c.rgb;
        o = vec4(v * gain, 1.0);
    }
}
)";

// Half the width: [1 3 3 1] / 8 along the rows, as two filtered reads.
const char* kHalfFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D src;
void main() {
    vec2 sz = vec2(textureSize(src, 0));
    float x = 2.0 * gl_FragCoord.x, y = gl_FragCoord.y / sz.y;
    o = 0.5 * (texture(src, vec2((x - 0.75) / sz.x, y)) + texture(src, vec2((x + 0.75) / sz.x, y)));
}
)";

// The horizontal Gaussian in one pass: the centre and pairs of neighbouring texels read between them (off[i], wt[i]),
// renormalised at the picture's sides; with `ratio` source pixels per output pixel it also reads a narrower source.
const char* kGaussFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D src;
uniform int pairs;
uniform float off[16], wt[16];
uniform float ratio;
void main() {
    vec2 sz = vec2(textureSize(src, 0));
    float xs = gl_FragCoord.x * ratio, y = gl_FragCoord.y / sz.y;
    vec4 acc = wt[0] * texture(src, vec2(xs / sz.x, y));
    float wsum = wt[0];
    for (int i = 1; i < pairs; i++) {
        float a = xs - off[i], b = xs + off[i];
        if (a > 0.0) { acc += wt[i] * texture(src, vec2(a / sz.x, y)); wsum += wt[i]; }
        if (b < sz.x) { acc += wt[i] * texture(src, vec2(b / sz.x, y)); wsum += wt[i]; }
    }
    o = acc / wsum;
}
)";

// The line jitter: band y of the picture (one original line) shows band lines[y].
const char* kLinesFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D src;
uniform float lines[200];
void main() {
    vec2 sz = vec2(textureSize(src, 0));
    float y = (sz.y - gl_FragCoord.y) / sz.y * 200.0;
    float band = min(floor(y), 199.0);
    float sy = lines[int(band)] + (y - band);
    o = texture(src, vec2(gl_FragCoord.x / sz.x, 1.0 - sy / 200.0));
}
)";

}  // namespace

void Drawer::init(Ctx& c, const Model& m) {
    art_ = c.art();
    bool ok = full_.build(kRectVS, kPictureFS, "writer picture") && gauss_.build(kFullscreenVS, kGaussFS, "writer blur") &&
              half_.build(kFullscreenVS, kHalfFS, "writer half") &&
              lines_.build(kFullscreenVS, kLinesFS, "writer lines");
    if (!ok) SDL_Log("writer: shader build failed");
    pics_.clear();
    pics_.resize(m.sprites().size());
    for (int i = 0; i < int(m.sprites().size()); i++) loadPicture(c, m, i);
}

void Drawer::loadPicture(Ctx& c, const Model& m, int i) {
    const Sprite& e = m.sprites()[size_t(i)];
    Pic& p = pics_[size_t(i)];
    const Picture& pic = c.pictures->picture(e.file);
    p.card = isCard(i);
    p.redraw = art_ && !p.card ? c.pictures->redraw(e.file) : nullptr;
    p.colour = &c.pictures->texture(e.file);
    if (pic.indexed) p.index = &c.pictures->indexTexture(e.file);
    if (e.type == kTypeOpaque) {
        std::vector<uint8_t> key(size_t(pic.w) * size_t(pic.h));
        for (size_t k = 0; k < key.size(); k++)
            key[k] = (pic.rgba[4 * k] | pic.rgba[4 * k + 1] | pic.rgba[4 * k + 2]) ? 255 : 0;
        p.mask.createRaw(pic.w, pic.h, GL_R8, GL_RED, GL_UNSIGNED_BYTE, key.data(), true, false, false);
    }
    if (e.jitter) {
        // the glitch blur's source: the brightness the sprite draws (the redraw's luma, or the index levels)
        std::vector<float> level;
        int w = pic.w, h = pic.h;
        std::string path = p.redraw ? c.pictures->redrawPath(PictureStore::artName(e.file)) : "";
        int rw = 0, rh = 0, n = 0;
        uint8_t* d = path.empty() ? nullptr : stbi_load(path.c_str(), &rw, &rh, &n, 4);
        if (d) {
            w = rw;
            h = rh;
            level.resize(size_t(w) * size_t(h));
            for (size_t k = 0; k < level.size(); k++)
                level[k] = (0.299f * d[4 * k] + 0.587f * d[4 * k + 1] + 0.114f * d[4 * k + 2]) / 255.0f;
            stbi_image_free(d);
        } else {
            level.resize(size_t(w) * size_t(h));
            for (size_t k = 0; k < level.size(); k++) level[k] = pic.indexed ? pic.idx[k] / 255.0f : 0.0f;
        }
        buildPrefix(p, level, w, h);
    }
}

void Drawer::buildPrefix(Pic& p, const std::vector<float>& level, int w, int h) {
    std::vector<float> sums(size_t(w + 1) * size_t(h));
    for (int y = 0; y < h; y++) {
        double s = 0;
        float* row = &sums[size_t(y) * size_t(w + 1)];
        row[0] = 0;
        for (int x = 0; x < w; x++) {
            s += level[size_t(y) * size_t(w) + size_t(x)];
            row[x + 1] = float(s);
        }
    }
    p.prefix.createRaw(w + 1, h, GL_R32F, GL_RED, GL_FLOAT, sums.data(), false, false, false);
    p.prefixW = w;
    p.prefixH = h;
}

void Drawer::bindSource(const Shader& s, const Pic& p, int source, const Texture* tex) const {
    s.set("source", source);
    if (tex) tex->bind(0);
    s.set("tex", 0);
    if (source == kBox) {
        p.prefix.bind(1);
        s.set("pre", 1);
        s.set("preSize", float(p.prefixW), float(p.prefixH));
        s.set("boxSharp", art_ ? 0 : 1);
    }
}

void Drawer::drawFull(Ctx& c, const Model& m, const Item& it, float frac) {
    (void)c;
    const Pic& p = pics_[size_t(it.sprite)];
    float a = it.alpha;
    float n = float(it.count) + frac;
    float d = it.duration > 0 ? it.duration : 1.0f;
    if (it.draw == Draw::FadeIn) a *= std::min(1.0f, n / d);
    else if (it.draw == Draw::FadeOut) a *= std::max(0.0f, 1.0f - n / d);
    if (a <= 0) return;
    int source;
    const Texture* tex = p.colour;
    if (p.redraw) { source = kRedraw; tex = p.redraw; }
    else if (!art_) source = kSharp;
    else source = p.card ? kSmooth : kBicubic;
    const Sprite& e = m.sprites()[size_t(it.sprite)];
    full_.use();
    bindSource(full_, p, source, tex);
    full_.set("rect", 0.0f, 0.0f, 320.0f, 200.0f);
    full_.set("org", 0.0f, 0.0f);
    full_.set("stepT", float(e.w) / 320.0f, float(e.h) / 200.0f);
    full_.set("picSize", float(e.w), float(e.h));
    full_.set("outMode", 1);
    full_.set("gain", std::min(a, 1.0f));
    setBlend(Blend::Alpha);
    drawQuad();
}

void Drawer::drawSprite(Ctx& c, const Model& m, const Item& it, float frac, bool moving) {
    (void)c;
    const Sprite& e = m.sprites()[size_t(it.sprite)];
    const Pic& p = pics_[size_t(it.sprite)];
    if (e.type != kTypeOpaque && it.gain <= 0) return;
    float cx = it.x + (moving ? it.vxRefresh * frac : 0.0f);
    float cy = it.y + (moving ? it.vyRefresh * frac : 0.0f);
    float w = float(e.w), h = float(e.h);
    float x0 = cx - w * 0.5f, y0 = cy - h * 0.5f;
    // texel k of the row at x0 + 0.5 + (k + 0.5) w / (w - 0.5) (0x425738's left-edge sampling with the step
    // (w - 0.5) / w); the rectangle from x0 (the first column repeats texel 0) to x0 + w + 0.5
    full_.use();
    full_.set("rect", x0, y0, x0 + w + 0.5f, y0 + h + 0.5f);
    full_.set("org", x0 + 0.5f, y0 + 0.5f);
    full_.set("stepT", (w - 0.5f) / w, (h - 0.5f) / h);
    full_.set("picSize", w, h);
    bool greyMode = (e.mode & kModeIndex) != 0;
    int source;
    const Texture* tex = greyMode && p.index ? p.index : p.colour;
    if (it.blur > 0 && p.prefixW > 0) {
        source = kBox;
        full_.set("rad", (float(it.blur) + 0.5f) * float(p.prefixW) / w);
    } else if (p.redraw) {
        source = kRedraw;
        tex = p.redraw;
    } else if (!art_) {
        source = kSharp;
    } else {
        source = p.card ? kSmooth : kBicubic;
    }
    bindSource(full_, p, source, tex);
    if (e.type == kTypeOpaque) {
        p.mask.bind(2);
        full_.set("mask", 2);
        full_.set("outMode", 2);
        setBlend(Blend::Alpha);
    } else {
        full_.set("outMode", 0);
        full_.set("grey", greyMode ? 1 : 0);
        full_.set("lum", source == kRedraw ? 1 : 0);
        full_.set("gain", it.gain);
        setBlend((e.mode & kModeSubtract) && greyMode ? Blend::Subtract : Blend::Add);
    }
    drawQuad();
}

void Drawer::render(Ctx& c, const Model& m, int pass, double refreshes) {
    const Frame* f = m.frame(pass);
    if (!f) return;
    const float frac = float(refreshes);
    const float wfrac = f->writer ? frac : 0.0f;
    gl::Disable(GL_DEPTH_TEST);
    gl::Disable(GL_CULL_FACE);
    gl::Disable(GL_SCISSOR_TEST);
    c.out->bind();

    // the tasks, from tail to head
    for (uint32_t k = 0; k < f->count; k++) {
        const Item& it = m.items()[f->first + k];
        if (it.draw == Draw::Sprite) drawSprite(c, m, it, wfrac, f->writer);
        else drawFull(c, m, it, wfrac);
    }
    // the colour flash: lerp(colour, frame, f) from the colour (7), lerp(frame, colour, f) towards it (6)
    if (f->flashMode == 6 || f->flashMode == 7) {
        float t = f->flashDuration > 0 ? std::min(1.0f, (float(f->flashCount) + wfrac) / float(f->flashDuration)) : 1.0f;
        float a = f->flashMode == 7 ? 1.0f - t : t;
        Vec3 col(float(f->flashColour >> 16 & 255) / 255.0f, float(f->flashColour >> 8 & 255) / 255.0f,
                 float(f->flashColour & 255) / 255.0f);
        if (a > 0) {
            setBlend(Blend::Alpha);
            c.rect(0, 0, 320, 200, col, a);
        }
    }
    // the noise frame, one cell per original pixel
    if (f->noise >= 0) {
        const Pic& p = pics_[size_t(kNoiseFirst + f->noise)];
        full_.use();
        bindSource(full_, p, kSharp, p.colour);
        full_.set("rect", 0.0f, 0.0f, 320.0f, 200.0f);
        full_.set("org", 0.0f, 0.0f);
        full_.set("stepT", 1.0f, 1.0f);
        full_.set("picSize", 320.0f, 200.0f);
        full_.set("outMode", 1);
        full_.set("gain", std::min(1.0f, f->noiseLevel));
        setBlend(Blend::Alpha);
        drawQuad();
    }

    // the end of frame: blur, white level, line jitter
    if (f->blurRadius > 0) blur(c, f->blurRadius);
    float level = f->flashLevel;
    if (level > 0 && f->flashDecay > 0) level *= std::pow(f->flashDecay, frac);
    if (level > 0) {
        setBlend(Blend::Add);
        float v = std::min(level, 255.0f) / 255.0f;
        c.rect(0, 0, 320, 200, Vec3(v, v, v), 1.0f);
    }
    if (f->wobble > 0 && f->lines >= 0) wobble(c, m, *f);
    setBlend(Blend::None);
}

void Drawer::copyFrame(Ctx& c, Target& t) {
    gl::BindFramebuffer(GL_READ_FRAMEBUFFER, c.out->fbo);
    gl::BindFramebuffer(GL_DRAW_FRAMEBUFFER, t.fbo);
    gl::BlitFramebuffer(0, 0, c.out->w, c.out->h, 0, 0, t.w, t.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    c.out->bind();
}

void Drawer::blur(Ctx& c, int radius) {
    // the box of 2r + 1 original pixels as a Gaussian of the same variance (output pixels squared); from 4 output
    // pixels on, on a copy of the frame halved in width L times ([1 3 3 1] / 8 each, variance 0.75 of that copy's
    // pixels squared) that keeps at least 2 of its pixels to blur, read back to the full width with linear filtering
    // (variance 1 / 6)
    const int W = c.out->w, H = c.out->h;
    const double sigma = std::sqrt(radius * (radius + 1.0) / 3.0) * W / 320.0;
    if (sigma < 0.3) return;
    setBlend(Blend::None);
    int levels = 0;
    while (levels < 12 && (sigma / double(2 << levels) >= 2.0 || sigma / double(1 << levels) > 10.0)) levels++;
    std::vector<TargetPool::Lease> half;
    half.reserve(size_t(levels));
    TargetPool::Lease copy;
    const Target* src = c.out;
    double var = 0;
    if (levels == 0) {
        copy = c.tempSized(c.out->w, c.out->h, false, kTempFormat);
        copyFrame(c, *copy);
        src = copy.t;
    }
    half_.use();
    half_.set("src", 0);
    for (int k = 0; k < levels; k++) {
        half.push_back(c.tempSized((src->w + 1) / 2, H, false, kTempFormat));
        half.back()->bind();
        src->bindTex(0);
        drawFullscreen();
        var += 0.75 * double(W) / src->w * double(W) / src->w;
        src = half.back().t;
    }
    const double unit = double(W) / src->w;   // output pixels per pixel of the halved copy
    const double s = std::sqrt(std::max(0.25, (sigma * sigma - var) / (unit * unit) - (levels > 0 ? 1.0 / 6.0 : 0.0)));
    // the taps 0, 1 .. K of exp(-k^2 / 2 s^2), 1 and 2, 3 and 4 .. read in pairs
    float off[kMaxPairs] = {}, wt[kMaxPairs] = {};
    const int K = std::min(2 * kMaxPairs - 2, int(std::ceil(3.0 * s)));
    auto g = [&](int k) { return k <= K ? std::exp(-0.5 * k * k / (s * s)) : 0.0; };
    wt[0] = 1.0f;
    int pairs = 1;
    for (int k = 1; k <= K; k += 2, pairs++) {
        double w = g(k) + g(k + 1);
        wt[pairs] = float(w);
        off[pairs] = float((k * g(k) + (k + 1) * g(k + 1)) / w);
    }
    TargetPool::Lease blurred;
    const Target* dst = c.out;
    if (levels > 0) {
        blurred = c.tempSized(src->w, H, false, kTempFormat);
        dst = blurred.t;
    }
    gauss_.use();
    gauss_.set("src", 0);
    dst->bind();
    src->bindTex(0);
    gl::Uniform1fv(gauss_.loc("off"), kMaxPairs, off);
    gl::Uniform1fv(gauss_.loc("wt"), kMaxPairs, wt);
    gauss_.set("pairs", pairs);
    gauss_.set("ratio", 1.0f);
    drawFullscreen();
    if (levels > 0) {
        c.out->bind();
        dst->bindTex(0);
        gauss_.set("pairs", 1);
        gauss_.set("ratio", float(dst->w) / float(c.out->w));
        drawFullscreen();
    }
    c.out->bind();
}

void Drawer::wobble(Ctx& c, const Model& m, const Frame& f) {
    // copy the frame, then draw it back by bands
    TargetPool::Lease t = c.tempSized(c.out->w, c.out->h, false, kTempFormat);
    copyFrame(c, *t);
    float lines[200];
    for (int y = 0; y < 200; y++) lines[y] = float(m.lines()[size_t(f.lines + y)]);
    setBlend(Blend::None);
    lines_.use();
    t->bindTex(0);
    lines_.set("src", 0);
    gl::Uniform1fv(lines_.loc("lines"), 200, lines);
    drawFullscreen();
}

}  // namespace hyper::writer
