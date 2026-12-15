// Contrast's soundtrack: CONTRAST.XM (Clawz of Impact), played by a port of MIDAS Sound System 0.50a's XM player and
// its GUS sound device on a model of the GF1 (xmplay.*, gusdev.*, gf1.*; contrast/re/notes-music.md), driven by
// MIDAS's screen-synchronised timer (notes-music.md section 6) and rendered whole at load time.
//
// Clock: the remake's refresh r is record r of contrast/re/full.frames; the retrace of record k (line 412 of refresh
// period k) is PIT time k x FRAME + 412 x LINE (FRAME = 1,193,182 / 70.086 clocks, LINE = FRAME / 449). Music time t
// (seconds, the playback clock) is 0 at the retrace of record 19, where tmrSyncScr returns and midasPlayModule starts
// the song (notes-core.md section 9): refresh = 19 + t x kRefreshHz. pcm frame 0 sounds at the display time of record
// 19 (the start of refresh period 20), so that the picture of record k and the sound written at its retrace come
// together; every GUS write sounds at its PIT time (its timer interrupt plus the card frames the device's ramp waits
// let pass before it).
//
// The demo's cues are the module's sync commands (XM effect W): the parts read the sync value (notes-music.md
// section 7, notes-core.md section 8) and wait for it. Every row the player plays is listed with its sync value and
// the instant of the tick that played it. The demo ends when part 9 sees sync 13 (order 118 row 32): main stops the
// module right after that tick (notes-core.md section 1).
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

class ContrastExe;

struct Soundtrack {
    static constexpr double kStartRecord = 19;   // the retrace at which the song starts: t = 0
    static constexpr double kRefreshHz = 25175000.0 / (800.0 * 449.0);   // 70.0863 refreshes per second

    int rate = 48000;                 // stereo int16 interleaved
    std::vector<int16_t> pcm;         // frame 0 = music time 0 (the display time of record 19)

    // A row the player plays (the tick that reads it, tick 0 of the row).
    struct Row {
        int order, row;
        int sync;                     // the sync value after this row's tick (handle +0x50; -1 before the first W)
        double at;                    // the tick's instant on the record scale: (PIT time - 412 LINE) / FRAME, so the
                                      // retrace of record k is at = k
        double refresh;               // the first record whose retrace comes after the tick: from this record's frame
                                      // on, the main line sees the row and its sync value
    };
    std::vector<Row> rows;            // every row in time order, from order 0 row 0 to the end of the demo
    double endAt = 0;                 // the end of the demo: the instant (record scale) of the tick that sets sync 13

    // The position and sync value the main line reads at the retrace of record floor(r) ({0, 0} and -1 before the
    // first row).
    std::pair<int, int> positionAt(double r) const;
    int syncAt(double r) const;
    // The first row whose tick comes at or after `from` (record scale) and sets the sync value to v; nullptr if there
    // is none. A part's wait loop for v ends right after that tick (notes-core.md section 8).
    const Row* syncRow(int v, double from) const;

    double refreshOf(double t) const { return kStartRecord + t * kRefreshHz; }   // music time (s) -> record
    double timeOf(double r) const { return (r - kStartRecord) / kRefreshHz; }
};

// Plays CONTRAST.XM as CONTRAST.EXE does, from order 0 to the end of the demo (sync 13), and renders it: the rows, the
// GUS register stream on the card's model, the mix. Throws std::runtime_error if the module is not one MIDAS loads or
// never sets sync 13. The player runs in well under a second; the mix is computed on worker threads.
Soundtrack renderSoundtrack(const ContrastExe& exe, int rate);

// ---- for checks (tools/test_music.cpp) ----

// The whole run as CONTRAST.EXE makes it, from the device's Detect to `irqs` timer interrupts, as
// contrast/re/models/music/player.py runs it. fakeGus: the capture's fake card answers the device's reads
// (contrast/re/full.gus); else the card's model does, as on hardware.
struct MusicTrace {
    std::string gus;                  // register writes in full.gus's text format (stamp: the timer interrupt)
    std::vector<uint8_t> dram;        // the card's DRAM at the end
    struct Tick { int irq; double clock; int order, row, sync; };   // every player tick of the GMP, PIT clocks
    std::vector<Tick> ticks;
    int64_t writes = 0, passes = 0;   // register writes; passes of the ramp waits that let the card run (model)
};
MusicTrace traceMusic(const ContrastExe& exe, int irqs, bool fakeGus);
