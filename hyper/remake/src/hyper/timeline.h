// The running order: HYPER.exe's script (168 entries of 28 bytes at 0x453aa0, run by the main loop 0x4004e4) placed
// on the capture's main-loop schedule (frame_steps.h), and the parts it starts and ends (hyper/re/NOTES.md "The main
// loop", notes-core.md "The main loop and the script", PARTS.md).
//
// The original's main loop: a pass reads the music position and handles the sync value that came, waits until the
// refresh counter [0x45dba0] differs from the previous pass's value (the retrace of refresh period 431 + c, line 490
// of 525, makes it c), calls the part's frame routine (which draws the part and the writer) and the end of frame, and
// then runs every script entry whose position (order * 64 + row) its read has reached; the next pass begins at once.
// The machine of the capture drew 0.56 to 1.0 frames per refresh, so a pass's counter c grows by 1 to 3 refreshes
// and its picture comes on screen 0 to 3 refreshes after the record c + 432. The remake follows that schedule pass by
// pass (Pass): an entry runs in the pass the capture ran it in, a part's first picture is the capture's record, and
// between two passes the picture is evaluated at the fraction of the way (Timeline::iteration).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

class HyperExe;
struct Soundtrack;

namespace hyper {

constexpr uint32_t kScript = 0x453aa0;      // the script: {order, row, type, routine, arg1, arg2, arg3} x int32
constexpr uint32_t kWriter = 0x4052c4;      // writer(cmd, a, b): the routine of the writer's type-3 entries
constexpr double kFirstRecord = 432;        // record c + 432 is the first that can show the picture of iteration c
constexpr double kReadOffset = 430.0 + 490.0 / 525.0;   // [0x45dba0] becomes c at record scale kReadOffset + c

// One pass of the capture's main loop (frame_steps.h).
struct Pass {
    int c = 0;              // [0x45dba0] at its frame-routine call: its iteration
    int dt = 0;             // [0x498948] = [0x45dba0] - the previous pass's c: refreshes since the previous frame
    double read = 0;        // record scale of its position read and sync handling (before its wait)
    double shown = 0;       // the first record that shows its picture
};

// A script entry and the pass that runs it (after drawing its own frame).
struct ScriptEntry {
    int index;
    int order, row, pos;                    // pos = order * 64 + row
    int type;                               // 0: routine(); 1: routine(arg1); 2: routine(arg1, arg2); 3: routine(arg1,
                                            // arg2, arg3) (jump table 0x400024)
    uint32_t routine;
    int32_t arg[3];
    int pass = 0;                           // the pass that runs it: the first whose read has reached pos
    int iteration = 0;                      // that pass's counter c
    double record = 0;                      // the first record that shows a picture drawn after it
};

// A run of a part: from the script entry that starts it to the one that starts the next part.
struct Segment {
    std::string scene;                      // the scene name (src/scenes/<scene>.cpp)
    int part = 0;                           // the run's number in PARTS.md (1 = space2 ... 20 = metamap)
    uint32_t routine = 0;                   // the start-up or set-up routine that starts this run
    uint32_t frame = 0;                     // the part's frame routine
    double start = 0, end = 0;              // records [start, end): the pictures this run shows
    double stop = 0;                        // the record after the last picture its frame routine drew (end, or less
                                            // when an end entry stops the frame routine before the next part)
    int firstPass = 0, lastPass = 0;        // the passes whose frame routine is this part's (inclusive)
    int base = 0;                           // the counter [0x45dba0] at which the part's counter [0x45db9c] was 0
                                            // (frame_steps.h, from the capture): counter = c - base (a run that
                                            // resumes a part keeps its base)
    int entry = 0;                          // the script entry that starts the run
};

class Timeline {
public:
    bool build(const HyperExe& exe, const Soundtrack& music, std::string* err);
    const std::vector<ScriptEntry>& script() const { return script_; }
    const std::vector<Segment>& segments() const { return segments_; }
    const Segment* segmentAt(double r) const;
    double end() const { return end_; }     // the record after the last picture (the script's end marker)

    // The capture's passes, in order.
    const std::vector<Pass>& passes() const { return passes_; }
    // The last pass whose counter is at most x (0 before the first).
    int passOf(double x) const;
    // The iteration on screen at record r, fractional: c_j at the record that first shows pass j's picture, and
    // linear between two pictures shown (so that a record shows exactly what the capture shows, and the time between
    // two records runs evenly from one picture to the next).
    double iteration(double r) const;
    // The record at which iteration(record) = x.
    double recordOf(double x) const;
    // The record scale instant of the position read that the frame of fractional iteration x sees (linear between
    // two passes' reads).
    double readAt(double x) const;

private:
    const Soundtrack* music_ = nullptr;
    std::vector<ScriptEntry> script_;
    std::vector<Segment> segments_;
    std::vector<Pass> passes_;
    std::vector<double> knotR_, knotX_;     // (record, iteration) of the pictures the capture shows
    double end_ = 0;
};

}  // namespace hyper
