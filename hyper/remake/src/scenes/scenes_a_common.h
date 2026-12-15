// Shared pieces of the 3D parts dmoykk2, hallu and piikit2 (hyper/re/notes-scenes-a.md sections 2, 6 and 7): the runs
// of a part as iterations, the particle emitters of hallu (0x4018e8) and piikit2 (0x402544) with their rand() calls,
// the stepped particle state with the history piikit2's feedback needs, and a light's position at a keyframe (the
// light part of the scene update 0x414148). Header only, so that each part builds on its own (HYPER_PARTS).
#pragma once
#include <climits>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "demo.h"
#include "hyper/engine.h"

namespace scenes_a {

namespace eng = hyper::eng;

// A run of a part as the iterations whose frames it draws, and the rand() seed the capture had at its first frame.
struct Run {
    int first = 0, last = 0;   // iterations, inclusive
    int base = 0;              // the part's counter is iteration - base
    uint32_t seed = 0;
};

// The runs of `scene` in the running order, in time order, with the seeds `seeds` (one per run, in the same order;
// missing ones 0).
inline std::vector<Run> runsOf(const Ctx& c, const std::string& scene, const std::vector<uint32_t>& seeds) {
    std::vector<Run> runs;
    for (const hyper::Segment& s : c.timeline->segments()) {
        if (s.scene != scene) continue;
        Run r;
        r.first = int(std::lround(c.iteration(s.start)));
        r.last = int(std::lround(c.iteration(s.stop))) - 1;
        r.base = s.base;
        r.seed = runs.size() < seeds.size() ? seeds[runs.size()] : 0;
        runs.push_back(r);
    }
    return runs;
}

inline const Run* runAt(const std::vector<Run>& runs, int iteration) {
    for (const Run& r : runs)
        if (iteration >= r.first && iteration <= r.last) return &r;
    return nullptr;
}

// A light's position at a keyframe, as Scene::update gives it (0x428e50), without updating the whole scene.
inline Vec3 lightPos(const eng::Light& L, double frame) {
    return L.tracks.pos.empty() ? L.base : L.tracks.pos.vec(frame);
}

// The emitters' parameters (code constants of 0x4018e8 and 0x402544; notes-scenes-a.md 6.3, 7.4).
struct Emitter {
    double perRefresh;    // particles per refresh: n = trunc(dt * perRefresh)
    double base[3];       // colour R, G, B
    double spread;        // colour spread: (rand() % 1000) * spread * 0.002 - spread, times 128
    bool square;          // piikit2: born on a 1000 x 1000 square at y = -1000; hallu: at the system's position
    double mass0;         // s = (rand() & 0xffff) / 65536 + mass0
    double life;          // refreshes
    double size0;         // size = (rand() % 1000) * 0.005 + size0
};

// The rand() calls one particle takes: 3 colour, 2 position (piikit2), 3 velocity, mass, size.
inline int randPerParticle(const Emitter& e) { return e.square ? 10 : 8; }

// One emission of a refresh (dt = 1): the emitter's loop, newest particles first, while the system has room.
inline void emit(eng::ParticleSystem& ps, const Emitter& e, eng::WatcomRand& rnd) {
    int n = int(1.0 * e.perRefresh);
    for (int i = 0; i < n && ps.count() < ps.max; i++) {
        eng::Particle p;
        double rgb[3];
        for (int k = 0; k < 3; k++) {
            double v = (rnd() % 1000) * e.spread * 0.002 - e.spread;
            rgb[k] = std::fmin(255.0, std::fmax(0.0, std::trunc(v * 128.0 + e.base[k])));
        }
        p.colour = Vec3(float(rgb[0]), float(rgb[1]), float(rgb[2]));
        if (e.square) {
            float x = float(rnd() % 1000 - 500);
            float z = float(rnd() % 1000 - 500);
            p.pos = Vec3(x, -1000.0f, z);
        } else {
            p.pos = ps.pos;
        }
        float v[3];
        for (float& c : v) c = float((rnd() % 1000) * 0.01 - 5.0);
        p.vel = Vec3(v[0], v[1], v[2]);
        float s = float((rnd() & 0xffff) / 65536.0 + e.mass0);
        p.mass = s;
        p.inv = 1.0f / s;
        p.life = p.left = float(e.life);
        p.size = float((rnd() % 1000) * 0.005 + e.size0);
        ps.add(p);
    }
}

// A part's stepped state after step n (one step per iteration), as TickStepper steps it from the first run's start,
// with copies of the states of the last few steps and a checkpoint every kEvery steps. piikit2's feedback renders the
// frames r - 5 .. r - 1 and then r, so the state is asked for up to five steps behind the last one in every frame:
// those come from the copies instead of a replay from the start; a seek backwards replays at most kEvery - 1 steps.
// The state of a step depends on nothing but the step, so every copy stays valid.
template <class State>
class StepHistory {
public:
    static constexpr int kEvery = 64;
    static constexpr int kRecent = 6;

    void setFirst(int first) {
        stepper_ = TickStepper{};
        stepper_.first = first;
        saved_.clear();
    }

    // The state after every step k <= x (k >= first). init(state) makes the state before the first step,
    // step(state, k) runs step k.
    template <class Init, class Step>
    const State& at(double x, Init&& init, Step&& step) {
        int target = int(std::floor(x));
        if (stepper_.done != INT_MIN && target < stepper_.done) {
            auto it = saved_.upper_bound(target);
            if (it != saved_.begin()) {
                --it;
                state_ = it->second;
                stepper_.done = it->first;
            }
        }
        stepper_.advance(
            x, [&] { init(state_); },
            [&](int k) {
                step(state_, k);
                if (k % kEvery == 0) saved_[k] = state_;
            });
        int done = stepper_.done;
        saved_[done] = state_;
        for (auto it = saved_.begin(); it != saved_.end();) {
            bool keep = it->first % kEvery == 0 || std::abs(it->first - done) <= kRecent;
            it = keep ? std::next(it) : saved_.erase(it);
        }
        return state_;
    }

private:
    TickStepper stepper_;
    State state_;
    std::map<int, State> saved_;
};

}  // namespace scenes_a
