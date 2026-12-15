"""Run HYPER.exe's 32-bit program headless in unicorn and record what it does.

No DOS and no PMODE/W: the program image (unpacked/hyper_img.bin from unpack.py: object 1 at 0x400000, object 2 at
0x450000) is loaded with flat selectors (CS 0x08, DS = SS = FS = GS 0x10, base 0), ES = the PSP selector 0x18 (the
environment selector at PSP:2C, here 0x20), ESP = 0x5adec0, and started at its entry 0x40ebf8 (Watcom's start-up).
The extender's services are answered where the program calls them (int 21h, int 31h with its simulated real-mode
int 10h for VBE, int 16h; anything unknown is printed). The environment holds ULTRASND=220,1,1,11,11, which MIDAS's
autodetection reads. Hyper.dat and Hypermmx.xm are read from ../original (names matched in any case, as DOS does).

Faked hardware:
  VBE 2.0  a BIOS with 2 MB of video memory, a linear frame buffer at 0xe0000000 and four 320x240 modes:
           0x140 32 bits per pixel (BGRX, 1280 bytes per line), 0x141 24 bits (BGR, 960), 0x142 16 bits (5:6:5,
           640) and 0x143 15 bits (5:5:5, 640); 4F00 / 4F01 / 4F02 / 4F05 / 4F07 / 4F0A through int 31h 0300 and
           the physical mapping int 31h 0800.
  VGA      the input status register 0x3da with the timing of a 640x480 screen (25.175 MHz, 800 x 525: 59.94 Hz;
           the 320x240 modes of the time double-scan it): bit 3 (vertical retrace) during lines 490..491, bit 0 from
           line 480 on. A loop that reads 0x3da at the same place and gets the same value again is spinning: time
           jumps to the next change of the register, so retrace waits cost no emulation time. --hz picks another
           refresh rate (70.086 Hz: the VGA's 449-line timing).
  PIT      channel 0 in modes 0 (one shot: MIDAS's screen-synchronised timer reprograms it in every interrupt) and
           2 / 3 (periodic), latch reads. IRQ0 runs the handler installed with int 21h AH=25h.
  keyboard IRQ1 and port 0x60: the demo's video-mode menu waits for a key; --mode-key (default '1': 320x240 in 32
           bits) is pressed when main first reaches the wait loop 0x400378 and released 0.1 s later.
  GUS      at 0x220, the register file with 1 MB DRAM, DMA uploads and the DMA IRQ.
  clock    int 21h 2A / 2C answer 13 June 1998 12:00:00.00 plus the emulated time, in DOS's 18.2 Hz steps (a
           repeated read at the same place jumps to the next step). main seeds rand() with time(), so the fixed date
           makes the run repeatable; --clock HH:MM:SS picks another seed. Watcom's delay(ms) (0x40eb3a, which counts
           calibrated loops of clock reads) is replaced by letting ms milliseconds of emulated time pass.

MIDAS's timer interrupt plays the music and, in its screen-synchronised mode, calls the demo's three routines before
and around each retrace: 0x400e94 counts the refreshes ([0x45db9c], [0x45dba0], [0x45dba4]) and flips the page
(NOTES.md, "Clock").

Time: the PIT clock (1,193,182 Hz). Main-line code runs at --ips instructions per second in slices of --quantum
instructions; port reads see the time at the start of the slice. Interrupt handlers run instantly, except that a
retrace wait inside a handler lets time pass.

Outputs (prefix --out):
  <out>.frames  header b'HYPRFRM1' + <IIII: width 320, height 240, record bytes 230400, header bytes 24; then per
                screen refresh, at the start of the first displayed line after its retrace, the picture on screen as
                320x240 RGB (8 bits per channel; 15/16-bit pixels scaled to 255). Record k is written at program
                time (k + 1) / hz s and shown from then on; black while the screen is in text mode.
  <out>.ticks   per screen refresh: frame, time (s), music order, pattern, row, the refresh counters [0x45db9c] and
                [0x45dba0], the script index [0x45db98], the frame routine [0x45dbb8], frames drawn so far (calls of
                the frame routine), timer interrupts so far, main EIP
  <out>.script  per script entry main runs: frame, time, index, order, row, type, routine, arguments
  <out>.gus     GUS register writes: v<voice> r<reg> value / g r<reg> value / p<port> value, stamped with the
                number of timer interrupts so far (the player runs in the timer interrupt)
  <out>.dram    final GUS DRAM (1 MB)
  stdout        text output, service calls, events (redirect it to <out>.log)

Snapshots (--snap-script) are taken at the first refresh after each script entry of type 0 (a part's start-up)
runs, as <snapdir>/f<frame>.snap; --load --snap resumes from one, and the resumed run reproduces the uninterrupted
one.

usage: python3 run_hyper.py --out full [--ips 300e6] [--frames N] [--snap-script] > full.log
       python3 run_hyper.py --load --snap snaps/f1234.snap --out x --frames 2000
"""
import argparse
import os
import pickle
import struct
import sys

import numpy as np
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_INTR, UC_HOOK_CODE, UC_HOOK_INSN, UcError
from unicorn.x86_const import *

HERE = os.path.dirname(os.path.abspath(__file__))
while not os.path.exists(os.path.join(HERE, 'unpacked', 'hyper_img.bin')) and os.path.dirname(HERE) != HERE:
    HERE = os.path.dirname(HERE)              # a copy in models/<scope>/ finds hyper/re
IMG = open(os.path.join(HERE, 'unpacked', 'hyper_img.bin'), 'rb').read()
ORIG = os.path.join(os.path.dirname(HERE), 'original')
BASE = 0x400000
ENTRY = 0x40ebf8
ESP0 = 0x5adec0

PIT_HZ = 1193182
RAM = 0x8000000                  # 128 MB
IRET = 0x7f000                   # default interrupt handlers: iretd
EXIT = 0x7f010                   # return address of the entry: int 21h 4C00
SENTINEL = 0x7fff0               # return address for IRQ delivery
GDT = 0x7e000
PSP = 0x80000
ENV = 0x80100
DOSMEM = 0x81000                 # DOS memory blocks (int 31h 0100) up to 0x9f000
VBEBUF = 0x70000                 # fake VBE mode list and OEM string
HEAP = 0x1000000                 # extended memory blocks
LFB = 0xe0000000
LFB_SIZE = 0x200000
SEL_CODE, SEL_DATA, SEL_PSP, SEL_ENV = 0x08, 0x10, 0x18, 0x20
W, H = 320, 240
MODES = {0x140: 32, 0x141: 24, 0x142: 16, 0x143: 15}

# demo variables (NOTES.md)
V_REFRESH = 0x45db9c             # int, +1 per screen refresh (0x400e94, before each retrace)
V_REFRESH2 = 0x45dba0            # the same, read by main to measure the frame time
V_SCRIPT = 0x45db98              # index of the next script entry
V_FRAMEFN = 0x45dbb8             # the frame routine main calls once per loop
GMP_HANDLE = 0x56a834            # MIDAS's play handle; +0x4c points at the info (position, pattern, row)
SCRIPT = 0x453aa0                # the script: 28-byte entries (order, row, type, routine, 3 arguments)
SCRIPT_RUN = (0x4005eb,)         # main's dispatch of the entry ESI (jump table 0x400024 by its type)
MENU_WAIT = 0x400378             # main's wait for a key in the video-mode menu
FRAME_CALL = 0x4005b1            # main calls the frame routine [0x45dbb8]
DELAY = 0x40eb3a                 # Watcom's delay(ms): replaced by letting that much emulated time pass
SCANCODES = {'1': 2, '2': 3, '3': 4, '4': 5, '0': 0x0b, 's': 0x1f}


class Gus:
    """Gravis UltraSound register file (contrast/re/run_contrast.py), with DMA uploads and the DMA IRQ."""
    def __init__(self, log, base=0x220):
        self.dram = bytearray(1 << 20)
        self.base = base
        self.voice = 0
        self.reg = 0
        self.addr = 0
        self.regs = {}
        self.glob = {}
        self.log = log
        self.tick = 0
        self.lo = 0
        self.reads = {}
        self.irq_status = 0
        self.dma_pending = False
        self.dma = None
        self.raise_irq = None
        self.dma_count = 0
        self.dma_bytes = 0
        self.mix = 0

    def out(self, port, size, val):
        p = port - self.base
        if size == 2 and p == 0x102:
            self.voice = val & 31
            self.reg = (val >> 8) & 0xff
        elif p == 0x102:
            self.voice = val & 31
        elif p == 0x103:
            self.reg = val & 0xff
            if size == 2:
                self.lo = (val >> 8) & 0xff
        elif p == 0x104:
            if size == 2:
                self._write(self.reg, val & 0xffff, 2)
            else:
                self.lo = val & 0xff
        elif p == 0x105:
            self._write(self.reg, val & 0xff, 1)
        elif p == 0x107:
            self.dram[self.addr & 0xfffff] = val & 0xff
        else:
            if p == 0x000:
                self.mix = val
            self.log.write('%d p%03x %x\n' % (self.tick, port, val))

    def _write(self, reg, val, size):
        if reg == 0x43:
            self.addr = (self.addr & 0xff0000) | (val & 0xffff)
        elif reg == 0x44:
            self.addr = (self.addr & 0xffff) | ((val & 0xff) << 16)
        elif reg == 0x41:
            self.glob[reg] = val
            self.log.write('%d g r41 %x\n' % (self.tick, val))
            if val & 1 and self.dma is not None:
                r42 = self.glob.get(0x42, 0)
                ch = self.glob.get('ch', 1)
                if val & 4:
                    dst = ((r42 & 0xc000) << 4) | ((r42 & 0x1fff) << 5)
                else:
                    dst = r42 << 4
                data = bytearray(self.dma(ch))
                if val & 0x80:                      # bit 7: invert the MSB (of every byte, or of every second byte
                    for i in range(1 if val & 0x40 else 0, len(data), 2 if val & 0x40 else 1):   # for 16-bit data)
                        data[i] ^= 0x80
                for i, b in enumerate(data):
                    self.dram[(dst + i) & 0xfffff] = b
                self.dma_count += 1
                self.dma_bytes += len(data)
                self.dma_pending = True
                self.irq_status |= 0x80
                if val & 0x20 and self.raise_irq:
                    self.raise_irq()
        elif reg >= 0x40:
            self.glob[reg] = val
            self.log.write('%d g r%02x %x\n' % (self.tick, reg, val))
        else:
            self.regs[(self.voice, reg)] = val
            self.log.write('%d v%d r%02x %x\n' % (self.tick, self.voice, reg, val))

    def inp(self, port, size):
        p = port - self.base
        if p == 0x107:
            return self.dram[self.addr & 0xfffff]
        if p in (0x105, 0x104):
            r = self.reg
            self.reads[r] = self.reads.get(r, 0) + 1
            if r < 0x10 or 0x80 <= r < 0x90:
                # MIDAS's GUS device also reads a voice register through its write index (it writes the frequency
                # and reads it back until it matches), so answer both
                r |= 0x80
                v = self.regs.get((self.voice, r - 0x80), 0)
                if r == 0x80: v |= 1        # voice stopped
                if r == 0x8d: v |= 1        # volume ramp stopped
                if p == 0x105 and size == 1 and r in (0x81, 0x82, 0x83, 0x84, 0x85, 0x89, 0x8a, 0x8b):
                    return (v >> 8) & 0xff
                return v & (0xff if size == 1 else 0xffff)
            if r == 0x8f:
                return 0xe0
            if r == 0x41:
                v = (self.glob.get(0x41, 0) & ~0x40) | (0x40 if self.dma_pending else 0)
                self.dma_pending = False
                self.irq_status &= ~0x80
                return v
            if r in (0x49, 0x45, 0x4c):
                return self.glob.get(r & 0x7f, 0) & 0xff
            return 0
        if p == 0x006:
            return self.irq_status
        if p == 0x008:
            return 0
        if p == 0x103:
            return self.reg
        if p == 0x102:
            return self.voice
        return 0xff


def desc(base, limit, access, flags=0xc):
    return struct.pack('<HHBBBB', limit & 0xffff, base & 0xffff, (base >> 16) & 0xff, access,
                       (flags << 4) | ((limit >> 16) & 0xf), (base >> 24) & 0xff)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', required=True)
    ap.add_argument('--frames', type=int, default=1 << 30, help='stop at this screen refresh')
    ap.add_argument('--ips', type=float, default=300e6, help='main-line instructions per second')
    ap.add_argument('--hz', type=float, default=25175000 / (800 * 525), help='screen refresh rate')
    ap.add_argument('--quantum', type=int, default=0, help='instructions per slice (default ips/20000)')
    ap.add_argument('--snap-at', default='', help='save snapshots at these frames (comma-separated)')
    ap.add_argument('--snap-script', action='store_true', help='save a snapshot at the first refresh after each '
                    'script entry of type 0 (a part\'s start-up) runs')
    ap.add_argument('--snapdir', default=os.path.join(HERE, 'snaps'))
    ap.add_argument('--snap', help='snapshot to resume from (with --load)')
    ap.add_argument('--load', action='store_true')
    ap.add_argument('--trace', default='', help='comma-separated addresses: print when each first runs')
    ap.add_argument('--no-frames', action='store_true')
    ap.add_argument('--args', default='', help='command line (-pos N starts at script position N)')
    ap.add_argument('--mode-key', default='1', help='key for the video-mode menu: 1 (32 bits), 2 (24), 3 (16), '
                    '4 (15), s (the secret mode)')
    ap.add_argument('--clock', default='12:00:00', help='time of day at the start (seeds rand())')
    ap.add_argument('--check-writer', default='', help='FROM:TO frames: run writer_model.py on every call of the '
                    'writer 0x405a48 and compare its frame buffer, memory writes and rand() seed (writer scope)')
    ap.add_argument('--dump-writer', default='', help='comma-separated frames: save before/after buffers as .npz')
    a = ap.parse_args()

    lines = 525 if abs(a.hz - 59.94) < 0.1 else 449
    FRAME = PIT_HZ / a.hz            # PIT clocks per screen refresh
    LINE = FRAME / lines
    VIS, RETR = (480, 490) if lines == 525 else (400, 412)
    hh, mm, ss = (int(x) for x in a.clock.split(':'))
    CLOCK0 = ((hh * 60 + mm) * 60 + ss) * 100

    mu = Uc(UC_ARCH_X86, UC_MODE_32)
    mu.mem_map(0, RAM)
    mu.mem_map(LFB, LFB_SIZE)
    mu.mem_write(BASE, IMG)
    psp = bytearray(256)
    struct.pack_into('<H', psp, 0x2c, SEL_ENV)
    struct.pack_into('<H', psp, 0x02, 0x9fff)
    cmdline = (' ' + a.args if a.args else '').encode('latin1')
    psp[0x80] = len(cmdline)
    psp[0x81:0x81 + len(cmdline) + 1] = cmdline + b'\r'
    mu.mem_write(PSP, bytes(psp))
    mu.mem_write(ENV, b'PATH=C:\\\x00COMSPEC=C:\\COMMAND.COM\x00ULTRASND=220,1,1,11,11\x00\x00\x01\x00C:\\HYPER\\HYPER.EXE\x00')
    mu.mem_write(IRET, b'\xcf')
    mu.mem_write(EXIT, b'\x66\xb8\x00\x4c\xcd\x21')
    gdt = bytearray(256 * 8)
    gdt[0x08:0x10] = desc(0, 0xfffff, 0x9a)
    gdt[0x10:0x18] = desc(0, 0xfffff, 0x92)
    gdt[0x18:0x20] = desc(PSP, 0xff, 0x92, 4)
    gdt[0x20:0x28] = desc(ENV, 0xffff, 0x92, 4)
    mu.mem_write(GDT, bytes(gdt))
    mu.reg_write(UC_X86_REG_GDTR, (0, GDT, len(gdt) - 1, 0))
    mu.reg_write(UC_X86_REG_CS, SEL_CODE)
    for r in (UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_FS, UC_X86_REG_GS):
        mu.reg_write(r, SEL_DATA)
    mu.reg_write(UC_X86_REG_ES, SEL_PSP)
    mu.mem_write(ESP0 - 4, struct.pack('<I', EXIT))
    mu.reg_write(UC_X86_REG_ESP, ESP0 - 4)

    glog = open(a.out + '.gus', 'w')
    slog = open(a.out + '.script', 'w')
    slog.write('# frame time_s index order row type routine arg1 arg2 arg3\n')
    gus = Gus(glog)
    st = {'frame': 0, 'now': 0.0, 'pit_mode': 3, 'pit_count': 0x10000, 'pit_start': 0.0, 'pit_armed': False,
          'next_irq': None, 'pit_w': 0, 'pit_lo': 0, 'latch': None, 'latch_n': 0, 'vec': {}, 'dos': DOSMEM,
          'heap': HEAP, 'sels': {}, 'nsel': 0x28, 'gfx': False, 'stop': False, 'text': '', 'files': {},
          'nextfh': 5, 'spin': None, 'clk_spin': None, 'in_irq': False, 'skip': False, 'snap_pending': False,
          'pic_mask': 0xb8, 'pic2_mask': 0xff, 'blocks': {}, 'irqs': 0, 'mode': 3, 'bits': 32, 'pitch': 1280,
          'disp': 0, 'kbd': [], 'kbd_data': 0, 'menu': False, 'draws': 0, 'flips': 0, 'sleep': 0.0}
    outs = {}
    ins = {}
    services = {}

    def reg(r): return mu.reg_read(r)

    def setflag(bit, c):
        f = mu.reg_read(UC_X86_REG_EFLAGS)
        mu.reg_write(UC_X86_REG_EFLAGS, (f | bit) if c else (f & ~bit))

    def setcf(c): setflag(1, c)

    def count(name):
        services[name] = services.get(name, 0) + 1

    def rd32(addr): return struct.unpack('<I', mu.mem_read(addr, 4))[0]

    def cstr(addr, end=b'\0', n=400):
        return bytes(mu.mem_read(addr, n)).split(end)[0].decode('latin1')

    def text(s):
        st['text'] += s
        while '\n' in st['text'] or '\r' in st['text']:
            i = min(x for x in (st['text'].find('\n'), st['text'].find('\r')) if x >= 0)
            line, st['text'] = st['text'][:i], st['text'][i + 1:]
            if line.strip():
                print('text: %s' % line.rstrip()[-200:], flush=True)

    def sel_base(sel):
        sel &= 0xfff8
        if sel in (SEL_CODE, SEL_DATA):
            return 0
        if sel == SEL_PSP:
            return PSP
        if sel == SEL_ENV:
            return ENV
        return st['sels'].get(sel, (0, 0))[0]

    def new_sel(base, limit):
        sel = st['nsel']
        st['nsel'] += 8
        st['sels'][sel] = (base, limit)
        mu.mem_write(GDT + sel, desc(base, min(limit, 0xfffff), 0x92, 4 if limit < 0x100000 else 0xc))
        return sel

    # ---- time -----------------------------------------------------------------------------------------------
    def pit_counter():
        el = st['now'] - st['pit_start']
        c = st['pit_count']
        if st['pit_mode'] == 3:
            return int(c - 2 * el) % c & 0xffff if c else 0
        if st['pit_mode'] == 2:
            return int(c - el) % c & 0xffff
        return int(c - el) & 0xffff               # mode 0: counts on through 0

    def vga_status(t):
        line = (t % FRAME) / LINE                 # line 0 = first displayed line
        v = 0
        if line >= VIS:
            v |= 1                                # blanking (approximately)
        if RETR <= line < RETR + 2:
            v |= 8
        return v

    def vga_next_change(t):
        ph = t % FRAME
        base = t - ph
        for edge in (VIS * LINE, RETR * LINE, (RETR + 2) * LINE, FRAME):
            if ph < edge - 1e-6:
                return base + edge + 1e-4            # just inside the new state
        return base + FRAME + 1e-4

    def dos_clock(t):
        """DOS's time of day in hundredths: the BIOS tick count (18.2 Hz) converted as DOS does."""
        ticks = int(t / 65536)
        return CLOCK0 + int(ticks * 65536 * 100 / PIT_HZ)

    # ---- DOS / PMODE/W services ----------------------------------------------------------------------------
    def open_file(name, mode):
        n = name.replace('\\', '/').split('/')[-1]
        path = None
        for f in os.listdir(ORIG):
            if f.lower() == n.lower():
                path = os.path.join(ORIG, f)
        if path is None:
            return None
        h = st['nextfh']
        st['nextfh'] += 1
        st['files'][h] = [path, 0]
        return h

    def int21():
        eax = reg(UC_X86_REG_EAX)
        ah = (eax >> 8) & 0xff
        ax = eax & 0xffff
        edx = reg(UC_X86_REG_EDX)
        ebx = reg(UC_X86_REG_EBX)
        ecx = reg(UC_X86_REG_ECX)
        count('int21/%02x' % ah)
        ds = sel_base(reg(UC_X86_REG_DS))
        if ah == 0x09:
            text(cstr(ds + edx, b'$'))
            setcf(0)
        elif ah == 0x02:
            text(chr(edx & 0xff))
        elif ah == 0x4c:
            print('exit code %d at frame %d (time %.2f s)' % (eax & 0xff, st['frame'], st['now'] / PIT_HZ),
                  flush=True)
            st['stop'] = True
            mu.emu_stop()
        elif ah == 0x30:
            mu.reg_write(UC_X86_REG_EAX, (eax & ~0xffff) | 0x0006)       # DOS 6.0
            mu.reg_write(UC_X86_REG_EBX, ebx & ~0xffff)
            setcf(0)
        elif ah == 0x35:
            n = eax & 0xff
            mu.reg_write(UC_X86_REG_ES, SEL_CODE)
            mu.reg_write(UC_X86_REG_EBX, st['vec'].get(n, IRET))
            setcf(0)
        elif ah == 0x25:
            n = eax & 0xff
            st['vec'][n] = edx
            print('set PM vector %#x -> %x (frame %d, time %.3f s)' % (n, edx, st['frame'], st['now'] / PIT_HZ),
                  flush=True)
            setcf(0)
        elif ah == 0x4a:
            setcf(0)
        elif ax == 0xff00:
            mu.reg_write(UC_X86_REG_EAX, eax | 0xff)                     # PMODE/W answers like DOS/4G (GS = 0)
            mu.reg_write(UC_X86_REG_GS, 0)
        elif ah == 0x48:
            if eax & 0x80000000:                  # extended: EBX bytes -> EAX linear
                size = ebx
            else:
                size = (ebx & 0xffff) * 16
            lin = st['heap']
            st['heap'] = (st['heap'] + size + 0xfff) & ~0xfff
            if st['heap'] > RAM:
                setcf(1)
                mu.reg_write(UC_X86_REG_EAX, 8)
                print('int 21h 48h: out of memory (%d bytes)' % size, flush=True)
                return
            st['blocks'][lin] = size
            if eax & 0x80000000:
                mu.reg_write(UC_X86_REG_EAX, lin)
            else:
                sel = new_sel(lin, size - 1)
                mu.reg_write(UC_X86_REG_EAX, sel)
            print('int 21h 48h eax=%x: %d bytes at %#x' % (eax, size, lin), flush=True)
            setcf(0)
        elif ah == 0x49:
            setcf(0)
        elif ah == 0x3d or ah == 0x3c:
            name = cstr(ds + edx)
            h = open_file(name, eax & 0xff) if ah == 0x3d else None
            print('open %r -> %s' % (name, h), flush=True)
            if h is None:
                setcf(1)
                mu.reg_write(UC_X86_REG_EAX, 2)
            else:
                mu.reg_write(UC_X86_REG_EAX, h)
                setcf(0)
        elif ah == 0x3e:
            st['files'].pop(ebx & 0xffff, None)
            setcf(0)
        elif ah == 0x3f:
            f = st['files'].get(ebx & 0xffff)
            if f is None:
                setcf(1)
                mu.reg_write(UC_X86_REG_EAX, 6)
                return
            data = open(f[0], 'rb').read()[f[1]:f[1] + ecx]
            f[1] += len(data)
            mu.mem_write(ds + edx, data)
            mu.reg_write(UC_X86_REG_EAX, len(data))
            setcf(0)
        elif ah == 0x40:
            h = ebx & 0xffff
            data = bytes(mu.mem_read(ds + edx, ecx))
            if h in (1, 2):
                text(data.decode('latin1'))
            mu.reg_write(UC_X86_REG_EAX, ecx)
            setcf(0)
        elif ah == 0x42:
            f = st['files'].get(ebx & 0xffff)
            if f is None:
                setcf(1)
                return
            off = ((ecx & 0xffff) << 16) | (edx & 0xffff)
            if off >= 0x80000000:
                off -= 1 << 32
            size = os.path.getsize(f[0])
            f[1] = [off, f[1] + off, size + off][eax & 0xff]
            mu.reg_write(UC_X86_REG_EAX, (eax & ~0xffff) | (f[1] & 0xffff))
            mu.reg_write(UC_X86_REG_EDX, (edx & ~0xffff) | ((f[1] >> 16) & 0xffff))
            setcf(0)
        elif ah == 0x44:
            al = eax & 0xff
            if al == 0:
                h = ebx & 0xffff
                mu.reg_write(UC_X86_REG_EDX, (edx & ~0xffff) | (0x80d3 if h < 5 else 0x0002))
            setcf(0)
        elif ah == 0x19:
            mu.reg_write(UC_X86_REG_EAX, (eax & ~0xff) | 2)
        elif ah == 0x47:
            mu.mem_write(sel_base(reg(UC_X86_REG_DS)) + reg(UC_X86_REG_ESI), b'HYPER\x00')
            setcf(0)
        elif ah == 0x2c:
            c = dos_clock(st['now'])
            eip = reg(UC_X86_REG_EIP)
            if st['clk_spin'] == (eip, c):            # Watcom's delay() spins on the clock: jump to its next step
                t = (int(st['now'] / 65536) + 1) * 65536 + 1e-3
                st['now'] = t
                c = dos_clock(t)
                if not st['in_irq']:
                    st['skip'] = True
                    mu.emu_stop()
            st['clk_spin'] = (eip, c)
            hs, s = c % 100, c // 100
            hh_, mm_, ss_ = (s // 3600) % 24, (s // 60) % 60, s % 60
            mu.reg_write(UC_X86_REG_ECX, (ecx & ~0xffff) | hh_ << 8 | mm_)
            mu.reg_write(UC_X86_REG_EDX, (edx & ~0xffff) | ss_ << 8 | hs)
        elif ah in (0x07, 0x08, 0x01):
            print('key read with int 21h ah=%02x: Enter' % ah, flush=True)
            mu.reg_write(UC_X86_REG_EAX, (eax & ~0xff) | 0x0d)
        elif ah == 0x2a:
            mu.reg_write(UC_X86_REG_EAX, (eax & ~0xff) | 6)                # Saturday
            mu.reg_write(UC_X86_REG_ECX, (ecx & ~0xffff) | 1998)
            mu.reg_write(UC_X86_REG_EDX, (edx & ~0xffff) | 0x060d)       # 13 June
        else:
            print('int 21h ax=%04x unhandled at %x' % (ax, reg(UC_X86_REG_EIP)), flush=True)
            setcf(1)

    # ---- VESA (real-mode int 10h AX=4Fxx through int 31h 0300) ----------------------------------------------
    def vesa(r):
        ax = r['eax'] & 0xffff
        lin = (r['es'] << 4) + (r['edi'] & 0xffff)
        if ax == 0x4f00:
            blk = bytearray(512)
            blk[0:4] = b'VESA'
            struct.pack_into('<HIIIH', blk, 4, 0x0200, (VBEBUF >> 4) << 16 | 0x100, 0,
                             (VBEBUF >> 4) << 16 | 0x0, LFB_SIZE >> 16)
            mu.mem_write(lin, bytes(blk))
            ml = b''.join(struct.pack('<H', m) for m in MODES) + b'\xff\xff'
            mu.mem_write(VBEBUF, ml + bytes(0x100 - len(ml)))
            mu.mem_write(VBEBUF + 0x100, b'run_hyper VBE\x00')
            r['eax'] = 0x4f
        elif ax == 0x4f01:
            m = r['ecx'] & 0x1ff
            if m not in MODES:
                r['eax'] = 0x014f
                return
            b = bytearray(256)
            bits = MODES[m]
            pitch = W * ((bits + 7) // 8)
            struct.pack_into('<HBBHHHHIH', b, 0, 0x9b, 7, 0, 64, 64, 0xa000, 0, 0, pitch)
            struct.pack_into('<HHBBBBBBBBB', b, 0x12, W, H, 8, 8, 1, bits, 1, 6, 0, LFB_SIZE // (pitch * H) - 1, 1)
            b[0x1f:0x27] = {32: bytes((8, 16, 8, 8, 8, 0, 8, 24)), 24: bytes((8, 16, 8, 8, 8, 0, 0, 0)),
                            16: bytes((5, 11, 6, 5, 5, 0, 0, 0)), 15: bytes((5, 10, 5, 5, 5, 0, 1, 15))}[bits]
            struct.pack_into('<I', b, 0x28, LFB)
            mu.mem_write(lin, bytes(b))
            r['eax'] = 0x4f
        elif ax == 0x4f02:
            st['mode'] = r['ebx'] & 0xffff
            m = st['mode'] & 0x1ff
            st['gfx'] = m in MODES
            if st['gfx']:
                st['bits'] = MODES[m]
                st['pitch'] = W * ((st['bits'] + 7) // 8)
                if not st['mode'] & 0x8000:
                    mu.mem_write(LFB, bytes(LFB_SIZE))
            st['disp'] = 0
            print('VBE set mode %#x (frame %d, time %.3f s)' % (st['mode'], st['frame'], st['now'] / PIT_HZ),
                  flush=True)
            r['eax'] = 0x4f
        elif ax == 0x4f07:
            bl = r['ebx'] & 0xff
            if bl in (0, 0x80):
                st['disp'] = (r['edx'] & 0xffff) * st['pitch'] + (r['ecx'] & 0xffff) * ((st['bits'] + 7) // 8)
                st['flips'] += 1
            else:
                bpp = (st['bits'] + 7) // 8
                r['ecx'] = (st['disp'] % st['pitch']) // bpp
                r['edx'] = st['disp'] // st['pitch']
                r['ebx'] &= ~0xffff
            r['eax'] = 0x4f
        elif ax == 0x4f05:
            r['eax'] = 0x4f
            r['edx'] &= ~0xffff
        elif ax == 0x4f0a:
            r['eax'] = 0x0100                   # no protected-mode interface
        else:
            print('VBE %04x unhandled' % ax, flush=True)
            r['eax'] = 0x0100

    def int10_rm(r):
        ax = r['eax'] & 0xffff
        ah = ax >> 8
        count('rmint10/%02x' % ah)
        if ah == 0x4f:
            vesa(r)
        elif ah == 0x00:
            st['mode'] = ax & 0xff
            st['gfx'] = False
            print('int 10h set mode %#x (frame %d)' % (st['mode'], st['frame']), flush=True)
        elif ah == 0x03:
            r['edx'] &= ~0xffff
            r['ecx'] = (r['ecx'] & ~0xffff) | 0x0607
        elif ah in (0x02, 0x0e, 0x09, 0x01):
            if ah == 0x0e:
                text(chr(ax & 0xff))
        else:
            print('real-mode int 10h ax=%04x unhandled' % ax, flush=True)

    RMS = (('edi', 0, 4), ('esi', 4, 4), ('ebp', 8, 4), ('ebx', 0x10, 4), ('edx', 0x14, 4), ('ecx', 0x18, 4),
           ('eax', 0x1c, 4), ('flags', 0x20, 2), ('es', 0x22, 2), ('ds', 0x24, 2))

    def int31():
        eax = reg(UC_X86_REG_EAX)
        ax = eax & 0xffff
        ebx = reg(UC_X86_REG_EBX)
        count('int31/%04x' % ax)
        if ax == 0x0006:
            b = sel_base(ebx & 0xffff)
            mu.reg_write(UC_X86_REG_ECX, (reg(UC_X86_REG_ECX) & ~0xffff) | (b >> 16))
            mu.reg_write(UC_X86_REG_EDX, (reg(UC_X86_REG_EDX) & ~0xffff) | (b & 0xffff))
            setcf(0)
        elif ax == 0x0002:
            seg = ebx & 0xffff
            sel = new_sel(seg << 4, 0xffff)
            mu.reg_write(UC_X86_REG_EAX, (eax & ~0xffff) | sel)
            setcf(0)
        elif ax == 0x0000:
            sel = new_sel(0, 0)
            for _ in range(max(1, reg(UC_X86_REG_ECX) & 0xffff) - 1):
                new_sel(0, 0)
            mu.reg_write(UC_X86_REG_EAX, (eax & ~0xffff) | sel)
            setcf(0)
        elif ax == 0x0007:
            sel = ebx & 0xfff8
            b = (reg(UC_X86_REG_ECX) & 0xffff) << 16 | (reg(UC_X86_REG_EDX) & 0xffff)
            lim = st['sels'].get(sel, (0, 0))[1]
            st['sels'][sel] = (b, lim)
            mu.mem_write(GDT + sel, desc(b, min(lim, 0xfffff), 0x92, 0xc))
            setcf(0)
        elif ax == 0x0008:
            sel = ebx & 0xfff8
            lim = (reg(UC_X86_REG_ECX) & 0xffff) << 16 | (reg(UC_X86_REG_EDX) & 0xffff)
            b = st['sels'].get(sel, (0, 0))[0]
            st['sels'][sel] = (b, lim)
            mu.mem_write(GDT + sel, desc(b, lim >> 12 if lim > 0xfffff else lim, 0x92,
                                         0xc if lim > 0xfffff else 4))
            setcf(0)
        elif ax in (0x0009, 0x0001, 0x0600, 0x0601, 0x0101, 0x0702, 0x0703, 0x000a):
            if ax == 0x000a:
                sel = new_sel(sel_base(ebx & 0xffff), 0xfffff)
                mu.reg_write(UC_X86_REG_EAX, (eax & ~0xffff) | sel)
            setcf(0)
        elif ax == 0x0100:
            paras = ebx & 0xffff
            lin = st['dos']
            st['dos'] += (paras * 16 + 0xff) & ~0xff
            sel = new_sel(lin, paras * 16 - 1)
            mu.reg_write(UC_X86_REG_EAX, (eax & ~0xffff) | (lin >> 4))
            mu.reg_write(UC_X86_REG_EDX, (reg(UC_X86_REG_EDX) & ~0xffff) | sel)
            print('DPMI DOS memory %d paragraphs -> segment %#x selector %#x' % (paras, lin >> 4, sel), flush=True)
            setcf(0)
        elif ax == 0x0501:
            size = (ebx & 0xffff) << 16 | (reg(UC_X86_REG_ECX) & 0xffff)
            lin = st['heap']
            st['heap'] = (st['heap'] + size + 0xfff) & ~0xfff
            mu.reg_write(UC_X86_REG_EBX, (ebx & ~0xffff) | (lin >> 16))
            mu.reg_write(UC_X86_REG_ECX, (reg(UC_X86_REG_ECX) & ~0xffff) | (lin & 0xffff))
            mu.reg_write(UC_X86_REG_ESI, (reg(UC_X86_REG_ESI) & ~0xffff) | (lin >> 16))
            mu.reg_write(UC_X86_REG_EDI, (reg(UC_X86_REG_EDI) & ~0xffff) | (lin & 0xffff))
            print('DPMI 0501: %d bytes at %#x' % (size, lin), flush=True)
            setcf(0)
        elif ax == 0x0502:
            setcf(0)
        elif ax == 0x0500:
            buf = bytearray(48)
            free = RAM - st['heap']
            struct.pack_into('<III', buf, 0, free, free >> 12, free >> 12)
            for i in range(3, 12):
                struct.pack_into('<I', buf, i * 4, free >> 12 if i in (4, 5, 6, 8) else 0xffffffff)
            mu.mem_write(sel_base(reg(UC_X86_REG_ES)) + reg(UC_X86_REG_EDI), bytes(buf))
            setcf(0)
        elif ax == 0x0204:
            n = ebx & 0xff
            mu.reg_write(UC_X86_REG_ECX, (reg(UC_X86_REG_ECX) & ~0xffff) | SEL_CODE)
            mu.reg_write(UC_X86_REG_EDX, st['vec'].get(n, IRET))
            setcf(0)
        elif ax == 0x0205:
            n = ebx & 0xff
            st['vec'][n] = reg(UC_X86_REG_EDX)
            print('DPMI set PM vector %#x -> %x (frame %d)' % (n, reg(UC_X86_REG_EDX), st['frame']), flush=True)
            setcf(0)
        elif ax == 0x0200:
            mu.reg_write(UC_X86_REG_ECX, reg(UC_X86_REG_ECX) & ~0xffff)
            mu.reg_write(UC_X86_REG_EDX, reg(UC_X86_REG_EDX) & ~0xffff)
            setcf(0)
        elif ax == 0x0201:
            setcf(0)
        elif ax == 0x0300:
            edi = sel_base(reg(UC_X86_REG_ES)) + reg(UC_X86_REG_EDI)
            blk = bytes(mu.mem_read(edi, 0x32))
            r = {k: int.from_bytes(blk[o:o + n], 'little') for k, o, n in RMS}
            intno = ebx & 0xff
            if intno == 0x10:
                int10_rm(r)
            else:
                print('real-mode int %x ax=%04x (simulated, ignored)' % (intno, r['eax'] & 0xffff), flush=True)
            b = bytearray(blk)
            for k, o, n in RMS:
                b[o:o + n] = (r[k] & ((1 << (8 * n)) - 1)).to_bytes(n, 'little')
            mu.mem_write(edi, bytes(b))
            setcf(0)
        elif ax == 0x0800:
            phys = (ebx & 0xffff) << 16 | reg(UC_X86_REG_ECX) & 0xffff
            size = (reg(UC_X86_REG_ESI) & 0xffff) << 16 | reg(UC_X86_REG_EDI) & 0xffff
            print('DPMI map physical %#x size %#x' % (phys, size), flush=True)
            setcf(0)                            # identity: BX:CX unchanged
        elif ax == 0x0400:
            mu.reg_write(UC_X86_REG_EAX, (eax & ~0xffff) | 0x005a)
            mu.reg_write(UC_X86_REG_EBX, (ebx & ~0xffff) | 0x0003)
            mu.reg_write(UC_X86_REG_ECX, (reg(UC_X86_REG_ECX) & ~0xff) | 5)
            mu.reg_write(UC_X86_REG_EDX, (reg(UC_X86_REG_EDX) & ~0xffff) | 0x0870)
            setcf(0)
        else:
            print('int 31h ax=%04x unhandled at %x' % (ax, reg(UC_X86_REG_EIP)), flush=True)
            setcf(1)

    def int10():
        eax = reg(UC_X86_REG_EAX)
        ah = (eax >> 8) & 0xff
        count('int10/%02x' % ah)
        if ah == 0x00:
            m = eax & 0x7f
            st['gfx'] = False
            st['mode'] = m
            print('int 10h set mode %#x (frame %d, time %.3f s)' % (m, st['frame'], st['now'] / PIT_HZ), flush=True)
        elif ah == 0x0f:
            mu.reg_write(UC_X86_REG_EAX, (eax & ~0xffff) | (0x5000 | 3))
        elif ah in (0x02, 0x03, 0x0e, 0x09, 0x01, 0x10, 0x11, 0x12, 0x1a):
            if ah == 0x0e:
                text(chr(eax & 0xff))
            if ah == 0x1a:
                mu.reg_write(UC_X86_REG_EAX, (eax & ~0xffff) | 0x1a)
                mu.reg_write(UC_X86_REG_EBX, (reg(UC_X86_REG_EBX) & ~0xffff) | 0x08)
        else:
            print('int 10h ax=%04x unhandled' % (eax & 0xffff), flush=True)

    def on_intr(mu, intno, _):
        if intno == 0x31:
            int31()
        elif intno == 0x21:
            int21()
        elif intno == 0x10:
            int10()
        elif intno == 0x16:
            ah = (reg(UC_X86_REG_EAX) >> 8) & 0xff
            count('int16/%02x' % ah)
            if ah in (0x01, 0x11):
                setflag(0x40, 1)
            else:
                mu.reg_write(UC_X86_REG_EAX, reg(UC_X86_REG_EAX) & ~0xffff)
        elif intno == 0x2f:
            count('int2f/%04x' % (reg(UC_X86_REG_EAX) & 0xffff))
        elif intno == 0x33:
            count('int33')
            mu.reg_write(UC_X86_REG_EAX, reg(UC_X86_REG_EAX) & ~0xffff)
        elif intno == 3:
            print('int 3 at %x' % reg(UC_X86_REG_EIP), flush=True)
        else:
            print('int %x at %x: stop' % (intno, reg(UC_X86_REG_EIP)), flush=True)
            print(' '.join('%s=%x' % (n, reg(r)) for n, r in (
                ('eax', UC_X86_REG_EAX), ('ebx', UC_X86_REG_EBX), ('ecx', UC_X86_REG_ECX), ('edx', UC_X86_REG_EDX),
                ('esi', UC_X86_REG_ESI), ('edi', UC_X86_REG_EDI), ('ebp', UC_X86_REG_EBP), ('esp', UC_X86_REG_ESP))),
                flush=True)
            st['stop'] = True
            mu.emu_stop()

    # ---- ports ----------------------------------------------------------------------------------------------
    DMA_PAGE = {0x87: 0, 0x83: 1, 0x81: 2, 0x82: 3, 0x8f: 4, 0x8b: 5, 0x89: 6, 0x8a: 7}
    dma = {'addr': [0] * 8, 'count': [0] * 8, 'page': [0] * 8, 'ff': [0, 0], 'mode': [0] * 8}

    def dma_out(port, val):
        if port < 0x10:
            c, ch0 = 0, 0
            p = port
        else:
            c, ch0 = 1, 4
            p = (port - 0xc0) >> 1
        if p < 8:
            ch = ch0 + (p >> 1)
            key = 'addr' if p % 2 == 0 else 'count'
            if dma['ff'][c] == 0:
                dma[key][ch] = (dma[key][ch] & 0xff00) | val
            else:
                dma[key][ch] = (dma[key][ch] & 0x00ff) | (val << 8)
            dma['ff'][c] ^= 1
        elif p == 0xc:
            dma['ff'][c] = 0
        elif p == 0xb:
            dma['mode'][ch0 + (val & 3)] = val

    def dma_read(ch):
        n = dma['count'][ch] + 1
        if ch < 4:
            lin = dma['page'][ch] << 16 | dma['addr'][ch]
        else:
            lin = (dma['page'][ch] & 0xfe) << 16 | dma['addr'][ch] << 1
            n *= 2
        return bytes(mu.mem_read(lin, n))

    def on_in(mu, port, size, _):
        ins['%x' % port] = ins.get('%x' % port, 0) + 1
        if port == 0x3da:
            t = st['now']
            v = vga_status(t)
            eip = reg(UC_X86_REG_EIP)
            if st['spin'] == (eip, v):
                st['now'] = vga_next_change(t)
                v = vga_status(st['now'])
                if not st['in_irq']:
                    st['skip'] = True
                    mu.emu_stop()
            st['spin'] = (eip, v)
            return v
        if port == 0x40:
            if st['latch'] is None:
                st['latch'] = pit_counter()
                st['latch_n'] = 0
            v = st['latch'] >> (8 * st['latch_n'])
            st['latch_n'] += 1
            if st['latch_n'] == 2:
                st['latch'] = None
            return v & 0xff
        if port == 0x21:
            return st['pic_mask']
        if port == 0xa1:
            return st['pic2_mask']
        if port == 0x60:
            return st['kbd_data']
        if port == 0x64:
            return 0x14
        if port == 0x61:
            return 0
        if gus.base <= port < gus.base + 0x10 or gus.base + 0x100 <= port < gus.base + 0x108:
            return gus.inp(port, size)
        return 0xff if size == 1 else 0xffff

    def on_out(mu, port, size, val, _):
        outs[port] = outs.get(port, 0) + 1
        if port == 0x43:
            if val & 0xc0 == 0:
                if val & 0x30 == 0:
                    st['latch'] = pit_counter()
                    st['latch_n'] = 0
                else:
                    st['pit_w'] = 0
                    st['pit_mode'] = (val >> 1) & 7
                    if st['pit_mode'] > 5:
                        st['pit_mode'] -= 4
                    st['pit_armed'] = False
        elif port == 0x40:
            if st['pit_w'] == 0:
                st['pit_lo'] = val & 0xff
                st['pit_w'] = 1
            else:
                c = st['pit_lo'] | (val & 0xff) << 8
                st['pit_count'] = c or 0x10000
                st['pit_start'] = st['now']
                st['pit_armed'] = True
                st['next_irq'] = st['now'] + st['pit_count']
                st['pit_w'] = 0
        elif port == 0x21:
            st['pic_mask'] = val & 0xff
        elif port == 0xa1:
            st['pic2_mask'] = val & 0xff
        elif port < 0x10 or 0xc0 <= port < 0xe0:
            dma_out(port, val & 0xff)
        elif port in DMA_PAGE:
            dma['page'][DMA_PAGE[port]] = val & 0xff
        elif gus.base <= port < gus.base + 0x10 or gus.base + 0x100 <= port < gus.base + 0x108:
            gus.out(port, size, val)

    gus.dma = dma_read

    def irq_vector(irq):
        return irq + 8 if irq < 8 else irq + 0x68

    def run_handler(vec):
        """Run an interrupt handler to its iretd (retrace waits inside it let time pass)."""
        ctx = mu.context_save()
        esp = reg(UC_X86_REG_ESP) - 12
        mu.mem_write(esp, struct.pack('<III', SENTINEL, SEL_CODE, 0x202))
        mu.reg_write(UC_X86_REG_ESP, esp)
        st['in_irq'] = True
        pc = vec
        try:
            for _ in range(100):
                mu.emu_start(pc, SENTINEL, count=200_000_000)
                pc = reg(UC_X86_REG_EIP)
                if pc == SENTINEL or st['stop']:
                    break
        except UcError as e:
            print('error in irq handler at %x: %s' % (reg(UC_X86_REG_EIP), e), flush=True)
            st['stop'] = True
        st['in_irq'] = False
        mu.context_restore(ctx)

    def gus_irq():
        v = st['vec'].get(irq_vector(11))
        if v is not None and not st['in_irq']:
            run_handler(v)
    gus.raise_irq = gus_irq

    def key_event(code):
        """A key press or release: the scan code on port 0x60 and IRQ1."""
        v = st['vec'].get(9)
        st['kbd_data'] = code
        print('key %#04x (frame %d, time %.3f s)' % (code, st['frame'], st['now'] / PIT_HZ), flush=True)
        if v is not None:
            run_handler(v)

    def music():
        h = rd32(GMP_HANDLE)
        if not h:
            return -1, -1, -1
        info = rd32(h + 0x4c)
        if not info:
            return -1, -1, -1
        return rd32(info), rd32(info + 4), rd32(info + 8)

    def on_script(mu, addr, size, _):
        i = reg(UC_X86_REG_ESI)                     # main keeps the index in ESI here ([0x45db98] is written later)
        e = struct.unpack('<7i', bytes(mu.mem_read(SCRIPT + 28 * i, 28)))
        slog.write('%d %.5f %d %d %d %d %x %d %d %d\n' % (st['frame'], st['now'] / PIT_HZ, i, e[0], e[1], e[2],
                                                          e[3] & 0xffffffff, e[4], e[5], e[6]))
        slog.flush()
        if e[2] == 0:
            st['snap_pending'] = True
        print('script %d: %d:%02d type %d %x (%d, %d, %d) frame %d time %.3f music %s' % (
            i, e[0], e[1], e[2], e[3] & 0xffffffff, e[4], e[5], e[6], st['frame'], st['now'] / PIT_HZ, music()),
            flush=True)

    def on_menu(mu, addr, size, _):
        if not st['menu']:
            st['menu'] = True
            code = SCANCODES[a.mode_key.lower()]
            st['kbd'] = [(st['now'] + 0.01 * PIT_HZ, code), (st['now'] + 0.11 * PIT_HZ, code | 0x80)]

    def on_delay(mu, addr, size, _):
        ms = reg(UC_X86_REG_EAX)
        esp = reg(UC_X86_REG_ESP)
        ret = rd32(esp)
        mu.reg_write(UC_X86_REG_ESP, esp + 4)
        mu.reg_write(UC_X86_REG_EIP, ret)
        st['sleep'] = st['now'] + ms * PIT_HZ / 1000
        print('delay(%d) at frame %d' % (ms, st['frame']), flush=True)
        st['skip'] = True
        mu.emu_stop()

    def on_draw(mu, addr, size, _):
        st['draws'] += 1

    traced = set()

    def on_trace(mu, addr, size, _):
        if addr not in traced:
            traced.add(addr)
            print('trace %x frame %d time %.3f' % (addr, st['frame'], st['now'] / PIT_HZ), flush=True)

    for x in filter(None, a.trace.split(',')):
        mu.hook_add(UC_HOOK_CODE, on_trace, None, int(x, 16), int(x, 16))
    for x in SCRIPT_RUN:
        mu.hook_add(UC_HOOK_CODE, on_script, None, x, x)
    mu.hook_add(UC_HOOK_CODE, on_menu, None, MENU_WAIT, MENU_WAIT)
    mu.hook_add(UC_HOOK_CODE, on_draw, None, FRAME_CALL, FRAME_CALL)
    mu.hook_add(UC_HOOK_CODE, on_delay, None, DELAY, DELAY)
    mu.hook_add(UC_HOOK_INSN, on_in, None, 1, 0, UC_X86_INS_IN)
    mu.hook_add(UC_HOOK_INSN, on_out, None, 1, 0, UC_X86_INS_OUT)
    mu.hook_add(UC_HOOK_INTR, on_intr)

    # ---- writer scope: check writer_model.py against the program on every call of 0x405a48
    if a.check_writer:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import writer_model
        wf0, wf1 = (int(x) for x in a.check_writer.split(':'))
        dump_frames = {int(x) for x in a.dump_writer.split(',') if x}
        wlog = open(a.out + '.writer', 'w')
        wstate = {}
        RETS = [x + 5 for x in (0x401849, 0x4020a6, 0x4024e4, 0x402dbc, 0x403d6b, 0x404007, 0x404305, 0x404611,
                                0x404f89, 0x406568, 0x406a5a, 0x407622, 0x407c40, 0x407fa4, 0x408520, 0x408b40,
                                0x4092e9)]
        WATCH = [(writer_model.ALPHA, 43), (writer_model.TABLE, 43 * 36), (0x47b060, 0x38), (writer_model.SEED, 4)]

        def fbptr():
            e = rd32(0x45db60)
            return rd32(e + 0x3c + 4 * rd32(e + 0x50))

        def on_writer_in(mu, addr, size, _):
            if not (wf0 <= st['frame'] <= wf1):
                return
            fb = np.frombuffer(bytes(mu.mem_read(fbptr(), 320 * 240 * 4)), '<u4').copy()
            mem = {k: bytes(mu.mem_read(k, n)) for k, n in WATCH}
            tasks = []
            t = rd32(writer_model.TAIL)
            while t:
                tasks.append((t, bytes(mu.mem_read(t, 0x24))))
                t = rd32(t + 4)
            wstate['in'] = (fb, mem, tasks)

        def rd_at_entry(addr, n):
            fb, mem, tasks = wstate['in']
            b = bytearray(mu.mem_read(addr, n))
            for base, data in list(mem.items()) + tasks:
                lo, hi = max(addr, base), min(addr + n, base + len(data))
                if lo < hi:
                    b[lo - addr:hi - addr] = data[lo - base:hi - base]
            return bytes(b)

        def on_writer_out(mu, addr, size, _):
            if 'in' not in wstate:
                return
            fb0 = wstate['in'][0]
            model = writer_model.Writer(rd_at_entry)
            try:
                fbm = model.run(fb0)
                err = ''
            except Exception as ex:                 # noqa
                fbm, err = fb0, repr(ex)
            fb1 = np.frombuffer(bytes(mu.mem_read(fbptr(), 320 * 240 * 4)), '<u4')
            vis = slice(0, 320 * 200)
            diff = (fbm[vis] ^ fb1[vis]) & 0xffffff
            bad = int(np.count_nonzero(diff))
            mbad = []
            for k, v in model.w.items():
                if k in (writer_model.SEED,) or True:
                    real = bytes(mu.mem_read(k, len(v)))
                    if real != v:
                        mbad.append((hex(k), v.hex(), real.hex()))
            changed = np.count_nonzero((fb0[vis] ^ fb1[vis]) & 0xffffff)
            wlog.write('frame %d dt %d calls %d changed %d bad %d mem %s %s log %s\n' % (
                st['frame'], rd32(writer_model.DT), model.rand_calls, changed, bad, mbad, err,
                [x for x in model.log]))
            wlog.flush()
            if st['frame'] in dump_frames or (bad and st['frame'] % 1 == 0 and wstate.get('dumped', 0) < 20):
                wstate['dumped'] = wstate.get('dumped', 0) + (1 if bad else 0)
                np.savez_compressed('%s_f%d.npz' % (a.out, st['frame']), before=fb0, after=fb1, model=fbm)
            del wstate['in']

        mu.hook_add(UC_HOOK_CODE, on_writer_in, None, 0x405a48, 0x405a48)
        for x in RETS:
            mu.hook_add(UC_HOOK_CODE, on_writer_out, None, x, x)

    eip = ENTRY
    if a.load:
        snap = pickle.load(open(a.snap, 'rb'))
        mu.mem_write(0, snap['mem'])
        mu.mem_write(LFB, snap['lfb'])
        mu.context_restore(snap['ctx'])
        st.update(snap['st'])
        gus.__dict__.update(snap['gus'])
        gus.log = glog
        gus.dma = dma_read
        gus.raise_irq = gus_irq
        dma.update(snap['dma'])
        eip = snap['eip']
        print('resumed at frame %d' % st['frame'])

    frames = None if a.no_frames else open(a.out + '.frames', 'wb')
    if frames is not None:
        frames.write(b'HYPRFRM1' + struct.pack('<IIII', W, H, W * H * 3, 24))
    ticks = open(a.out + '.ticks', 'w')
    ticks.write('# frame time_s order pattern row refresh refresh2 script framefn draws irqs eip\n')
    snap_frames = {int(x) for x in a.snap_at.split(',') if x}

    def save_snap(name, eip):
        os.makedirs(a.snapdir, exist_ok=True)
        g = {k: v for k, v in gus.__dict__.items() if k not in ('log', 'dma', 'raise_irq')}
        path = os.path.join(a.snapdir, name)
        pickle.dump({'mem': bytes(mu.mem_read(0, st['heap'])), 'lfb': bytes(mu.mem_read(LFB, LFB_SIZE)),
                     'ctx': mu.context_save(), 'st': dict(st), 'gus': g, 'dma': dma, 'eip': eip,
                     'hz': a.hz}, open(path, 'wb'))
        print('snapshot %s at frame %d' % (path, st['frame']), flush=True)

    def visible():
        """The picture on screen as 320x240 RGB bytes."""
        if not st['gfx']:
            return bytes(W * H * 3)
        bits = st['bits']
        if bits == 32:
            px = np.frombuffer(bytes(mu.mem_read(LFB + st['disp'], W * H * 4)), np.uint8).reshape(H, W, 4)
            return px[:, :, 2::-1].tobytes()
        if bits == 24:
            px = np.frombuffer(bytes(mu.mem_read(LFB + st['disp'], W * H * 3)), np.uint8).reshape(H, W, 3)
            return px[:, :, ::-1].tobytes()
        px = np.frombuffer(bytes(mu.mem_read(LFB + st['disp'], W * H * 2)), '<u2').reshape(H, W).astype(np.uint32)
        if bits == 16:
            rgb = np.stack([((px >> 11) & 31) * 255 // 31, ((px >> 5) & 63) * 255 // 63, (px & 31) * 255 // 31], -1)
        else:
            rgb = np.stack([(px >> 10) & 31, (px >> 5) & 31, px & 31], axis=-1) * 255 // 31
        return rgb.astype(np.uint8).tobytes()

    def record(eip):
        o, p, r = music()
        ticks.write('%d %.5f %d %d %d %d %d %d %x %d %d %x\n' % (
            st['frame'], st['now'] / PIT_HZ, o, p, r, rd32(V_REFRESH), rd32(V_REFRESH2), rd32(V_SCRIPT),
            rd32(V_FRAMEFN), st['draws'], st['irqs'], eip))
        if frames is not None:
            frames.write(visible())

    # frames are recorded at the start of each refresh's line 0; a resumed run continues at the snapshot's frame
    next_frame = FRAME * (st['frame'] + 1)
    while not st['stop'] and st['frame'] < a.frames:
        # the next event: a key, a PIT interrupt or the start of a retrace
        if st['kbd'] and st['now'] >= st['kbd'][0][0]:
            key_event(st['kbd'].pop(0)[1])
            continue
        irq_t = st['next_irq'] if (st['pit_armed'] and 8 in st['vec'] and not st['pic_mask'] & 1) else None
        if irq_t is not None and irq_t <= next_frame and st['now'] >= irq_t - 1e-6:
            if st['pit_mode'] == 0:
                st['pit_armed'] = False
                st['next_irq'] = None
            else:
                st['pit_start'] = irq_t
                st['next_irq'] = irq_t + st['pit_count']
            st['irqs'] += 1
            gus.tick = st['irqs']
            run_handler(st['vec'][8])
            continue
        if st['now'] >= next_frame - 1e-6:
            f = st['frame']
            if f in snap_frames or (a.snap_script and st['snap_pending']):
                st['snap_pending'] = False
                save_snap('f%d.snap' % f, eip)
            record(eip)
            st['frame'] += 1
            next_frame += FRAME
            if f % 60 == 0:
                print('frame %d time %.2f music %s refresh %d draws %d eip %x' % (
                    f, st['now'] / PIT_HZ, music(), rd32(V_REFRESH), st['draws'], eip), flush=True)
            continue
        if st['pit_armed'] and st['now'] >= (st['next_irq'] or 0) and irq_t is None and st['pit_mode'] == 0:
            st['pit_armed'] = False                  # interrupt masked or no handler: the one shot is lost
        rate = a.ips
        q = a.quantum or max(500, int(a.ips // 20000))
        limit = next_frame if irq_t is None else min(irq_t, next_frame)
        if st['kbd']:
            limit = min(limit, st['kbd'][0][0])
        if st['sleep'] > st['now']:                  # in delay(): time passes, interrupts come, main waits
            st['now'] = min(st['sleep'], limit)
            continue
        n = int(min(q, max(1.0, (limit - st['now']) * rate / PIT_HZ + 1)))
        st['skip'] = False
        try:
            mu.emu_start(eip, 0xffffffff, count=n)
        except UcError as e:
            print('error in main at %x: %s' % (reg(UC_X86_REG_EIP), e), flush=True)
            break
        eip = reg(UC_X86_REG_EIP)
        if not st['skip']:
            st['now'] += n * PIT_HZ / rate
    open(a.out + '.dram', 'wb').write(bytes(gus.dram))
    ticks.close()
    if frames is not None:
        frames.close()
    glog.close()
    slog.close()
    print('ended at frame %d, time %.2f s' % (st['frame'], st['now'] / PIT_HZ))
    print('out ports', {hex(k): v for k, v in sorted(outs.items())})
    print('in ports', dict(sorted(ins.items())))
    print('services', dict(sorted(services.items())))
    print('GUS register reads', {hex(k): v for k, v in sorted(gus.reads.items())})
    print('GUS DMA transfers %d, %d bytes' % (gus.dma_count, gus.dma_bytes))
    print('text output:', repr(st['text']))


if __name__ == '__main__':
    main()
