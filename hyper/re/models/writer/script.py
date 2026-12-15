"""List the script (0x453aa0, 28-byte entries) and decode the writer's commands (0x4052c4)."""
import struct, sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
import rep

NAMES = [rep.cstr(rep.rd32(0x454dec + 36 * i)) for i in range(43)]
CMD = {1: 'add', 2: 'remove', 3: 'front', 4: 'fadein', 5: 'fadeout', 6: 'flash-to', 7: 'flash-from', 8: 'flash-stop',
       9: 'noise', 10: 'glitch', 11: 'shakex', 12: 'shakey', 13: 'vx'}

def entries():
    a = 0x453aa0
    i = 0
    while True:
        o, r, t, fn, a1, a2, a3 = struct.unpack('<iiiIiii', rep.rd(a, 28))
        if o == 1000: break
        yield i, o, r, t, fn, a1, a2, a3
        a += 28; i += 1

def describe(fn, t, a1, a2, a3):
    if fn == 0x4052c4:
        c = CMD.get(a1, '?')
        if a1 in (1, 2, 3, 4, 5, 13):
            s = f'{c} {a2} ({NAMES[a2]})'
            if a1 in (4, 5): s += f' over {a3}'
            if a1 == 13: s += f' {a3}'
            return s
        if a1 in (6, 7): return f'{c} colour {a2:06x} over {a3}'
        return f'{c} ({a2}, {a3})'
    return f'call {fn:06x}' + (f' ({a1}, {a2}, {a3})'[: {0: 0, 1: 4, 2: 8, 3: 99}[t] and 99] if t else '')

if __name__ == '__main__':
    for i, o, r, t, fn, a1, a2, a3 in entries():
        print(f'{i:3d} {o:2d}:{r:02d} t{t} {fn:06x} {a1:9d} {a2:9d} {a3:5d}  {describe(fn, t, a1, a2, a3)}')
