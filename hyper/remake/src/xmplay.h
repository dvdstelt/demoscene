// MIDAS Sound System 0.7 beta 1's XM loader (loadxm.c: xmLoadModule 0x421520, pattern conversion 0x421190) and its
// Generic Module Player for XM modules (gmplayer.c: gmpPlaySong 0x41ec90, gmpPlay 0x41f28c, update 0x41f334, playRow
// 0x41fa6c, tickCommands 0x4201d4, setTempo 0x4202e8, notePeriod 0x420334, periodToRate 0x42059c, setPeriod 0x420624,
// changePeriod 0x42065c, setVolume 0x42068c, setPanning 0x4206dc, newNote 0x420758; gmpcmds.c: the commands
// 0x433cd0..0x4348b3), as HYPER.exe plays Hypermmx.xm (hyper/re/notes-music.md sections 3 and 4). Routine by routine
// after hyper/re/models/music/midas07.py, which reproduces every register write of hyper/re/full.gus and was checked
// tick by tick against the original gmpPlay in unicorn (gmptest.py).
//
// Everything is the original's integer arithmetic, quirks included: the per-command info memory, the handlers that
// read the row's raw info, the instrument byte with a tone portamento keeping the current instrument, the vibrato row
// that keeps the vibrato's period, Kxx as an immediate key off, E2y's tiny porta up (period - (y >> 2)), envelopes
// interpolated from a position (the panning envelope reading point n past its end), the fadeout at twice the XM
// value, the auto-vibrato, setPanning that only stores the XM panning (update() passes it on every tick).
//
// Tables are read from HYPER.exe at their addresses: the XM effect table 0x45a72c and the Exy table 0x45a750
// (loader), the info memory flags 0x45a700, the Amiga period table 0x459850, the linear frequency table 0x459a00, the
// vibrato sine 0x45c6f0, the auto-vibrato sine 0x45a600, the Rxy factor / change tables 0x45c710 / 0x45c720, and the
// XM command handler tables 0x45c840 (row) and 0x45c8c8 (tick), whose handler addresses select the port's handlers.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

class HyperExe;

namespace midas {

class GusDevice;

struct Envelope {     // 0x34 bytes: numPoints, sustain, loop start, loop end (signed bytes, -1 none), 12 points
    int n = 0, sus = -1, ls = -1, le = -1;
    // as in memory, then zero bytes for the reads past the points (a point index is a byte, so up to point 255)
    std::array<uint8_t, 4 + 4 * 256 + 4> raw{};
    int x(int k) const;                      // point k's x as the code reads it (k = -1: the header bytes)
    int y(int k) const;
};

struct Sample {
    int handle = 0;                          // the sound device's (0: none)
    uint32_t length = 0, loopStart = 0, loopEnd = 0;
    int volume = 0, panning = 0, relNote = 0, finetune = 0;
    int type = 0;                            // 0 none, 1 8-bit, 2 16-bit (kept 16-bit for the GUS)
    int loop = 0, loopType = 0;              // loop 0 / 1; type 0 none, 1 forward, 2 bidirectional
};

struct Instrument {
    std::vector<uint8_t> keymap;             // 96 entries, or empty (sample 0 for every note)
    bool hasVolEnv = false, hasPanEnv = false;
    Envelope volEnv, panEnv;
    int fadeout = 0;                         // +0x30
    int vibType = 0, vibSweep = 0, vibDepth = 0, vibRate = 0;  // +0x34..+0x37: the auto-vibrato
    std::vector<Sample> samples;             // none if no pattern uses the instrument
};

struct Pattern {
    int rows = 64;
    std::vector<uint8_t> data;               // converted (notes-music 3.1): per row entries, ended by a 0 byte
};

struct Module {
    std::string name;
    int length = 0, restart = 0, numChans = 0;
    int globalVolume = 0x40;                 // +0x35 (the play handle copies it)
    int speed = 6, tempo = 125;
    bool linear = false;                     // linear frequencies (else Amiga periods)
    std::vector<int> orders;
    std::vector<Pattern> patterns;
    std::vector<Instrument> instruments;
};

// 0x421520: loads an XM module and gives every sample to the sound device (AddSample, in instrument / sample order,
// after the whole file is read). Throws std::runtime_error if the file is not an XM module MIDAS loads.
Module loadXM(std::span<const uint8_t> file, const HyperExe& exe, GusDevice& sd);

// The Generic Module Player playing one module on channels 0..numChans-1 of the sound device (one play handle).
class Player {
public:
    struct Position { int order = 0, pattern = 0, row = 0; };

    Player(Module& m, const HyperExe& exe, GusDevice& sd);

    void playSong();                         // 0x41ec90 gmpPlaySong(module, -1, -1, -1, -1, channels from 0)
    void play();                             // 0x41f28c: one tick
    int tempo() const { return tempo_; }     // BPM ([0x56a924]); the timer's period is 0x71ca5f0 / (40 x BPM)
    // setTempo ran since the last call (gmpSetUpdRateFunct's callback, tmrSetUpdRate, would have been called)
    bool tempoChanged() { bool c = tempoChanged_; tempoChanged_ = false; return c; }
    // What gmpGetInformation (0x41f2f0) gives the demo: the position of the row read last (info +0, +4, +8, written
    // by playRow when it starts a row; gmpPlaySong's start before the first) and the sync value (handle +0x54: the
    // last Wxx, -1 before the first).
    Position position() const { return info_; }
    int sync() const { return sync_; }
    int tick() const { return tick_; }
    bool rowRead() const { return rowRead_; }  // the last play() ran playRow
    // The demo's music sync callback (handle +0x50, MIDASsetMusicSyncCallback 0x40b108): the W row handler 0x4346c8
    // calls it at once with (value, position, row).
    std::function<void(int, int, int)> onSync;

private:
    struct Channel {                         // 0x74 bytes (notes-music 4.1); unset fields are 0 (a fresh heap)
        int64_t period = 0;                  // +0x00
        int inst = -1;                       // +0x04 current instrument
        int newInst = -1;                    // +0x08 instrument of the last instrument byte
        int64_t target = 0;                  // +0x0c tone portamento target
        int64_t offset = 0;                  // +0x10 sample offset
        int sample = 0xff;                   // +0x14
        int sdch = 0;                        // +0x15
        int volCol = 0;                      // +0x16 volume column (kept after its row)
        int note = 0xff;                     // +0x17
        std::array<int, 0x22> mem{};         // +0x1c: the last non-zero info of each command
        int vol = 0x40;                      // +0x40
        int cmd = 0, info = 0;               // +0x41, +0x42 (the row's raw info)
        int portaSpeed = 0;                  // +0x43
        int vol2 = 0x40;                     // +0x44 volume used
        int vdone = 0, pdone = 0;            // +0x45, +0x46 envelope held at its sustain point
        int pan = 0;                         // +0x48 0..255
        int vpos = 0, ppos = 0;              // +0x4c, +0x50 envelope positions
        int fade = 0;                        // +0x54 fadeout volume (0x10000 full)
        int keyoff = 0;                      // +0x58
        int retrig = 0;                      // +0x59
        int finalVol = 0;                    // +0x5a
        int lastNote = 0xff;                 // +0x5b
        int vibSpeed = 0, vibDepth = 0, vibPos = 0;  // +0x5c..+0x5e
        int offMem = 0;                      // +0x5f
        int64_t realPeriod = 0;              // +0x60 the period sent (vibrato and arpeggio included)
        int64_t finalPeriod = 0;             // +0x64 with the auto-vibrato
        int avDepth = 0, avPos = 0;          // +0x68 (<< 8), +0x6c
        int loopRow = 0, loopCount = 0;      // +0x6d, +0x6e
        int volSlideMem = 0;                 // +0x6f
        int flags = 0;                       // +0x70: 1 note, 2 volume, 4 instrument, 8 command, 0x10 delayed note
    };

    const Instrument& ins(int i) const;
    const Sample& sampleOf(const Instrument& in, int s) const;
    int keymapSample(const Instrument& in, int note) const;
    int64_t notePeriod(int note) const;      // 0x420334
    uint32_t periodRate(int64_t per) const;  // 0x42059c
    int64_t clampPeriod(int64_t per) const;  // unsigned compares: a negative period becomes the maximum
    void setPeriod(int64_t per);             // 0x420624
    void changePeriod(int64_t per);          // 0x42065c
    void setVolume(int v);                   // 0x42068c
    void setPanning(int p);                  // 0x4206dc
    void setTempo(int bpm);                  // 0x4202e8
    void newNote();                          // 0x420758
    void playRow();                          // 0x41fa6c
    void advanceOrder();
    void tickCommands();                     // 0x4201d4
    void update();                           // 0x41f334
    int infoMem(int cmd) const;              // 0x45a700: 1 = info 0 takes the command's memory
    static int envValue(const Envelope& e, int pos, bool lastIsNMinus1);   // 0x41f334's interpolation
    static void envStep(const Envelope& e, int& pos, int& done, int keyoff);
    void rowCommand(int cmd, int info);      // by the handler address in 0x45c840
    void tickCommand(int cmd, int info);     // by the handler address in 0x45c8c8
    void volumeRow(Channel& c);              // 0x4347a0
    void volumeTick(Channel& c);             // 0x43481c
    void volSlide(int info);                 // 0x433d9c
    void tonePortaRow();                     // 0x434160
    void tonePortaCore(int speed);           // 0x434144
    void vibratoCore(int info);              // 0x4341dc

    Module& m_;
    const HyperExe& exe_;
    GusDevice& sd_;
    std::array<uint32_t, 0x22> rowTable_{}, tickTable_{};  // the handlers' addresses
    std::array<uint8_t, 0x22> memFlags_{};
    std::vector<Channel> ch_;
    Channel* cur_ = nullptr;
    Position info_;
    int pos_ = 0, pattern_ = 0, row_ = 0, loopEnd_ = 0, restart_ = 0;
    int tempo_ = 0, speed_ = 6, tick_ = 0, patDelay_ = 0, sync_ = -1, globalVolume_ = 0x40;
    bool hasData_ = false;                   // +0x08 (0: find row +0x14 in pattern +0x10)
    size_t dataPos_ = 0;
    bool tempoChanged_ = false, rowRead_ = false;
};

}  // namespace midas
