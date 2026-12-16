// The pictures (pictures.h): decoded from Hyper.dat as the loader 0x416114 does (image.h), and the redraws and
// upscales in hyper/remake/art.
#include "pictures.h"

#include <SDL3/SDL.h>

#include <cctype>
#include <cstdio>

#include "exe.h"
#include "stb_image.h"   // compiled in image.cpp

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
}  // namespace

void PictureStore::init(const HyperExe* exe, std::string artDir, bool useArt) {
    exe_ = exe;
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

std::string PictureStore::artName(const std::string& file) {
    size_t a = file.find_last_of("/\\");
    std::string base = a == std::string::npos ? file : file.substr(a + 1);
    size_t dot = base.find_last_of('.');
    if (dot != std::string::npos) base = base.substr(0, dot);
    for (char& ch : base) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return base;
}

std::string PictureStore::redrawPath(const std::string& name) const {
    if (!useArt_) return "";
    std::string p = artDir_ + "/" + name + ".png";
    if (FILE* f = std::fopen(p.c_str(), "rb")) {
        std::fclose(f);
        return p;
    }
    return "";
}

const Picture& PictureStore::picture(const std::string& file) {
    auto& p = pictures_[artName(file)];
    if (!p) p = std::make_unique<Picture>(decodePicture(exe_->file(file), file));
    return *p;
}

const Texture& PictureStore::texture(const std::string& file, bool repeat) {
    auto& t = textures_[artName(file)];
    if (!t) {
        const Picture& pic = picture(file);
        t = std::make_unique<Texture>();
        t->createRaw(pic.w, pic.h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, pic.rgba.data(), true, repeat, false);
    }
    t->setRepeat(repeat);
    return *t;
}

const Texture& PictureStore::indexTexture(const std::string& file) {
    auto& t = indexTextures_[artName(file)];
    if (!t) {
        const Picture& pic = picture(file);
        std::vector<uint8_t> idx = pic.idx;
        if (idx.empty()) idx.assign(size_t(pic.w) * size_t(pic.h), 0);
        gl::PixelStorei(GL_UNPACK_ALIGNMENT, 1);
        t = std::make_unique<Texture>();
        t->createRaw(pic.w, pic.h, GL_R8, GL_RED, GL_UNSIGNED_BYTE, idx.data(), true, false, false);
        gl::PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    }
    return *t;
}

const Texture* PictureStore::redraw(const std::string& file) {
    const std::string name = artName(file);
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

const PictureStore::Upscale* PictureStore::upscale(const std::string& file) {
    if (!useArt_) return nullptr;
    auto it = upscales_.find(artName(file));
    if (it == upscales_.end()) return nullptr;
    const Upscale& u = it->second.get();
    return u.w > 0 ? &u : nullptr;
}

const Texture* PictureStore::upscaleTex(const std::string& file, bool repeat) {
    const std::string name = artName(file);
    auto it = upscaleTex_.find(name);
    if (it != upscaleTex_.end()) {
        if (it->second) it->second->setRepeat(repeat);
        return it->second.get();
    }
    std::unique_ptr<Texture> tex;
    if (const Upscale* u = upscale(file)) {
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
    for (auto* m : {&textures_, &indexTextures_, &redraws_, &upscaleTex_}) {
        for (auto& [k, t] : *m)
            if (t) t->destroy();
        m->clear();
    }
    pictures_.clear();
    for (auto& [k, f] : decoding_) f.wait();
    for (auto& [k, f] : upscales_) f.wait();
    decoding_.clear();
    upscales_.clear();
}
