// The player of Fashion's module (overlay file 00, "Een Vaag Roulerende Mod", the group's own VRF format) and its Gravis
// Ultrasound code, as main has them in 0x3a4a..0x7cc8 (fashion/re/notes-music.md):
//
//   vrf::Module   the loader 0x3a4a: header, order list, events, tracks, instruments, samples
//   vrf::Player   the card's set-up (0x49bc, 0x4618, 0x4819), the sample upload (0x3d8c), the start (0x6132), the timer
//                 interrupt (0x5e09) with the tick (0x64e9), and the stop (0x6316)
//
// The player does everything the original's code does, including the effects the song does not use, on a gus::Card
// (fashion/re/models/music/fuzz.py compares the two on random modules). All tables are read from the program at their
// addresses.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

class FashionExe;
namespace gus { class Card; }

namespace vrf {

constexpr int kRows = 64;

// An event (5 bytes in the file): a note (0 none, 1 the lowest, 0xff key off), an instrument (0 none), an effect and its
// parameter, and the volume column.
struct Event { uint8_t note, instrument, effect, param, volume; };

// A sample's header (0x11 bytes) and the address in the card's memory the upload gives it ([+0x11]).
struct Sample {
    uint32_t length, loopStart, loopLength;
    uint8_t volume;
    int8_t finetune;
    uint8_t pan;            // 0 left .. 128 centre .. 255
    uint8_t type;           // bit 0 loop, bit 1 bidirectional, bit 7 16-bit data (not used)
    int8_t relativeNote;
    uint32_t address;
    std::span<const uint8_t> data;   // delta coded
};

// An envelope of an instrument: up to 12 points at +0x101 (volume) or +0x131 (panning).
struct Envelope {
    static constexpr int kPoints = 12;
    std::array<uint16_t, kPoints> x;   // ticks
    std::array<uint8_t, kPoints> y;    // 0..64
    uint8_t count, sustain, loopStart, loopEnd;
    bool on, hasSustain, hasLoop;    // the flags at +0x169
};

// An instrument (0x170 bytes).
struct Instrument {
    std::array<uint8_t, 256> sampleOf;   // the sample of note n: the byte at n + 1
    Envelope volume, panning;
    uint16_t fadeout;                    // +0x16e, per tick after a key off, of 0x8000
};

struct Module {
    int orders, channels, restart, speed, tempo;    // tempo in beats per minute
    std::vector<uint16_t> orderList;                // orders x channels track numbers
    std::vector<Event> events;
    std::vector<uint16_t> tracks;                   // 64 event numbers per track
    std::vector<Instrument> instruments;
    std::vector<Sample> samples;

    const Event& event(int order, int row, int channel) const;
};

// Reads the module. Throws std::runtime_error if it is not one the original loads.
Module loadModule(std::span<const uint8_t> file);

// The position variables main keeps at 0x63fe..0x6405, which the parts read.
struct Position {
    uint8_t order = 0;      // [0x63fe]
    uint8_t row = 0;        // [0x63ff]: the row that is read next: one more than the row that plays, 1..64
    uint8_t speed = 0;      // [0x6404]: ticks per row
    uint8_t ticksLeft = 0;  // [0x6405]: ticks until the next row is read
};

class Player {
public:
    Player(const FashionExe& exe, const Module& module, gus::Card& card);

    void setUpCard();       // 0x49bc: find the card, reset it, program its interrupt and DMA latches, reset it again
    void upload();          // 0x3d8c, 0x424b: the samples, decoded, to the card's memory
    void start();           // 0x6132: the variables, the channels, the card's timer 2. The player starts paused
    void timerInterrupt();  // 0x5e09 with timer 2's bit set
    void stop();            // 0x6316: the timer off, the card reset

    // What main writes to the player's variables.
    void setPaused(bool p) { paused_ = p; }                       // [0x5dff]
    void setTicksLeft(uint8_t n) { position_.ticksLeft = n; }     // [0x6405]
    void setOrderRow(uint8_t order, uint8_t row) { position_.order = order; position_.row = row; }   // [0x63fe], [0x63ff]

    const Position& position() const { return position_; }
    uint8_t timerCount() const { return timerCount_; }            // [0x5e04]: what the next interrupt puts in register 0x47
    // The row this interrupt read, if it read one: its order and row.
    bool rowRead() const { return rowRead_; }
    int playedOrder() const { return playedOrder_; }
    int playedRow() const { return playedRow_; }

private:
    // One envelope of a channel while it plays.
    struct EnvelopeState {
        uint16_t tick = 0;                 // [+0x4a] / [+0x59]
        uint8_t point = 0;                 // [+0x4c] / [+0x5b]: the next point's number
        uint16_t value = 0;                // [+0x4d] / [+0x5c]: 8.8
        uint16_t step = 0;                 // [+0x56] / [+0x65]: per tick, 8.8
        bool changed = false;              // [+0x4f] / [+0x5e]
        uint8_t hold = 0;                  // [+0x50] / [+0x5f]: 1 = waits at the sustain point, 2 = the key is off
    };
    // A channel's record (0x73 bytes from 0x4f9f; the offsets are from there).
    struct Channel {
        bool on = false;                   // [+0x00]
        uint8_t trigger = 0;               // [+0x01]: bit 0 a note, bit 1 an instrument
        uint8_t volume = 0, lastVolume = 0;          // [+0x02], [+0x04]
        uint8_t panRegister = 0;           // [+0x03]
        uint8_t effect = 0, param = 0;     // [+0x07], [+0x08]: the parameter is the last one that was not 0
        uint32_t target = 0, period = 0, glide = 0;  // [+0x0b], [+0x0f], [+0x13]: 64 per half tone
        uint32_t frequency = 0;            // [+0x17]: the card's register 1
        uint32_t glideSpeed = 0;           // [+0x20]
        uint8_t countdown = 0, countdownFrom = 0;    // [+0x24], [+0x25]
        uint32_t address = 0, offset = 0;  // [+0x26], [+0x2a]
        uint32_t last = 0, loopStart = 0, loopLength = 0;   // [+0x2e] (the length less 1), [+0x32], [+0x36]
        uint8_t type = 0;                  // [+0x3a]
        uint8_t sampleVolume = 0;          // [+0x3b]
        int8_t finetune = 0;               // [+0x3c]
        uint8_t pan = 0;                   // [+0x3d]
        uint8_t volumeColumn = 0;          // [+0x3e]
        uint8_t note = 0;                  // [+0x40]
        uint8_t instrument = 0;            // [+0x43]
        uint8_t sample = 0;                // [+0x46]
        EnvelopeState volumeEnvelope, panEnvelope;
        bool refresh = false;              // [+0x58]: never set
        uint16_t fade = 0;                 // [+0x67]: of 0x8000
        bool keyOff = false;               // [+0x6b]
    };

    void resetCard();                                         // 0x4618
    void programLatches();                                    // 0x4819
    void tick();                                              // 0x64e9
    void readRow();                                           // 0x6524
    void nextOrder();                                         // 0x653e
    void readEvent(Channel& c, const Event& e);               // 0x65d6..0x6870
    void setInstrument(Channel& c, uint8_t number);           // 0x6639
    void rowVolumeColumn(Channel& c, uint8_t v);              // 0x67fb
    void rowEffect(Channel& c, uint8_t effect, uint8_t param);          // the table at 0x6875
    void rowExtended(Channel& c, uint8_t param);              // the table at 0x692d
    void tickEffects();                                       // 0x7010
    void tickEffect(Channel& c, uint8_t effect, uint8_t param);         // the table at 0x7242
    void tickExtended(Channel& c, uint8_t param);             // 0x71d3
    void glideToTarget(Channel& c, uint8_t speed);            // 0x70f3
    void slideVolume(Channel& c, uint8_t param);              // 0x7172, 0x71a2
    void setPeriod(Channel& c, uint32_t period);              // 0x70a2 and its copies
    void envelopes();                                         // 0x72fa
    void volumeEnvelope(Channel& c);                          // 0x73c4
    void panEnvelope(Channel& c);                             // 0x750c
    void updateCard();                                        // 0x7981
    void updatePan(Channel& c);                               // 0x79b6
    void startSample(const Channel& c);                       // 0x7a6f, 0x7ad4
    void rampVolume(const Channel& c);                        // 0x7be8
    void setAddress(int high, uint32_t address);              // the pairs of registers 2/3, 4/5, 0xa/0xb
    static uint32_t finalVolume(const Channel& c);            // 0x7791
    uint32_t frequencyOf(uint32_t period) const;              // 0x6ec0
    uint8_t panEnvelopeLoopPoint(int instrument) const;       // 0x75bc

    const FashionExe& exe_;
    const Module& module_;
    gus::Card& card_;
    std::vector<uint32_t> frequencies_;                       // 0x1f370, scaled by 0x6132
    std::vector<int8_t> finetunes_;                           // the samples' [+0xd], which effect E5 changes
    std::vector<Channel> channels_;
    int voices_ = 32;                                         // [0x4358]
    Position position_;
    uint8_t timerCount_ = 0;                                  // [0x5e04]
    uint8_t breakRow_ = 0, loopRow_ = 0, loopCount_ = 0;      // [0x6400], [0x6402], [0x6403]
    bool breakRowSet_ = false;                                // [0x6401]
    bool started_ = false;                                    // [0x6406]
    bool paused_ = true;                                      // [0x5dff]: 1 in the file, and 0x5f94 sets it
    bool rowRead_ = false;
    int playedOrder_ = 0, playedRow_ = 0;
};

}  // namespace vrf
