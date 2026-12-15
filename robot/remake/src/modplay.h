// You Am I You Am The Robot's music player: a ProTracker MOD player with its own GUS driver in RELIGION.EXE's code32
// (0x3b224..0x3fa49, tables from 0x3b1a0), The Sea Robot of Love's player (KORSO2.EXE 0x10414..0x14bd9, the intro's
// INFOFILE credits "the player by Phantom") moved by +0x2ae10 / +0x2ae6f / +0x2ae70 with one effect added (E9x
// retrigger, 0x3eb09), ported routine by routine (robot/re/notes-music.md; mirrors robot/re/models/music/robotplay.py,
// which reproduces the capture's GUS memory full.dram, register stream full.gus and music positions full.ticks).
//
// Routines (code32 offsets; file offset in the unpacked image = 0xec0 + offset): main 0x3a6dc sets the master volume
// to 0 and calls 0x3f7a5 GUS init (16 voices, DRAM probe, timer 2 at count 0xc2), 0x3ed97 MOD load (the module in
// place at 0xdc03; 0x3f77c pan table, 0x3f5f8 PIO sample upload) and 0x3ed20 start (0x3f584); main 0x3a84f then sets
// the position to 0:0 again. At the end main calls 0x3ed87 stop (0x3f5cb) and 0x3f73a shutdown. The GUS IRQ 0x3f2ac:
// timer 2 -> 0x3f401 (0x3e24c tick: row with the effect tables 0x3e55c / 0x3e5a4, tick effects 0x3e4ee with 0x3e5e4 /
// 0x3e62c; tempo -> timer count; then voice by voice 0..15: a voice that (re)starts its sample is ramped down with the
// ramp IRQ on, and the handler waits with interrupts enabled until the nested ramp IRQ has switched the voice; 0x3f4d3
// writes frequency, pan and volume), volume ramp -> 0x3f322 (one voice: stop it, program the new sample, start it).
//
// Static data is read from the program image by address: the module 0xdc03 (0x2ab04 bytes), the base-octave periods
// 0x3b1a0, the C-2 rates 0x3b1b8, the ProTracker periods 0x3b1dc, the Amiga clock 0x3b224, the pan table 0x3b385, the
// instrument records 0x3ba60, the arpeggio clamp 0x3d992, the channel records 0x3d9a8, the 32 module bytes 4xx reads
// as its sine (0xdda8: 16-bit addressing of 0x3dda8, notes 2), the first timer count 0x3f1fa, the IRQ latches 0x3f216
// and the volume table 0x3f22a.
#pragma once
#include <cstdint>
#include <functional>
#include <vector>

#include "gf1.h"

class RobotExe;

namespace modplay {

// Timer interrupts the capture serves before main stops the music (full.gus log ticks 1..12807, position 67:38).
// Main starts the player before the first one (kStartAfter = 0), so player tick j (j = 0 reads row 0:01: main's
// position reset skips row 0:00) is timer interrupt j + 1.
constexpr int kCaptureTicks = 12807;
constexpr int kStartAfter = 0;

struct Position {
    int order = 0, row = 0, countdown = 0;  // [0x3d985], [0x3d982], [0x3d981]
    bool operator==(const Position&) const = default;
};

// One interrupt of a capture's log (the `irq` lines of full.gus): kind 't' (timer) or 'r' (ramp), service time.
struct CaptureIrq {
    char kind = 't';
    double time = 0;
};

struct Options {
    // Program time of the GUS init: timer 2 starts with count 0xc2 then (the capture: 3.003305 s).
    double initTime = 0;
    // Schedule: the capture's service times of every interrupt (the check; the stop after the last), or
    // tickTime: player tick j served at tickTime[j] (or at its timer overflow when that is within 1.5 us, or later),
    // every ramp IRQ at its ramp end (+ 0.1 us, as the emulator raises it); the stop at stopTime, or at the timer
    // overflow after the last tick if stopTime < 0.
    const std::vector<CaptureIrq>* capture = nullptr;
    const std::vector<double>* tickTime = nullptr;
    double stopTime = -1;
    // [0x3d99c] at card time t (main sets 0 before the init; the first part fades it in, the last part out); null:
    // the image's value (63).
    std::function<int(double)> master;
    int otherRead = 0;  // what the GF1 answers for a read of register select 0x09 (the emulator: 0)
};

struct Run {
    std::vector<double> timerEvent;  // per timer interrupt (log tick n = index + 1): its overflow (card time, s)
    std::vector<double> timerServed; // the time its handler ran
    std::vector<double> timerDone;   // the time its handler returned: after the last ramp IRQ its voice loop waited for
                                     // (0x3f4b6), timerServed when the tick started no note (handler time is 0)
    std::vector<Position> pos;       // the position after it
    Position prestart;               // the position before the first player tick (main's 0:0, countdown 1)
    double stopTime = 0;   // the stop 0x3ed87 and the shutdown 0x3f73a (no sound after them)
    uint32_t dramEnd = 0;  // end of the uploaded samples
    int irqs = 0;          // interrupts served
    int early = 0;         // interrupts served more than 1.5 us before their event (the schedule disagrees)
    int late = 0;          // interrupts served more than 1.5 us after their event
    double maxLate = 0;
    int notes = 0;         // note starts read from the pattern (not tone portamento)
    int retriggers = 0;    // E9x restarts (0x3eb09)
    int ramps = 0;         // ramp-downs waited for
};

// Runs main's music start (0x3a6dc: the GUS init 0x3f7a5 at card time opt.initTime, the module load 0x3ed97
// (instantly), the start 0x3ed20, then main's position reset 0x3a84f), the interrupts of the schedule, the stop
// 0x3ed87 and the shutdown 0x3f73a, on `card`. Throws std::runtime_error when the program image is not what the
// player expects.
void run(const RobotExe& exe, gus::Card& card, const Options& opt, Run& out);

// The tick 0x3e24c alone (the positions do not depend on the card or on time): the position after each of `ticks`
// player ticks from main's start on, whether the tick read a row, and the timer-2 count the tick writes.
void songPositions(const RobotExe& exe, int ticks, std::vector<Position>& pos, std::vector<uint8_t>& newRow,
                   std::vector<uint8_t>& count);

}  // namespace modplay
