"""Dump the writer's sprite table at 0x454dec (43 entries of 36 bytes) from the program image."""
import struct, sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
import rep

BASE = 0x454dec
def entry(i):
    a = BASE + 36 * i
    w = struct.unpack('<9I', rep.rd(a, 36))
    f = struct.unpack('<9f', rep.rd(a, 36))
    return a, w, f

if __name__ == '__main__':
    for i in range(44):
        a, w, f = entry(i)
        name = rep.cstr(w[0]) if w[0] else '-'
        mask = rep.cstr(w[1]) if w[1] else '-'
        print(f'{i:2d} {a:06x} {name:14s} {mask:12s} x={f[2]:8.2f} y={f[3]:8.2f} '
              f'flags={w[4]:08x} a={f[5]:.4f} w6={w[6]:08x}({f[6]:.4g}) w7={w[7]:08x}({f[7]:.4g}) w8={w[8]:08x}({f[8]:.4g})')
