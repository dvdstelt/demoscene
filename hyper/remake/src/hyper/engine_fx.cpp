// The particle systems and the light flares (hyper/re/notes-engine.md 10, 11): the default particle step 0x413a44
// (with the size growth of the parts' steps 0x401c24 / 0x402858 / 0x40706c), a particle's projection 0x415f10 and the
// flares 0x414180 (glow sprites, the lens elements of the table 0x455b08). They queue sprites for the blit 0x425738
// (notes-raster.md 4), which Frame::draw draws after the polygons with the point z test 0x40e6a8.
#include <cmath>

#include "demo.h"
#include "exe.h"
#include "hyper/engine.h"
#include "hyper/engine_impl.h"

namespace hyper::eng {
namespace {

constexpr uint32_t kLensTable = 0x455b08;   // 10 elements: r, g, b scale, size (pixels), position (floats)

// One particle moved on by a frame dt refreshes after the previous one (0x413a44 without the life test): the drag
// once per frame.
void advance(Particle& p, const Physics& ph, double dt, double grow) {
    p.left -= float(dt);
    Vec3 a = ph.gravity + p.acc;
    float t = float(dt / 70.0);
    p.vel = p.vel + a * t;
    p.vel = p.vel + (ph.wind - p.vel) * (ph.drag * p.inv);
    p.pos = p.pos + p.vel * t + a * (0.5f * t * t);
    if (grow != 1.0) p.size *= float(std::pow(grow, double(t)));
}

}  // namespace

void ParticleSystem::step(const Physics& ph, double dt, double grow) {
    std::vector<Particle> kept;
    kept.reserve(list.size());
    for (Particle p : list) {
        advance(p, ph, dt, grow);
        if (p.left > 0) kept.push_back(p);
    }
    list = std::move(kept);
}

ParticleSystem ParticleSystem::preview(const Physics& ph, double frac, double grow, double dt) const {
    // the state `frac` of the way to the next step: positions and sizes between this step and the next
    ParticleSystem out = *this;
    if (frac <= 0 || dt <= 0) return out;
    out.list.clear();
    for (const Particle& p : list) {
        Particle n = p;
        advance(n, ph, dt, grow);
        const float f = float(frac), left = p.left - float(frac * dt);
        if (left <= 0) continue;
        Particle q = p;
        q.pos = p.pos + (n.pos - p.pos) * f;
        q.vel = p.vel + (n.vel - p.vel) * f;
        q.size = p.size + (n.size - p.size) * f;
        q.left = left;
        out.list.push_back(q);
    }
    return out;
}

void Frame::particles(const ParticleSystem& system, const Physics& ph, double frac, double grow, double dt) {
    ParticleSystem ps = system.preview(ph, frac, grow, dt);
    for (const Particle& p : ps.list) {
        Vec3 q = view_.toCam * p.pos;
        if (q.z < view_.nearZ || q.z > view_.farZ || p.size * 160.0f < q.z) continue;
        Sprite s;
        s.x = view_.screenX(q);
        s.y = view_.screenY(q);
        s.w = s.h = 2.0f * p.size * 160.0f / q.z;
        s.colour = p.colour * (p.left / p.life);
        s.mode = 3;
        s.texture = 2;
        s.px = s.x;
        s.py = s.y;
        s.pz = q.z;
        sprites_.push_back(s);
    }
}

void Frame::flares(const Scene& scene) {
    const float N = view_.nearZ, F = view_.farZ;
    for (const Light& L : scene.lights) {
        if (!L.flare) continue;
        Vec3 q = view_.toCam * L.pos;
        if (!view_.inside(q)) continue;
        float sx = view_.screenX(q), sy = view_.screenY(q);
        float size = 2.0f * L.inner0 * 160.0f / q.z;
        if (size > 512.0f) continue;
        float b = L.brightness;
        if (env.fog) b *= 1.0f - (env.fogNear + (q.z - N) * (env.fogFar - env.fogNear) / (F - N));
        else if (env.cue) b *= 0.5f + 0.5f * (1.0f - env.cueNear - q.z * (env.cueFar - env.cueNear) / F);
        if (L.flare & 1) sprites_.push_back({sx, sy, size, size, L.colour * b, 3, 0, sx, sy, q.z});
        float e = size * L.multiplier * b;
        if (!env.lens || e <= 10.0f) continue;
        float dx = 159.5f - sx, dy = 99.5f - sy;
        float r2 = (dx * dx + dy * dy) / (2.0f * 160.0f * 160.0f);
        float g = (e < 20.0f ? (e - 10.0f) / 10.0f : 1.0f) * (1.0f - r2);
        for (uint32_t i = 0; i < 10; i++) {
            uint32_t a = kLensTable + 20 * i;
            Vec3 scale(c_.exe->f32(a), c_.exe->f32(a + 4), c_.exe->f32(a + 8));
            float px = c_.exe->f32(a + 12), pos = c_.exe->f32(a + 16);
            Vec3 col(L.colour.x / 255.0f * g * scale.x, L.colour.y / 255.0f * g * scale.y,
                     L.colour.z / 255.0f * g * scale.z);
            sprites_.push_back({159.5f - pos * dx, 99.5f - pos * dy, px, px, col, 4, 1, sx, sy, q.z});
        }
    }
}

}  // namespace hyper::eng
