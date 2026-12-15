// The intro's shared helpers (robot/re/NOTES.md, notes-core.md): main's sine table and its interpolated read, the
// generators the parts step, and palettes read from the program.
//
//   robot::Sine (0x39e92, read by 0x3a0be and the parts' copies such as 0x5b1dc): 256 signed words, round(32767
//   sin(2 pi i / 256)); S(p) interpolates between entries by the low byte of the 16-bit phase p. Parts whose integer
//   state must stay exact (it feeds wrapping int32 arithmetic, as part 1's map coefficients) use Sine::S; everything
//   else uses the continuous curve robot::sinS(p) = 32767 sin(2 pi p / 65536).
#pragma once
#include <array>
#include <cmath>
#include <cstdint>

#include "demo.h"

namespace robot {

constexpr double kPi = 3.14159265358979323846;

// The continuous curve of the sine table: p in units of 2 pi / 65536.
inline double sinS(double p) { return 32767.0 * std::sin(2.0 * kPi * p / 65536.0); }

class Sine {
public:
    explicit Sine(Ctx& c);
    // The original's value for the 16-bit phase p (0x5b1dc / 0x3a0be): a + (((b - a) * (p & 0xff)) >> 8).
    int S(uint32_t p) const {
        int i = int((p >> 8) & 0xff);
        int a = t_[size_t(i)], b = t_[size_t((i + 1) & 0xff)];
        return a + (((b - a) * int(p & 0xff)) >> 8);
    }

private:
    std::array<int, 256> t_{};
};

// A palette of n colours at code32 address `addr` (3 bytes each, 6-bit DAC values) as display-space floats v / 63.
std::array<Vec3, 256> palette(const RobotExe& exe, uint32_t addr, int n = 256);

// The generators (notes-particles.md 6, notes-voxel.md 9, notes-texts.md 7): one step each.
inline uint32_t ror32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
inline uint32_t stepRor13(uint32_t x) { return ror32(x + 0x9d, 13) ^ 0x13e4c; }   // [0x40008], part 4's and 6's
inline uint32_t stepRor11(uint32_t x) { return ror32(x + 0x9d, 11) ^ 0x9d; }      // the voxel terrain, part 7's

}  // namespace robot
