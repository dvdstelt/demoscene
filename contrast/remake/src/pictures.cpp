// The pictures (pictures.h): decoded from CONTRAST.BIN, and the redraws in contrast/remake/art.
#include "pictures.h"

#include <SDL3/SDL.h>

#include <cctype>
#include <cstdio>

#include "exe.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_FAILURE_USERMSG
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#include "stb_image.h"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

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

void PictureStore::init(const ContrastExe* exe, std::string artDir, bool useArt) {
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
    return dot == std::string::npos ? base : base.substr(0, dot);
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

const contrast::Indexed& PictureStore::indexed(const std::string& file) {
    auto& p = indexed_[file];
    if (!p) p = std::make_unique<contrast::Indexed>(contrast::loadPicture(*exe_, file));
    return *p;
}

const Texture& PictureStore::indices(const std::string& file) {
    auto& t = indices_[file];
    if (!t) t = std::make_unique<Texture>(contrast::uploadIndices(indexed(file)));
    return *t;
}

const Texture* PictureStore::redraw(const std::string& file) {
    auto it = redraws_.find(file);
    if (it != redraws_.end()) return it->second.get();
    std::unique_ptr<Texture> tex;
    auto dec = decoding_.find(artName(file));
    if (useArt_ && dec != decoding_.end()) {
        const Image& im = dec->second.get();
        if (im.w > 0) {
            tex = std::make_unique<Texture>();
            tex->create(im, false, true);
        }
        decoding_.erase(dec);
    }
    Texture* raw = tex.get();
    redraws_[file] = std::move(tex);
    return raw;
}

const PictureStore::Upscale* PictureStore::upscale(const std::string& name) {
    if (!useArt_) return nullptr;
    std::string key = name;   // the archive's names ignore case (the 3D materials name "SCENE2.GIF")
    for (char& ch : key) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    auto it = upscales_.find(key);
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
    for (auto& [k, t] : indices_) if (t) t->destroy();
    for (auto& [k, t] : redraws_) if (t) t->destroy();
    for (auto& [k, t] : upscaleTex_) if (t) t->destroy();
    indices_.clear();
    redraws_.clear();
    upscaleTex_.clear();
    indexed_.clear();
    for (auto& [k, f] : decoding_) f.wait();
    for (auto& [k, f] : upscales_) f.wait();
    decoding_.clear();
    upscales_.clear();
}
