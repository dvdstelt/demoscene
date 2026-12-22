// Fashion's soundtrack: the module of overlay file 00, played by a port of main's player (vrfplay.*) on a model of the
// Gravis Ultrasound (gf1.*), and rendered whole at load time. fashion/re/notes-music.md.
//
// Clock: music time, in seconds. 0 is the first timer interrupt of the card after main starts the player (0x6132), and
// frame 0 of the pcm. Program time (the time column of fashion/re/dump/full.ticks) = music time + kProgramStart.
//
// The player does not depend on the parts, but main stops it, moves it and starts it again (struct Cues): it is paused
// while the first parts are loaded, and the end part pauses it, sets another position and lets it go on.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "vrfplay.h"

class FashionExe;

struct Soundtrack {
    // Program time of music time 0, measured in the capture (its first `irq t` line in full.gus).
    static constexpr double kProgramStart = 0.438075;

    // What main does to the player, in music time: the capture's program times (known to the refresh, 17 ms, and to the
    // tick) minus kProgramStart.
    struct Cues {
        double begin = 0.5659 - kProgramStart;       // 0xdd3: main lets the player run and sets the first row 30 ticks later
        double endPause = 221.880 - kProgramStart;     // 0x1ebc7, the end part: the player stops, its voices go on
        double endPosition = 223.320 - kProgramStart;  // 0x1ed05: the next row is 0x20 of order 0x61
        double endResume = 223.406 - kProgramStart;    // 0x1ed42: the player runs again
        double stop = 231.430 - kProgramStart;         // 0xe93: main stops the music
    };

    int rate = 48000;
    std::vector<int16_t> pcm;              // stereo, interleaved; frame 0 = music time 0
    double length = 0;                     // seconds: when main stops the music

    struct Row { int order, row; double at; };         // a row that is played (0..63), and the instant of its tick
    std::vector<Row> rows;

    // What the parts read at an instant: [0x63fe] order, [0x63ff] row (one more than the row that plays, 1..64; 0 before
    // the first), [0x6404] speed, [0x6405] ticks left.
    using Position = vrf::Position;
    Position positionAt(double seconds) const;

    struct Change { double at; Position position; };
    std::vector<Change> changes;           // every change of the position's variables, in time order
};

// Plays and renders the soundtrack. Throws std::runtime_error if the module is damaged.
Soundtrack renderSoundtrack(const FashionExe& exe, int rate);

// For tools/test_music.cpp: the run without the rendering, with the card's log in the format of full.gus.
struct MusicTrace {
    std::string log;
    std::vector<uint8_t> memory;           // the card's, 1 MB
    std::vector<Soundtrack::Change> changes;
    int ticks = 0;                         // timer interrupts
};
MusicTrace traceMusic(const FashionExe& exe);
