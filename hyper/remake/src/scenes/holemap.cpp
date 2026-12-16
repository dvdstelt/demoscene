// Holemap (33:00 .. 34:56, records 7317 .. 8143): a raytraced flight down into a funnel, the surface of revolution
// x^2 + z^2 = 64 + 1e-5 y^4, textured with holemap0.png (two repeats around, scrolling along the radius), with
// holemap1.png on a "sky" 500 units from the screen along each ray added on top, both darkened with distance
// (hyper/re/notes-fx2d.md section 2). Ports the load 0x402e00, the start-up 0x402e50, the frame 0x403bc4 (the camera
// step and the look-at 0x4152dc / 0x413244), the raytrace 0x4032a4 with its polynomial solvers 0x418548 / 0x4185c4 /
// 0x4187f8, the grid mapper 0x417db4 and the two-layer combiner 0x417d24 / 0x4181ef with the half shade tables
// 0x417bd4.
//
// Evaluated exactly instead of the original's shortcuts: the ray of every output pixel is traced (the original traces
// the corners of 8 x 8 pixel blocks and interpolates the texel coordinates and the shade bilinearly, coarse where the
// texture compresses toward the throat); the intersection is the smallest positive root of the same quartic, isolated
// exactly (the roots of its second derivative are closed-form, so its first derivative is monotone between them, and
// the quartic is monotone between the first derivative's roots: each piece is bisected) instead of the closed-form
// Ferrari solution with its tolerances; the shade is continuous (64 levels, truncated, in the original); the textures
// are read filtered (nearest texels). Rays that do not meet the wall within 600 units (where the level is at its
// floor of 1 / 128 anyway) take holemap0's mean colour instead of the texel at the far hit or at the original's
// 1e11 units for no hit. Kept: the hit point taken from the screen point P instead of the eye (H = P + t D), the view
// axis meeting the screen at pixel (164, 104) and the mapper's one-line shift (fx2d_common.h). The silhouettes (the
// throat's rim, the edge of the bulb below it) are anti-aliased: where the smallest local value of the quartic along
// the ray changes sign within about 1.5 output pixels, the pixel is traced 4 x 4 times.
//
// The camera steps at the capture's passes (775 frames in the part's 826 refreshes): the angle once per drawn frame
// (not scaled by the time since the last frame), the height, the radius and the roll by dt (the refreshes since the
// previous frame), each with k = 1 + 0.002 n at the frame's counter n; between two passes the camera is blended by
// the fraction of the way.
#include <algorithm>
#include <cmath>
#include <vector>

#include "fx2d_common.h"

namespace {

constexpr uint32_t kNames[2] = {0x4504f8, 0x450505};   // "holemap0.png", "holemap1.png", passed by the load 0x402e00
// the camera's state in initialised data (Y [0x454d80], R [0x454d7c]) and the step's constants (0x403bc4)
constexpr uint32_t kY0 = 0x454d80, kR0 = 0x454d7c;
constexpr uint32_t kYStep = 0x450608, kRStep = 0x45060c, kRollStep = 0x450610, kTurn = 0x450600, kSpeedUp = 0x4505f8;
constexpr double kPiD = 3.14159265358979323846;

const char* kFS = R"(
in vec2 uv;
out vec4 o;
uniform sampler2D hole, holeUp, sky, skyUp;
uniform int holeArt, skyArt;
uniform vec3 holeMean;          // holemap0's mean colour
uniform vec3 eye, camR, camU, camF;
uniform float n;                // [0x45db9c]: the texture's scroll along the radius

const float kReach = 600.0;     // beyond about 596.7 units the shade is at its floor

// The funnel along the ray o + t d: f(t) = 64 + 1e-5 y^4 - x^2 - z^2 (positive inside) and its derivative.
float fF(vec3 o, vec3 d, float t) {
    vec3 q = o + t * d;
    float y2 = q.y * q.y;
    return 64.0 + 1e-5 * y2 * y2 - dot(q.xz, q.xz);
}
float fD(vec3 o, vec3 d, float t) {
    vec3 q = o + t * d;
    return 4e-5 * q.y * q.y * q.y * d.y - 2.0 * dot(q.xz, d.xz);
}

// The smallest t in (0, kReach) where the ray leaves the funnel, or -1. f is a quartic in t: its second derivative
// 12e-5 y^2 dy^2 - 2 |d.xz|^2 vanishes at y = +-|d.xz| / (|dy| sqrt(6e-5)), the first derivative is monotone between
// those points and has at most one root in each piece, and f is monotone between the first derivative's roots.
// fmin: the smallest value of f at those roots and at kReach. Where it crosses 0 the ray grazes the wall: the
// funnel's silhouettes (the throat's rim, the far bulb's edge) lie there.
float hitFunnel(vec3 o, vec3 d, out float fmin) {
    fmin = fF(o, d, kReach);
    float b[4];
    int nb = 0;
    b[nb++] = 0.0;
    if (abs(d.y) > 1e-7) {
        float yc = length(d.xz) / (abs(d.y) * sqrt(6e-5));
        float t1 = (-yc - o.y) / d.y, t2 = (yc - o.y) / d.y;
        float lo = min(t1, t2), hi = max(t1, t2);
        if (lo > 0.0 && lo < kReach) b[nb++] = lo;
        if (hi > 0.0 && hi < kReach) b[nb++] = hi;
    }
    b[nb++] = kReach;
    float p[5];
    int np = 0;
    p[np++] = 0.0;
    for (int i = 0; i + 1 < nb; i++) {
        float lo = b[i], hi = b[i + 1];
        bool up = fD(o, d, lo) > 0.0;
        if ((fD(o, d, hi) > 0.0) == up) continue;
        for (int k = 0; k < 24; k++) {
            float m = 0.5 * (lo + hi);
            if ((fD(o, d, m) > 0.0) == up) lo = m; else hi = m;
        }
        p[np] = 0.5 * (lo + hi);
        fmin = min(fmin, fF(o, d, p[np]));
        np++;
    }
    p[np++] = kReach;
    if (fF(o, d, 0.0) <= 0.0) return 0.0;
    for (int i = 0; i + 1 < np; i++) {
        float hi = p[i + 1];
        if (fF(o, d, hi) > 0.0) continue;
        float lo = p[i];
        for (int k = 0; k < 26; k++) {
            float m = 0.5 * (lo + hi);
            if (fF(o, d, m) > 0.0) lo = m; else hi = m;
        }
        return 0.5 * (lo + hi);
    }
    return -1.0;
}

// What the raytrace 0x4032a4 gives for the picture position p: the texel coordinates of both textures and the level.
struct Ray {
    bool hit;
    vec2 holeT, skyT;
    float level;
};

Ray trace(vec2 p, out float fmin) {
    // the camera-space point of the screen (0x475c38's corners, 41 x 26 grid steps across) and the ray through it
    vec2 g = fxGrid(p);
    vec3 V = vec3(-1.6 + 3.2 * g.x / 328.0, 1.0 - 2.0 * g.y / 208.0, 1.2);
    vec3 P = eye + V.x * camR + V.y * camU + V.z * camF;
    vec3 D = normalize(P - eye);
    float t = hitFunnel(eye, D, fmin);
    Ray r;
    r.hit = t >= 0.0;
    float th = r.hit ? t : kReach;
    vec3 H = P + th * D;
    // texels: 512 per turn around the axis (two repeats), the radius minus n along; the sky 512 per turn and 1.024
    // per unit of height
    r.holeT = vec2(atan(H.x, H.z) * (256.0 / PI), length(H.xz) - n);
    vec3 S = P + 500.0 * D;
    r.skyT = vec2(atan(S.x, S.z) * (256.0 / PI), S.y * 1.024);
    float dy = eye.y - H.y;
    float s = 360400.0 - th * th - 0.8 * dy * dy;
    r.level = r.hit ? clamp(s * (63.0 / 360000.0), 1.0, 63.0) : 1.0;
    return r;
}

// The two half tables added: (holemap0 + holemap1) x level / 128; dh, ds: the texel coordinates' footprints.
vec3 colour(Ray r, vec4 dh, vec4 ds) {
    vec3 c0 = r.hit ? fxTexelGrad(hole, holeUp, holeArt, r.holeT, dh.xy, dh.zw) : holeMean;
    vec3 c1 = fxTexelGrad(sky, skyUp, skyArt, r.skyT, ds.xy, ds.zw);
    return (c0 + c1) * r.level / 128.0;
}

void main() {
    vec2 p = fxPicture();
    float fmin;
    Ray r = trace(p, fmin);
    vec4 dh = vec4(fxWrap(dFdx(r.holeT)), fxWrap(dFdy(r.holeT)));
    vec4 ds = vec4(fxWrap(dFdx(r.skyT)), fxWrap(dFdy(r.skyT)));
    float edge = fwidth(fmin);
    vec3 c;
    if (abs(fmin) < 1.5 * edge) {
        // within a pixel or two of a silhouette: 4 x 4 samples over the pixel
        vec2 px = vec2(320.0, 200.0) / fxRes;
        c = vec3(0.0);
        for (int j = 0; j < 4; j++)
            for (int i = 0; i < 4; i++) {
                float f;
                c += colour(trace(p + (vec2(i, j) - 1.5) * 0.25 * px, f), dh * 0.25, ds * 0.25);
            }
        c /= 16.0;
    } else {
        c = colour(r, dh, ds);
    }
    o = vec4(c, 1.0);
}
)";

class HolemapScene : public Scene {
public:
    void init(Ctx& c) override {
        hole_.load(c, c.exe->cstr(kNames[0]));
        sky_.load(c, c.exe->cstr(kNames[1]));
        y0_ = c.exe->f32(kY0);
        r0_ = c.exe->f32(kR0);
        yStep_ = c.exe->f32(kYStep) * kPartSeconds;
        rStep_ = c.exe->f32(kRStep) * kPartSeconds;
        rollStep_ = c.exe->f64(kRollStep) * kPartSeconds;
        turn_ = c.exe->f64(kTurn);
        speedUp_ = c.exe->f32(kSpeedUp);
        shader_.build(kFullscreenVS, std::string(fx2d::kGLSL) + kFS, "holemap");
        steps_.clear();
        for (const hyper::Segment& g : c.timeline->segments())
            if (g.scene == "holemap") steps(c, g);
    }

    void render(Ctx& c, double r) override {
        double n = std::max(0.0, fx2d::frameN(c, r));
        const Ctx::FrameAt at = c.frameAt(r);
        Camera cam = camera(at.pass - first_, at.frac);
        setBlend(Blend::None);
        shader_.use();
        fx2d::setTarget(c, shader_);
        hole_.bind(shader_, "hole", 0);
        sky_.bind(shader_, "sky", 2);
        shader_.set("holeMean", hole_.mean);
        shader_.set("eye", cam.eye);
        shader_.set("camR", cam.right);
        shader_.set("camU", cam.up);
        shader_.set("camF", cam.fwd);
        shader_.set("n", float(n));
        drawFullscreen();
    }

private:
    struct Camera {
        Vec3 eye, right, up, fwd;
    };

    // The frame routine's state after each pass of the run: the angle in 1024ths of a turn (not wrapped, so that two
    // passes blend), Y, R and the roll.
    struct Step {
        double turns, Y, R, roll;
    };

    // The frame routine's steps (0x403bc4) at the run's passes: k = 1 + 0.002 n with the pass's counter n, the angle
    // by trunc(2.1 k), Y, R and the roll by dt x k.
    void steps(const Ctx& c, const hyper::Segment& g) {
        const std::vector<hyper::Pass>& ps = c.timeline->passes();
        first_ = g.firstPass;
        double turns = 0, Y = y0_, R = r0_, roll = 0;
        for (int j = g.firstPass; j <= g.lastPass; j++) {
            const hyper::Pass& p = ps[size_t(j)];
            const double k = 1.0 + (p.c - g.base) * speedUp_;
            turns += std::trunc(turn_ * k);
            Y -= yStep_ * p.dt * k;
            R = std::max(1.0, R - rStep_ * p.dt * k);
            roll += rollStep_ * p.dt * k;
            steps_.push_back({turns, Y, R, roll});
        }
    }

    // The camera of the run's step i, `frac` of the way to the next.
    Camera camera(int i, double frac) const {
        if (steps_.empty()) return Camera{};
        i = std::clamp(i, 0, int(steps_.size()) - 1);
        const Step& s0 = steps_[size_t(i)];
        const Step& s1 = steps_[size_t(std::min(i + 1, int(steps_.size()) - 1))];
        auto mix = [&](double u, double v) { return u + (v - u) * frac; };
        double Y = mix(s0.Y, s1.Y), R = mix(s0.R, s1.R), roll = mix(s0.roll, s1.roll);
        double ang = mix(s0.turns, s1.turns) * kPiD / 512.0;
        // the look-at 0x413244 / 0x4152dc toward (0, Y - 200, 0), rolled
        double px = R * std::cos(ang), pz = R * std::sin(ang);
        double fx = -px, fy = -200.0, fz = -pz;
        double fl = std::sqrt(fx * fx + fy * fy + fz * fz);
        fx /= fl, fy /= fl, fz /= fl;
        double h = std::sqrt(fx * fx + fz * fz);
        double a = fx / h, b = fz / h;
        double rx = b, ry = 0, rz = -a;
        double ux = -a * fy, uy = a * fx + b * fz, uz = -b * fy;
        double cr = std::cos(roll), sr = std::sin(roll);
        Camera cam;
        cam.eye = Vec3(float(px), float(Y), float(pz));
        cam.right = Vec3(float(cr * rx + sr * ux), float(cr * ry + sr * uy), float(cr * rz + sr * uz));
        cam.up = Vec3(float(cr * ux - sr * rx), float(cr * uy - sr * ry), float(cr * uz - sr * rz));
        cam.fwd = Vec3(float(fx), float(fy), float(fz));
        return cam;
    }

    fx2d::Map hole_, sky_;
    double y0_ = 0, r0_ = 0, yStep_ = 0, rStep_ = 0, rollStep_ = 0, turn_ = 0, speedUp_ = 0;
    std::vector<Step> steps_;
    int first_ = 0;
    Shader shader_;
};

}  // namespace

REGISTER_SCENE(HolemapScene, "holemap");
