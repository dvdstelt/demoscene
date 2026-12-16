// PNG and BMP decoding for Hyper.dat's pictures (image.h); the one place that compiles stb_image.
#include "image.h"

#include <cstdlib>
#include <cstring>
#include <stdexcept>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_FAILURE_USERMSG
#define STBI_SUPPORT_ZLIB
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#include "stb_image.h"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace {
uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

int paeth(int a, int b, int c) {
    int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

void fillRgba(Picture& im) {
    im.rgba.resize(size_t(im.w) * im.h * 4);
    for (size_t i = 0; i < size_t(im.w) * im.h; ++i) {
        uint32_t c = im.palette[im.idx[i]];
        im.rgba[i * 4 + 0] = uint8_t(c >> 16);
        im.rgba[i * 4 + 1] = uint8_t(c >> 8);
        im.rgba[i * 4 + 2] = uint8_t(c);
        im.rgba[i * 4 + 3] = uint8_t(c >> 24);
    }
}

Picture decodePng(std::span<const uint8_t> d, const std::string& name) {
    auto fail = [&](const char* m) -> Picture { throw std::runtime_error(name + ": " + m); };
    if (d.size() < 8 || std::memcmp(d.data(), "\x89PNG\r\n\x1a\n", 8) != 0) return fail("not a PNG");
    Picture im;
    int depth = 0, type = -1;
    std::vector<uint8_t> idat;
    std::vector<uint32_t> pal(256, 0xff000000u);
    for (size_t p = 8; p + 12 <= d.size();) {
        const uint32_t len = be32(&d[p]);
        const uint8_t* c = &d[p + 4];
        const uint8_t* data = &d[p + 8];
        if (p + 12 + size_t(len) > d.size()) return fail("truncated chunk");
        if (!std::memcmp(c, "IHDR", 4)) {
            im.w = int(be32(data));
            im.h = int(be32(data + 4));
            depth = data[8];
            type = data[9];
            if (data[10] || data[11] || data[12]) return fail("interlaced or unknown compression");
        } else if (!std::memcmp(c, "PLTE", 4)) {
            for (uint32_t i = 0; i < len / 3 && i < 256; ++i)
                pal[i] = 0xff000000u | uint32_t(data[i * 3]) << 16 | uint32_t(data[i * 3 + 1]) << 8 | data[i * 3 + 2];
        } else if (!std::memcmp(c, "tRNS", 4) && type == 3) {
            for (uint32_t i = 0; i < len && i < 256; ++i) pal[i] = (pal[i] & 0xffffffu) | uint32_t(data[i]) << 24;
        } else if (!std::memcmp(c, "IDAT", 4)) {
            idat.insert(idat.end(), data, data + len);
        } else if (!std::memcmp(c, "IEND", 4)) {
            break;
        }
        p += 12 + len;
    }
    if (im.w <= 0 || im.h <= 0 || im.w > 8192 || im.h > 8192) return fail("bad size");
    int channels = 0;
    switch (type) {
        case 0: channels = 1; break;
        case 2: channels = 3; break;
        case 3: channels = 1; break;
        case 4: channels = 2; break;
        case 6: channels = 4; break;
        default: return fail("unknown colour type");
    }
    if (depth != 8 && !(type == 3 && (depth == 1 || depth == 2 || depth == 4))) return fail("unsupported bit depth");
    const size_t bitsPerPixel = size_t(channels) * depth;
    const size_t stride = (size_t(im.w) * bitsPerPixel + 7) / 8, bpp = (bitsPerPixel + 7) / 8;
    int rawLen = 0;
    char* raw = stbi_zlib_decode_malloc_guesssize_headerflag(reinterpret_cast<const char*>(idat.data()),
                                                              int(idat.size()), int((stride + 1) * im.h), &rawLen, 1);
    if (!raw) return fail("bad compressed data");
    if (size_t(rawLen) < (stride + 1) * im.h) { std::free(raw); return fail("short image data"); }
    std::vector<uint8_t> rows(stride * im.h);
    for (int y = 0; y < im.h; ++y) {
        const uint8_t* in = reinterpret_cast<const uint8_t*>(raw) + size_t(y) * (stride + 1);
        uint8_t* out = &rows[size_t(y) * stride];
        const uint8_t* prev = y ? out - stride : nullptr;
        for (size_t x = 0; x < stride; ++x) {
            int a = x >= bpp ? out[x - bpp] : 0, b = prev ? prev[x] : 0, c = prev && x >= bpp ? prev[x - bpp] : 0;
            int v = in[1 + x];
            switch (in[0]) {
                case 0: break;
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: v += paeth(a, b, c); break;
                default: std::free(raw); return fail("unknown filter");
            }
            out[x] = uint8_t(v);
        }
    }
    std::free(raw);
    const size_t n = size_t(im.w) * im.h;
    if (type == 3) {
        im.indexed = true;
        im.palette = pal;
        im.idx.resize(n);
        for (int y = 0; y < im.h; ++y)
            for (int x = 0; x < im.w; ++x) {
                const size_t bit = size_t(x) * depth;
                const uint8_t byte = rows[size_t(y) * stride + bit / 8];
                im.idx[size_t(y) * im.w + x] = uint8_t(byte >> (8 - depth - bit % 8) & ((1 << depth) - 1));
            }
        fillRgba(im);
        return im;
    }
    im.rgba.resize(n * 4);
    for (size_t i = 0; i < n; ++i) {
        const uint8_t* s = &rows[i * channels];
        uint8_t* o = &im.rgba[i * 4];
        switch (type) {
            case 0: o[0] = o[1] = o[2] = s[0]; o[3] = 255; break;
            case 2: o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; o[3] = 255; break;
            case 4: o[0] = o[1] = o[2] = s[0]; o[3] = s[1]; break;
            case 6: std::memcpy(o, s, 4); break;
        }
    }
    return im;
}

Picture decodeBmp(std::span<const uint8_t> d, const std::string& name) {
    auto fail = [&](const char* m) -> Picture { throw std::runtime_error(name + ": " + m); };
    if (d.size() < 54 || d[0] != 'B' || d[1] != 'M') return fail("not a BMP");
    const uint32_t off = le32(&d[10]), hdr = le32(&d[14]);
    Picture im;
    im.w = int(le32(&d[18]));
    int h = int(le32(&d[22]));
    const int bits = le16(&d[28]);
    if (le32(&d[30]) != 0) return fail("compressed BMP");
    const bool bottomUp = h > 0;
    im.h = bottomUp ? h : -h;
    if (im.w <= 0 || im.h <= 0 || (bits != 8 && bits != 24)) return fail("unsupported BMP");
    const size_t stride = (size_t(im.w) * bits / 8 + 3) & ~size_t(3);
    if (off + stride * im.h > d.size()) return fail("truncated BMP");
    const size_t n = size_t(im.w) * im.h;
    auto row = [&](int y) { return &d[off + stride * size_t(bottomUp ? im.h - 1 - y : y)]; };
    if (bits == 8) {
        uint32_t colours = le32(&d[46]);
        if (colours == 0 || colours > 256) colours = 256;
        im.indexed = true;
        im.palette.assign(256, 0xff000000u);
        for (uint32_t i = 0; i < colours && 14 + hdr + i * 4 + 4 <= off; ++i) {
            const uint8_t* q = &d[14 + hdr + i * 4];   // B, G, R, 0
            im.palette[i] = 0xff000000u | uint32_t(q[2]) << 16 | uint32_t(q[1]) << 8 | q[0];
        }
        im.idx.resize(n);
        for (int y = 0; y < im.h; ++y) std::memcpy(&im.idx[size_t(y) * im.w], row(y), size_t(im.w));
        fillRgba(im);
        return im;
    }
    im.rgba.resize(n * 4);
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x) {
            const uint8_t* q = row(y) + size_t(x) * 3;
            uint8_t* o = &im.rgba[(size_t(y) * im.w + x) * 4];
            o[0] = q[2]; o[1] = q[1]; o[2] = q[0]; o[3] = 255;
        }
    return im;
}
}  // namespace

uint32_t Picture::at(int x, int y) const {
    const uint8_t* p = &rgba[(size_t(y) * w + x) * 4];
    return uint32_t(p[3]) << 24 | uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2];
}

Picture decodePicture(std::span<const uint8_t> data, const std::string& name) {
    if (data.size() >= 2 && data[0] == 'B' && data[1] == 'M') return decodeBmp(data, name);
    return decodePng(data, name);
}
