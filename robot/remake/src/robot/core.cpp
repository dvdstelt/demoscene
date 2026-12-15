// The intro's shared helpers (core.h): main's sine table 0x39e92 and palettes, read from RELIGION.EXE.
#include "robot/core.h"

#include "exe.h"

namespace robot {

Sine::Sine(Ctx& c) {
    for (int i = 0; i < 256; i++) t_[size_t(i)] = c.exe->s16(0x39e92 + 2 * uint32_t(i));
}

std::array<Vec3, 256> palette(const RobotExe& exe, uint32_t addr, int n) {
    std::array<Vec3, 256> p{};
    for (int i = 0; i < n && i < 256; i++)
        p[size_t(i)] = Vec3(exe.u8(addr + 3 * uint32_t(i)) / 63.0f, exe.u8(addr + 3 * uint32_t(i) + 1) / 63.0f,
                            exe.u8(addr + 3 * uint32_t(i) + 2) / 63.0f);
    return p;
}

}  // namespace robot
