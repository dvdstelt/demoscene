// Demo framework: render context, scene registry, clocks, the running order and picture drawing (fashion/re/PORT.md is the
// porters' guide to all of it).
//
// Time: `r` counts refreshes of the original's 320x200 mode (25.175 MHz / (800 x 449) = 70.0863 Hz) since the program
// started, so r = program time in seconds x kRefreshHz, and it is fractional. The program's timer interrupt, which the
// parts' animation counts ([0x7ccd]), is a little slower: kTimerHz, 70.002 Hz. Record k of the capture (fashion/re/dump/full.frames) is on screen
// from r = its time in full.ticks x kRefreshHz; that is k itself until the first 320x256 picture, whose mode has another
// refresh rate. A scene is asked for the picture at, say, r = 3000.37: at the start of a record it shows what the
// capture shows there, and between two pictures it moves evenly from one to the next.
//
// Playback, --start, --shots, --video and --bench use seconds of music time t: 0 is the player's first interrupt, program
// time Soundtrack::kProgramStart. --refshots takes r.
//
// Screen: the original draws 320x200 (or 320x256, 640x480) pixels in 256 colours, shown at 4:3. The remake renders a 4:3
// frame of any size into ctx.out: colours are display-space floats (a 6-bit palette value v is v / 63; no sRGB
// conversion). "Picture coordinates" mean x 0..320 (left to right) and y 0..200 (top to bottom) over the whole frame, so the
// pixel (x, y) of the original covers [x, x+1] x [y, y+1].
#pragma once
#include <climits>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <typeindex>
#include <vector>

#include "fashion/timeline.h"
#include "pictures.h"
#include "render.h"

class FashionExe;
struct Soundtrack;
struct Ctx;

struct Scene {
    virtual ~Scene() = default;
    // Once at start-up with the GL context current: read the data from the program, build textures, tables, meshes.
    virtual void init(Ctx&) {}
    // Draw the part's picture at `r` into ctx.out (already bound, viewport set, cleared to black). ctx.part is the part
    // being drawn. Must be a pure function of `r` as far as the viewer can tell: the player seeks, and shots / videos
    // render any instant in any order. It is called from the part's start (main calls it) to the next part's start.
    virtual void render(Ctx& c, double r) = 0;
};

using SceneFactory = std::function<Scene*()>;
std::map<std::string, SceneFactory>& sceneRegistry();
struct SceneRegistrar {
    SceneRegistrar(const char* name, SceneFactory f) { sceneRegistry()[name] = std::move(f); }
};
// In a scene's .cpp: REGISTER_SCENE(LogoScene, "p03");
#define REGISTER_SCENE(cls, name) static SceneRegistrar s_reg_##cls(name, [] { return (Scene*)new cls; })

enum class Blend { None, Alpha, Add, Screen, Multiply, Premul, Max, Min, Subtract };
void setBlend(Blend b);

// Whole steps and the fraction of a clock: n = floor(x).
struct Steps {
    int n;
    double frac;
};
inline Steps stepsOf(double x) {
    double f = std::floor(x);
    return {int(f), x - f};
}

// Deterministic stepped simulation that follows a fractional clock.
//   stepper.advance(x, reset, step): makes sure step(n) has run for every whole n with first <= n <= floor(x), in
//   order; after a backwards seek it calls reset() and replays from `first`. Returns floor(x).
struct TickStepper {
    int first = 0;
    int done = INT_MIN;
    template <class Reset, class Step>
    int advance(double x, Reset&& reset, Step&& step) {
        int target = int(std::floor(x));
        if (done == INT_MIN || target < done) { reset(); done = first - 1; }
        while (done < target) step(++done);
        return target;
    }
};

// Scratch render targets borrowed from a pool (safe across nested rendering).
class TargetPool {
public:
    struct Lease {
        Target* t = nullptr;
        bool* busy = nullptr;
        Lease() = default;
        Lease(Target* t_, bool* b) : t(t_), busy(b) {}
        Lease(Lease&& o) noexcept : t(o.t), busy(o.busy) { o.t = nullptr; o.busy = nullptr; }
        Lease& operator=(Lease&& o) noexcept { release(); t = o.t; busy = o.busy; o.t = nullptr; o.busy = nullptr; return *this; }
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        ~Lease() { release(); }
        void release() { if (busy) *busy = false; t = nullptr; busy = nullptr; }
        Target* operator->() const { return t; }
        Target& operator*() const { return *t; }
    };
    Lease get(int w, int h, bool depth, GLenum fmt);
    void clear();

private:
    struct Entry { Target t; bool depth; GLenum fmt; bool busy; };
    std::vector<std::unique_ptr<Entry>> entries_;
};

struct Ctx {
    int w = 0, h = 0;                      // frame size (4:3)
    const FashionExe* exe = nullptr;       // the original's program image and the overlay's files
    const Soundtrack* music = nullptr;     // the rendered soundtrack and the song's positions (music.h)
    const fashion::Timeline* timeline = nullptr;   // when each part runs (fashion/timeline.h)
    const fashion::Part* part = nullptr;   // the part being drawn (set before render())
    Target* out = nullptr;                 // the target the current scene draws into (bound when render() is called)

    // The instant (r) from which the player's position is at or past (order, row), as the parts compare it: [0x63fe] > order,
    // or equal with [0x63ff] >= row. A part that polls the position sees it at its next frame.
    double musicAt(int order, int row) const;

    // ---- pictures (pictures.h): a redraw (art/<name>.png) or an upscale (art/tex_<name>).
    bool art() const { return pictures && pictures->useArt(); }

    // Borrow a scratch target: same size as the frame times `scale`, RGBA16F unless fmt says otherwise.
    TargetPool::Lease temp(bool depth = false, float scale = 1.0f, GLenum fmt = GL_RGBA16F);
    TargetPool::Lease tempSized(int w, int h, bool depth = false, GLenum fmt = GL_RGBA16F);
    // Render another part's picture at r into `target` (a placeholder if that scene is not built): for a part that starts
    // on the picture the one before it left on the screen.
    void renderScene(const std::string& name, double r, Target& target);
    bool hasScene(const std::string& name) const;

    // ---- 2D helpers. Coordinates are picture coordinates (see top of file); the current blend mode is used.
    Mat4 pictureProj() const;  // picture coordinates -> clip space (y down), for your own geometry
    void drawTexture(GLuint tex, float x, float y, float w, float h, float alpha = 1.0f, float u0 = 0, float v0 = 0,
                     float u1 = 1, float v1 = 1, Vec3 tint = Vec3(1, 1, 1));
    void drawTarget(const Target& t, float alpha = 1.0f);
    void rect(float x, float y, float w, float h, Vec3 color, float alpha = 1.0f);
    void clear(Vec3 color = Vec3(0, 0, 0));
    // Text in a 5x7 pixel font (for placeholders and debugging): `size` = picture units per font pixel.
    void text(float x, float y, float size, const std::string& s, Vec3 color);

    // One shared instance of T per context, created on first use as T(ctx) (for the core library: textures, tables
    // and shaders that several scenes use). Created with the GL context current.
    template <class T> T& shared() {
        auto& p = shared_[std::type_index(typeid(T))];
        if (!p) p = std::make_shared<T>(*this);
        return *static_cast<T*>(p.get());
    }

    // Owned by Demo.
    Shader imageShader, flatShader;
    PictureStore* pictures = nullptr;
    std::map<std::type_index, std::shared_ptr<void>> shared_;
    TargetPool pool;
    std::map<std::string, std::unique_ptr<Scene>>* scenes = nullptr;
};

class Demo {
public:
    struct Options {
        std::string artDir;   // the redraws and upscales (empty: none)
        bool art = true;      // false: --original-art
        bool censor = false;  // --censor: the pictures with nude figures as a mosaic
    };
    bool init(const FashionExe& exe, const Soundtrack& music, int w, int h, const Options& o, std::string* err);
    void resize(int w, int h);
    // Render the frame at r into the internal target and return it.
    const Target& render(double r);
    double length() const { return timeline_.end(); }   // r at which the demo ends
    const char* sceneAt(double r) const { const fashion::Part* p = timeline_.partAt(r); return p ? p->scene.c_str() : ""; }
    const fashion::Timeline& timeline() const { return timeline_; }
    void release();
    Ctx ctx;

private:
    std::map<std::string, std::unique_ptr<Scene>> scenes_;
    fashion::Timeline timeline_;
    PictureStore pictures_;
    Target frame_;
};
