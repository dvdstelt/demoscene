// MIDAS Sound System 0.7 beta 1's "Gravis Ultrasound Sound Device v4.10" (structure 0x45bce8, code
// 0x42f940..0x431564) as HYPER.exe uses it: delay 0x42f940, Detect 0x42f955, Init 0x42fa33, reset 0x42fc8f, Close
// 0x42fcb6, OpenChannels 0x42fd32, CloseChannels 0x42fe83 (ClearChannels 0x42fea1), PlaySound 0x4300ef, StopSound
// 0x4301c9, SetRate 0x4301f6, SetVolume 0x430298, SetSample 0x430303, SetPosition 0x43041b, SetPanning 0x4305ce,
// AddSample 0x4306b9 (the DRAM heap 0x431049, allocation 0x4310bb), SetUpdRate 0x430973, Play 0x430986
// (hyper/re/notes-music.md section 5; hyper/re/models/music/midas07.py's GusDevice, which reproduces every register
// write of hyper/re/full.gus). Stereo (HYPER.exe passes mode 0), 8-bit samples uploaded byte by byte through port 3X7,
// no IRQ or DMA. The calls only change the voice records; Play, run by the timer before the player at every player
// interrupt, writes the registers: a voice to stop or start is ramped down, then (after the wait for its ramp) gets
// its loop addresses, is stopped and, for a new note, started with a ramp up. It talks to the card through gus::Card
// (the capture's fake card or the card's model) and reads its tables from HYPER.exe: the GF1 output rates 0x45be56
// and the volume table 0x45be7c.
//
// Ported from Contrast's port of 0.50a's v4.00, with 0.7's changes: Init takes mono / stereo from the mode, Close
// writes register 0x19, SetPanning has no surround branch, Play writes the frequency once and stops a voice in its
// start loop, after the ramp-down, also a voice with only a stop pending. 16-bit samples (the heap's bank rule, the
// address conversion of Play) are refused: Hypermmx.xm has none and the synthesiser plays 8-bit DRAM data only.
#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "gf1.h"

class HyperExe;

namespace midas {

class GusDevice {
public:
    GusDevice(const HyperExe& exe, gus::Card& card);

    void detect();                 // 0x42f955 (the port comes from ULTRASND: 0x220)
    void init(int mode);           // 0x42fa33 (mode bit 0: mono; HYPER.exe: 0)
    void close();                  // 0x42fcb6
    void openChannels(int n);      // 0x42fd32
    void closeChannels();          // 0x42fe83 (ClearChannels 0x42fea1)

    void setRate(int ch, uint32_t rate);      // 0x4301f6
    int playSound(int ch, uint32_t rate);     // 0x4300ef
    void stopSound(int ch);                   // 0x4301c9
    void setVolume(int ch, uint32_t vol);     // 0x430298
    int setSample(int ch, int handle);        // 0x430303
    int setPosition(int ch, uint32_t pos);    // 0x43041b
    void setPanning(int ch, int pan);         // 0x4305ce: -64..64
    void setUpdRate(int rate) { updRate_ = rate; }  // 0x430973
    // 0x4306b9: uploads an 8-bit unsigned sample (type 1; type 0 = empty), returns its handle.
    int addSample(std::span<const uint8_t> data, int type, uint32_t length, int loop, uint32_t loopStart,
                  uint32_t loopEnd, int loopType);
    // 0x430986: the register writes of one player interrupt; false if the device is not playing (no player call).
    bool play();

    int outputRate() const { return outRate_; }
    // The DRAM ranges the uploads wrote (address, bytes incl. the padding), for checks.
    const std::vector<uint32_t>& uploads() const { return uploads_; }

private:
    struct Voice {  // 0x45b3e4 + 0x48 v
        int flags = 0;      // 1 stop, 2 start, 4 volume, 8 rate, 0x10 sample addresses, 0x20 paused, 0x40 panning,
                            // 0x80 muted, 0x100 released
        int sample = 0;     // +4 handle
        int playing = 0;    // +8 handle being played
        uint32_t fc = 0;    // +0xc
        uint32_t rate = 0;  // +0x10 Hz
        uint32_t volume = 0;  // +0x14 0..64
        int type = 0, loopMode = 0, loop1 = 0, loop2 = 0;               // +0x18 .. +0x24
        uint32_t start = 0, loopStart = 0, loopEnd = 0, loop2Start = 0, loop2End = 0;  // +0x28 .. +0x38
        int pan = 0;        // +0x3c -64..64
        int gf1pan = 0;     // +0x40 register 0x0c: 0 left .. 15 right
        int active = 0;     // +0x44
    };
    struct Sample {  // [0x45bce4] + 0x2c h
        int type = 0;         // 0: free slot; 1: 8-bit (and empty)
        uint32_t addr = 0, length = 0;
        int mode = 0, loop1 = 0, loop2 = 0;
        uint32_t l1start = 0, l1end = 0, l2start = 0, l2end = 0;
    };
    void reset();                                  // 0x42fc8f
    void resetState();
    uint32_t fcOf(uint32_t rate) const;
    int volume(const Voice& r) const;              // the volume table entry of the voice's volume
    void delay() {}                                // 0x42f940: 8 reads of port 0x300 (no time in the model)

    const HyperExe& exe_;
    gus::Card& p_;
    Voice v_[32];
    std::vector<Sample> samples_;  // by handle (0 unused)
    std::vector<uint32_t> uploads_;
    int channels_ = 0, outRate_ = 0, updRate_ = 0, master_ = 0x40;
    int everyVolume_ = 0, open_ = 0, paused_ = 0, mono_ = 0, mute_ = 0;
    int nextHandle_ = 1, maxHandle_ = 0;
    uint32_t heap_ = 0;  // the DRAM heap: one free block from 0, 8-bit samples taken in order (best fit = in order)
    static constexpr uint32_t kDram = 1u << 20;  // the card's DRAM as the remake models it (1 MB)
};

}  // namespace midas
