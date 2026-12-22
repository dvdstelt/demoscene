// The Gravis Ultrasound as Fashion's player uses it (fashion/re/notes-music.md, "The card"): the card from the program's
// side, which the player's port accesses (0x4618, 0x4819, 0x42d5, 0x7981) go to, and the GF1's voices. From the models of
// Hyperventilation's and JIZZ's remakes.
//
// gus::Card takes the register writes: it keeps the 1 MB of sample memory, answers the one register the player's
// decisions depend on (0x89, the current volume), logs in the format of fashion/re/dump/full.gus (run_fashion.py's class
// Gus) and keeps every write with its instant for the synthesiser.
//
// gus::Synth renders the voices from those writes at any output rate. The card makes 617,400 / 14 = 44,100 frames per
// second with this player's 14 voices; the position and volume steps are scaled from that to the output rate, so pitch,
// ramp times and timing stay the card's and only the sampling of the voices is finer. Voices: 8-bit samples with linear
// interpolation, one-shots, forward and bidirectional loops, volume ramps, the 12-bit logarithmic volume
// (256 + mantissa) * 2^(exponent - 24), and the 16 pan positions with L = (15 - pan) / 15, R = pan / 15. A stopped voice
// stays in the mix at the position where it stopped.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gus {

constexpr int kBase = 0x240;               // ULTRASND=240,3,3,7,7: the capture's card (only for the log)
constexpr double kGf1Clock = 617400.0;     // voice frames per second x active voices
constexpr double kTimer2Step = 320e-6;     // timer 2 overflows every (256 - register 0x47) x 320 microseconds
constexpr size_t kMemory = size_t(1) << 20;

// A register write: its value as written (8 or 16 bits) and its instant in seconds.
struct Write {
    double at;
    uint8_t voice, reg;
    uint16_t value;
};

class Card {
public:
    Card() : memory_(kMemory, 0) {}

    std::string* log = nullptr;   // full.gus's text, or null
    int tick = 0;                 // the log's stamp: timer interrupts so far
    double now = 0;               // the instant of the writes that follow
    std::vector<Write> writes;

    void port(int offset, int value);              // out base + offset
    void select(int voice) { voice_ = voice & 31; }          // base + 0x102
    void write8(int reg, int value) { write(reg, value & 0xff); }       // base + 0x103, 0x105
    void write16(int reg, int value) { write(reg, value & 0xffff); }    // base + 0x103, 0x104
    void poke(uint32_t address, uint8_t v) { memory_[address & (kMemory - 1)] = v; }   // registers 0x43, 0x44, base + 0x107
    int readVolume() const { return volume_[voice_].now << 4; }         // register 0x89 of the selected voice
    const std::vector<uint8_t>& memory() const { return memory_; }

private:
    void write(int reg, int value);
    // The volume the program can read. A ramp takes at most 0xfe0 / 63 = 65 frames (1.5 ms at 44,100), and the player
    // reads a voice's volume once per tick (10 ms or more) before it starts a ramp, so a ramp has always ended by then.
    struct Volume { int now = 0, low = 0, high = 0; };       // 12 bits
    Volume volume_[32];
    int voice_ = 0;
    std::vector<uint8_t> memory_;
};

// Copyable: a copy is a snapshot of all voices (the sample memory is shared).
class Synth {
public:
    using Samples = std::shared_ptr<const std::vector<float>>;
    Synth(Samples samples, double rate);           // rate: output frames per second
    static Samples decode(const std::vector<uint8_t>& memory);   // signed bytes / 128

    void write(const Write& w);
    void advance(int64_t n);                       // n frames without output
    // Adds n frames to left / right. A voice that stays constant from frame k on adds its value to stepL[k] / stepR[k]
    // and takes it away at [n]: the caller adds the running sums of these.
    void mix(int n, double* left, double* right, double* stepL, double* stepR);

private:
    static constexpr int kPosFrac = 32;            // a position: address << 32
    static constexpr int kVolFrac = 24;            // a volume: the card's 12 bits << 24
    struct Voice {
        int control = 3;                           // register 0: bit 0 stopped, 1 stop, 3 loop, 4 bidirectional, 6 backwards
        int frequency = 0;                         // register 1
        int64_t start = 0, end = 0, pos = 0;       // registers 2/3, 4/5, 0xa/0xb
        int64_t step = 0;                          // per output frame
        int rampControl = 3, rampRate = 0;         // registers 0xd (bit 6: down), 6
        int64_t low = 0, high = 0, volume = 0;     // registers 7, 8, 9
        int64_t rampStep = 0;                      // per output frame
        int pan = 7;                               // register 0xc: 0 left .. 15 right
        bool moving() const { return !(control & 3) && step > 0; }
        bool ramping() const { return !(rampControl & 3) && rampStep > 0; }
        bool pingPong() const { return (control & 0x18) == 0x18 && end > start; }
        bool loops() const { return (control & 8) && end > start; }
    };

    void reset();
    void setSteps(Voice& v) const;
    static void movePosition(Voice& v, int64_t n);
    static void moveVolume(Voice& v, int64_t n);
    void mixVoice(Voice& v, int n, double* left, double* right, double* stepL, double* stepR) const;
    int mixPingPong(Voice& v, int n, double gainL, double gainR, double* left, double* right) const;
    int mixForward(Voice& v, int n, double gainL, double gainR, double* left, double* right) const;
    double sample(int64_t pos) const;
    static double gain(int64_t volume);

    Samples samples_;
    double rate_;
    Voice voices_[32];
    int active_ = 14;
    bool dac_ = false;                             // register 0x4c bit 1
};

}  // namespace gus
