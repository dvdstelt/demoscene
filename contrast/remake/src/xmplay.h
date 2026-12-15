// MIDAS Sound System 0.50a's XM loader (xmLoadModule 0x1badc, pattern conversion 0x1b668) and Generic Module Player
// for XM modules (gmpPlaySong 0x1d830, gmpPlay 0x1ddb4, the row 0x1e220, tick 0x1e9dc and update 0x1de38 routines,
// the commands 0x23c40..0x245c4), as CONTRAST.EXE plays CONTRAST.XM (contrast/re/notes-music.md sections 3 and 4;
// contrast/re/models/music/midas.py, which reproduces the capture's register stream). Ported from Vivid Experiment's
// remake, with Contrast's build of MIDAS: the 0x50-byte channel whose envelopes are stepped segment by segment, the
// XM branch of setPanning that passes the panning on at once, the instrument byte that restarts the envelopes at the
// segment from point 0 to point 1, 29 commands (no pattern loop, X or P), the arpeggio without the instrument check,
// and the loader's own conversion of H and E1 / E2 / EA / EB (Contrast's effect tables have 0 there).
//
// Everything is the original's integer arithmetic, quirks included: the shared info memory of the commands, the
// sample offset that adds up, tone portamento with an instrument keeping the current one, the vibrato row that keeps
// the vibrato's period, Kxx as an immediate key off. Tables are read from CONTRAST.EXE: the XM effect table 0x377c0
// and the Exy table 0x377e4 (loader), the Amiga period table 0x37bbc, the linear frequency table 0x37d6c and the
// vibrato sine 0x39ba8 (player).
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

class ContrastExe;

namespace midas {

class GusDevice;

struct Envelope {     // 0x34 bytes: numPoints, sustain, loop start, loop end (signed bytes, -1 none), 12 points
    int n = 0, sus = -1, ls = -1, le = -1;
    // as in memory, then zero bytes for the reads past the points (an ended envelope reads point n; a point index is
    // a byte, so up to point 255)
    std::array<uint8_t, 4 + 4 * 256 + 4> raw{};
    int x(int k) const;                      // point k's x as the code reads it (k = -1: the header bytes)
    int y(int k) const;
};

struct Sample {
    int handle = 0;                          // the sound device's
    uint32_t length = 0, loopStart = 0, loopEnd = 0;
    int volume = 0, panning = 0, relNote = 0, finetune = 0;
    int type = 0;                            // 0 none, 1 8-bit (16-bit is converted)
    int loop = 0, loopType = 0;              // loop 0 / 1; type 0 none, 1 forward, 2 bidirectional
};

struct Instrument {
    std::vector<uint8_t> keymap;             // 96 entries, or empty (sample 0 for every note)
    bool hasVolEnv = false, hasPanEnv = false;
    Envelope volEnv, panEnv;
    int fadeout = 0;
    std::vector<Sample> samples;             // none if no pattern uses the instrument
};

struct Pattern {
    int rows = 64;
    std::vector<uint8_t> data;               // converted (notes-music 3.1): per row entries, ended by a 0 byte
};

struct Module {
    std::string name;
    int length = 0, restart = 0, numChans = 0;
    int globalVolume = 0x40;                 // Gxx writes it here
    int speed = 6, tempo = 125;
    bool linear = false;                     // linear frequencies (else Amiga periods)
    std::vector<int> orders;
    std::vector<Pattern> patterns;
    std::vector<Instrument> instruments;
};

// 0x1badc: loads an XM module and gives every sample to the sound device (AddSample, in loader order). Throws
// std::runtime_error if the file is not an XM module MIDAS loads.
Module loadXM(std::span<const uint8_t> file, const ContrastExe& exe, GusDevice& sd);

// The Generic Module Player playing one module on channels 0..numChans-1 of the sound device.
class Player {
public:
    struct Position { int order = 0, pattern = 0, row = 0; };

    // curType: [0x698d8], the module type the GMP last worked on (0 before the first tick of the program:
    // gmpPlaySong sets the initial panning through the MOD/S3M branch).
    Player(Module& m, const ContrastExe& exe, GusDevice& sd, int& curType);

    void playSong();                         // 0x1d830
    void play();                             // 0x1ddb4: one tick
    int tempo() const { return tempo_; }     // BPM; the timer's period is 0x71ca5f0 / (40 x BPM)
    bool tempoChanged() { bool c = tempoChanged_; tempoChanged_ = false; return c; }
    // What gmpGetInformation (0x1de08) gives the demo: the position of the row read last (info +0, +4, +8, written
    // by playRow) and the sync value (handle +0x50 -> info +0x14: the last Wxx, -1 before the first).
    Position position() const { return info_; }
    int sync() const { return sync_; }
    int tick() const { return tick_; }
    bool rowRead() const { return rowRead_; }  // the last play() read a row (playRow ran)

private:
    // An envelope's state in the channel (volume: +0x22 point, +0x24 position, +0x28 value, +0x2c step, +0x40 held,
    // +0x41 new segment; panning: +0x23, +0x30, +0x34, +0x38, +0x42, +0x43).
    struct EnvState {
        int pt = 0;                          // the point the segment runs to (a byte)
        int pos = 0, val = 0, delta = 0;     // position (ticks), value (y << 8), step per tick
        int hold = 0;                        // held at a sustain point or at the end
        int fresh = 0;                       // start the segment that ends at point pt
    };
    struct Channel {                         // 0x50 bytes
        uint32_t period = 0;                 // +0x00
        int inst = -1;                       // +0x04 current instrument
        int newInst = -1;                    // +0x08 instrument of the last instrument byte
        uint32_t target = 0;                 // +0x0c tone portamento target
        uint32_t offset = 0;                 // +0x10 sample offset
        int sample = 0xff;                   // +0x14
        int sdch = 0;                        // +0x15
        int volByte = 0;                     // +0x16 volume column
        int note = 0xff;                     // +0x17
        int info = 0;                        // +0x18 last non-zero info of any command
        int vol = 0x40;                      // +0x1c
        int cmd = 0, rawInfo = 0;            // +0x1d, +0x1e
        int portaSpeed = 0;                  // +0x1f
        int vol2 = 0x40;                     // +0x20 volume used
        int pan = 0x80;                      // +0x21
        EnvState venv, penv;                 // +0x22..+0x43 (see EnvState)
        int fade = 0x10000;                  // +0x3c
        int release = 0;                     // +0x44 key off
        int retrig = 0;                      // +0x45
        int finalVol = 0;                    // +0x46
        int lastNote = 0xff;                 // +0x47
        int vibSpeed = 0, vibDepth = 0, vibPos = 0;  // +0x48..+0x4a
        int offMem = 0;                      // +0x4b
        int flags = 0;                       // +0x4c: 1 note, 2 volume, 4 instrument, 8 command, 0x10 delayed note
    };

    const Instrument& ins(int i) const;
    const Sample& sampleOf(const Instrument& in, int s) const;
    uint32_t notePeriod(int note) const;     // 0x1eafc
    uint32_t periodRate(uint32_t per) const; // 0x1ed58
    void setPeriod(int64_t per);             // 0x1ede0
    void changePeriod(int64_t per);          // 0x1ee44
    void setVolume(int v);                   // 0x1ee9c
    void setPanning(int p);                  // 0x1eeec
    void setTempo(int bpm);                  // 0x1eab4
    void newNote();                          // 0x1ef8c
    void playRow();                          // 0x1e220
    void advanceOrder();
    void tickCommands();                     // 0x1e9dc
    void update();                           // 0x1de38
    static int envelope(const Envelope& e, EnvState& s, int release);  // 0x1de82 (volume) / 0x1e005 (panning)
    void rowCommand(int cmd, int info);   // info: the shared memory (+0x18), or the row's byte in a pattern delay
    void tickCommand(int cmd, int info);
    void volumeRow(Channel& c);              // 0x244b0
    void volumeTick(Channel& c);             // 0x2452c
    void volSlide(int info);                 // 0x23d04
    void tonePortaRow();                     // 0x23f28
    void tonePortaTick(int speed);           // 0x23f0c
    void vibratoTick(int x);                 // 0x23fb4

    Module& m_;
    const ContrastExe& exe_;
    GusDevice& sd_;
    int& curType_;
    std::vector<Channel> ch_;
    Channel* cur_ = nullptr;
    Position info_;
    int pos_ = 0, pattern_ = 0, row_ = 0, loopEnd_ = 0, restart_ = 0;
    int tempo_ = 125, speed_ = 6, tick_ = 0, patDelay_ = 0, sync_ = -1;
    bool hasData_ = false;                   // +0x08 (0: read the pattern from row +0x14)
    size_t dataPos_ = 0;
    bool tempoChanged_ = false, rowRead_ = false;
};

}  // namespace midas
