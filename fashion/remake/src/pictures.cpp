// The redraws and upscales in fashion/remake/art (pictures.h), decoded on worker threads.
#include "pictures.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

namespace {
Image decodePng(const std::string& path) {
    Image im;
    int w = 0, h = 0, n = 0;
    if (uint8_t* d = stbi_load(path.c_str(), &w, &h, &n, 4)) {
        im.w = w;
        im.h = h;
        im.rgba.assign(d, d + size_t(w) * size_t(h) * 4);
        stbi_image_free(d);
    } else {
        SDL_Log("cannot read %s: %s", path.c_str(), stbi_failure_reason());
    }
    return im;
}

// art/tex_<name>.jpg: colour; art/tex_<name>.png: 16-bit grey, 65535 * level / 255.
PictureStore::Upscale decodeUpscale(const std::string& path, bool level) {
    PictureStore::Upscale u;
    int w = 0, h = 0, n = 0;
    if (level) {
        if (uint16_t* d = stbi_load_16(path.c_str(), &w, &h, &n, 1)) {
            u.level.resize(size_t(w) * size_t(h));
            for (size_t i = 0; i < u.level.size(); i++) u.level[i] = float(d[i]) * (255.0f / 65535.0f);
            stbi_image_free(d);
        }
    } else if (uint8_t* d = stbi_load(path.c_str(), &w, &h, &n, 4)) {
        u.rgba.assign(d, d + size_t(w) * size_t(h) * 4);
        stbi_image_free(d);
    }
    if (u.rgba.empty() && u.level.empty()) {
        SDL_Log("cannot read %s: %s", path.c_str(), stbi_failure_reason());
        return u;
    }
    u.w = w;
    u.h = h;
    return u;
}

// Every cell of the grid in its mean colour; the picture's first pixel is at (x0, y0) of the grid.
void makeMosaic(Image& im, int cell, int x0, int y0) {
    for (int top = -(y0 % cell); top < im.h; top += cell)
        for (int left = -(x0 % cell); left < im.w; left += cell) {
            const int y1 = std::min(top + cell, im.h), x1 = std::min(left + cell, im.w);
            uint32_t sum[4] = {}, n = 0;
            for (int y = std::max(top, 0); y < y1; y++)
                for (int x = std::max(left, 0); x < x1; x++, n++)
                    for (size_t k = 0; k < 4; k++) sum[k] += im.rgba[(size_t(y) * size_t(im.w) + size_t(x)) * 4 + k];
            for (int y = std::max(top, 0); y < y1; y++)
                for (int x = std::max(left, 0); x < x1; x++)
                    for (size_t k = 0; k < 4; k++)
                        im.rgba[(size_t(y) * size_t(im.w) + size_t(x)) * 4 + k] = uint8_t((sum[k] + n / 2) / n);
        }
}
}  // namespace

Palette readPalette(std::span<const uint8_t> dac, int first) {
    Palette p{};
    for (size_t i = 0; i * 3 + 2 < dac.size() && size_t(first) + i < p.size(); i++)
        p[size_t(first) + i] = Vec3(float(dac[i * 3] & 63), float(dac[i * 3 + 1] & 63), float(dac[i * 3 + 2] & 63)) * (1 / 63.0f);
    return p;
}

Image coloursOf(std::span<const uint8_t> pixels, int w, int h, const Palette& palette) {
    Image im;
    im.w = w;
    im.h = h;
    im.rgba.resize(size_t(w) * size_t(h) * 4);
    for (size_t i = 0; i < size_t(w) * size_t(h); i++) {
        const Vec3& c = palette[pixels[i]];
        const float v[4] = {c.x, c.y, c.z, 1.0f};
        for (size_t k = 0; k < 4; k++) im.rgba[i * 4 + k] = uint8_t(clamp01(v[k]) * 255.0f + 0.5f);
    }
    return im;
}

void PictureStore::init(std::string artDir, bool useArt, bool censor) {
    censor_ = censor;
    artDir_ = std::move(artDir);
    useArt_ = useArt && !artDir_.empty();
    decoding_.clear();
    upscales_.clear();
    if (!useArt_) return;
    // decode every redraw and upscale in the art folder on worker threads while the scenes initialise
    for (const char* pattern : {"*.png", "*.jpg"}) {
        int count = 0;
        char** names = SDL_GlobDirectory(artDir_.c_str(), pattern, 0, &count);
        if (!names) continue;
        for (int i = 0; i < count; ++i) {
            const std::string file = names[i];
            const std::string name = file.substr(0, file.size() - 4);
            const std::string path = artDir_ + "/" + file;
            const bool png = pattern[2] == 'p';
            if (name.rfind("tex_", 0) == 0)
                upscales_[name.substr(4)] = std::async(std::launch::async, decodeUpscale, path, png).share();
            else if (png)
                decoding_[name] = std::async(std::launch::async, decodePng, path).share();
        }
        SDL_free(names);
    }
}

const Texture& PictureStore::colours(const std::string& name, std::span<const uint8_t> pixels, int w, int h,
                                     const Palette& palette, bool repeat) {
    if (const Texture* up = upscaleTex(name, repeat)) return *up;
    return original(name, pixels, w, h, palette, repeat);
}

const Texture& PictureStore::original(const std::string& name, std::span<const uint8_t> pixels, int w, int h,
                                      const Palette& palette, bool repeat) {
    auto& t = originals_[name];
    if (!t) {
        t = std::make_unique<Texture>();
        t->create(coloursOf(pixels, w, h, palette), repeat, true);
    }
    t->setRepeat(repeat);
    return *t;
}

const Texture& PictureStore::nude(const std::string& name, std::span<const uint8_t> pixels, int w, int h, const Palette& palette,
                                  int cell, int x0, int y0) {
    auto& t = originals_[name];
    if (!t) {
        Image im = coloursOf(pixels, w, h, palette);
        if (censor_) makeMosaic(im, cell, x0, y0);
        t = std::make_unique<Texture>();
        t->create(im, false, true);
    }
    return *t;
}

const Texture* PictureStore::redraw(const std::string& name) {
    auto it = redraws_.find(name);
    if (it != redraws_.end()) return it->second.get();
    std::unique_ptr<Texture> tex;
    auto dec = decoding_.find(name);
    if (useArt_ && dec != decoding_.end()) {
        const Image& im = dec->second.get();
        if (im.w > 0) {
            tex = std::make_unique<Texture>();
            tex->create(im, false, true);
        }
        decoding_.erase(dec);
    }
    Texture* raw = tex.get();
    redraws_[name] = std::move(tex);
    return raw;
}

const PictureStore::Upscale* PictureStore::upscale(const std::string& name) {
    if (!useArt_) return nullptr;
    auto it = upscales_.find(name);
    if (it == upscales_.end()) return nullptr;
    const Upscale& u = it->second.get();
    return u.w > 0 ? &u : nullptr;
}

const Texture* PictureStore::upscaleTex(const std::string& name, bool repeat) {
    auto it = upscaleTex_.find(name);
    if (it != upscaleTex_.end()) {
        if (it->second) it->second->setRepeat(repeat);
        return it->second.get();
    }
    std::unique_ptr<Texture> tex;
    if (const Upscale* u = upscale(name)) {
        tex = std::make_unique<Texture>();
        if (u->isLevel())
            tex->createRaw(u->w, u->h, GL_R32F, GL_RED, GL_FLOAT, u->level.data(), true, repeat, true);
        else
            tex->createRaw(u->w, u->h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, u->rgba.data(), true, repeat, true);
        gl::TexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, 8.0f);
        gl::GetError();   // anisotropy is optional
    }
    Texture* raw = tex.get();
    upscaleTex_[name] = std::move(tex);
    return raw;
}

void PictureStore::release() {
    for (auto* m : {&originals_, &redraws_, &upscaleTex_}) {
        for (auto& [k, t] : *m)
            if (t) t->destroy();
        m->clear();
    }
    for (auto& [k, f] : decoding_) f.wait();
    for (auto& [k, f] : upscales_) f.wait();
    decoding_.clear();
    upscales_.clear();
}
