// GIF and palette decoding and indexed uploads (images.h).
#include "contrast/images.h"

#include <algorithm>
#include <stdexcept>

#include "exe.h"

namespace contrast {

namespace {
// Variable-width LZW of a GIF image's data sub-blocks into out (stops when out is full or at the end code).
void lzw(std::span<const uint8_t> f, size_t p, int minSize, std::vector<uint8_t>& out) {
    // gather the sub-blocks
    std::vector<uint8_t> data;
    while (p < f.size() && f[p]) {
        size_t n = f[p++];
        if (p + n > f.size()) throw std::runtime_error("GIF data past the end of the file");
        data.insert(data.end(), f.begin() + std::ptrdiff_t(p), f.begin() + std::ptrdiff_t(p + n));
        p += n;
    }
    const int clear = 1 << minSize, eoi = clear + 1;
    std::vector<uint16_t> prefix(4096);
    std::vector<uint8_t> suffix(4096), first(4096), stack;
    stack.reserve(4096);
    for (int i = 0; i < clear; ++i) { prefix[size_t(i)] = 0xffff; suffix[size_t(i)] = uint8_t(i); first[size_t(i)] = uint8_t(i); }
    int size = minSize + 1, next = eoi + 1, prev = -1;
    size_t bit = 0, o = 0;
    const size_t bits = data.size() * 8;
    while (o < out.size() && bit + size_t(size) <= bits) {
        int code = 0;
        for (int k = 0; k < size; ++k, ++bit) code |= ((data[bit >> 3] >> (bit & 7)) & 1) << k;
        if (code == clear) { size = minSize + 1; next = eoi + 1; prev = -1; continue; }
        if (code == eoi) break;
        int c = code;
        if (prev < 0) {
            if (code >= clear) throw std::runtime_error("GIF: bad first code");
            out[o++] = uint8_t(code);
            prev = code;
            continue;
        }
        uint8_t firstByte;
        if (code < next) {
            firstByte = first[size_t(code)];
        } else if (code == next) {
            firstByte = first[size_t(prev)];
            stack.push_back(firstByte);
            c = prev;
        } else {
            throw std::runtime_error("GIF: bad code");
        }
        while (c >= clear) { stack.push_back(suffix[size_t(c)]); c = prefix[size_t(c)]; }
        stack.push_back(uint8_t(c));
        while (!stack.empty() && o < out.size()) { out[o++] = stack.back(); stack.pop_back(); }
        stack.clear();
        if (next < 4096) {
            prefix[size_t(next)] = uint16_t(prev);
            suffix[size_t(next)] = firstByte;
            first[size_t(next)] = first[size_t(prev)];
            ++next;
            if (next == (1 << size) && size < 12) ++size;
        }
        prev = code;
    }
}
}  // namespace

Indexed decodeGif(std::span<const uint8_t> f) {
    if (f.size() < 13 || f[0] != 'G' || f[1] != 'I' || f[2] != 'F') throw std::runtime_error("not a GIF");
    Indexed p;
    p.w = f[6] | f[7] << 8;
    p.h = f[8] | f[9] << 8;
    size_t at = 13;
    if (f[10] & 0x80) {
        const size_t n = size_t(3) << ((f[10] & 7) + 1);
        if (at + n > f.size()) throw std::runtime_error("GIF colour table past the end");
        std::copy_n(f.begin() + std::ptrdiff_t(at), std::min<size_t>(n, 768), p.pal.begin());
        at += n;
    }
    while (at < f.size() && f[at] == 0x21) {   // extensions
        at += 2;
        while (at < f.size() && f[at]) at += size_t(f[at]) + 1;
        ++at;
    }
    if (at + 10 > f.size() || f[at] != 0x2c) throw std::runtime_error("GIF without an image");
    const int x0 = f[at + 1] | f[at + 2] << 8, y0 = f[at + 3] | f[at + 4] << 8;
    const int iw = f[at + 5] | f[at + 6] << 8, ih = f[at + 7] | f[at + 8] << 8;
    const uint8_t flags = f[at + 9];
    at += 10;
    if (flags & 0x80) at += size_t(3) << ((flags & 7) + 1);
    if (flags & 0x40) throw std::runtime_error("interlaced GIF");
    if (at >= f.size()) throw std::runtime_error("GIF too short");
    const int minSize = f[at++];
    if (minSize < 2 || minSize > 8) throw std::runtime_error("GIF: bad code size");
    std::vector<uint8_t> img(size_t(iw) * size_t(ih), 0);
    lzw(f, at, minSize, img);
    p.px.assign(size_t(p.w) * size_t(p.h), 0);
    for (int y = 0; y < ih; ++y)
        for (int x = 0; x < iw; ++x)
            if (x0 + x < p.w && y0 + y < p.h) p.px[size_t(y0 + y) * size_t(p.w) + size_t(x0 + x)] = img[size_t(y) * size_t(iw) + size_t(x)];
    return p;
}

Indexed loadPicture(const ContrastExe& exe, const std::string& name) { return decodeGif(exe.file(name)); }

Pal8 loadPal(const ContrastExe& exe, const std::string& name) {
    std::span<const uint8_t> f = exe.file(name);
    Pal8 p{};
    std::copy_n(f.begin(), std::min<size_t>(768, f.size()), p.begin());
    return p;
}

Palette toColours(const Pal8& p8) {
    Palette c;
    for (size_t i = 0; i < 256; ++i) c[i] = Vec3(dac(p8[i * 3]), dac(p8[i * 3 + 1]), dac(p8[i * 3 + 2]));
    return c;
}

Texture uploadIndices(std::span<const uint8_t> px, int w, int h) {
    Texture t;
    t.createRaw(w, h, GL_R8UI, GL_RED_INTEGER, GL_UNSIGNED_BYTE, px.data(), false, true, false);
    return t;
}

Texture uploadIndices(const Indexed& p) { return uploadIndices(p.px, p.w, p.h); }

namespace {
std::vector<float> paletteData(const Palette& pal) {
    std::vector<float> d(256 * 4);
    for (size_t i = 0; i < 256; ++i) {
        d[i * 4 + 0] = pal[i].x;
        d[i * 4 + 1] = pal[i].y;
        d[i * 4 + 2] = pal[i].z;
        d[i * 4 + 3] = 1.0f;
    }
    return d;
}
}  // namespace

Texture uploadPalette(const Palette& pal) {
    std::vector<float> d = paletteData(pal);
    Texture t;
    t.createRaw(256, 1, GL_RGBA32F, GL_RGBA, GL_FLOAT, d.data(), false, false, false);
    return t;
}

void updatePalette(Texture& t, const Palette& pal) {
    std::vector<float> d = paletteData(pal);
    gl::BindTexture(GL_TEXTURE_2D, t.id);
    gl::TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_FLOAT, d.data());
}

const char* kIndexedGLSL = R"(
vec3 palColor(sampler2D pal, uint i) { return texelFetch(pal, ivec2(int(i), 0), 0).rgb; }
uint idxAt(usampler2D tex, ivec2 t) {   // wrapping (a floor modulo: GLSL leaves % of negative ints undefined)
    ivec2 s = textureSize(tex, 0);
    return texelFetch(tex, t - s * ivec2(floor(vec2(t) / vec2(s))), 0).r;
}
uint idxClamp(usampler2D tex, ivec2 t) {
    ivec2 s = textureSize(tex, 0);
    return texelFetch(tex, clamp(t, ivec2(0), s - 1), 0).r;
}
)";

}  // namespace contrast
