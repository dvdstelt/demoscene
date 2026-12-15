// The intro's clocks (robot/re/notes-core.md section 5, notes-music.md section 8): the record grid in its two video
// modes, when the player's ticks are served, when each part starts and ends, and the master volume's fades. All of it
// is computed from the song (music.h songTicks) and the parts' rules; it reproduces the capture's part changes
// (PARTS.md) on a real PC's timing.
//
// - Program time 0 is the GUS init (main 0x3a6dc), where the soundtrack starts; the capture's program time is the
//   remake's + 3.003305 s (its prompts and set-ups before the music depend on the CPU).
// - Records keep the capture's numbers: record k is the picture at the end of refresh k (robot/re/full.frames), shown
//   on the monitor during refresh k + 1. Refresh 211 starts 7.268 ms after the GUS init (the capture); every refresh
//   lasts the length of the mode it ends in: mode A (parts 1, 4, 6, 7: 808 x 524 at 25.175 MHz, 16.818 ms, retrace at
//   line 442) or mode X (parts 2, 3, 5: 800 x 527, 16.747 ms, retrace at line 490). Main switches the mode in the
//   refresh X in which a part ends; that refresh already has the new mode's length (as in the emulator).
// - GUS timer 2 overflows every (256 - count) x 320 us from the init (count 0xc2, from the overflow after row 1:00's
//   tick 0xc4); player tick j is the j-th interrupt served. A part's timer calibration keeps interrupts off from its
//   install to the end of the second retrace after it: the first overflow in that window is served at its end, a second
//   one is lost (the GUS latches one IRQ).
// - Part p's callback c runs at the retrace of refresh F + c - 1; record F + n shows the frame drawn after n callbacks
//   (one frame per refresh: the remake draws every refresh).
// - A part ends at the first exit test that reads its exit position (once per drawn frame, at a fixed place in its
//   loop, notes-core.md 5.4); the frame (and its test) of a refresh whose retrace the main loop misses is not drawn.
//   It misses it when the player's interrupt handler, which waits inside for the GUS volume ramps of its new notes,
//   runs across the retrace's two lines. Then main calls the next part, whose set-up takes as long as in the capture
//   before it installs its timer.
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "music.h"

class RobotExe;

constexpr double kDotClock = 25175000.0;
constexpr double kLenA = 808.0 * 524.0 / kDotClock;   // 16.817954 ms (59.46 Hz)
constexpr double kLenX = 800.0 * 527.0 / kDotClock;   // 16.746773 ms (59.71 Hz)
constexpr double kLen13h = 800.0 * 449.0 / kDotClock; // 14.268 ms: mode 13h of the set-ups (records before 211)
constexpr int kLinesA = 524, kLinesX = 527;
constexpr double kRetraceA = 442.0, kRetraceX = 490.0;   // the callbacks' line (the retrace start, 2 lines long)
constexpr int kFirstRecord = 211;                        // the first record in mode A (part 1's set-up)
constexpr double kFirstRecordTime = 0.007268;           // its start after the GUS init (the capture)

struct PartSchedule {
    std::string scene;     // src/scenes name
    uint32_t entry = 0;    // the routine main calls (code32)
    bool modeX = false;    // its screen: mode X 320x240 (else mode A 320x200)
    int enter = 0;         // the refresh in which main calls it: the previous part's exit refresh X
    int first = 0;         // F: the refresh of its first callback; record F + n shows the frame after n callbacks
    int end = 0;           // its own exit refresh X: from that record on the next part's set-up shows
};

// The refresh grid: refresh k starts at start(k) (program time) and lasts len(k).
struct RecordClock {
    int first = kFirstRecord;      // refresh with the first stored start
    std::vector<double> t;         // start of refresh first + i
    std::vector<uint8_t> modeX;    // 1: refresh first + i is in mode X
    double start(double k) const;  // the start of refresh floor(k), plus the fraction of its length
    double len(int k) const;
    int lines(int k) const { return isModeX(k) ? kLinesX : kLinesA; }
    bool isModeX(int k) const;
    double at(int k, double line) const { return start(k) + line / lines(k) * len(k); }  // refresh k, scan line
    double refreshAt(double time) const;   // the fractional refresh at program time `time` (inverse of start)
};

struct IntroSchedule {
    MusicSchedule music;
    std::vector<PartSchedule> parts;
    RecordClock clock;
    int exitRefresh = 0;   // the refresh in which the intro stops the music and sets text mode
    // The parts' timer calibrations (program time): interrupts off from `first` to `second`, part by part.
    std::vector<std::pair<double, double>> holds;
    // The music position (order * 64 + row) at program time t (-1 before the first tick).
    int positionAtTime(double t) const;
    // The record shown at program time t (record k is scanned out during refresh k + 1) and the program time at
    // which record r (fractional) is shown.
    double recordAt(double t) const { return clock.refreshAt(t) - 1.0; }
    double timeOfRecord(double r) const { return clock.start(r + 1.0); }

    const SongTicks* song = nullptr;
};

// `busy[j]`: how long player tick j's interrupt handler runs after it is served (it waits for the volume ramps of the
// tick's new notes), in seconds; empty: no handler time (then no retrace is missed).
IntroSchedule buildSchedule(const RobotExe& exe, const SongTicks& song, const std::vector<double>& busy);
