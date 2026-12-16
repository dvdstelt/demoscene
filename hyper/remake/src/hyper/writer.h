// The writer's model: HYPER.exe's overlay layer stepped pass by pass on the capture's main-loop schedule
// (hyper/timeline.h; hyper/re/notes-writer.md, notes-core.md "Sync values" and "End of frame").
//
// Ports, as state changes per pass (no drawing; writer_draw.* draws what this computes):
//   0x405030  the writer's initialiser: the sprite table 0x454dec (43 x 36 bytes) with the -1 / -2 positions resolved
//   0x4052c4  the script command writer(cmd, a, b): add, remove, front, fade in / out, flashes, velocity (1 .. 13)
//   0x4056d0  writer_param(cmd, a, b, c): noise, glitch, shake x / y from the music's sync values (9 .. 12)
//   0x4007af  the sync handling of the main loop (table 0x400010): writer_param or the blur 0x401210
//   0x405a48  the per-frame draw: the task list from tail to head, the colour flash, the noise; with 0x405bf8 (a
//             sprite: shakes, jitter, flicker, motion, glitch blur), 0x405f64 / 0x405fa8 / 0x406070 (full-screen
//             pictures, fade in, fade out)
//   0x40c6fc  the engine's end of frame: blur radius, white flash level, zoom pulse, line jitter
//   0x4011d0, 0x4011e4, 0x401210, 0x401248, 0x401254, 0x401260  the script's frame-effect routines
//   0x40b182  Watcom's rand(), replayed from the capture's seed for the whole program (hyper/rand_stream.h)
//
// A pass handles the sync value that arrived since the previous pass's read, draws (the part with its own rand()
// calls, then the writer, then the end of frame, each stepping its counts by dt = [0x498948], the refreshes since the
// previous pass) and runs the script entries its read has reached. What moves or fades continuously is stored so that
// the drawing can evaluate it at the refreshes since the pass.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

class HyperExe;
struct Soundtrack;

namespace hyper {
class Timeline;
struct RandStream;

namespace writer {

constexpr int kSprites = 43;            // entries of the sprite table 0x454dec
constexpr int kNoiseFirst = 7;          // the noise frames roskaa1 .. 7 are sprites 7 .. 13 (0x405a48: bitmaps[7 + r])
constexpr int kNoiseFrames = 7;         // rand() % 7

// Sprite types (table +0x10) and blend modes of type 2 (+0x18).
constexpr int kTypeOpaque = 1;          // drawn opaque with colour key 0 (filler 0x436a39)
constexpr int kTypeAdditive = 2;        // palette picture added / subtracted with alpha (0x436ecc, 0x436ff8, 0x436d6c)
constexpr int kTypeMasked = 0x10000;    // full-screen picture with a layer mask (no entry uses it)
constexpr int kTypeFull = 0x10001;      // full-screen picture blended with its alpha (0x405f64)
constexpr int kModeIndex = 4;           // bit 2: add the index as a grey level
constexpr int kModeSubtract = 8;        // bit 3 (with bit 2): subtract it

// One entry of the sprite table, as the initialiser 0x405030 leaves it.
struct Sprite {
    std::string file;       // the picture in Hyper.dat (the name the table points at)
    float x = 0, y = 0;     // centre in the 320 x 200 picture (-1 / -2 resolved with the picture's size)
    int type = 0;
    float alpha = 1;
    int mode = 0;
    bool freePicture = true;  // remove frees the picture (0 for the noise frames)
    int jitter = 0;         // n: random offsets of -n/2 .. n/2-1 pixels, flicker, glitch blur
    int w = 0, h = 0;       // the picture's size
};

// How a task draws (its routine).
enum class Draw : uint8_t { Sprite, Full, FadeIn, FadeOut };

// What one task draws in one iteration.
struct Item {
    int sprite = 0;
    Draw draw = Draw::Sprite;
    // Full / FadeIn / FadeOut: the table's alpha, the task's count (refreshes since the command) and duration
    float alpha = 1;
    int count = 0;
    float duration = 1;
    // Sprite: centre with this iteration's offsets, the motion per refresh, the brightness factor of a type-2
    // sprite (0x425738's 6-bit alpha evaluated continuously, rows 64 and up as the original reads them) and the
    // glitch blur's radius in original pixels
    float x = 0, y = 0;
    float vxRefresh = 0, vyRefresh = 0;
    float gain = 1;
    int blur = 0;
};

// What one iteration draws, and the end of frame's state after it.
struct Frame {
    int dt = 0;                   // [0x498948] of the pass
    bool writer = false;          // a frame routine ran, so the writer drew (else the items are the last drawn ones)
    int sync = -1, late = 0;      // the sync value handled before the pass (-1: none) and how late (refreshes)
    uint32_t first = 0, count = 0;  // its items in Model::items(), from tail to head (the last on top)
    // the colour flash (commands 6 / 7): mode 0 none, 6 towards the colour, 7 from the colour
    int flashMode = 0;
    uint32_t flashColour = 0;     // 0x00RRGGBB
    int flashCount = 0, flashDuration = 1;
    // the noise frame (sync values 0 .. 15): 0 .. 6, or -1
    int noise = -1;
    float noiseLevel = 0;
    // the end of frame 0x40c6fc
    int blurRadius = 0;           // horizontal box radius in original pixels (0: none)
    float flashLevel = 0;         // the white level added to R, G, B (0 .. 255) and its decay per refresh
    float flashDecay = 1;
    int zoom = 0;                 // the zoom pulse counter after this iteration's end of frame
    int wobble = 0;               // the line jitter's window (0: none) and its 200 source lines
    int32_t lines = -1;           // index of the first of the 200 lines in Model::lines()
};

class Model {
public:
    // Reads the sprite table and the pictures' sizes, then steps every pass of the demo, with the parts' rand() calls
    // from `rands` (whose seeds it fills).
    bool build(const HyperExe& exe, const Timeline& timeline, const Soundtrack& music, RandStream& rands,
               std::string* err);

    const std::vector<Sprite>& sprites() const { return sprites_; }
    // The pass's frame (nullptr outside the demo).
    const Frame* frame(int pass) const;
    const std::vector<Item>& items() const { return items_; }
    const std::vector<int16_t>& lines() const { return lines_; }
    int passes() const { return int(frames_.size()); }
    // The zoom pulse factor [0x455a88] for the camera of pass `pass`'s picture moved on by `frac` of the way to the
    // next pass: the previous pass's end of frame computed it, from its counter, which drops by dt per pass.
    double zoomFactor(int pass, double frac) const;

private:
    std::vector<Sprite> sprites_;
    std::vector<Frame> frames_;
    std::vector<Item> items_;
    std::vector<int16_t> lines_;
    double zoomC_[4] = {};   // 0x40c6fc's zoom constants, read from the program
};

}  // namespace writer
}  // namespace hyper
