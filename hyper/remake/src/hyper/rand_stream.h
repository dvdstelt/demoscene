// The original's one rand() sequence (0x40b182: Watcom's LCG, seed [0x4557f4]) as the whole program shares it: in
// every pass of the main loop the part's frame routine, the writer's per-frame draw 0x405a48 and the end of frame
// 0x40c6fc call it in turn, and metamap's start-up in its script entry (hyper/re/notes-writer.md "Replaying it"). The
// writer's model (writer.cpp) replays the sequence from the capture's seed at start-up, pass by pass on the capture's
// schedule: a part that calls rand() registers its calls here in its init(), and steps its state later from the seed
// its frame routine started with in each pass (seedAt).
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace hyper {

struct RandStream {
    // The calls of a part's frame routine in pass `pass` (before the writer's draw), from `seed`, which they leave at
    // the seed after the last call. Called for every pass of the part's runs, in order, once.
    using FrameCalls = std::function<void(int pass, uint32_t& seed)>;
    // The calls of a start-up routine (in the pass that runs its script entry, after the frame).
    using StartCalls = std::function<void(uint32_t& seed)>;

    std::map<std::string, FrameCalls> frames;   // by scene name
    std::map<uint32_t, StartCalls> starts;      // by start-up routine
    std::vector<uint32_t> seeds;                // per pass: the seed at its frame-routine call

    uint32_t seedAt(int pass) const { return pass >= 0 && size_t(pass) < seeds.size() ? seeds[size_t(pass)] : 0; }
};

}  // namespace hyper
