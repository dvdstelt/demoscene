// The running order: HYPER.exe's script (168 entries of 28 bytes at 0x453aa0, run by the main loop 0x4004e4) placed
// on the remake's clock, and the parts it starts and ends (hyper/re/NOTES.md "The main loop", notes-core.md "The main
// loop and the script", PARTS.md).
//
// The original's main loop: iteration c waits for the refresh counter [0x45dba0] to become c (the retrace of refresh
// period 431 + c, line 490 of 525), calls the part's frame routine, the writer's per-frame draw and the end of frame,
// then runs every script entry whose position (order * 64 + row) the music has reached. The position is read at the
// iteration's start, so an entry's effect is drawn from the next iteration on. The picture of iteration c is record
// c + 432 of the capture (record scale: on screen from r = c + 432 to c + 433).
//
// The remake reads the position at the retrace that starts the iteration (record scale 430.933 + c). In the capture the
// read comes earlier or later by up to a refresh, depending on how long the previous frame took, so an entry runs one
// iteration earlier or later there than here in some places (hyper/remake/README.md, "Known differences").
#pragma once
#include <cstdint>
#include <string>
#include <vector>

class HyperExe;
struct Soundtrack;

namespace hyper {

constexpr uint32_t kScript = 0x453aa0;      // the script: {order, row, type, routine, arg1, arg2, arg3} x int32
constexpr uint32_t kWriter = 0x4052c4;      // writer(cmd, a, b): the routine of the writer's type-3 entries
constexpr double kFirstRecord = 432;        // the record that shows iteration 0's picture: record = c + 432
constexpr double kReadOffset = 430.0 + 490.0 / 525.0;   // iteration c reads the music position at this + c

// A script entry and the iteration that runs it (after drawing its own frame).
struct ScriptEntry {
    int index;
    int order, row, pos;                    // pos = order * 64 + row
    int type;                               // 0: routine(); 1: routine(arg1); 2: routine(arg1, arg2); 3: routine(arg1,
                                            // arg2, arg3) (jump table 0x400024)
    uint32_t routine;
    int32_t arg[3];
    int iteration;                          // the iteration that runs it
    double record() const { return iteration + kFirstRecord + 1; }   // the first record drawn after it
};

// A run of a part: from the script entry that starts it to the one that starts the next part.
struct Segment {
    std::string scene;                      // the scene name (src/scenes/<scene>.cpp)
    int part = 0;                           // the run's number in PARTS.md (1 = space2 ... 20 = metamap)
    uint32_t routine = 0;                   // the start-up or set-up routine that starts this run
    uint32_t frame = 0;                     // the part's frame routine
    double start = 0, end = 0;              // records [start, end): the pictures this run shows
    double stop = 0;                        // the record after the last picture its frame routine drew (end, or the
                                            // part's end entry when no frame routine runs until the next part)
    int base = 0;                           // the iteration in which the part's counter [0x45db9c] was 0: counter of
                                            // iteration c = c - base (a run that resumes a part keeps its base)
    int entry = 0;                          // the script entry that starts the run
};

class Timeline {
public:
    bool build(const HyperExe& exe, const Soundtrack& music, std::string* err);
    const std::vector<ScriptEntry>& script() const { return script_; }
    const std::vector<Segment>& segments() const { return segments_; }
    const Segment* segmentAt(double r) const;
    double end() const { return end_; }     // the record after the last picture (the script's end marker)
    // The first iteration whose position read has reached script position `pos` (order * 64 + row).
    int iterationOf(int pos) const;
    // The iteration whose picture record r shows (fractional: r - 432).
    static double iteration(double r) { return r - kFirstRecord; }

private:
    const Soundtrack* music_ = nullptr;
    std::vector<ScriptEntry> script_;
    std::vector<Segment> segments_;
    double end_ = 0;
};

}  // namespace hyper
