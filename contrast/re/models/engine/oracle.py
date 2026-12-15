"""Run the original engine code for any animation frame: the 'oracle' the Python model is checked against.

Loads a snapshot taken inside a 3D part's frame loop (after the part has loaded its .3dm file), and runs, in
unicorn, the part's own block of engine calls (camera, light, objects, hierarchy, transform, face list, sort, draw)
for a chosen animation frame ([0x62a58]) into a cleared back buffer. No timer, no music: the engine reads only its
own data. Returns the 64,000-byte back buffer.

PARTS gives each part's block: (start, end) addresses in its frame loop.
"""
import pickle
import struct

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP

PARTS = {
    3: (0x15f61, 0x16036),      # 0x147d0 .. 0x14164 (the counter test for the distortion follows)
    5: (0x1649a, 0x16563),
    7: (0x1689a, 0x16956),      # draws with 0x1421c (lines), stops before 0x169b0
    8: (0x16be0, 0x16ca1),
    9: (0x16e96, 0x16f73),      # includes the music position call 0x1de08
}
BUF = 0x7c0000                  # our back buffer (free memory above the program)


class Oracle:
    def __init__(self, snap_path, part):
        snap = pickle.load(open(snap_path, 'rb'))
        self.mu = Uc(UC_ARCH_X86, UC_MODE_32)
        self.mu.mem_map(0, 0x4000000)
        self.mu.mem_write(0, snap['mem'])
        self.mu.context_restore(snap['ctx'])
        self.esp = (self.mu.reg_read(UC_X86_REG_ESP) - 0x800) & ~3
        self.mem0 = snap['mem']
        self.start, self.end = PARTS[part]

    def rd32(self, a):
        return struct.unpack('<I', self.mu.mem_read(a, 4))[0]

    def wr32(self, a, v):
        self.mu.mem_write(a, struct.pack('<I', v & 0xffffffff))

    def render(self, frame, clear=0):
        mu = self.mu
        mu.mem_write(0x62a58, struct.pack('<h', frame))
        mu.mem_write(BUF, bytes([clear]) * 64000)
        self.wr32(0x44e38, BUF)
        mu.reg_write(UC_X86_REG_ESP, self.esp)
        mu.emu_start(self.start, self.end)
        return bytes(mu.mem_read(BUF, 64000))

    def mem(self, a, n):
        return bytes(self.mu.mem_read(a, n))
