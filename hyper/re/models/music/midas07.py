"""Port of MIDAS Sound System 0.7 beta 1 as HYPER.exe uses it: the XM loader (loadxm.c), the Generic Module Player
(gmplayer.c / gmpcmds.c, XM branch) and the "Gravis Ultrasound Sound Device v4.10". Routine by routine; the addresses
in the comments are HYPER.exe's (hyper/re/notes-music.md has the pseudo-C and the differences from Contrast's 0.50a).

The structure follows contrast/re/models/music/midas.py (Contrast's MIDAS 0.50a port), so that the two can be compared
side by side; every routine follows HYPER.exe's code (player.py, snapcheck.py and gmptest.py check it against the
capture, the snapshots and the original code in unicorn).

The GUS device does not touch hardware: every port write it would make goes through Gf1Port, which logs the register
writes in the format of run_hyper.py's .gus files and answers the reads like run_hyper.py's Gus class does (a read
returns the last value written, the voice is always stopped and the ramp always done), or from a GF1 model
(answers=<object with read(voice, reg)>).

Tables are read from the program image (hyper/re/unpacked/hyper_img.bin), never copied.
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, RE)
import rep  # noqa: E402  (hyper/re/rep.py: the image)

sys.path.insert(0, HERE)
import xm  # noqa: E402


def s8(x):
    x &= 0xff
    return x - 0x100 if x & 0x80 else x


def s16(x):
    x &= 0xffff
    return x - 0x10000 if x & 0x8000 else x


def s32(x):
    x &= 0xffffffff
    return x - 0x100000000 if x & 0x80000000 else x


def tdiv(a, b):
    """idiv / C division: quotient truncated toward zero."""
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b >= 0) else -q


# ---- tables in the image (the bytes equal CONTRAST.EXE's where both have them) ---------------------------------------
XM_AMIGA = 0x459850        # FT2's Amiga periods: 8 finetunes per semitone (the code also reads the entries around it)
XM_LINEAR = 0x459a00       # 768 dwords: linear-frequency table
VIB_SINE = 0x45c6f0        # 32 bytes: half sine 0..255 (vibrato)
AUTOVIB_SINE = 0x45a600    # 256 signed bytes: auto-vibrato sine (FT2's, starts 0, -2, -3, ...)
RETRIG_MUL = 0x45c710      # 16 signed bytes: Rxy volume factor (x 1/16); 0 = add RETRIG_ADD instead
RETRIG_ADD = 0x45c720      # 16 signed bytes: Rxy volume change
GUS_RATES = 0x45be56       # 19 words: GF1 output rate for 14..32 active voices
GUS_VOLTAB = 0x45be7c      # 65 words: GF1 volume (12.4 log) for volume 0..64
XM_FX = 0x45a72c           # 36 bytes: XM effect 0x00..0x23 -> GMP command
XM_EFX = 0x45a750          # 16 bytes: XM Exy x -> GMP command
INFO_MEM = 0x45a700        # 34 bytes: 1 = a command with info 0 takes the channel's last non-zero info for it
NCMD = 0x22                # commands 0 .. 0x21; 0x22 and up: error 0x11
PANTAB_IW = 0x45bf7e       # InterWave panning words (InterWave cards only; not used with a GUS)


# ======================================================================================================================
# XM loader (0x421520) and pattern conversion (0x421190)
# ======================================================================================================================
def convert_pattern(raw, rows, nchan, state):
    """0x421190: FT2 packed pattern -> GMP pattern data (per row: entries flag|channel [note inst] [vol] [cmd info],
    ended by 0). state: dict with 'maxinst' ([0x56a9b8]) and 'used' (256 flags, [0x56a998])."""
    if not raw:
        return bytes(rows)                     # packed size 0: rows zero bytes (every row empty)
    out = bytearray()
    i = 0
    for r in range(rows):
        for c in range(nchan):
            flag = 0
            note = 0xff
            inst = 0xff
            vol = 0
            fx = 0
            fp = 0
            cmd = 0
            b = raw[i]
            if b & 0x80:
                f = b & 0x7f
                i += 1
            else:
                f = 0x7f
            if f & 1:
                n = raw[i]
                if n > 0x60:
                    note = 0xfe                    # 97 (key off) and above
                else:
                    n -= 1                         # note 0 -> 0xff (no note), but the flag is set
                    note = ((tdiv(n, 12) << 4) | (n - tdiv(n, 12) * 12)) & 0xff
                flag |= 0x20
                i += 1
            if f & 2:
                inst = (raw[i] - 1) & 0xff         # kept with a key off note (0.50a cleared it)
                i += 1
                if inst != 0xff:
                    state['maxinst'] = max(state['maxinst'], inst)
                    state['used'][inst] = 1
                    flag |= 0x20
            if f & 4:
                vol = raw[i]
                i += 1
                if vol:
                    if 0x10 <= vol <= 0x50:
                        vol -= 0x10
                    flag |= 0x40
            if f & 8:
                fx = raw[i]
                i += 1
            if f & 0x10:
                fp = raw[i]
                i += 1
            if fx or fp:
                cmd = rep.rd(XM_FX + fx, 1)[0]     # the raw parameter is kept (0.50a converted x / -y)
                if fx == 0xe:
                    cmd = rep.rd(XM_EFX + (fp >> 4), 1)[0]
                    fp &= 0xf
                elif fx == 0xf:
                    cmd = 0x10 if fp >= 0x20 else 0xf
                elif fx == 0x14:                   # Kxx: key off now (the tick is ignored)
                    flag |= 0x20
                    note = 0xfe
                    cmd = 0
                elif fx == 0x21:                   # X1y / X2y: extra fine porta
                    cmd = 0
                    if fp & 0xf0 == 0x10:
                        cmd = 0x1f
                    if fp & 0xf0 == 0x20:
                        cmd = 0x20
                    fp &= 0xf
                if cmd:
                    flag |= 0x80
            if flag:
                out.append(flag | c)
                if flag & 0x20:
                    out += bytes((note, inst))
                if flag & 0x40:
                    out.append(vol)
                if flag & 0x80:
                    out += bytes((cmd, fp & 0xff))
        out.append(0)
    return bytes(out)


class Sample:
    pass


class Instrument:
    pass


def make_env(n, sus, ls, le, points_raw):
    """The GMP envelope (0x34 bytes): n, sustain (0xff none), loop start, loop end (0xff none), the 12 points as in
    the file (x, y words). The loader sets no loop when the loop start equals the loop end."""
    raw = bytes((n & 0xff, sus & 0xff, ls & 0xff, le & 0xff)) + points_raw
    return {'n': n, 'sus': s8(sus), 'ls': s8(ls), 'le': s8(le), 'raw': raw}


def env_x(env, k):
    """x of point k as the code reads it: k = -1 reads the header bytes (n, sustain), k = n.. the unused points the
    file stored, past 12 the heap (zeros here)."""
    return s16(struct.unpack_from('<H', env['raw'] + bytes(64), 4 + 4 * k)[0])


def env_y(env, k):
    return s16(struct.unpack_from('<H', env['raw'] + bytes(64), 6 + 4 * k)[0])


def load_xm(path, sd):
    """0x421520 xmLoadModule(name, addSD = 1, callback = 0): returns the module dict; adds every sample to the sound
    device sd (AddSample, in instrument / sample order, after the whole file has been parsed)."""
    f = xm.load(path)
    d = open(path, 'rb').read()
    m = {'type': 3, 'name': f['name'], 'length': f['length'], 'restart': f['restart'], 'nchan': f['channels'],
         'gv': 0x40, 'speed': f['speed'], 'tempo': f['tempo'], 'linear': bool(f['flags'] & 1),
         'panning': [0x80] * f['channels']}
    m['orders'] = list(f['orders'])
    npat = f['npatterns']
    if npat <= max(m['orders']):               # patterns the orders use but the file lacks: 64 empty rows
        npat = max(m['orders']) + 1
    state = {'maxinst': 0, 'used': [0] * 256}
    pats = []
    for i in range(npat):
        if i < f['npatterns']:
            p = f['patterns'][i]
            rows = p['rows']
            if rows > 256 or rows == 0:
                raise ValueError('error 0xf: bad pattern')
            raw = d[p['offset'] + p['hdr']:p['offset'] + p['hdr'] + p['packed']]
        else:
            raw, rows = b'', 64
        pats.append({'rows': rows, 'data': convert_pattern(raw, rows, f['channels'], state)})
    m['patterns'] = pats
    ninst = f['ninstruments']
    if ninst <= state['maxinst']:
        ninst = state['maxinst'] + 1
    insts = []
    for i in range(ninst):
        ins = Instrument()
        fi = f['instruments'][i] if i < f['ninstruments'] else None
        nfile = fi['nsamples'] if fi else 0
        nkey = max(fi['keymap']) + 1 if nfile else 0
        n = (nkey if nkey > 0 else 1) if state['used'][i] else 0
        ins.n = n
        ins.used = state['used'][i]
        ins.keymap = None
        ins.volenv = ins.panenv = None
        ins.fadeout = 0
        ins.vibtype = ins.vibsweep = ins.vibdepth = ins.vibrate = 0
        if nfile:
            if nkey > 1:
                ins.keymap = list(fi['keymap'])
            q = fi['offset'] + 29
            if fi['voltype'] & 1:
                ins.volenv = make_env(fi['nvol'], fi['volsus'] if fi['voltype'] & 2 else 0xff,
                                      *(((fi['volls'], fi['volle']) if fi['voltype'] & 4 and fi['volls'] != fi['volle']
                                         else (0xff, 0xff))), d[q + 100:q + 148])
            if fi['pantype'] & 1:
                ins.panenv = make_env(fi['npan'], fi['pansus'] if fi['pantype'] & 2 else 0xff,
                                      *(((fi['panls'], fi['panle']) if fi['pantype'] & 4 and fi['panls'] != fi['panle']
                                         else (0xff, 0xff))), d[q + 148:q + 196])
            ins.fadeout = fi['fadeout']
            ins.vibtype, ins.vibsweep, ins.vibdepth, ins.vibrate = (fi['vibtype'], fi['vibsweep'], fi['vibdepth'],
                                                                   fi['vibrate'])
        ins.samples = []
        for s in range(n):
            sm = Sample()
            sm.handle = 0
            if s < nfile:
                h = fi['samples'][s]
                sm.length = h['length']
                sm.loopstart = h['loopstart']
                sm.loopend = h['loopstart'] + h['looplen']
                sm.volume = h['volume']
                sm.panning = h['panning']
                sm.relnote = h['relnote']
                sm.finetune = h['finetune']
                sm.type = 2 if h['type'] & 0x10 else 1
                lt = h['type'] & 3
                sm.loop, sm.looptype = (1, 1) if lt == 1 else (1, 2) if lt == 2 else (0, 0)
                if sm.loopend == sm.loopstart:
                    sm.loop, sm.looptype = 0, 0
                sm.raw = h['raw']
            else:                                  # an instrument without samples: one empty sample record
                sm.length = sm.loopstart = sm.loopend = sm.volume = sm.panning = 0
                sm.relnote = sm.finetune = 0
                sm.type = 0
                sm.loop = sm.looptype = 0
                sm.raw = b''
            ins.samples.append(sm)
        insts.append(ins)
    m['instruments'] = insts
    # second pass: sample data, delta decoding and AddSample, in instrument / sample order
    for ins in insts:
        for sm in ins.samples:
            if sm.type == 0:
                sm.data = b''
                continue
            if sm.length == 0:
                sm.type = 0
            data = b''
            if sm.type == 2 and isinstance(sd, GusDevice):   # the GUS keeps 16-bit samples (signed words)
                acc = 0
                out = bytearray()
                for k in range(sm.length >> 1):
                    acc = (acc + struct.unpack_from('<h', sm.raw, 2 * k)[0]) & 0xffff
                    out += struct.pack('<H', acc)
                data = bytes(out) + sm.raw[len(out):sm.length]
            elif sm.type == 2:                     # other devices: 8-bit unsigned (high byte + 0x80)
                acc = 0
                out = bytearray()
                for k in range(sm.length >> 1):
                    acc = acc + struct.unpack_from('<h', sm.raw, 2 * k)[0]
                    out.append(((acc >> 8) + 0x80) & 0xff)
                data = bytes(out)
                sm.type = 1
                sm.length >>= 1
                sm.loopstart >>= 1
                sm.loopend >>= 1
            elif sm.type == 1:
                acc = 0
                out = bytearray()
                for b in sm.raw[:sm.length]:
                    acc = (acc + s8(b)) & 0xff
                    out.append((acc + 0x80) & 0xff)
                data = bytes(out)
            sm.data = data                         # unsigned 8-bit (or signed 16-bit words), as MIDAS keeps them
            sm.handle = sd.add_sample(data if sm.type else b'', sm.type, sm.length, sm.loop, sm.loopstart,
                                      sm.loopend, sm.looptype)
    return m


# ======================================================================================================================
# GF1 port access
# ======================================================================================================================
class Gf1Port:
    """Register writes as run_hyper.py logs them; reads answered like its Gus class (or by a GF1 model)."""

    def __init__(self, answers='capture'):
        self.log = []                # (stamp, text)
        self.stamp = 0
        self.voice = 0
        self.regs = {}
        self.answers = answers
        self.listeners = []          # objects with write(voice, reg, value, size) and port(p, value)

    def select(self, v):
        self.voice = v & 31

    def w8(self, reg, val):
        self._w(reg, val & 0xff, 1)

    def w16(self, reg, val):
        self._w(reg, val & 0xffff, 2)

    def _w(self, reg, val, size):
        if reg in (0x43, 0x44):
            return
        if reg >= 0x40:
            self.log.append((self.stamp, 'g r%02x %x' % (reg, val)))
        else:
            self.regs[(self.voice, reg)] = val
            self.log.append((self.stamp, 'v%d r%02x %x' % (self.voice, reg, val)))
        for l in self.listeners:
            l.write(self.voice, reg, val, size)

    def port(self, p, val):
        self.log.append((self.stamp, 'p%03x %x' % (p, val)))
        for l in self.listeners:
            l.port(p, val)

    def wait(self):
        if self.answers != 'capture':
            self.answers.wait()

    def r16(self, reg):
        if self.answers != 'capture':
            return self.answers.read(self.voice, reg) & 0xffff
        v = self.regs.get((self.voice, reg & 0x7f), 0)
        if reg == 0x80 or reg == 0x8d:
            v |= 1
        return v & 0xffff

    def r8(self, reg):
        if self.answers != 'capture':
            return self.answers.read(self.voice, reg) & 0xff
        v = self.regs.get((self.voice, reg & 0x7f), 0)
        if reg == 0x80 or reg == 0x8d:
            v |= 1
        return v & 0xff


# ======================================================================================================================
# GUS sound device v4.10 (0x42f940..0x431564): voice records at 0x45b3e4 (0x48 bytes), sample records at [0x45bce4]
# ======================================================================================================================
class Voice:
    def __init__(self):
        self.flags = 0          # +0x00: 1 stop, 2 start, 4 volume, 8 rate, 0x10 sample, 0x20 paused, 0x40 pan,
        #                                0x80 muted, 0x100 released
        self.sample = 0         # +0x04 handle
        self.playing = 0        # +0x08 handle being played
        self.fc = 0             # +0x0c
        self.rate = 0           # +0x10 Hz
        self.volume = 0         # +0x14 0..64
        self.stype = 0          # +0x18 1 = 8 bit, 2 = 16 bit
        self.loopmode = 0       # +0x1c
        self.loop1 = 0          # +0x20 0 none, 1 forward, 2 bidi
        self.loop2 = 0          # +0x24
        self.start = 0          # +0x28 DRAM
        self.lstart = 0         # +0x2c
        self.lend = 0           # +0x30
        self.l2start = 0        # +0x34
        self.l2end = 0          # +0x38
        self.pan = 0            # +0x3c -64..64
        self.gf1pan = 0         # +0x40
        self.active = 0         # +0x44


class GusDevice:
    def __init__(self, port, mem=0x100000):
        self.p = port
        self.mem = mem                      # the card's real memory; Init's test finds 16 MB on run_hyper's card
        self.dram = bytearray(1 << 20)
        self.reset_state()

    def reset_state(self):
        self.voices = [Voice() for _ in range(32)]
        self.samples = {}        # handle -> dict (records of 0x2c bytes)
        self.next_handle = 1     # [0x45b3a4]
        self.max_handle = 0      # [0x45b3b8]
        self.nchan = 0           # [0x45b390]
        self.outrate = 0         # [0x45b39c]
        self.updrate = 0         # [0x45b3a0]
        self.master = 0x40       # [0x45b3b0]
        self.every_volume = 0    # [0x45b3b4]
        self.open = 0            # [0x45b3dc]
        self.mute = 0            # [0x45b3a8]
        self.paused = 0          # [0x45b3ac]
        self.mono = 0            # [0x45b3d0]
        self.amplification = 0x40  # [0x45b3e0]
        self.alloc_next = 0      # the DRAM heap (0x4310bb): one free block from 0, 8-bit samples taken in order

    # -- 0x42fc8f reset, 0x42f955 Detect, 0x42fa33 Init, 0x42fcb6 Close ----------------------------------------------
    def reset(self):
        self.p.w8(0x4c, 0)
        self.p.w8(0x4c, 1)

    def detect(self):
        self.reset()
        self.dram[0] = 0x55                       # 0x55 / 0xaa at DRAM 0 / 1, read back
        self.dram[1] = 0xaa

    def init(self, mode=0):
        self.reset_state()
        self.mono = mode & 1                      # HYPER.exe: mode 0 (stereo)
        self.reset()
        for bank in range(64):                    # the memory test, 64 banks of 256 KB (0x55 / 0xaa at each start)
            self.dram[(bank << 18) & 0xfffff] = 0x55
            self.dram[((bank << 18) + 1) & 0xfffff] = 0xaa
        self.p.port(0x220, 3)
        self.p.w8(0x0e, 0xdf)                     # on the voice selected before (the capture: 0)
        for v in range(32, 0, -1):                # 32 selects voice 0
            self.p.select(v)
            self.p.w8(0x00, 3)
            self.p.w16(0x09, 0x500)
            self.p.w8(0x0c, 8)
            self.p.w8(0x0d, 3)
            self.p.w8(0x06, 0x3f)
        self.p.w8(0x4c, 3)
        self.p.port(0x220, 0)

    def close(self):
        self.reset()
        self.p.w8(0x19, 0)                        # 0x42fcb6: reg 0x19 <- 0 (InterWave enhanced mode off)
        self.p.port(0x220, 0)

    # -- 0x42fd32 OpenChannels, 0x42fe83 CloseChannels, 0x42fea1 ClearChannels, 0x42ff78 Mute ---------------------------
    def open_channels(self, n):
        self.amplification = 0x40
        self.nchan = n
        self.mute = 0
        self.paused = 0
        nv = max(n, 14)
        self.outrate = rep.rd16(GUS_RATES + 2 * (nv - 14))
        self.p.w8(0x0e, (nv - 1) | 0xc0)          # on the voice selected before (the capture: 1, Init's last)
        self.voices = [Voice() for _ in range(32)]
        for v in range(n):
            self.p.select(v)
            self.p.w8(0x0c, 8)
            self.voices[v].pan = 0
            self.voices[v].flags = 1
        self.open = 1
        self.p.port(0x220, 0)
        self.set_mute(0)

    def set_mute(self, m):                        # 0x42ff78
        if self.mute != m:
            self.mute = m
            self.p.w8(0x4c, 1 if m else 3)

    def clear_channels(self):
        for v in range(self.nchan):
            self.p.select(v)
            self.p.w8(0x00, 3)
            self.p.w8(0x00, 3)
            self.p.w8(0x0c, 8)
            r = self.voices[v]
            r.pan = 0
            r.sample = 0
            r.playing = 0
            r.flags = 1

    def close_channels(self):
        self.clear_channels()
        self.open = 0
        self.nchan = 0

    # -- the per-channel calls (they change the voice record only; Play writes the registers) ----------------------------
    def set_rate(self, ch, rate):                       # 0x4301f6
        r = self.voices[ch]
        if r.rate != rate:
            r.rate = rate
            r.fc = tdiv(s32(rate << 10), self.outrate) & ~1 & 0xffffffff
            r.flags |= 8

    def play_sound(self, ch, rate):                     # 0x4300ef
        r = self.voices[ch]
        if r.rate != rate:
            r.rate = rate
            r.fc = tdiv(s32(rate << 10), self.outrate) & ~1 & 0xffffffff
            r.flags |= 8
        h = r.sample
        if h == 0 or h > self.max_handle:
            return 0x13
        s = self.samples[h]
        if s['length'] == 0:
            self.stop_sound(ch)
            return 0
        r.start = s['addr']
        r.flags = (r.flags & ~0x101) | 2
        r.active = 1
        return 0

    def release_sound(self, ch):                        # 0x4301a0
        self.voices[ch].flags |= 0x100

    def stop_sound(self, ch):                           # 0x4301c9
        r = self.voices[ch]
        r.flags = (r.flags & ~2) | 1

    def set_volume(self, ch, vol):                      # 0x430298
        vol &= 0xffffffff
        if vol > 0x40:
            vol = 0x40
        r = self.voices[ch]
        if r.volume != vol:
            r.volume = vol
            r.flags |= 4

    def set_sample(self, ch, h):                        # 0x430303
        if h == 0 or h > self.max_handle:
            return 0x13
        r = self.voices[ch]
        if r.sample == h:
            return 0
        r.sample = h
        s = self.samples[h]
        if s['length'] == 0:
            self.stop_sound(ch)
            return 0
        r.stype = s['type']
        r.start = s['addr']
        r.loop1 = s['loop1']
        r.loop2 = s['loop2']
        r.loopmode = s['mode']
        a = s['addr']
        if s['mode'] not in (0, 4):
            r.l2end = a + s['l2end']
            r.l2start = a + s['l2start']
            r.lend = a + s['l1end']
            r.lstart = a + s['l1start']
        else:
            r.lend = a + s['length']
            r.lstart = a
        r.flags |= 0x10
        return 0

    def set_position(self, ch, pos):                    # 0x43041b
        r = self.voices[ch]
        h = r.sample
        if h == 0:
            return 0
        s = self.samples[h]
        pos &= 0xffffffff
        if s['type'] == 2:
            pos &= ~1                                   # a byte position, even for 16-bit samples
        if s['length'] < pos:
            if s['mode'] != 5:
                self.stop_sound(ch)
                return 0
            pos = s['l1start']
        r.start = pos + s['addr']
        r.flags = (r.flags & ~1) | 2
        r.active = 1
        return 0

    def set_panning(self, ch, pan):                     # 0x4305ce
        self.p.select(ch)                               # writes the voice select port (not logged)
        r = self.voices[ch]
        if r.pan == pan:
            return
        r.pan = pan
        if self.mono:
            return
        g = pan >> 3
        if g < 0:
            g += 1
        r.gf1pan = g + 7
        r.flags |= 0x40
        if ch + self.nchan < 32:
            self.voices[ch + self.nchan].flags |= 0x80
        self.every_volume = 1

    def mute_channel(self, ch, m):                      # 0x430677
        r = self.voices[ch]
        if m == 1:
            r.flags |= 0x84
        else:
            r.flags = (r.flags & ~0x80) | 4

    def set_master_volume(self, v):                     # 0x430093
        if self.master != v:
            self.master = v
            self.every_volume = 1

    def set_upd_rate(self, rate):                       # 0x430973
        self.updrate = rate

    # -- 0x4306b9 AddSample (upload through port 3X7), 0x4310bb DRAM allocation --------------------------------------
    def add_sample(self, data, stype, length, loop, l1start, l1end, l1type, l2start=0, l2end=0, l2type=0):
        if stype not in (0, 1, 2):
            return 0x10
        if stype == 0:
            length = 0
        h = self.next_handle
        s = {'type': stype or 1, 'length': length, 'mode': loop, 'loop1': l1type, 'l1start': l1start,
             'l1end': l1end, 'loop2': l2type, 'l2start': l2start, 'l2end': l2end, 'addr': 0}
        if length:
            size = (length & ~0x1f) + 0x40
            if stype == 2 and (self.alloc_next >> 18) != ((self.alloc_next + size) >> 18):
                raise NotImplementedError('16-bit sample across a 256 KB bank: the heap splits the block')
            addr = self.alloc_next
            self.alloc_next += size
            s['addr'] = addr
            signed = bytes(b ^ 0x80 for b in data[:length]) if stype == 1 else bytes(data[:length])
            for k in range(length):
                self.dram[(addr + k) & 0xfffff] = signed[k]
            a = addr + length
            pad = 0x40 - (a & 0x1f)
            if loop in (0, 2, 4):                       # no loop: the last byte repeated
                fill = bytes([signed[-1]]) * pad
            else:                                       # loop: the bytes from the loop start
                ls = l2start if (loop == 3 and l2type) else l1start
                fill = (signed[ls:] + bytes(pad))[:pad]
            for k in range(pad):
                self.dram[(a + k) & 0xfffff] = fill[k]
        self.samples[h] = s
        nh = h
        while nh in self.samples:
            nh += 1
        self.next_handle = nh
        if self.max_handle < h:
            self.max_handle = h
        return h

    # -- 0x430986 Play: the register writes, once per player interrupt before the player runs --------------------------
    def voltab(self, r):
        vol = 0 if r.flags & 0x80 else r.volume
        return rep.rd16(GUS_VOLTAB + 2 * (((vol & 0xff) * (self.master & 0xff) & 0xffff) >> 6))

    def play(self):
        if self.paused or not self.open:
            return 0
        p = self.p
        for v in range(self.nchan):
            r = self.voices[v]
            if not r.active:
                continue
            p.select(v)
            if r.flags & 3:                             # stop or start pending: ramp down (the stop comes below)
                p.w8(0x07, 0x15)
                p.w8(0x0d, 0x40)
                p.w8(0x0d, 0x40)
            elif self.every_volume or r.flags & 4:
                r.flags &= ~4
                cur = p.r16(0x89) & 0xff00
                tgt = self.voltab(r) & 0xff00
                if cur != tgt:
                    if cur < tgt:
                        lo, hi, d = cur >> 8, tgt >> 8, 0
                    else:
                        lo, hi, d = tgt >> 8, cur >> 8, 0x40
                    p.w8(0x0d, 3)
                    p.w8(0x0d, 3)
                    p.w8(0x07, lo)
                    p.w8(0x08, hi)
                    p.w8(0x0d, d)
                    p.w8(0x0d, d)
            if r.flags & 8:
                r.flags &= ~8
                p.w16(0x01, r.fc)
            if r.flags & 0x40:
                r.flags &= ~0x40
                p.w8(0x0c, r.gf1pan)
            if r.flags & 0x10 and r.loopmode in (4, 5) and not r.flags & 2:
                raise NotImplementedError('Amiga loop emulation (MOD only)')
        while True:
            retry = False
            for v in range(self.nchan):
                r = self.voices[v]
                if not r.active or not r.flags & 3:
                    continue
                p.select(v)
                if not p.r8(0x8d) & 1:
                    retry = True
                    continue
                if r.flags & 0x10:
                    e = self.addr(r, r.lend)
                    p.w16(0x04, e >> 7)
                    p.w16(0x05, e << 9)
                    s = self.addr(r, r.lstart)
                    p.w16(0x02, s >> 7)
                    p.w16(0x03, s << 9)
                    r.flags &= ~0x10
                p.w8(0x00, 3)
                p.w8(0x00, 3)
                r.flags &= ~1
                if not r.flags & 2:
                    continue
                a = self.addr(r, r.start)
                p.w16(0x0a, a >> 7)
                p.w16(0x0b, a << 9)
                p.w16(0x0b, a << 9)
                p.w16(0x0a, a >> 7)
                p.w8(0x00, 3)
                r.playing = r.sample
                ctl = {0: 0, 1: 8}.get(r.loop1, 0x18)
                if r.stype == 2:
                    ctl |= 4
                p.w8(0x00, ctl)
                p.w8(0x08, self.voltab(r) >> 8)
                p.w8(0x0d, 0)
                p.w8(0x0d, 0)
                p.w8(0x00, ctl)
                r.flags &= ~6
            if not retry:
                break
            p.wait()                                    # the loop polls again: time passes on the card
        self.every_volume = 0
        return 1

    @staticmethod
    def addr(r, a):
        if r.stype == 2:
            return ((a >> 1) & 0x1ffff) ^ (a & 0xc0000)
        return a


# ======================================================================================================================
# Generic Module Player, XM branch (gmplayer.c 0x41ec00..0x4208f0, gmpcmds.c 0x433cd0..0x4348b3)
# ======================================================================================================================
class Channel:
    """The GMP channel (0x74 bytes); gmpPlaySong initialises part of it, the rest is zero (fresh heap)."""

    def __init__(self, sdch):
        self.period = 0          # +0x00
        self.inst = -1           # +0x04 instrument in use
        self.newinst = -1        # +0x08 last instrument byte
        self.target = 0          # +0x0c tone portamento target
        self.offset = 0          # +0x10 sample offset (bytes)
        self.sample = 0xff       # +0x14
        self.sdch = sdch         # +0x15
        self.volcol = 0          # +0x16 volume column (kept after its row)
        self.note = 0xff         # +0x17
        self.infomem = [0] * 0x22  # +0x1c + cmd: last non-zero info per command
        self.vol = 0x40          # +0x40
        self.cmd = 0             # +0x41
        self.info = 0            # +0x42 raw info of the row
        self.portaspeed = 0      # +0x43
        self.vol2 = 0x40         # +0x44 volume the envelope / fade scale
        self.vdone = 0           # +0x45 volume envelope held at its sustain point
        self.pdone = 0           # +0x46
        self.pan = 0             # +0x48 0..255
        self.vpos = 0            # +0x4c volume envelope position (ticks)
        self.ppos = 0            # +0x50
        self.fade = 0            # +0x54 fadeout volume (0x10000 = full)
        self.keyoff = 0          # +0x58
        self.retrig = 0          # +0x59
        self.final = 0           # +0x5a
        self.lastnote = 0xff     # +0x5b
        self.vibspeed = 0        # +0x5c
        self.vibdepth = 0        # +0x5d
        self.vibpos = 0          # +0x5e
        self.offmem = 0          # +0x5f
        self.realperiod = 0      # +0x60
        self.finalperiod = 0     # +0x64 with auto-vibrato
        self.avdepth = 0         # +0x68 (<< 8)
        self.avpos = 0           # +0x6c
        self.looprow = 0         # +0x6d
        self.loopcount = 0       # +0x6e
        self.volslidemem = 0     # +0x6f
        self.flags = 0           # +0x70: 1 note, 2 volume, 4 instrument, 8 command, 0x10 delayed note


class Gmp:
    """One play handle (0x58 bytes) on one XM module."""

    def __init__(self, module, sd, sdchannels=None):
        self.m = module
        self.sd = sd
        self.sdchannels = sdchannels or list(range(module['nchan']))
        self.upd_funct = None    # [0x56a920]: the timer's tmrSetUpdRate, set by gmpSetUpdRateFunct
        self.tempo_global = 0    # [0x56a924]
        self.sync_cb = None      # handle +0x50 (the demo's 0x400d2c)

    def set_tempo(self, bpm):                           # 0x4202e8
        if bpm == 0:
            return
        self.tempo_global = bpm
        self.sd.set_upd_rate(bpm * 40)
        if self.upd_funct:
            self.upd_funct(bpm * 40)

    def set_upd_rate_funct(self, f):                    # 0x41ec5c gmpSetUpdRateFunct: calls it at once
        self.upd_funct = f
        if f:
            f(self.tempo_global * 40)

    def play_song(self):                                # 0x41ec90 gmpPlaySong(module, -1, -1, -1, -1, chans, &h)
        m = self.m
        self.patdata = None      # +0x08: offset of the next row in the pattern data (None = locate)
        self.tempo = m['tempo']  # +0x20
        self.speed = m['speed']  # +0x24
        self.tick = 0            # +0x28
        self.row = 0             # +0x14
        self.patdelay = 0        # +0x2c
        self.sync = -1           # +0x54
        self.gv = m['gv']        # +0x46
        self.nchan = m['nchan']  # +0x30
        self.tempo_global = self.tempo
        self.set_tempo(self.tempo)
        self.pos = 0             # +0x0c
        self.loopend = m['length'] - 1   # +0x18
        self.restart = m['restart']      # +0x1c
        self.pattern = m['orders'][0]    # +0x10
        self.maxper = 0xd600     # +0x34 (XM)
        self.minper = 0x39       # +0x38
        self.shift = 2           # +0x3c
        self.maxvol = 0x40       # +0x40
        self.ch = []
        for i in range(self.nchan):
            c = Channel(self.sdchannels[i])
            self.ch.append(c)
            self.cur = c
            self.set_panning(m['panning'][i])   # XM: stored only (the type is already 3 here)
        self.info = [self.pos, self.pattern, self.row, self.tempo_global, self.speed]   # handle +0x4c

    def get_information(self):                          # 0x41f2f0 gmpGetInformation: speed, tempo, sync
        return {'pos': self.info[0], 'pattern': self.info[1], 'row': self.info[2], 'tempo': self.tempo_global,
                'speed': self.speed, 'sync': self.sync}

    # -- helpers 0x420334 .. 0x4206dc --------------------------------------------------------------------------------------
    def ins(self, i):
        return self.m['instruments'][i]

    def keymap_sample(self, ins, note):
        n = (note >> 4) * 12 + (note & 0xf)
        n = min(max(n, 0), 0x5f)
        return ins.keymap[n] if ins.keymap else 0

    def note_period(self, note):                        # 0x420334 (XM)
        c = self.cur
        sm = self.ins(c.inst).samples[c.sample]
        n = (note & 0xf) + ((note & 0xf0) >> 4) * 12 + sm.relnote
        n = min(max(n, 0), 0x76)
        if self.m['linear']:
            return 0x1e00 - n * 64 - tdiv(sm.finetune, 2)
        octv, semi = tdiv(n, 12), n - tdiv(n, 12) * 12
        ft = sm.finetune
        f16 = tdiv(ft, 16)
        p1 = rep.rd32(XM_AMIGA + 4 * (semi * 8 + f16))
        if ft < 0:
            f16 -= 1
            ft = -ft
        else:
            f16 += 1
        p2 = rep.rd32(XM_AMIGA + 4 * (f16 + semi * 8))
        frac = ft & 0xf
        return s32(((p1 * (16 - frac) + p2 * frac) & 0xffffffff) * 2) >> octv

    def period_rate(self, per):                         # 0x42059c (XM)
        per &= 0xffffffff
        if per == 0:
            raise ValueError('error 0x11: period 0')
        if self.m['linear']:
            return rep.rd32(XM_LINEAR + 4 * (per % 0x300)) >> ((per // 0x300) & 31)
        return 0xda7790 // per

    def clamp_period(self, per):
        per &= 0xffffffff                               # unsigned compares: a negative period becomes the maximum
        if per < self.minper:
            per = self.minper
        if per > self.maxper:
            per = self.maxper
        return per

    def set_period(self, per):                          # 0x420624
        if per & 0xffffffff == 0:
            return
        per = self.clamp_period(per)
        self.cur.period = per
        self.cur.realperiod = per

    def change_period(self, per):                       # 0x42065c (the real period only)
        self.cur.realperiod = self.clamp_period(per)

    def set_volume(self, v):                            # 0x42068c
        v = min(max(v, 0), self.maxvol)
        self.cur.vol = v
        self.cur.vol2 = v

    def set_vol2(self, v):                              # 0x4206b4
        self.cur.vol2 = min(max(v, 0), self.maxvol)

    def set_panning(self, p):                           # 0x4206dc: XM: clamp 0..255 and store; update() sends it
        self.cur.pan = min(max(p, 0), 0xff)

    def play_note_rate(self, per):                      # 0x420558: real period, SD PlaySound
        self.cur.realperiod = per
        self.sd.play_sound(self.cur.sdch, self.period_rate(per))

    def new_note(self):                                 # 0x420758
        c = self.cur
        c.vibpos = 0
        if c.inst != -1 and c.sample != 0xff:
            if c.note == 0xfe:                          # key off
                c.vdone = 0
                c.pdone = 0
                c.keyoff = 1
                if self.ins(c.inst).volenv is None and not c.flags & 4:
                    c.vol = c.vol2 = 0
            else:
                c.lastnote = c.note
                c.period = self.note_period(c.note)
                self.play_note_rate(c.period)
                if c.offset:
                    self.sd.set_position(c.sdch, c.offset)
        c.flags &= ~1

    # -- 0x41f28c gmpPlay: one tick of every song ----------------------------------------------------------------------
    def play(self):
        self.tick += 1
        if self.tick >= self.speed:
            self.tick = 0
            self.play_row()
        else:
            self.tick_commands()
        self.update()

    def info_for(self, c, cmd, info):
        if info:
            c.infomem[cmd] = info
        elif rep.rd(INFO_MEM + cmd, 1)[0]:
            info = c.infomem[cmd]
        return info

    def play_row(self):                                 # 0x41fa6c
        m = self.m
        self.info[0], self.info[1], self.info[2] = self.pos, self.pattern, self.row
        if self.patdelay:
            for c in self.ch:
                self.cur = c
                if c.flags & 8:
                    ROW[c.cmd](self, c.info)
            self.tick_commands()
            self.patdelay -= 1
            return
        data = m['patterns'][self.pattern]['data']
        if self.patdata is None:
            i = 0
            for _ in range(self.row):
                while True:
                    f = data[i]
                    i += 1
                    if f & 0x20:
                        i += 2
                    if f & 0x40:
                        i += 1
                    if f & 0x80:
                        i += 2
                    if not f:
                        break
            self.patdata = i
        for c in self.ch:
            c.flags &= ~0xf
        i = self.patdata
        while True:
            f = data[i]
            i += 1
            n = f & 0x1f
            if n >= self.nchan:
                i += (2 if f & 0x20 else 0) + (1 if f & 0x40 else 0) + (2 if f & 0x80 else 0)
            else:
                c = self.ch[n]
                if f & 0x20:
                    note, inst = data[i], data[i + 1]
                    i += 2
                    if note != 0xff:
                        c.note = note
                        c.flags |= 1
                    if inst != 0xff:
                        c.newinst = inst
                        c.flags |= 4
                if f & 0x40:
                    c.volcol = data[i]
                    c.flags |= 2
                    i += 1
                if f & 0x80:
                    c.cmd, c.info = data[i], data[i + 1]
                    c.flags |= 8
                    i += 2
            if not f:
                break
        self.patdata = i
        for c in self.ch:
            self.cur = c
            if c.flags & 4:                             # instrument byte (XM)
                c.vdone = 0
                c.ppos = 0
                c.pdone = 0
                c.fade = 0x10000
                c.avpos = 0
                c.avdepth = 0
                c.keyoff = 0
                c.vpos = 0
                if c.flags & 1 and c.note < 0xfe and not (c.flags & 8 and c.cmd == 4):
                    c.inst = c.newinst
                    c.sample = self.keymap_sample(self.ins(c.inst), c.note)
                if c.sample != 0xff:
                    ins = self.ins(c.inst)
                    sm = ins.samples[c.sample]
                    v = s32(sm.volume)
                    v = 0 if v < 0 else v
                    v = min(v, self.maxvol)
                    c.vol = c.vol2 = v
                    self.set_panning(sm.panning)
                    c.offset = 0
                    if c.flags & 1 and sm.handle:
                        self.sd.set_sample(c.sdch, sm.handle)
            if c.flags & 2:                             # volume column
                if c.volcol <= 0x40:
                    c.vol = c.vol2 = min(c.volcol, self.maxvol)
                else:
                    vol_row(self, c)
            if c.flags & 8 and c.cmd:
                if c.cmd >= NCMD:
                    raise ValueError('error 0x11: command %#x' % c.cmd)
                ROW[c.cmd](self, self.info_for(c, c.cmd, c.info))
            if c.flags & 1:                             # note
                if c.inst != -1:
                    ins = self.ins(c.inst)
                    if c.note < 0xfe:
                        c.sample = self.keymap_sample(ins, c.note)
                    if c.sample != 0xff and c.note != 0xfe:
                        c.offset = 0
                        c.inst = c.newinst              # the instrument byte's instrument, also without one now
                        h = self.ins(c.inst).samples[c.sample].handle
                        if h:
                            self.sd.set_sample(c.sdch, h)
                self.new_note()
            elif not ((c.flags & 8 and c.cmd == 5) or (c.volcol & 0xf0) == 0xb0):
                c.realperiod = self.clamp_period(c.period)   # vibrato (command or volume column) keeps its period
        if self.patdata is not None:
            self.row += 1
            if self.row >= m['patterns'][self.pattern]['rows']:
                self.row = 0
                self.advance_order()

    def advance_order(self):                            # the end of playRow and Dxx (0x434440)
        m = self.m
        while True:
            self.pos += 1
            if self.pos > self.loopend or m['orders'][self.pos] == 0xffff:
                self.pos = self.restart
            if m['orders'][self.pos] != 0xfffe:
                break
        self.pattern = m['orders'][self.pos]
        self.patdata = None

    def tick_commands(self):                            # 0x4201d4
        for c in self.ch:
            self.cur = c
            if c.flags & 2 and c.volcol > 0x40:
                vol_tick(self, c)
            if c.flags & 8:
                if c.cmd >= NCMD:
                    raise ValueError('error 0x11: command %#x' % c.cmd)
                info = c.info
                if not info and rep.rd(INFO_MEM + c.cmd, 1)[0]:
                    info = c.infomem[c.cmd]
                TICK[c.cmd](self, info)

    # -- 0x41f334 update: volume, fadeout, envelopes, panning, auto-vibrato; the SD calls --------------------------------
    @staticmethod
    def env_value(env, pos, last_is_n_minus_1):
        n = env['n']
        pt = -1
        for k in range(n):
            if env_x(env, k) >= pos:
                pt = k
                break
        if pt == -1:
            pt = n - 1 if last_is_n_minus_1 else n      # the panning envelope takes point n (0x41f61d)
        x1 = env_x(env, pt)
        if x1 == pos:
            return env_y(env, pt) << 8
        x0, y0, y1 = env_x(env, pt - 1), env_y(env, pt - 1), env_y(env, pt)
        return (y0 << 8) + tdiv((y1 - y0) << 8, x1 - x0) * (pos - x0)

    @staticmethod
    def env_step(env, c, which):
        """The sustain / position / loop part (0x41f49d .. 0x41f562), on c.vpos / c.vdone or c.ppos / c.pdone."""
        pos_attr, done_attr = ('vpos', 'vdone') if which == 'v' else ('ppos', 'pdone')
        n, sus, ls, le = env['n'], env['sus'], env['ls'], env['le']
        if env_x(env, sus) == getattr(c, pos_attr) and not c.keyoff and sus != -1:
            setattr(c, done_attr, 1)
        if getattr(c, done_attr):
            return
        if env_x(env, n - 1) > getattr(c, pos_attr):
            setattr(c, pos_attr, getattr(c, pos_attr) + 1)
        if env_x(env, le) <= getattr(c, pos_attr) and le != -1:
            setattr(c, pos_attr, env_x(env, ls))
        if env_x(env, sus) == getattr(c, pos_attr) and not c.keyoff and sus != -1:
            setattr(c, done_attr, 1)

    def update(self):
        sd = self.sd
        for c in self.ch:
            self.cur = c
            vol = c.vol2
            if c.inst != -1:
                ins = self.ins(c.inst)
                vol = (vol * c.fade) >> 16
                if c.keyoff:
                    c.fade = max(c.fade - 2 * ins.fadeout, 0)
                if ins.volenv is not None:
                    e = self.env_value(ins.volenv, c.vpos, True)
                    vol = (e * vol) >> 14
                    vol = min(max(vol, 0), 0x40)
                    self.env_step(ins.volenv, c, 'v')
            vol = (vol * self.gv) >> 6
            vol = min(max(vol, 0), 0x40)
            c.final = vol & 0xff
            sd.set_volume(c.sdch, vol)
            pan = c.pan
            if c.inst != -1:
                ins = self.ins(c.inst)
                if ins.panenv is not None:
                    e = self.env_value(ins.panenv, c.ppos, False)
                    d = (e >> 8) - 0x20
                    if pan >= 0x80:
                        pan += tdiv(d * (0x80 - (pan - 0x80)), 32)
                    else:
                        pan += tdiv(d * pan, 32)
                    pan = min(max(pan, 0), 0xff)
                    self.env_step(ins.panenv, c, 'p')
            pan = tdiv(pan - 0x80, 2)
            pan = min(max(pan, -0x40), 0x40)
            sd.set_panning(c.sdch, pan)
            if c.inst == -1:
                continue
            ins = self.ins(c.inst)
            if ins.vibdepth == 0:
                c.finalperiod = c.realperiod
            else:
                if ins.vibsweep == 0:
                    c.avdepth = ins.vibdepth << 8
                elif not c.keyoff:
                    c.avdepth += tdiv(ins.vibdepth << 8, ins.vibsweep)
                    if (c.avdepth >> 8) > ins.vibdepth:
                        c.avdepth = ins.vibdepth << 8
                c.avpos = (c.avpos + ins.vibrate) & 0xff
                t = ins.vibtype
                if t == 1:
                    v = 0x40 if c.avpos & 0x80 else -0x40
                elif t == 2:
                    v = ((0x40 + (c.avpos >> 1)) & 0x7f) - 0x40
                elif t == 3:
                    v = ((0x40 - (c.avpos >> 1)) & 0x7f) - 0x40
                else:
                    v = s8(rep.rd(AUTOVIB_SINE + c.avpos, 1)[0])
                c.finalperiod = ((v * c.avdepth) >> 14) + c.realperiod
                if s32(c.finalperiod) < s32(self.minper):
                    c.finalperiod = self.minper
                if s32(c.finalperiod) > s32(self.maxper):
                    c.finalperiod = self.maxper
            if c.finalperiod:
                sd.set_rate(c.sdch, self.period_rate(c.finalperiod))


# ======================================================================================================================
# Commands (gmpcmds.c, XM tables: row 0x45c840, tick 0x45c8c8). info: the row's info, or the remembered one for the
# commands of INFO_MEM; several handlers read the raw info of the row (c.info) instead.
# ======================================================================================================================
def c_none(g, info):                    # 0x433cd0
    pass


def c_speed(g, info):                   # 0x433cd4 (Fxx < 0x20): raw info; F00 restarts the song
    c = g.cur
    if c.info:
        g.speed = c.info
    else:
        g.pos = g.restart
        g.patdata = None
        g.row = 0
        g.pattern = g.m['orders'][g.pos]


def c_tempo(g, info):                   # 0x433d34 (Fxx >= 0x20)
    if g.cur.info >= 0x20:
        g.set_tempo(g.cur.info)


def c_setvol(g, info):                  # 0x433d54 (Cxx): raw info
    g.set_volume(g.cur.info)


def c_globalvol(g, info):               # 0x433d68 (Gxx)
    g.gv = min(g.cur.info, 0x40)


def c_setpan(g, info):                  # 0x433d88 (8xx)
    g.set_panning(g.cur.info)


def c_volslide(g, info):                # 0x433d9c (Axy, XM branch; ticks only): its own memory at +0x6f
    c = g.cur
    if info == 0:
        info = c.volslidemem
    else:
        c.volslidemem = info
    if info & 0xf0:
        g.set_volume(c.vol + (info >> 4))
    else:
        g.set_volume(c.vol - (info & 0xf))


def c_gvolslide(g, info):               # 0x433ed8 (Hxy tick)
    v = g.gv + (info >> 4) if info & 0xf0 else g.gv - (info & 0xf)
    g.gv = min(max(v, 0), 0x40)


def c_finevolup(g, info):               # 0x433f18 (EAx row)
    g.set_volume(g.cur.vol + info)


def c_finevoldown(g, info):             # 0x433f34 (EBx row)
    g.set_volume(g.cur.vol - info)


def c_panslide(g, info):                # 0x433f50 (Pxy tick)
    c = g.cur
    g.set_panning(c.pan + (info >> 4) if info & 0xf0 else c.pan - (info & 0xf))


def c_portaup(g, info):                 # 0x433f7c (1xx tick, XM branch)
    g.set_period(g.cur.period - (info << g.shift))


def c_portadown(g, info):               # 0x433ff4 (2xx tick)
    g.set_period(g.cur.period + (info << g.shift))


def c_fineportaup(g, info):             # 0x43406c (E1x row)
    g.set_period(g.cur.period - (info << g.shift))


def c_fineportadown(g, info):           # 0x43408c (E2x row): MIDAS 0.7's bug: period -= info >> 2
    g.set_period(g.cur.period - (info >> g.shift))


def c_xfineup(g, info):                 # 0x4340ac (X1x row)
    g.set_period(g.cur.period - info)


def c_xfinedown(g, info):               # 0x4340c0 (X2x row)
    g.set_period(g.cur.period + info)


def toneporta_core(g, speed):           # 0x434144
    c = g.cur
    if c.target == 0:
        return
    if speed:
        c.portaspeed = speed
    if c.period == c.target:
        return
    step = c.portaspeed << g.shift
    if c.period < c.target:
        p = c.period + step
        g.set_period(c.target if p >= c.target else p)
    else:
        if c.period - c.target <= step:
            g.set_period(c.target)
        else:
            g.set_period(c.period - step)


def c_toneporta(g, info):               # 0x434134 (3xx tick): the raw info of the row
    toneporta_core(g, g.cur.info)


def c_toneporta_row(g, info):           # 0x434160 (3xx and 5xy row, volume column Fx row): the target
    c = g.cur
    if c.flags & 1 and c.inst != -1 and c.sample != 0xff and c.note != 0xfe:
        c.target = g.note_period(c.note)
        c.flags &= ~1


def c_tpvolslide(g, info):              # 0x4341a8 (5xy tick)
    c_volslide(g, info)
    toneporta_core(g, 0)


def vibrato_core(g, info):              # 0x4341dc
    c = g.cur
    if info & 0xf:
        c.vibdepth = info & 0xf
    if info & 0xf0:
        c.vibspeed = info >> 4
    d = (rep.rd(VIB_SINE + (c.vibpos & 0x1f), 1)[0] * c.vibdepth) >> (7 - g.shift)
    if c.vibpos & 0x20:
        g.change_period(c.period - d)
    else:
        g.change_period(c.period + d)
    c.vibpos = (c.vibpos + c.vibspeed) & 0xff


def c_vibrato(g, info):                 # 0x4341cc (4xy tick): the raw info
    vibrato_core(g, g.cur.info)


def c_vibvolslide(g, info):             # 0x434250 (6xy tick)
    c_volslide(g, info)
    vibrato_core(g, 0)


def c_offset(g, info):                  # 0x43425c (9xx row): the note starts here, at the offset
    c = g.cur
    if c.info:
        c.offmem = c.info
    if c.flags & 1:
        c.offset = c.offmem << 8
        g.new_note()


def c_retrig_row(g, info):              # 0x4342b8 (E9x, Rxy row)
    g.cur.retrig = 1


def c_retrig(g, info):                  # 0x4342c4 (E9x tick): the raw info; restarts the sample at the offset
    c = g.cur
    if c.info and c.retrig >= (c.info & 0xf):
        g.sd.set_position(c.sdch, c.offset)
        c.retrig = 0
    c.retrig = (c.retrig + 1) & 0xff


def c_mretrig(g, info):                 # 0x434334 (Rxy tick)
    c = g.cur
    if c.retrig >= (info & 0xf):
        g.sd.set_position(c.sdch, c.offset)
        x = info >> 4
        c.retrig = 0
        if rep.rd(RETRIG_MUL + x, 1)[0] == 0:         # read as dwords at 0x45c70d / 0x45c71d, sar 24
            g.set_volume(c.vol + s8(rep.rd(RETRIG_ADD + x, 1)[0]))
        else:
            g.set_volume((s8(rep.rd(RETRIG_MUL + x, 1)[0]) * c.vol) >> 4)
    c.retrig = (c.retrig + 1) & 0xff


def c_jump(g, info):                    # 0x4343d8 (Bxx)
    g.pos = g.cur.info
    if g.pos > g.loopend:
        g.pos = g.restart
    g.pattern = g.m['orders'][g.pos]
    g.patdata = None
    g.row = 0


def c_break(g, info):                   # 0x434440 (Dxx)
    if g.patdata is not None:
        g.advance_order()
    i = g.cur.info
    g.row = (i >> 4) * 10 + (i & 0xf) if i <= 0x63 else 0x3f


def c_notecut(g, info):                 # 0x4344f8 (ECx row and tick)
    if g.cur.info == g.tick:
        g.set_volume(0)


def c_notedelay_row(g, info):           # 0x434524 (EDx row)
    c = g.cur
    if c.info and c.flags & 1:
        c.flags = (c.flags | 0x10) & ~1
    else:
        c.flags &= ~0x10


def c_notedelay(g, info):               # 0x434564 (EDx tick)
    c = g.cur
    if c.info == g.tick and c.flags & 0x10:
        g.new_note()


def c_patdelay(g, info):                # 0x434598 (EEx)
    if g.patdelay == 0:
        g.patdelay = g.cur.info


def c_e8(g, info):                      # 0x4345bc (E8x: 16 panning positions)
    i = g.cur.info
    if i < 7:
        g.set_panning(i << 3)
    elif i > 8:
        g.set_panning(0x80 - (0xf - i) * 8)
    else:
        g.set_panning(0x40)


def c_patloop(g, info):                 # 0x434704 (E6x, XM branch)
    c = g.cur
    i = c.info
    row = -1
    if i == 0:
        c.looprow = g.row & 0xff
    elif c.loopcount == 0:
        c.loopcount = i
        row = c.looprow
    else:
        c.loopcount -= 1
        if c.loopcount:
            row = c.looprow
    if row != -1:
        g.patdata = None
        g.row = row


def c_arpeggio(g, info):                # 0x434604 (0xy tick)
    c = g.cur
    semi, octv = c.note & 0xf, (c.note >> 4) & 0xf
    if c.inst == -1 or c.sample == 0xff or c.note == 0xfe:
        return
    k = g.tick % 3
    if k == 1:
        semi += (info >> 4) & 0xf
    elif k == 2:
        semi += info & 0xf
    if semi > 11:
        semi -= 12
        octv += 1
    g.change_period(g.note_period((octv << 4) | semi))


def c_sync(g, info):                    # 0x4346c8 (Wxx): handle +0x54 = info; the callback gets (info, pos, row)
    g.sync = g.cur.info
    if g.sync_cb:
        g.sync_cb(g.cur.info, g.pos, g.row)


def vol_row(g, c):                      # 0x4347a0: volume column > 0x40, row
    lo, hi = c.volcol & 0xf, c.volcol & 0xf0
    if hi == 0x80:
        g.set_volume(c.vol - lo)
    elif hi == 0x90:
        g.set_volume(c.vol + lo)
    elif hi == 0xa0:
        c.vibspeed = lo
    elif hi == 0xc0:
        g.set_panning((lo << 4) | lo)
    elif hi == 0xf0:
        c_toneporta_row(g, 0)


def vol_tick(g, c):                     # 0x43481c: volume column > 0x40, ticks
    lo, hi = c.volcol & 0xf, c.volcol & 0xf0
    if hi == 0x60:
        g.set_volume(c.vol - lo)
    elif hi == 0x70:
        g.set_volume(c.vol + lo)
    elif hi == 0xb0:
        vibrato_core(g, lo)
    elif hi == 0xd0:
        g.set_panning(c.pan - lo)
    elif hi == 0xe0:
        g.set_panning(c.pan + lo)
    elif hi == 0xf0:
        toneporta_core(g, lo << 4)


# GMP command n -> row handler / tick handler (XM tables 0x45c840 / 0x45c8c8; check_tables() compares them)
ROW = [c_none] * NCMD
TICK = [c_none] * NCMD
ROW[4] = ROW[6] = c_toneporta_row
ROW[9] = c_setpan
ROW[0xa] = c_offset
ROW[0xc] = c_jump
ROW[0xd] = c_setvol
ROW[0xe] = c_break
ROW[0xf] = c_speed
ROW[0x10] = c_tempo
ROW[0x11] = c_fineportaup
ROW[0x12] = c_fineportadown
ROW[0x13] = c_patloop
ROW[0x14] = c_e8
ROW[0x15] = ROW[0x1d] = c_retrig_row
ROW[0x16] = c_finevolup
ROW[0x17] = c_finevoldown
ROW[0x18] = c_notecut
ROW[0x19] = c_notedelay_row
ROW[0x1a] = c_patdelay
ROW[0x1b] = c_globalvol
ROW[0x1e] = c_sync
ROW[0x1f] = c_xfineup
ROW[0x20] = c_xfinedown
TICK[1] = c_arpeggio
TICK[2] = c_portaup
TICK[3] = c_portadown
TICK[4] = c_toneporta
TICK[5] = c_vibrato
TICK[6] = c_tpvolslide
TICK[7] = c_vibvolslide
TICK[0xb] = c_volslide
TICK[0x15] = c_retrig
TICK[0x18] = c_notecut
TICK[0x19] = c_notedelay
TICK[0x1c] = c_gvolslide
TICK[0x1d] = c_mretrig
TICK[0x21] = c_panslide

HANDLER_ADDR = {c_none: 0x433cd0, c_speed: 0x433cd4, c_tempo: 0x433d34, c_setvol: 0x433d54, c_globalvol: 0x433d68,
                c_setpan: 0x433d88, c_volslide: 0x433d9c, c_gvolslide: 0x433ed8, c_finevolup: 0x433f18,
                c_finevoldown: 0x433f34, c_panslide: 0x433f50, c_portaup: 0x433f7c, c_portadown: 0x433ff4,
                c_fineportaup: 0x43406c, c_fineportadown: 0x43408c, c_xfineup: 0x4340ac, c_xfinedown: 0x4340c0,
                c_toneporta: 0x434134, c_toneporta_row: 0x434160, c_tpvolslide: 0x4341a8, c_vibrato: 0x4341cc,
                c_vibvolslide: 0x434250, c_offset: 0x43425c, c_retrig_row: 0x4342b8, c_retrig: 0x4342c4,
                c_mretrig: 0x434334, c_jump: 0x4343d8, c_break: 0x434440, c_notecut: 0x4344f8,
                c_notedelay_row: 0x434524, c_notedelay: 0x434564, c_patdelay: 0x434598, c_e8: 0x4345bc,
                c_arpeggio: 0x434604, c_sync: 0x4346c8, c_patloop: 0x434704}


def check_tables():
    """The handler tables of the port against the image's XM tables (0x45c840 row, 0x45c8c8 tick)."""
    for k in range(NCMD):
        for tab, arr in ((0x45c840, ROW), (0x45c8c8, TICK)):
            want = rep.rd32(tab + 4 * k)
            got = HANDLER_ADDR[arr[k]]
            if want != got:
                raise AssertionError('command %#x: table %#x has %#x, the port %#x' % (k, tab, want, got))
