// Demo framework: render context, scene registry, clocks, the running order, picture drawing, and the frame: the part,
// the writer's overlay and the end of frame (hyper/re/PORT.md is the porters' guide to all of it).
//
// Time: everything is in screen refreshes of the original, counted as in hyper/re/full.frames: refresh k is record k
// of the capture, on screen from program time (k + 1) / 59.94048 s (the 320x240 VESA modes are line-doubled 640x480
// modes: 25.175 MHz / (800 x 525)). The original's main loop draws one picture per pass: a pass waits for the
// refresh counter [0x45dba0] to change (to c, its iteration), calls the part's frame routine, the writer's per-frame
// draw 0x405a48 and the engine's end of frame 0x40c6fc, and runs the script (hyper/re/notes-core.md "The main loop").
// The remake follows the capture's schedule of passes (hyper/timeline.h, frame_steps.h): the counter of each pass, the
// refreshes since the previous one and the record from which its picture is shown. The parts animate from their
// counter [0x45db9c] (refreshes since the part's start-up), from [0x498944] (refreshes since the previous frame / 70)
// and from the music position. The remake's clock is fractional: a scene is asked for the frame at, say, record
// 6000.37; Ctx::iteration gives the iteration on screen there (the capture's pass at a whole record, linear between
// two pictures), counter(r) the part's counter; state the original steps once per drawn frame is stepped at the
// capture's passes (Ctx::frameAt, with their dt; replayed after a backwards seek) and blended by the fraction.
//
// Playback, --start, --shots, --video and --bench use seconds of music time t (t = 0 at the display start of record
// 431, music->refreshOf(t)); --refshots renders records of the capture directly.
//
// Screen: the original draws a 320x200 true-colour picture (0x00RRGGBB) in the middle of a 320x240 mode, shown here at
// 4:3. The remake renders a 4:3 frame of any size into ctx.out: colours are display-space floats (an 8-bit value v is
// v / 255; no sRGB conversion). "Picture coordinates" mean x 0..320 (left to right) and y 0..200 (top to bottom) over
// the whole frame, so the pixel (x, y) of the original covers [x, x+1] x [y, y+1].
#pragma once
#include <climits>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <typeindex>
#include <vector>

#include "hyper/rand_stream.h"
#include "hyper/timeline.h"
#include "pictures.h"
#include "render.h"

class HyperExe;
struct Soundtrack;
struct Ctx;

struct Scene {
    virtual ~Scene() = default;
    // Once at start-up with the GL context current: read the data from the release, build textures, tables, meshes.
    virtual void init(Ctx&) {}
    // Draw the part's picture at record `r` (fractional) into ctx.out (already bound, viewport set, cleared to
    // black). ctx.seg is the run being drawn (the part, its records, its counter's base). Must be a pure function of
    // `r` as far as the viewer can tell: the player seeks, and shots / videos render arbitrary records in any order.
    // Stepped state steps at the capture's passes (Ctx::frameAt). The writer's overlay and the end of frame are drawn over it by the framework.
    virtual void render(Ctx& c, double r) = 0;
};

using SceneFactory = std::function<Scene*()>;
std::map<std::string, SceneFactory>& sceneRegistry();
struct SceneRegistrar {
    SceneRegistrar(const char* name, SceneFactory f) { sceneRegistry()[name] = std::move(f); }
};
// In a scene's .cpp: REGISTER_SCENE(Space2Scene, "space2");
#define REGISTER_SCENE(cls, name) static SceneRegistrar s_reg_##cls(name, [] { return (Scene*)new cls; })

enum class Blend { None, Alpha, Add, Screen, Multiply, Premul, Max, Min, Subtract };
void setBlend(Blend b);

constexpr double kRefreshHz = 25175000.0 / (800.0 * 525.0);  // 59.94048 refreshes per second
constexpr double kPartSeconds = 1.0 / 70.0;                    // the program's "seconds" per refresh ([0x498944])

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

// What the framework draws over the part: the writer's per-frame draw 0x405a48 (photographs, lyric cards, names,
// titles, colour flashes and noise) and the end of frame 0x40c6fc (box blur, white flash, line jitter), both driven
// by the script and the music's sync values (src/hyper/overlay.*; hyper/re/notes-writer.md, notes-core.md). The
// framework creates one and calls it after the scene of every frame.
struct Overlay {
    virtual ~Overlay() = default;
    virtual void init(Ctx&) {}
    // Draw the writer's layer at record r over ctx.out, then apply the end of frame to ctx.out.
    virtual void render(Ctx& c, double r) = 0;
    // The zoom pulse the end of frame sets for the next frame's camera: the factor [0x455a88] the camera update 0x415128
    // multiplies the field of view by (1 while no pulse runs; notes-core.md "Frame-wide effects").
    virtual double zoom(const Ctx&, double r) const { (void)r; return 1.0; }
};
// Defined in src/hyper/overlay.cpp (a placeholder that draws nothing until the writer is ported).
std::unique_ptr<Overlay> makeOverlay();

struct Ctx {
    int w = 0, h = 0;                      // frame size (4:3)
    const HyperExe* exe = nullptr;         // the original's program image, Hyper.dat's files and the module
    const Soundtrack* music = nullptr;     // the rendered soundtrack and the song's positions (music.h)
    const hyper::Timeline* timeline = nullptr;   // the script and the parts' runs (hyper/timeline.h)
    Target* out = nullptr;                 // the target the current scene draws into (bound when render() is called)

    // ---- the run being drawn (set before render())
    const hyper::Segment* seg = nullptr;
    // The iteration (the counter [0x45dba0] of the main-loop pass) whose picture record r shows, fractional: the
    // capture's pass at the record that first shows it, linear in between (Timeline::iteration); within a run, held
    // at the run's last pass after it.
    double iteration(double r) const {
        double x = timeline ? timeline->iteration(r) : r - hyper::kFirstRecord;
        if (seg && timeline) x = std::min(x, double(timeline->passes()[size_t(seg->lastPass)].c));
        return x;
    }
    // The part's counter [0x45db9c] in that iteration (fractional): iteration(r) - seg->base. 1 in the run's first
    // picture when the start-up took no refresh.
    double counter(double r) const { return seg ? iteration(r) - seg->base : iteration(r); }
    // The pass on screen at record r for a part that steps state per drawn frame: the pass, the refreshes since its
    // counter (0 .. the next pass's dt) and that as a fraction of the way to the next pass (0 at the run's last pass).
    struct FrameAt {
        int pass = 0;
        double refreshes = 0;
        double frac = 0;
    };
    FrameAt frameAt(double r) const;
    // The instant (record scale) of the music position read that the picture at record r sees: main's read of the
    // pass on screen, linear between two passes (meta1 and ball2 read [0x45db78] / [0x45db80]).
    double readAt(double r) const { return timeline->readAt(iteration(r)); }
    // The record whose picture is the one the pass `back` passes before the one on screen at r drew, at the same
    // fraction of the way (piikit2's feedback and tvfin's screens show the previous frame).
    double previousFrame(double r, int back = 1) const;
    // The original's rand() sequence, shared by the parts, the writer and the end of frame (hyper/rand_stream.h).
    hyper::RandStream* rands = nullptr;

    // The capture's record shown at refresh r (for checks).
    int captureRecord(double r) const { return int(std::floor(r)); }

    // ---- pictures (pictures.h): the original's pixels, or a redraw (art/<name>.png) or upscale (art/tex_<name>).
    bool art() const { return pictures && pictures->useArt(); }

    // Borrow a scratch target: same size as the frame times `scale`, RGBA16F unless fmt says otherwise.
    TargetPool::Lease temp(bool depth = false, float scale = 1.0f, GLenum fmt = GL_RGBA16F);
    TargetPool::Lease tempSized(int w, int h, bool depth = false, GLenum fmt = GL_RGBA16F);
    // Render another scene at record r into `target` for run `s` (a placeholder if that scene is not built). The
    // writer's overlay is not drawn.
    void renderScene(const std::string& name, const hyper::Segment* s, double r, Target& target);
    bool hasScene(const std::string& name) const;
    // Render the whole frame at record r (the part, the overlay and the end of frame, as the screen shows it) into
    // `target`: for the parts that read the previous frame (piikit2's feedback, tvfin's TV screens). Nested calls
    // deeper than `maxDepth` draw black.
    void renderFrame(double r, Target& target, int maxDepth = 3);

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
    Overlay* overlay = nullptr;
    bool drawOverlay = true;               // false: --no-overlay (the zoom pulse stays)
    std::map<std::type_index, std::shared_ptr<void>> shared_;
    TargetPool pool;
    std::map<std::string, std::unique_ptr<Scene>>* scenes = nullptr;
    int depth = 0;
};

class Demo {
public:
    struct Options {
        std::string artDir;   // the redraws (empty: none)
        bool art = true;      // false: --original-art
        bool overlay = true;  // false: --no-overlay, for comparing a part with its model
    };
    bool init(const HyperExe& exe, const Soundtrack& music, int w, int h, const Options& o, std::string* err);
    void resize(int w, int h);
    // Render the frame at record r into the internal target and return it.
    const Target& render(double r);
    double length() const { return timeline_.end(); }   // record at which the demo ends
    const hyper::Segment* segmentAt(double r) const { return timeline_.segmentAt(r); }
    const char* sceneAt(double r) const { const hyper::Segment* s = segmentAt(r); return s ? s->scene.c_str() : ""; }
    const hyper::Timeline& timeline() const { return timeline_; }
    void release();
    Ctx ctx;

private:
    std::map<std::string, std::unique_ptr<Scene>> scenes_;
    std::unique_ptr<Overlay> overlay_;
    hyper::Timeline timeline_;
    hyper::RandStream rands_;
    PictureStore pictures_;
    Target frame_;
    Options opt_;
};
