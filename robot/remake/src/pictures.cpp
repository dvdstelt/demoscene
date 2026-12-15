// The pictures (pictures.h): pixels from RELIGION.EXE, and the redraws in robot/remake/art (decoded with
// stb_image on worker threads at start-up).
#include "pictures.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <future>
#include <mutex>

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
// der piipo's font (notes-texts.md section 5, models/core/font_sheet.py): 22 rows of 1760 bytes at 0x23fa, one coverage
// level 0..3 per pixel (main shifts them to 0x00..0xc0 at start-up, 0x3a51a); the printer uses rows 0..19 and glyph
// cell k at columns 32 k .. 32 k + width - 1 (the glyph table 0xbb3a). White with alpha = level / 3 (premultiplied).
Image fontSheet(const RobotExe& exe) {
    Image im;
    im.w = 1760;
    im.h = 20;
    im.rgba.assign(size_t(im.w) * im.h * 4, 0);
    for (int i = 0; i < im.w * im.h; i++) {
        uint8_t v = uint8_t((std::min<int>(exe.u8(0x23fa + uint32_t(i)), 3) * 255 + 1) / 3), *q = &im.rgba[size_t(i) * 4];
        q[0] = q[1] = q[2] = q[3] = v;
    }
    return im;
}
// The Orange logo (notes-particles.md section 2, notes-texts.md 10.3): 320x200 bytes at 0x4b24a, 0 or 255, "orange"
// in white on black. Part 1 samples its pixels and blurs a crop of it, part 7 reads it as a height. White = letter,
// opaque.
Image logoMask(const RobotExe& exe) {
    Image im;
    im.w = 320;
    im.h = 200;
    im.rgba.assign(size_t(im.w) * im.h * 4, 0);
    for (int i = 0; i < im.w * im.h; i++) {
        uint8_t v = exe.u8(0x4b24a + uint32_t(i)) ? 255 : 0, *q = &im.rgba[size_t(i) * 4];
        q[0] = q[1] = q[2] = v;
        q[3] = 255;
    }
    return im;
}
// The voxel part's rock texture (notes-voxel.md 2, 3.4): 64x64 palette indices at 0x38708 through the part's palette
// 0x3970a, opaque. A texture the part reads by index through its shade table, so its art file is a 4x upscale
// (tools/upscale_art.py) whose detail the part adds to what it computes from the indices.
Image rockTexture(const RobotExe& exe) {
    Image im;
    im.w = 64;
    im.h = 64;
    im.rgba.assign(size_t(im.w) * im.h * 4, 0);
    for (int i = 0; i < im.w * im.h; i++) {
        uint32_t c = 0x3970a + 3u * exe.u8(0x38708 + uint32_t(i));
        uint8_t* q = &im.rgba[size_t(i) * 4];
        for (int k = 0; k < 3; k++) q[k] = uint8_t((std::min<int>(exe.u8(c + uint32_t(k)), 63) * 255 + 31) / 63);
        q[3] = 255;
    }
    return im;
}
}  // namespace

const std::vector<PictureInfo>& pictureList() {
    // The pictures parts draw as they are (robot/re/notes-*.md).
    static const std::vector<PictureInfo> list = {
        {"font", 1760, 20, fontSheet, true},
        {"logo", 320, 200, logoMask, false},
        {"tex_rock", 64, 64, rockTexture, false},
    };
    return list;
}

const PictureInfo* findPicture(const std::string& name) {
    for (const PictureInfo& p : pictureList())
        if (name == p.name) return &p;
    return nullptr;
}

namespace {
bool exists(const std::string& p) {
    if (FILE* f = std::fopen(p.c_str(), "rb")) { std::fclose(f); return true; }
    return false;
}

// Decoded redraws, premultiplied, waiting to be uploaded.
struct Decoded { Image im; std::string err; };
std::mutex g_pendingLock;
std::map<std::string, std::shared_future<Decoded>> g_pending;

Decoded decode(const std::string& path) {
    Decoded d;
    int w = 0, h = 0, ch = 0;
    unsigned char* px = stbi_load(path.c_str(), &w, &h, &ch, 4);
    if (!px) {
        d.err = stbi_failure_reason() ? stbi_failure_reason() : "unknown error";
        return d;
    }
    d.im.w = w;
    d.im.h = h;
    d.im.rgba.assign(px, px + size_t(w) * h * 4);
    stbi_image_free(px);
    if (ch == 2 || ch == 4)
        for (size_t i = 0; i < d.im.rgba.size(); i += 4) {
            uint8_t* p = &d.im.rgba[i];
            for (int k = 0; k < 3; k++) p[k] = uint8_t((p[k] * p[3] + 127) / 255);
        }
    return d;
}
}  // namespace

void PictureStore::init(const RobotExe* exe, std::string artDir, bool useArt) {
    exe_ = exe;
    artDir_ = std::move(artDir);
    useArt_ = useArt && !artDir_.empty();
    if (!useArt_) return;
    std::lock_guard<std::mutex> g(g_pendingLock);
    for (const PictureInfo& p : pictureList()) {
        std::string path = redrawPath(p.name);
        if (!path.empty()) g_pending[p.name] = std::async(std::launch::async, decode, path).share();
    }
}

std::string PictureStore::redrawPath(const std::string& name) const {
    if (artDir_.empty()) return "";
    for (const char* ext : {".png", ".jpg"})
        if (exists(artDir_ + "/" + name + ext)) return artDir_ + "/" + name + ext;
    return "";
}

const Picture& PictureStore::get(const std::string& name) {
    auto it = cache_.find(name);
    if (it != cache_.end()) return *it->second;
    const PictureInfo* info = findPicture(name);
    auto pic = std::make_unique<Picture>();
    pic->name = name;
    if (!exe_ || !info) {
        SDL_Log("picture: no picture named '%s'", name.c_str());
        return *cache_.emplace(name, std::move(pic)).first->second;
    }
    pic->srcW = info->w;
    pic->srcH = info->h;
    std::string path = useArt_ ? redrawPath(name) : "";
    if (!path.empty()) {
        std::shared_future<Decoded> fut;
        {
            std::lock_guard<std::mutex> g(g_pendingLock);
            auto p = g_pending.find(name);
            if (p != g_pending.end()) {
                fut = p->second;
                g_pending.erase(p);
            }
        }
        Decoded own;
        if (!fut.valid()) own = decode(path);
        const Decoded& d = fut.valid() ? fut.get() : own;
        if (d.im.w > 0) {
            if (info->alphaFromBlack) {
                Image im = d.im;
                for (size_t i = 0; i < im.rgba.size(); i += 4)
                    im.rgba[i + 3] = std::max({im.rgba[i], im.rgba[i + 1], im.rgba[i + 2]});
                pic->tex.create(im, false, true);
            } else {
                pic->tex.create(d.im, false, true);
            }
            pic->redraw = true;
        } else {
            SDL_Log("picture: cannot read %s (%s): using the original's pixels", path.c_str(), d.err.c_str());
        }
    }
    if (!pic->redraw) pic->tex.create(info->original(*exe_), false, false);
    return *cache_.emplace(name, std::move(pic)).first->second;
}

void PictureStore::release() {
    for (auto& [n, p] : cache_) p->tex.destroy();
    cache_.clear();
    std::lock_guard<std::mutex> g(g_pendingLock);
    g_pending.clear();
}
