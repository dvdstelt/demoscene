// You Am I You Am The Robot's soundtrack (dune's 8-channel MOD at code32 0xdc03 of RELIGION.EXE): the intro's
// ProTracker player on its GUS driver (modplay.*) and a model of the GUS (gf1.*), rendered whole at load time
// (robot/re/notes-music.md).
//
// Clock (notes-music.md section 8): main initialises the GUS just before the first part and starts the player at
// once; the player ticks on GUS timer 2, independently of the screen: 19.84 ms per tick at tempo 125 (count 0xc2),
// 19.2 ms at tempo 132 (count 0xc4, from row 1:00 on), each count taking effect one overflow after the tick that
// writes it. The parts follow its position. What the player does at a tick does not depend on when the tick comes,
// only the master volume [0x3d99c] (main's 0, the first part's fade in, the last part's fade out) does. So the song is
// first run for its positions (songTicks), schedule.cpp works out when each tick is served (the grid from the GUS
// init, the ticks the parts' timer calibrations hold off) and when the parts change, and renderSoundtrack plays the
// song at those times.
//
// Program time is the schedule's (schedule.h: 0 at the GUS init; the capture's time is program time + 3.003305 s);
// the card starts at MusicSchedule::initTime, and pcm frame 0 sounds at program time 0. The playback clock (music time
// t, seconds) is program time. Records and refreshes are schedule.h's (IntroSchedule::recordAt, timeOfRecord,
// positionAtTime, RecordClock): the intro's two video modes make refreshes unequal.
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

class RobotExe;

// The song tick by tick, from the player (player tick j = 0 is the first tick, which reads row 0:01: main's position
// reset 0x3a84f skips row 0:00; the capture's interrupt n = j + 1).
struct SongTicks {
    std::vector<int> pos;           // order * 64 + row as [0x3d985] / [0x3d982] read after tick j (the order copy
                                    // [0x3d986] that the last part reads equals [0x3d985] in every row played)
    std::vector<uint8_t> newRow;    // 1 where tick j reads a row (its countdown ran out)
    std::vector<uint8_t> count;     // the timer-2 count tick j writes (0xc2, from row 1:00 0xc4): the GF1 loads it at
                                    // the overflow after tick j's, so it sets the period from that overflow to the
                                    // next ((256 - count) x 320 us)
};
// Runs the player's tick 0x3e24c for `ticks` ticks from main's start (no sound; the positions do not depend on time).
// Throws std::runtime_error if the program image is not what the player expects.
SongTicks songTicks(const RobotExe& exe, int ticks);

// When the player's ticks are served and what the master volume is (schedule.cpp).
struct MusicSchedule {
    double initTime = 0;                        // program time (s) of the GUS init (main 0x3a6dc): timer 2 starts
    std::vector<double> tickTime;               // program time (s) at which player tick j is served
    std::vector<std::pair<double, int>> master; // (program time, [0x3d99c]) from then on; 0 before the first entry
                                                // (main 0x3a6e9 sets 0 before the GUS init)
    double stopTime = 0;                        // program time at which main stops the music (0x3ed87)
};

struct Soundtrack {
    int rate = 48000;                 // stereo int16 interleaved
    std::vector<int16_t> pcm;         // from program time 0
    double endTime = 0;               // program time (s) at which the intro ends (text mode)

    // Every row the song plays, in order: its start (the program time of its tick) and its position.
    std::vector<double> rowTime;
    std::vector<int> rowPos;
    // The tick schedule and the song (for the parts and the timeline).
    MusicSchedule schedule;
    SongTicks song;

    int positionAtTime(double programTime) const;   // order * 64 + row then (-1 before the first row)
    // The program time of the first row at or after position `pos` (order * 64 + row) that starts at or after
    // program time `after` (+inf if none).
    double timeOfPosition(int pos, double after = -1e9) const;
};

// How long player tick j's interrupt handler runs after it is served, in seconds: its voice loop (0x3f401) ramps each
// new note's voice down and busy-waits (0x3f4b6) for that ramp's IRQ before it goes on, so the handler returns at the
// service of the last ramp IRQ it waited for (0 when the tick starts no note; the instructions themselves take no
// time here). The player runs on the card's model at the schedule's tick times and master volume, without recording
// or mixing (the ramps start from the voices' volumes, which depend on the master volume). One entry per tick of
// `song`; ticks after sch.stopTime or beyond sch.tickTime get 0. For buildSchedule's `busy`. Throws
// std::runtime_error if the program image is not what the player expects.
std::vector<double> handlerTimes(const RobotExe& exe, const SongTicks& song, const MusicSchedule& sch);

// Renders the soundtrack: the song played at the schedule's tick times on the GF1 model, from program time 0 to the
// stop, at `rate` frames per second. Fills pcm, rowTime / rowPos, schedule and song.
//
// The player (modplay.cpp) runs on the card's model (gf1.cpp) from the GUS init at sch.initTime: player tick j at
// sch.tickTime[j] (not before its timer overflow), every volume-ramp IRQ at its ramp end (the timer interrupt waits
// for it, so a new note starts 0.7..1.65 ms after the tick per new note on a lower or equal voice), the master volume
// [0x3d99c] as sch.master gives it at each volume write, and the stop and shutdown at
// sch.stopTime. Every register write is recorded with its time and applies from the first output frame at or after
// it; the GF1 model then renders the 16 voices at the output rate with the card's pitch (+31.7 cents), ramps and
// timing. The voices' state is advanced once through the song without output to take a snapshot every block of
// frames, and the blocks are mixed in parallel from their snapshots, so the result does not depend on the number of
// threads. The mix passes a 5 Hz one-pole high-pass (the card's AC-coupled line output) and is normalised so that its
// peak is at -1 dBFS. Throws std::runtime_error if the program image is not what the player expects.
Soundtrack renderSoundtrack(const RobotExe& exe, const SongTicks& song, const MusicSchedule& sch, int rate);

// For checks (tools/test_music.cpp): the mix before the high-pass and the normalisation, interleaved stereo float
// (1.0 = one voice at full scale and gain 1, hard panned).
struct MixSpec {
    double rate = 48000;            // output frames per second
    double origin = 0;              // program time of output frame 0 (earlier writes apply at frame 0)
    bool stopAtOverflow = false;    // stop at the timer overflow after the last tick (robotplay.py --wav) instead of
                                    // at sch.stopTime
    uint32_t voices = 0xffffffffu;  // the GF1 voices mixed (bit v = voice v = channel v)
};
struct MusicMix {
    std::vector<float> pcm;           // interleaved stereo from spec.origin to the stop
    double peak = 0;                  // max |sample|
    std::vector<double> timerServed;  // program time of timer interrupt n (index n - 1)
    double stopTime = 0;
};
MusicMix renderMix(const RobotExe& exe, const MusicSchedule& sch, const MixSpec& spec);
