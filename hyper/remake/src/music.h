// Hyperventilation's soundtrack: Hypermmx.xm (Lebeau and Yolque), played by a port of MIDAS Sound System 0.7 beta 1's
// XM player (GMP) and its "Gravis Ultrasound Sound Device v4.10" on a model of the GF1 (xmplay.*, gusdev.*, gf1.*;
// hyper/re/notes-music.md), driven by MIDAS's screen-synchronised timer (notes-music.md section 6) and rendered whole
// at load time.
//
// Clock: the remake's refresh r is record r of hyper/re/full.frames (59.94 per second: the 320x240 VESA modes are
// line-doubled 640x480 modes, 25.175 MHz / (800 x 525)). Record k is on screen from program time (k + 1) / 59.94048 s,
// the start of refresh period k + 1; the retrace of period p (inVR, where the counters change) is at line 490 of 525.
// Music time t (seconds, the playback clock) is 0 at the display start of record 431 (program time 432 / 59.94048
// = 7.20715 s), the first record with a music position (notes-core.md "The clock"): refresh = 431 + t x kRefreshHz.
// pcm frame 0 sounds at t = 0; every GUS write sounds at its PIT time (its timer interrupt plus the card frames the
// device's ramp waits let pass before it).
//
// The demo's cues are the module's positions (the script runs by order x 64 + row) and its sync commands (XM effect
// W: the music callback keeps the last value of a tick; the main loop handles one per iteration). Every row the
// player plays is listed with the instant of the tick that played it, and every sync value with the instant of its
// tick. The demo ends at order 50 row 60 (the script's end marker; the song's F00 at 50:63 is never reached).
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

class HyperExe;

struct Soundtrack {
    static constexpr double kStartRecord = 431;                         // t = 0: the display start of record 431
    static constexpr double kRefreshHz = 25175000.0 / (800.0 * 525.0);  // 59.94048 refreshes per second

    int rate = 48000;                 // stereo int16 interleaved
    std::vector<int16_t> pcm;         // frame 0 = music time 0

    // A row the player plays (the tick that reads it, tick 0 of the row).
    struct Row {
        int order, row;
        int sync;                     // the sync value the callback holds after this row's tick (-1 before the first)
        double at;                    // the tick's instant on the record scale: record k is on screen from at = k
                                      // (the start of refresh period k + 1, program time (k + 1) / kRefreshHz s)
    };
    std::vector<Row> rows;            // every row in time order, from order 0 row 0 to the end of the demo

    // A sync value (XM effect W) as the music callback 0x400d2c receives it: the value and its tick's instant (record
    // scale). Several W in one tick give one callback with the value notes-music.md says (the last one wins).
    struct Sync {
        int value;
        double at;
    };
    std::vector<Sync> syncs;
    double endAt = 0;                 // the tick that reaches order 50 row 60 (record scale)

    double playAt = 0;                // the instant (record scale) MIDASplayModule starts the song: from here on
                                      // MIDASgetPlayStatus reports order 0 row 0, before the first row is played
                                      // (record 431 of the capture is the first with a position)

    // The position MIDASgetPlayStatus reports at instant `at` (record scale): the last row whose tick came at or
    // before it, {0, 0} from playAt until the first row, {-1, -1} before playAt.
    std::pair<int, int> positionAt(double at) const;
    // order * 64 + row of positionAt(at), -1 before playAt (the script's key).
    int scriptPosAt(double at) const;

    double refreshOf(double t) const { return kStartRecord + t * kRefreshHz; }   // music time (s) -> record
    double timeOf(double r) const { return (r - kStartRecord) / kRefreshHz; }
};

// Plays Hypermmx.xm as HYPER.exe does, from order 0 to the end of the demo, and renders it: the rows, the sync values,
// the GUS register stream on the card's model, the mix. Throws std::runtime_error if the module is not the one MIDAS
// loads. The player runs in well under a second; the mix is computed on worker threads.
Soundtrack renderSoundtrack(const HyperExe& exe, int rate);

// ---- for checks (tools/test_music.cpp) ----

// The whole run as HYPER.exe makes it, from the device's Detect to `irqs` timer interrupts, as
// hyper/re/models/music/player.py runs it. fakeGus: the capture's fake card answers the device's reads
// (hyper/re/full.gus); else the card's model does, as on hardware.
struct MusicTrace {
    std::string gus;                  // register writes in full.gus's text format (stamp: the timer interrupt)
    std::vector<uint8_t> dram;        // the card's DRAM at the end
    struct Tick { int irq; double clock; int order, row, sync; };   // every player tick of the GMP, PIT clocks
    std::vector<Tick> ticks;
    int64_t writes = 0, passes = 0;   // register writes; passes of the ramp waits that let the card run (model)
};
MusicTrace traceMusic(const HyperExe& exe, int irqs, bool fakeGus);
