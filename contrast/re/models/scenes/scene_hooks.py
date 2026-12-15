"""Hooks for the scenes scope's copy of run_contrast.py: log the frame loops of the 3D parts 3, 5, 7, 8, 9 and dump
their buffers around the post-processing routines.

--scene-log FILE: one line per event:
  kind part frame counter c2 anim amp p0 p1 eax edx order row sync
  frame = screen refresh (record of the .frames), counter = [0x44e20], c2 = [0x44e2c], anim = [0x62a58] (the animation
  frame counter), amp = [0x628f4], p0 = [0x62900], p1 = [0x62904] (distortion amplitude and phases), eax / edx at the
  hooked instruction, order / row = music position, sync = [[0x698dc] + 0x50] (the last MIDAS sync command W).
--scene-parts 3,5,...: the parts to hook (go, top, end; --scene-all: every event of EVENTS)
--dump kind@frame,... --dumpdir DIR: at the first event `kind` at or after refresh `frame`, save the buffers:
  distort  part 3 / 5: the source [0x62a64] before 0x100b5 and the result [0x628e4] after it (+ amp, p0, p1)
  wire     part 7: the back buffer before 0x1421c (wireframe), after it, the lines it drew (0x145f4 calls), and both
           buffers after 0x169b0 (feedback), with their 0x280-byte margins (whole 0x14000-byte allocations)
"""
import os
import struct

import numpy as np
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_ESP

EVENTS = {
    # part 3 (0x15bd0)
    0x15e9c: ('go', 3), 0x15ecb: ('top', 3), 0x15f02: ('pal', 3), 0x15f37: ('pal', 3), 0x15f46: ('show', 3),
    0x15f5c: ('showclr', 3), 0x15f6f: ('cam', 3), 0x16048: ('distort', 3), 0x1604d: ('distorted', 3),
    0x16104: ('end', 3),
    # part 5 (0x16130)
    0x163d5: ('go', 5), 0x16404: ('top', 5), 0x1643b: ('pal', 5), 0x16470: ('pal', 5), 0x1647f: ('show', 5),
    0x16495: ('showclr', 5), 0x164a8: ('cam', 5), 0x16575: ('distort', 5), 0x1657a: ('distorted', 5),
    0x16631: ('end', 5),
    # part 7 (0x16644)
    0x16855: ('go', 7), 0x16882: ('top', 7), 0x16895: ('show', 7), 0x168a5: ('cam', 7), 0x16951: ('wire', 7),
    0x16956: ('feedback', 7), 0x1695b: ('fed', 7), 0x169a4: ('end', 7),
    # part 8 (0x16a7c)
    0x16b7c: ('go', 8), 0x16baa: ('top', 8), 0x16bd6: ('pal', 8), 0x16bdb: ('showclr', 8), 0x16bee: ('cam', 8),
    0x16ce8: ('end', 8),
    # part 9 (0x16cf0)
    0x16e35: ('go', 9), 0x16e62: ('top', 9), 0x16e8c: ('pal', 9), 0x16e91: ('showclr', 9), 0x16eb8: ('cam', 9),
    0x16fbb: ('loopend', 9), 0x17007: ('show_contr', 9), 0x17011: ('pal', 9), 0x17063: ('show_oxyge', 9),
    0x170b4: ('show_tank', 9), 0x170c6: ('fadesetup', 9), 0x17125: ('pal', 9), 0x1713e: ('fadedone', 9),
    0x17168: ('end', 9),
}
LINE = 0x145f4


def install(mu, st, a, rd32, music):
    log = open(a.scene_log, 'w') if a.scene_log else None
    if log:
        log.write('# kind part frame counter c2 anim amp p0 p1 eax edx order row sync\n')
    dumps = []
    for x in filter(None, a.dump.split(',')):
        k, f = x.split('@')
        dumps.append([k, int(f), False])
    ddir = a.dumpdir or '.'
    if dumps:
        os.makedirs(ddir, exist_ok=True)
    cur = {}

    def rds32(addr):
        v = rd32(addr)
        return v - (1 << 32) if v & 0x80000000 else v

    def buf(ptr, n=64000, off=0):
        return np.frombuffer(bytes(mu.mem_read(ptr + off, n)), np.uint8)

    logged_once = set()

    def on_event(mu, addr, size, _):
        kind, part = EVENTS[addr]
        if kind == 'fadedone':                       # 0x1713e is also the top of the wait loop for sync 13
            if kind in logged_once:
                return
            logged_once.add(kind)
        f = st['frame']
        eax = mu.reg_read(UC_X86_REG_EAX)
        edx = mu.reg_read(UC_X86_REG_EDX)
        o, r = music()
        h = rd32(0x698dc)
        sync = rds32(h + 0x50) if h else -99
        if log:
            log.write('%s %d %d %d %d %d %d %d %d %x %x %d %d %d\n' % (
                kind, part, f, rds32(0x44e20), rds32(0x44e2c), rds32(0x62a58), rds32(0x628f4), rds32(0x62900),
                rds32(0x62904), eax, edx, o, r, sync))
            log.flush()
        # dumps
        for d in dumps:
            if d[2] or f < d[1]:
                continue
            if d[0] == 'distort' and kind == 'distort':
                cur['distort'] = {'src': buf(rd32(0x62a64)), 'amp': rds32(0x628f4), 'p0': rds32(0x62900),
                                  'p1': rds32(0x62904), 'frame': f, 'part': part,
                                  'sin': buf(rd32(0x6291c), 0x800), 'ty': buf(rd32(0x62a5c), 0xc8),
                                  'tx': buf(rd32(0x62908), 0x140)}
            elif d[0] == 'distort' and kind == 'distorted' and 'distort' in cur:
                c = cur.pop('distort')
                c['dst'] = buf(rd32(0x628e4))
                np.savez_compressed(os.path.join(ddir, 'distort_p%d_f%d.npz' % (c['part'], c['frame'])), **c)
                d[2] = True
            elif d[0] == 'wire' and kind == 'wire':
                cur['wire'] = {'pre': buf(rd32(0x44e38) - 0x280, 0x14000), 'lines': [], 'frame': f}
                cur['wire_ptr'] = rd32(0x44e38)
            elif d[0] == 'wire' and kind == 'feedback' and 'wire' in cur:
                cur['wire']['post'] = buf(rd32(0x44e38) - 0x280, 0x14000)
                cur['wire']['table'] = buf(rd32(0x628e8), 0x20000)
                cur['wire']['blocks'] = buf(rd32(0x6290c), 0x500)
                cur['wire']['ec'] = rd32(0x628ec)
                cur['wire']['f0'] = rd32(0x628f0)
            elif d[0] == 'wire' and kind == 'fed' and 'wire' in cur:
                c = cur.pop('wire')
                c['dst'] = buf(rd32(0x44e38) - 0x280, 0x14000)        # [0x44e38] = the new [0x628f0]
                c['src'] = buf(rd32(0x628ec) - 0x280, 0x14000)
                c['lines'] = np.array(c['lines'], np.int32).reshape(-1, 5)
                np.savez_compressed(os.path.join(ddir, 'wire_f%d.npz' % c['frame']), **c)
                d[2] = True

    def on_line(mu, addr, size, _):
        if 'wire' in cur:
            esp = mu.reg_read(UC_X86_REG_ESP)
            col = rd32(esp + 4)
            v = [mu.reg_read(r) for r in (UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_EBX, UC_X86_REG_ECX)]
            v = [x - (1 << 32) if x & 0x80000000 else x for x in v]
            cur['wire']['lines'].append(v + [col])

    # every code hook slows unicorn down for all code (it checks each hook per instruction), so install only the
    # events needed: go / top / end of the parts in --scene-parts, and the dump events when dumps are asked for
    parts = {int(x) for x in a.scene_parts.split(',') if x}
    want = {'go', 'top', 'end', 'loopend', 'show_contr', 'show_oxyge', 'show_tank', 'fadesetup', 'fadedone'}
    kinds = {d[0] for d in dumps}
    if 'distort' in kinds:
        want |= {'distort', 'distorted'}
    if 'wire' in kinds:
        want |= {'wire', 'feedback', 'fed'}
    if a.scene_all:
        want |= {k for k, p in EVENTS.values()}
    for addr, (kind, part) in EVENTS.items():
        if part in parts and kind in want:
            mu.hook_add(UC_HOOK_CODE, on_event, None, addr, addr)
    if 'wire' in kinds:
        mu.hook_add(UC_HOOK_CODE, on_line, None, LINE, LINE)
