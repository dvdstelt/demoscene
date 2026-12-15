# Contrast: music (scope "music": MIDAS Sound System 0.50a, CONTRAST.XM, the GUS device)

Addresses are linear addresses of the running program (`unpacked/contrast_img.bin` from 0x10000). "Interrupt i" = the i-th timer interrupt (the stamp of `full.gus`, the `irqs` column of `full.ticks`); "record k" = record k of `full.frames` / `full.ticks`, written at program time (k + 1) * FRAME; "refresh" = one screen refresh, FRAME = 1,193,182 / 70.086 = 17,024.47 PIT clocks; the retrace of refresh k starts at k * FRAME + 412 * LINE (LINE = FRAME / 449) in `run_contrast.py`'s timing. PIT clock 1,193,182 Hz.

This file is written against Vivid Experiment's MIDAS, decompiled in `vividexp/re/notes-music.md` ("Vivid" below) and ported in `vividexp/remake/src/xmplay.*`, `gusdev.*`, `gf1.*`, `music.*`. Contrast's MIDAS is the same code base, a little later (0.50a): most routines are identical instruction for instruction. Sections 2 to 6 list every difference; what is not listed is as Vivid's notes describe it, with the addresses of the map in section 2.1. Section 9 is the list of changes to Vivid's C++ port.

Everything below was checked, not only read (scripts in `models/music/`, see its README):

- `player.py` loads CONTRAST.XM through Vivid's routine-by-routine port of MIDAS (`midas.py`, copied from `vividexp/re/models/music/` and changed where Contrast differs, each place marked "Contrast:"), runs it from the same port of MIDAS's screen-synchronised timer and reproduces **every GUS register write of `full.gus`** (all 163,462 writes of the complete capture, to the end of the demo: same values, same order, same interrupt stamps);
- the **order / row columns of `full.ticks`**: 37,928 records with the music playing (records 21 to 37,948; records 19 and 20 come before the first tick and show the 0:0 of gmpPlaySong), all equal to the model's position at the record's time (the demo's own reads do not matter: run_contrast.py reads the info block itself);
- `statecheck.py`: the module the loader builds (header, orders, all 93 converted patterns byte for byte, 38 instruments, 38 sample records) and the GUS sample memory after loading (1 MB, byte for byte) equal snapshot f19's; the play handle, the 34 fields of each of the 12 channels and 12 fields of each GUS voice record equal the snapshots' (all 9: f19, f3398, f6634, f12889, f16057, f22641, f27151, f28933, f32334), apart from fields MIDAS never initialises (section 4.6);
- the sample memory at the end equals `full.dram` (1 MB, byte for byte);
- `envtest.py`: CONTRAST.XM has no envelopes, so the original update (0x1de38) and playRow (0x1e220) were run in unicorn on snapshot f19's memory with made-up envelopes (1,000 random pairs, 250 ticks each, with sustain, loops, fadeout and key off) and compared with the port: equal.

- the C++ port (`contrast/remake/src/xmplay.*`, `gusdev.*`, `gf1.*`, `music.cpp`; `contrast/remake/tools/test_music.cpp`): with the capture's card, the same 163,462 writes of `full.gus` with their stamps, the same `full.dram`, the positions of all 37,928 records; the model's ticks (interrupt, PIT time, order, row, sync) of one pass up to the end; with the GF1 model as card the same ticks; the render (48 kHz, 541.18 s) has no clipped sample and its right channel is 7/8 of the left to 0.9 LSB (every voice at pan 7).

There is no audio capture to compare a render with.

---------------------------------------------------------------------------------------------------------------

## 0. Summary

- **Music system**: MIDAS Sound System 0.50a: `midas.c`'s API (0x19d30..0x1a3c2), MIDAS's timer (0x1cd80..0x1d485), the Generic Module Player (GMP, 0x1d7a0..0x1f0cc, commands 0x23c40..0x245c4), the XM loader (0x1badc, pattern conversion 0x1b668) and the "Gravis Ultrasound Sound Device v4.00" (structure 0x3935c, code 0x1f8c0..0x21450 with its DRAM heap; Vivid 0x41b1a0..0x41cd10). As in Vivid, the MOD / S3M branches and the other sound devices are linked in but not used (midasDetectSD knows 5 devices here, Vivid 6).
- **Same as Vivid**: the timer (byte for byte), the tables (Amiga and linear periods, vibrato sine, GUS rates and volume table: same bytes), the loader's structures (module 0x4c bytes, instruments, samples, envelopes), the period / frequency routines, most commands, the whole GUS device except two places, the sample upload (poked through port 0x327, same heap).
- **Different** (details in sections 3 to 5): (1) **stereo**: the GUS device's Init forces stereo whatever the mode, so SetPanning computes the GF1 pan and Play writes register 0x0c; (2) the GUS device's Play **reads the frequency back** after writing it and writes again until it matches (0x20d00); (3) the GMP's channel is 0x50 bytes and **envelopes are stepped segment by segment** (point index, value, step, hold and "new segment" flags) instead of interpolated from the position; (4) the GMP's **setPanning passes XM panning to the device at once**; (5) the instrument byte restarts the envelopes at the segment from point 0 to point 1, and a sustain point 0 holds at once; (6) **29 commands** instead of 31: no pattern loop (E6x is ignored), no X (extra fine portamento), no P (panning slide); R is dropped by the loader; (7) arpeggio does not check the instrument; (8) the play handle is 0x54 bytes: channels at +0x44, info at +0x48, sync callback at +0x4c, sync value at +0x50.
- **CONTRAST.XM**: FastTracker 2.00 format 0x104, 12 channels, 119 orders (restart 0), 93 patterns of 64 rows, 38 instruments with one sample each, Amiga periods, speed 4 / tempo 130. No envelopes, no auto-vibrato, no volume column, all sample panning 128, no panning commands; the effects are arpeggio (twice), porta up / down, tone porta, volume slide, set volume, fine volume slides, speed / tempo and sync (section 1). One pass through the song lasts 39,180.4 refreshes (559.0 s); then it restarts at order 0.
- **The demo's cues are the module's Wxx (sync) commands**: gmpGetInformation (0x1de08) copies the sync value to info +0x14, and the parts wait for it (values 0..15; section 7). The order / row are not used by the demo.
- **GUS**: 12 channels on voices 0..11, 14 active voices (GF1 output 44,100 Hz, from the rate table). Every voice plays at GF1 pan 7 (the song is centred: (128 + 1) / 2 - 64 = 0, GF1 (0 >> 3) + 7 = 7): one register 0x0c write per voice, at its first note.
- **Time**: as Vivid's timer (Vivid section 6), with sync = 34,049, S = 16,173, R = 851 and P = 0x71ca5f0 / (40 * BPM): tempo 130 (22,945 clocks), 160 (18,643), 145 (20,572), 125 (23,863). tmrSyncScr waits for the retrace of refresh 19; midasPlayModule runs right after it; the first GMP tick is interrupt 13 (refresh 21.319), the first row is read at interrupt 20 (refresh 25.363, program time 0.362 s). Section 6 has the exact time of every tick.

---------------------------------------------------------------------------------------------------------------

## 1. What runs when, and the song

| when | what |
|---|---|
| main (NOTES.md "Main" 1) | midasSetDefaults 0x1a0b8, midasConfig 0x1b2ac (the menus), midasInit 0x19e18: midasDetectSD (the GUS's Detect **once**: stamp 0 `g r4c 0, g r4c 1`), tmrInit, SD Init(44100, mode) 0x1f987 (stamp 0: reset, memory test, `p220 3`, `v0 r0e df`, 32 x (r00 3, r09 500, r0c 8, r0d 3, r06 3f) for voices 0, 31..1, `g r4c 3`, `p220 0`), tmrPlaySD (the timer calls the device at 50 Hz: interrupts 1..11, records 0..14), gmpInit (tempo 125: SD SetUpdRate(5000)) |
| main 2 | xmLoadModule 0x1badc("contrast.xm", from disk): patterns converted, every sample uploaded (no logged writes; the 50 Hz interrupts run meanwhile) |
| main 4 | tmrGetScrSync 0x1d0f6 → [0x44e44] = 34,049; the timer is stopped while it measures (records 15..17: still 11 interrupts) |
| main 5 | tmrSyncScr 0x1d363(34049, 0x10790, 0, 0): waits for the retrace of refresh 19 (record 18 waits at 0x1d3d2), PIT = S = 16,173 |
| main 6 | midasPlayModule 0x1a1c8: before the timer's first interrupt (stamp 11): OpenChannels(12) (`v1 r0e cd`, v0..v11 `r0c 8`, `p220 0`), gmpPlaySong 0x1d830 (P becomes 22,945; playCount keeps 23,863), tmrAddPlayer |
| interrupt 12 | the first refresh interrupt (retrace(19) + 16,173) |
| interrupt 13 | first GMP tick (refresh 21.319); ticks 1..3 run tick commands only (gmpPlaySong sets tick 0; the row is read when tick wraps to 0) |
| interrupt 20 | order 0 row 0 read (refresh 25.363); the first notes are written at interrupt 22 (voices 3, 4, 8) |
| end | the tick at interrupt 68,024 sets sync 13 (order 118 row 32, refresh 37,949.36); part 9 returns and main stops the module before the next interrupt (stamp 68,024): midasStopModule (CloseChannels: v0 .. v11 `r00 3, r00 3, r0c 8`), xmFreeModule (no register writes), midasClose (the device's Close: `g r4c 0, g r4c 1, p220 0`); the capture ends at record 37,949 |

The song (`xm.py ../../../original/CONTRAST.XM`): orders `11 8 8 8 8 9 9 9 9 37 0 1 2 3 4 5 45 10 6 23 7 21 22 12 13 14 16 17 15 18 19 20 28 25 26 27 24 25 26 27 29 30 31 32 33 34 35 36 38 39 40 39 47 41 42 41 42 43 43 43 46 48 49 50 51 52 53 54 44 52 53 54 44 55 56 57 58 59 60 61 62 63 64 63 65 66 67 68 69 70 71 71 82 89 73 72 74 83 73 72 80 75 76 72 80 90 78 91 92 85 86 87 88 89 73 77 79 81 84`. Effects in the played patterns: 0 (arpeggio, 2), 1 (porta up, 168), 2 (porta down, 292), 3 (tone porta, 712), A (volume slide, 3,039), C (set volume, 1,987), E (1,354: EA 499, EB 855, the rest none), F (26), W (sync, 36). No Bxx, Dxx, Gxx, Hxx, Kxx, volume column or key-off notes. Instruments: fadeout 0 (1..7) or 128 (unused without envelopes), finetunes 0, -40, 40, 32, 4, forward and bidirectional loops.

Speed / tempo / sync in song order (`runs/sync_times.txt`: interrupt, PIT time, refresh of the tick that reads the row):

```
order  0 row  0  speed 4, tempo 130                     refresh    25.36 (first row)
order  1..9 row 24 / 25  sync 1, then 0 (each order)   refresh   500.53 / 505.96, 846.14 / 851.53, ... 3265.35 / 3270.74
order  9 row 56  sync 15                                refresh  3438.14
order 10 row 24 / 25  sync 2 / 0                        refresh  3610.96 / 3616.35
orders 12, 14, 16, 18 row 20 / 21  sync 3 / 0, row 24 / 25  sync 2 / 0   (4280.53 .. 6381.14)
order 20 row  0  tempo 160, sync 3                      refresh  6937.35
order 42 row  0  tempo 145, sync 4                      refresh 13132.49
order 47 row  0 / 32  speed 8 / 18                      refresh 14681.96 / 14991.84
order 48 row  0 / 48  speed 6 / 12                      refresh 15689.13 / 16037.75
order 49 row  0  tempo 160, speed 3, sync 5             refresh 16270.17
order 78 row 32  speed 8                                refresh 22500.49
order 79 row  0  tempo 125, speed 6, sync 6             refresh 22782.11
order 86 row 48 / 61  speed 18, sync 7                  refresh 26955.35 / 27283.45
order 87 row  0  speed 3                                refresh 27359.19
order 93 row  0  sync 8                                 refresh 28974.63
order 115, 116, 117 row 0  sync 9, 10, 11               refresh 34897.96, 35167.19, 35436.42
order 117 row 32 / 34 / 36 / 38  speed 6 / 12 / 18 / 28 refresh 35571.04 .. 35672.01
order 118 row  0 / 32  sync 12 / 13                     refresh 36692.92 / 37949.36
order  0 again (song restart, tempo 130, speed 4)       refresh 39205.81
```

Order starts (refresh of the tick that reads row 0): `runs/order_starts.txt`.

---------------------------------------------------------------------------------------------------------------

## 2. Routine map and what is identical

### 2.1 Vivid → Contrast

| routine | Vivid | Contrast | |
|---|---|---|---|
| midasDetectSD / Init / Close / PlayModule / StopModule | 0x40d1f4 / 0x40d25c / 0x40d3c4 / 0x40d618 / 0x40d728 | 0x19db0 / 0x19e18 / 0x19f80 / 0x1a1c8 / 0x1a2d8 | equal (DetectSD: 5 devices) |
| midasSetDefaults | 0x40d4fc | 0x1a0b8 | a call (0x22a60) instead of Vivid's hook pointer 0x844bc0 |
| gmpInit / gmpClose / gmpSetUpdRateFunct | 0x40d820 / 0x40d854 / 0x40d87c | 0x1d7a0 / 0x1d7d4 / 0x1d7fc | equal |
| gmpPlaySong | 0x40d8b0 | 0x1d830 | channel layout (4.1) |
| gmpStopSong / free | 0x40dc40 / 0x40dc74 | 0x1dbb4 / 0x1dbe8 | offsets only |
| gmpPlay (tick) | 0x40de40 | 0x1ddb4 | equal |
| gmpGetInformation | 0x40de94 | 0x1de08 | handle offsets (4.1) |
| update | 0x40dec4 | 0x1de38 | envelopes (4.3) |
| playRow | 0x40e3dc | 0x1e220 | instrument block (4.4), command limit |
| tickCommands | 0x40eaf8 | 0x1e9dc | offsets, command limit |
| setTempo / notePeriod / playNote / periodToRate / setPeriod / changePeriod / setVolume | 0x40ebc8 / 0x40ec10 / 0x40ee34 / 0x40ee6c / 0x40eef4 / 0x40ef58 / 0x40efb0 | 0x1eab4 / 0x1eafc / 0x1ed20 / 0x1ed58 / 0x1ede0 / 0x1ee44 / 0x1ee9c | equal |
| setPanning | 0x40f000 | 0x1eeec | 4.2 |
| newNote | 0x40f0a4 | 0x1ef8c | offsets (key off clears the new hold flags) |
| command tables (MOD, XM, S3M; row, tick) | 0x824c70 (6 x 31) | 0x39be8 (6 x 29); XM row 0x39cd0, XM tick 0x39d44 | 4.5 |
| xmLoadModule / pattern conversion / heap check | 0x418d44 / 0x418918 / 0x4188a0 | 0x1badc / 0x1b668 / 0x1b5f0 | loader: register allocation only (output checked); conversion: 3.1 |
| timer: setNext / handler / tmrGetScrSync / tmrInit / tmrPlaySD / tmrAddPlayer / tmrSyncScr / tmrStopScrSync / tmrSetUpdRate | 0x41074d / 0x410802 / 0x410ab6 / 0x410b45 / 0x410bea / 0x410cdb / 0x410d23 / 0x410ddf / 0x410e21 | 0x1cd8d / 0x1ce42 / 0x1d0f6 / 0x1d185 / 0x1d22a / 0x1d31b / 0x1d363 / 0x1d41f / 0x1d461 | equal (0x1cd80..0x1d485 = 0x410740..0x410e45 byte for byte apart from a selector) |
| GUS: delay / Detect / Init / reset / Close / OpenChannels / CloseChannels / ClearChannels | 0x41b1a0 / 0x41b1b5 / 0x41b267 / 0x41b436 / 0x41b45d / 0x41b4c3 / 0x41b5ce / 0x41b5ea | 0x1f8c0 / 0x1f8d5 / 0x1f987 / 0x1fb60 / 0x1fb87 / 0x1fbed / 0x1fcf8 / 0x1fd14 | Init: 5.1 |
| GUS: PlaySound / ReleaseSound / StopSound / SetRate / SetVolume / SetSample / SetPosition / SetPanning | 0x41b80c / 0x41b92a / 0x41b951 / 0x41b99f / 0x41ba68 / 0x41baf1 / 0x41bc76 / 0x41be67 | 0x1ff36 / 0x20054 / 0x2007b / 0x200c9 / 0x20192 / 0x2021b / 0x203a0 / 0x20591 | equal |
| GUS: AddSample / upload / RemoveSample / SetUpdRate / StartPlay / Play / heap | 0x41c001 / 0x41c2a4 / 0x41c3a0 / 0x41c42b / 0x41c43b / 0x41c43e / 0x41cb45 | 0x2072b / 0x209ce / 0x20aca / 0x20b55 / 0x20b65 / 0x20b68 / 0x21285 | Play: 5.2 |

`models/music/matchall.py` makes this map from the device table and the API (and propagates through the calls) and counts the differing instructions per pair after normalising addresses (`runs/matchall.txt`).

### 2.2 Data

| | Vivid | Contrast |
|---|---|---|
| Amiga periods (96 dwords; reads reach 9 dwords before) | 0x822280 | 0x37bbc |
| linear frequencies (768 dwords) | 0x822430 | 0x37d6c |
| vibrato sine (32 bytes) | 0x824c30 | 0x39ba8 |
| GUS output rates (19 words) / volume table (65 words) | 0x824452 / 0x824478 | 0x39486 / 0x394ac |
| XM effect table (36 bytes) / Exy table (16 bytes) | 0x8238e4 / 0x823908 | 0x377c0 / 0x377e4 (contents differ: 3.1) |
| GUS structure / voice records (0x4c bytes) / sample table pointer | 0x824328 / 0x8239a4 / [0x824324] | 0x3935c / 0x389d8 / [0x39358] |
| GUS globals: channels, voice port, register port, output rate, update rate, next handle, mute, paused, master, every-volume, max handle, DRAM size, free, mono, uploading, open | 0x823950 .. 0x82399c | 0x38984, 0x38988, 0x3898c, 0x38990, 0x38994, 0x38998, 0x3899c, 0x389a0, 0x389a4, 0x389a8, 0x389ac, 0x389b0, 0x389b4, 0x389c4, 0x389cc, 0x389d0 |
| surround option | 0x846e48 | 0x69984 (0) |
| timer: system count, playCount, P, SD, playSD, inPlayer, scrCount, S, R, preVR, immVR, inVR, syncScr, inRetrace, tempo flag, mode | 0x8231d6 .. 0x82325a | 0x377fa, 0x377fe, 0x37802, 0x37806, 0x3784a, 0x3784e, 0x3785a, 0x3785e, 0x37862, 0x37866, 0x3786a, 0x3786e, 0x37872, 0x37876, 0x3787a, 0x3787e |
| GMP: current channel, module, type, handle, SD, tempo, 16 handle slots | 0x844cac, 0x844cb0, 0x844cb4, 0x844cb8, 0x844cbc, 0x844cc0, 0x844c68 | 0x698d0, 0x698d4, 0x698d8, 0x698dc, 0x698e0, 0x698e4, 0x6988c |
| sync (tmrGetScrSync's result) / module pointer | [0x825c60] / [0x825c68] | [0x44e44] / [0x44e30] |

All tables were compared byte for byte with Vivid's; they are equal. The remake reads them from CONTRAST.EXE at these addresses.

---------------------------------------------------------------------------------------------------------------

## 3. The loader

### 3.1 Pattern conversion (0x1b668)

As Vivid (section 3.2 there; arguments: eax the XM pattern header, edx the output, ebx the size out; [0x69824] channels, [0x6981c] highest instrument, [0x69828] the "used" flags) except the effect conversion. The tables: XM effect → GMP command at 0x377c0: 0..9 → 1..0xa, A..D → 0xb..0xe, E and F → 0 (handled in code), G (0x10) → 0x19, **H (0x11) → 0 in the table but converted in code**, K (0x14) handled in code, **P (0x19), R (0x1b), X (0x21) → 0**, W (0x20) → 0x1c, the rest 0. Exy table at 0x377e4: E6 → 0x12, E8 → 0x13, E9 → 0x14, EC → 0x16, ED → 0x17, EE → 0x18, the rest 0.

```
if (fx || fp) {
    lo = fp & 0xf; hi = fp & 0xf0;
    switch (fx) {
    case 5: case 6: case 0xa: case 0x11:          // 0x1b86b..0x1b93c: x != 0 -> +x, else -y
        fp = hi ? fp >> 4 : -lo;  cmd = fx == 5 ? 6 : fx == 6 ? 7 : fx == 0xa ? 0xb : 0x1a; break;
    case 0xe:                                      // jump table 0x1b63c for E1..EB
        switch (fp >> 4) {
        case 1: cmd = 0x11; fp = -lo; break;       // E1y fine porta up
        case 2: cmd = 0x11; fp = lo; break;        // E2y
        case 0xa: cmd = 0x15; fp = lo; break;      // EAy fine volume slide up
        case 0xb: cmd = 0x15; fp = -lo; break;     // EBy
        default: cmd = table_377e4[fp >> 4]; fp = lo;
        } break;
    case 0xf: cmd = fp >= 0x20 ? 0x10 : 0xf; break;
    case 0x14: note = 0xfe; flag |= 0x20; cmd = 0; break;   // Kxx: key off now
    default: cmd = table_377c0[fx];                // info unchanged (Contrast: no P / X conversion)
    }
    if (cmd) flag |= 0x80;
}
```

Vivid converts P (→ 0x1e, x / -y), R (→ 0x1b) and X (X1y → 0x1d -y, X2y → +y); Contrast drops them. E6x (pattern loop) is still converted to 0x12, which does nothing (4.5). CONTRAST.XM has none of these.

### 3.2 xmLoadModule (0x1badc)

The differing instructions are register allocation; the result was checked against snapshot f19 (`statecheck.py`: module header and flags, orders, all 93 patterns byte for byte, the 38 instruments' sample counts, keymap / envelope pointers, fadeout, used flags, and the 38 sample records: handle, length, type, loop, loop type, loop start / end, volume, panning, relative note, finetune) and the GUS memory after loading (1 MB byte for byte). Structures as Vivid section 3: module 0x4c bytes (type +0x20, length +0x24, restart +0x28, instruments +0x2c, patterns +0x30, channels +0x34, global volume +0x35, speed +0x36, tempo +0x37, panning +0x38 (12 dwords, all 0x80), orders +0x3c, instruments +0x40, patterns +0x44, flags +0x48 (bit 3 linear)); instrument 0x3c + n * 0x54 bytes; envelope 0x34 bytes (n, sustain or 0xff, loop start, loop end or 0xff, 12 points as in the file).

---------------------------------------------------------------------------------------------------------------

## 4. The GMP

### 4.1 Play handle (0x54 bytes) and channel (0x50 bytes)

```
handle: +0x04 module  +0x08 pattern data pointer (0: read the pattern from row +0x14)  +0x0c position  +0x10 pattern
        +0x14 row  +0x18 loop end (song length - 1)  +0x1c restart  +0x20 tempo  +0x24 speed  +0x28 tick
        +0x2c pattern delay  +0x30 channels  +0x34 max period 0xd600  +0x38 min period 0x39  +0x3c period shift 2
        +0x40 max volume 0x40  +0x44 channels (Vivid +0x48)  +0x48 info (Vivid +0x4c)  +0x4c sync callback 0
        (Vivid +0x50)  +0x50 sync value, -1 at the start (Vivid +0x54)
info (0x1c bytes): +0 position, +4 pattern, +8 row (written by playRow when it starts a row), +0xc tempo
        ([0x698e4]), +0x10 speed, +0x14 sync value, +0x18 channels; +0xc..+0x14 are filled by gmpGetInformation
channel: +0x00 period  +0x04 instrument (-1)  +0x08 new instrument (-1)  +0x0c tone porta target  +0x10 sample offset
        +0x14 sample (0xff)  +0x15 SD channel  +0x16 volume column  +0x17 note (0xff)  +0x18 info memory
        +0x1c volume  +0x1d command  +0x1e info (raw)  +0x1f porta speed  +0x20 volume used  +0x21 panning
        +0x22 volume envelope: next point (byte)  +0x23 panning envelope: next point
        +0x24 volume envelope position (int)  +0x28 value (y << 8)  +0x2c step per tick
        +0x30 panning envelope position  +0x34 value  +0x38 step
        +0x3c fadeout volume (0x10000)  +0x40 volume envelope held  +0x41 volume envelope: new segment
        +0x42 panning envelope held  +0x43 panning envelope: new segment  +0x44 key off  +0x45 retrig count
        +0x46 final volume  +0x47 last note  +0x48 vibrato speed  +0x49 vibrato depth  +0x4a vibrato position
        +0x4b sample offset memory  +0x4c flags: 1 note, 2 volume, 4 instrument, 8 command, 0x10 delayed note
```

Vivid's channel has +0x22 / +0x26 envelope positions, +0x2a fade, +0x2e / +0x2f done flags, +0x30 key off, +0x31 retrig, +0x32 final, +0x33 last note, +0x34..+0x37 vibrato and offset memory, +0x38 / +0x39 pattern loop row / count, +0x3c flags. gmpPlaySong 0x1d830 initialises the same fields as Vivid's (period 0, instruments -1, target 0, offset 0, sample 0xff, note 0xff, last note 0xff, volumes 0x40, command 0, porta speed 0, key off 0, +0x48..+0x4b 0, the SD channel) and then sets the panning from the module's table through setPanning; as in Vivid the GMP type [0x698d8] is still 0 then, so the MOD branch runs: SD panning 0x80 - 0x40 = 0x40, channel panning 0x40.

### 4.2 setPanning (0x1eeec)

```
setPanning(p):                                   // p: 0..255 for XM (sample panning, 8xx, volume column Cx, E8x)
    if (type == 3) { SD.SetPanning(ch, (p + 1) / 2 - 64); ch.pan = p; }        // Contrast; C division (truncates)
    else { p = p == 0xa4 ? 0x80 : p - 0x40; SD.SetPanning(ch, p); ch.pan = p; } // no clamp (Vivid: -0x40..0x40)
```

Vivid's XM branch clamps p to 0..255 and only stores it; update() passes it on. In Contrast update() also passes it on (as (pan - 0x80) / 2, 4.3) in the same tick, so for XM only the last value of the tick reaches the card; the extra call matters only for the device's "same panning" test and its every-volume flag (5.1).

### 4.3 update (0x1de38): envelopes stepped per segment

The volume part is Vivid's (fadeout, `vol = vol2; if volEnv: vol = vol * fade >> 16; if key off: fade -= fadeout (>= 0); vol = env * vol >> 14; clamp 0..64; vol = vol * globalVolume >> 6; final = vol; SD.SetVolume(ch, vol)`), the panning part too (`d = (0x80 - |pan - 0x80|) * ((env >> 8) - 0x20) / 32` (truncating), `pan += d`, below 0 or above 0xff → 0xff, `SD.SetPanning(ch, (pan - 0x80) / 2)`), but the envelope value comes from this step instead of Vivid's interpolation from the position (the volume envelope at 0x1de82, the panning envelope at 0x1e005, the same code with the panning fields):

```
int envelope(env, &pt, &pos, &val, &delta, &hold, &newseg, keyoff) {
    if (!newseg && env.x[pt] <= pos) {          // reached point pt
        newseg = 1;
        if (pt == (int8)env.loopEnd) pt = env.loopStart;          // 0xff (-1) never matches
        if (pt == (int8)env.sustain && !keyoff) hold = 1;
        pt++;
        if (pt >= env.n) hold = 1;                                 // past the last point
    }
    if (newseg) {                               // the segment from point pt - 1 to point pt
        pos = env.x[pt - 1];  val = env.y[pt - 1] << 8;
        dx = env.x[pt] - env.x[pt - 1];  if (dx <= 0) dx = 1;
        delta = ((env.y[pt] - env.y[pt - 1]) << 8) / dx;            // idiv, truncates
        newseg = 0;
    }
    int value = val;                            // this tick's value
    if (!hold) { pos++; val += delta; }
    return value;
}
```

x and y are the 16-bit words of the points, read signed. While a segment runs the value is y0 * 256 + delta * (pos - x0), which is what Vivid computes; the differences are at the points: a sustain or end point holds the value y[point] exactly, and a loop end jumps to the loop start's segment. An envelope that has ended has read point n, which is not a point: for n < 12 one of the unused points the file stores (usually zeros), for n = 12 the heap bytes after the 0x34-byte envelope. newNote's key off clears both hold flags, so after a key off an envelope that had ended (no sustain point) continues towards that point n: if x[n] is not beyond the last point (zeros), the value becomes y[n] at the next tick (0 with zeros); otherwise it slides there by the segment's step. CONTRAST.XM has no envelopes, so the capture does not exercise this; `envtest.py` checks it against the original code (top of this file).

### 4.4 playRow (0x1e220)

As Vivid's (tables: MOD 0x39be8 / 0x39c5c, XM 0x39cd0 / 0x39d44, S3M 0x39db8 / 0x39e2c; the info position at the start of the row; pattern delay; the parse; the volume column; the note block; the period reset; the row advance), except:

```
instrument byte (flags & 4, XM):
    ch.vpt = ch.ppt = 1;  ch.vhold = ch.phold = 0;  ch.vnew = ch.pnew = 1;   // Vivid: vpos = ppos = 0, done = 0
    ch.fade = 0x10000;  ch.keyoff = 0;
    (keep / take the instrument, keymap, sample volume, setPanning(sample panning), offset 0, SetSample: as Vivid)
    if (ins.volEnv && ins.volEnv.sustain == 0) ch.vhold = 1;                 // 0x1e6d3: sustain at point 0
    if (ins.panEnv && ins.panEnv.sustain == 0) ch.phold = 1;
command: if (cmd >= 0x1d) error 0x11                                         // Vivid 0x1f
```

### 4.5 Commands (XM row table 0x39cd0, tick table 0x39d44)

| cmd | XM | row | tick | vs Vivid |
|---|---|---|---|---|
| 1 | 0xy arpeggio | | 0x243c4 | only `note != 0xfe` is checked (Vivid also checks instrument != -1 and sample != 0xff): an arpeggio before the channel's first instrument would read the instrument table at -1. The MOD octave fix only for type 1. CONTRAST.XM's two arpeggios come after instruments. |
| 2, 3 | 1xx, 2xx porta up / down | | 0x23e34, 0x23e54 | equal (no S3M code) |
| 4 | 3xx tone porta | 0x23f28 | 0x23efc (core 0x23f0c) | equal |
| 5 | 4xy vibrato | | 0x23fa4 (core 0x23fb4) | equal |
| 6, 7 | 5xy, 6xy | 0x23f28 (6) | 0x23f7c, 0x2402c | equal |
| 9 | 8xx panning | 0x23cf0 | | through the new setPanning |
| 0xa | 9xx offset | 0x2403c | | equal (adds up) |
| 0xb | Axy volume slide | | 0x23d04 | equal |
| 0xc, 0xe | Bxx, Dxx | 0x241b0, 0x24204 | | equal (no S3M bits) |
| 0xd | Cxx | 0x23cb8 | | equal |
| 0xf, 0x10 | Fxx speed / tempo | 0x23c44, 0x23ca4 | | equal (F00: restart) |
| 0x11 | E1y / E2y | 0x23e74 | | equal |
| 0x12 | E6y pattern loop | **none** | | Vivid 0x41f28c |
| 0x13 | E8y | 0x2437c | | equal |
| 0x14, 0x1b | E9y, Rxy | 0x2408c | 0x24098, 0x24108 | equal (Rxy unreachable: the loader drops R) |
| 0x15 | EAy / EBy | 0x23d04 | | equal |
| 0x16 | ECy | 0x242bc | 0x242bc | equal |
| 0x17 | EDy | 0x242e8 | 0x24324 | equal |
| 0x18 | EEy | 0x24358 | | equal |
| 0x19 | Gxx | 0x23ccc | | equal |
| 0x1a | Hxy | | 0x23e04 | equal |
| 0x1c | Wxx sync | 0x24474 | | handle +0x50 = xx; if the callback +0x4c is set, calls it (xx, position, row); the demo sets none |
| 0x1d, 0x1e | X, P | **none** | **none** | Vivid 0x41ec4c, 0x41eb1c; the table has 29 entries |

The volume column (0x244b0 row, 0x2452c tick) is Vivid's. No command reads the instrument's auto-vibrato bytes (+0x34..+0x37): there is no auto-vibrato.

### 4.6 Uninitialised channel fields

gmpPlaySong leaves +0x16 (volume column), +0x18 (info memory), +0x1e (raw info), the envelope fields +0x22..+0x43, +0x45 (retrig count), +0x46 (final volume) and +0x4c (flags) as the heap had them. Two things can read them: the tick commands of the first three ticks (the first row is read at the fourth tick), which test flags bit 1 and the volume column (in the capture only channel 8 has both, volume column 0xf7: a tone portamento with target 0, which does nothing; the command is 0, so no command runs); and a command with info 0 before any non-zero info on its channel (none in CONTRAST.XM). So the remake can start them at 0.

---------------------------------------------------------------------------------------------------------------

## 5. The GUS device

All 34 routines are Vivid's instruction for instruction except Init and Play.

### 5.1 Init (0x1f987): always stereo

```
0x1f9ce: mono = mode & 1;
0x1f9d3: mono = 0;                       // [0x389c4]: Contrast adds this store
```

So SetPanning (0x20591, Vivid's code) does its stereo part:

```
SetPanning(ch, pan):                     // pan -64..63, or 0x80 surround
    select voice ch;  if (ch >= channels) return 0x12;
    if (voice.pan == pan) return;  voice.pan = pan;  if (mono) return;
    if (pan == 0x80) {
        if (surround option [0x69984]) { voice.gf1pan = 0; voice.flags |= 0x40; voice.surround = 1;
            voice[ch + channels] = { gf1pan 0xf, surround 1, flags = voice.flags }; everyVolume = 1; return; }
        pan = 0;                          // no surround: centred
    }
    voice.surround = 0;
    voice.gf1pan = (pan >> 3) + (pan < 0 ? 1 : 0) + 7;   // sar 3, +1 if negative: -64 -> 0, -32 -> 4, -8..7 -> 7, 63 -> 14, 64 -> 15
    voice.flags |= 0x40;
    if (ch + channels < 32) { voice[ch + channels].surround = 0; voice[ch + channels].flags |= 0x80; }
    everyVolume = 1;                      // [0x389a8]: Play re-ramps every active voice's volume once
```

Play writes `reg 0x0c = gf1pan` for a voice with flags 0x40 (after the frequency, 5.2), and with the every-volume flag ramps every active voice to its volume (if its current volume differs). With CONTRAST.XM: gmpPlaySong gives every channel SD panning 0x40 (GF1 15), the first update -32 (GF1 4), every instrument trigger 0 (GF1 7): only the last reaches the card, at each voice's first note, and the every-volume flag is set at most a few times per channel at the start. Pans 15 and 4 are never written because the voices are not active yet.

### 5.2 Play (0x20b68): the frequency read-back

Vivid writes the frequency once (`select reg 1; out 3X4, fc`). Contrast (0x20cf6..0x20d1c):

```
do {
    out(regsel, 0x01);  outw(3X4, fc);    // write FC
    delay();                               // 0x1f8c0: 8 reads of port 0x300
    v = inw(3X4);                          // read through the write index (not 0x81)
} while (v != fc);
```

The capture's card answers a read through a write index with the register's value, so the loop runs once and the register stream is Vivid's. On a real GF1, what a read of index 1 returns is not known here; the loop is MIDAS's guard against a lost frequency write. The remake (`contrast/remake/src/gusdev.cpp`) keeps the loop; both of its card models (the capture's fake card and the GF1 model) answer a read of index 1 with the value written, so it writes once.

Everything else in Play is Vivid's section 5.4: per active voice, stop / start (ramp down 0x15, stop), volume ramps from the current volume (reg 0x89 & 0xff00) to the table value (rate 0x3f), the frequency, the panning (Contrast's stereo), then the start loop that waits for every starting voice's ramp.

### 5.3 OpenChannels

12 channels: `voices = max(12, 14) = 14`, output rate 44,100 Hz (rate table entry 0), `reg 0x0e = 13 | 0xc0 = 0xcd` (logged with voice 1 selected), `reg 0x0c = 8` for voices 0..11, port 2X0 = 0. Channel n plays on voice n.

---------------------------------------------------------------------------------------------------------------

## 6. The timer and the time of every player tick

The timer is Vivid's (`vividexp/re/notes-music.md` section 6.1, 6.2, with the addresses of 2.1 here). Contrast's numbers: sync = [0x44e44] = 34,049, S = (950 * 34,049 / 1000) >> 1 = 16,173 clocks, R = (34,049 >> 1) - S = 851, so the timer counts a refresh as 17,024 clocks (the real one is 17,024.47); P = 0x71ca5f0 / (40 * BPM) = 119,318,000 / (40 * BPM).

```
tmrSyncScr (main 5): waits for the retrace of refresh 19 (339,086.4 clocks); PIT = S; scrCount = S; mode 2;
                     playCount = 23,863 (tmrPlaySD's 50 Hz count, kept)
midasPlayModule:     P = 22,945 (tempo 130); the GMP is called from the next player interrupt
refresh interrupt:   at retrace(k) + 16,173 (851 clocks before the next retrace): preVR (0x10790: the demo's
                     refresh counters [0x44e20], [0x44e2c] + 1); playCount -= scrCount + R (so a refresh counts
                     17,024 clocks in all); scrCount = S; waits for the retrace of refresh k + 1; setNext from it
player interrupt:    scrCount -= playCount; playCount = P; setNext; SD Play (writes the registers of the last
                     tick); gmpPlay (one tick); if the tempo changed: playCount = P (and setNext if mode 1)
setNext:             playCount < 0 -> 10 clocks (mode 1); playCount < scrCount -> playCount (mode 1);
                     else scrCount (mode 2)
```

So a player tick comes `playCount` clocks after the last retrace or tick, and a tick whose count runs out in the 851 clocks between a refresh interrupt and its retrace is taken 10 clocks after the retrace (1,682 of the 30,990 ticks up to interrupt 70,200: one pass through the song and the first row of the next). Mean tick intervals over one pass (`runs/order_starts.txt`): tempo 130: 22,983.0 clocks (P 22,945, +0.17 %), 160: 18,726.8 (18,643, +0.45 %), 145: 20,608.6 (20,572, +0.18 %), 125: 23,873.4 (23,863, +0.04 %). A remake must run this state machine (in PIT clocks within a refresh, anchored at each retrace) to get the capture's tick times; P alone drifts by 0.2 to 0.45 %.

The first ticks: interrupt 12 is the first refresh interrupt; player interrupts 13 (362,949.9 clocks, refresh 21.319), 15 (22.667), 18 (24.015), 20 (25.363, row 0 of order 0), 22 (26.711). `player.py --ticks FILE` writes every tick (interrupt, PIT time, refresh = time / FRAME, order, row, tick, sync); `runs/full_model.ticks` has them for the capture, `python3 player.py full --irqs 70200 --no-end --ticks ...` for one pass through the song (`runs/song_model.ticks`).

The register writes of a tick are made at the next player interrupt (Play runs before the GMP), so what a tick changes is heard one tick later.

---------------------------------------------------------------------------------------------------------------

## 7. The position and sync the demo reads

0x1de08 (gmpGetInformation(handle, &info)) writes info +0x10 = speed, +0xc = [0x698e4] tempo, +0x14 = handle +0x50 (the sync value) and returns the info pointer in [0x44e3c]; +0, +4, +8 (position, pattern, row) were written by playRow at the start of the row now playing. `run_contrast.py` reads +0 and +8 for the `.ticks` columns; **the demo reads only +0x14**:

| call | what it does with the sync value |
|---|---|
| 0x11b15 (part 1) | when the previous value [0x3009a] was 1 and it is now 0 (order n row 25): [0x44e20] = 0 and the beat count [0x30098] + 1; stores the value in [0x3009a] |
| 0x12c61 | waits for 15 (order 9 row 56) |
| 0x12d66 | while [0x4c840] == 2: when the value equals the one the part keeps in edi, [0x44e20] = the value, [0x3011c] = 1, [0x30120] + 1 |
| 0x15e7b | 3 (order 20 row 0, or orders 12..18 row 20) |
| 0x1878b | 4 (order 42) |
| 0x163b4 | 5 (order 49) |
| 0x18ebd | 6 (order 79) |
| 0x1683a | 7 (order 86 row 61) |
| 0x16b61 | 8 (order 93) |
| 0x16ea2 | (the call only; the value is not read there) |
| 0x17022, 0x17074 | 10 (order 116), 11 (order 117) |
| 0x170d7 | 12 (order 118) or Escape |
| 0x1714a | 13 (order 118 row 32) or Escape |

The value changes at the tick that reads the W command's row (section 1 lists them with their refreshes); the main line sees it at its next call. Which parts these are and what they do is the core / parts scope (NOTES.md, PARTS.md).

---------------------------------------------------------------------------------------------------------------

## 8. The register stream (for checking a port against `full.gus`)

| stamps | writes |
|---|---|
| 0 | Detect: g r4c 0, g r4c 1; Init: g r4c 0, g r4c 1, p220 3, v0 r0e df, 32 x (r00 3, r09 500, r0c 8, r0d 3, r06 3f) for voices 0, 31 .. 1, g r4c 3, p220 0 |
| 11 | OpenChannels(12): v1 r0e cd, v0 .. v11 r0c 8, p220 0 |
| 22 .. | the music: per note start r07 15, r0d 40, r00 3, r00 3, r0d 40 (ramp down, stop), r01 FC, r0c 7 at the voice's first note, then the start (r04, r05, r02, r03 loop addresses, r00 3, r0a, r0b, r0b, r0a, r00 3, r00 ctl, r08 volume, r0d 0, r0d 0, r00 ctl); volume changes r0d 3, r0d 3, r07 lo, r08 hi, r0d 0 / 40, r0d 0 / 40 |
| 68024 | the end, after the tick that sets sync 13: v0 .. v11 (r00 3, r00 3, r0c 8), g r4c 0, g r4c 1, p220 0 (the last music writes are at stamp 67,690) |

Every music write is made by Play at the player interrupt after the tick that changed the voice; the stamp is that interrupt's number. With the capture's card every volume ramp starts at 0x05 (reg 0x89 returns the 0x0500 of Init) and the ramp waits end at once (Vivid 5.6).

---------------------------------------------------------------------------------------------------------------

## 9. Porting Vivid's C++ to Contrast

Vivid's port (`vividexp/remake/src/`) reproduces Vivid's captures register for register; with these changes it plays Contrast as `models/music/midas.py` does (which has every change, marked "Contrast:"). The port is done: `contrast/remake/src/xmplay.*`, `gusdev.*`, `gf1.*`, `music.cpp`, checked by `contrast/remake/tools/test_music.cpp` (build target `test_music`; results at the top of this file).

**xmplay.h / xmplay.cpp** (loader and GMP)

1. Addresses (constants at the top of xmplay.cpp): kXmFx 0x8238e4 → 0x377c0, kXmEfx 0x823908 → 0x377e4, kAmiga 0x822280 → 0x37bbc, kLinear 0x822430 → 0x37d6c, kVibSine 0x824c30 → 0x39ba8; the comments' routine addresses as in 2.1. Read through an image class for CONTRAST.EXE instead of VividExe.
2. Pattern conversion (`convertPattern`): drop the P (fx 0x19 slide), X (fx 0x21) cases; keep 5, 6, A, H (0x11 → cmd 0x1a, slide), E (E1 / E2 → 0x11 -y / +y, EA / EB → 0x15 +y / -y, the others from the Exy table with info y), F, K; everything else straight from the table (whose P, R, X entries are 0). Note that H's command comes from code, not from the table.
3. `Channel`: replace `vpos, ppos, vdone, pdone` by `vpt, ppt` (point bytes), `vpos, vval, vdelta, ppos, pval, pdelta` (ints), `vhold, vnew, phold, pnew`; remove `loopRow, loopCount`.
4. `Player::setPanning`: XM branch `sd_.setPanning(cur_->sdch, cdiv(p + 1, 2) - 0x40); cur_->pan = p & 0xff;` without clamping; MOD branch without the clamp (`p - 0x40`).
5. `Player::envelope`: replace with the step of 4.3 (one function for both envelopes, on the channel's fields); `update()` calls it instead of the position interpolation.
6. `Player::playRow`, instrument block: `vpt = ppt = 1; vhold = phold = 0; vnew = pnew = 1; fade = 0x10000; release = 0;` and after the sample block `if (hasVolEnv && volEnv.sus == 0) vhold = 1; if (hasPanEnv && panEnv.sus == 0) phold = 1;`. The command limit `cmd >= 0x1d` → error.
7. `Player::newNote`: key off clears `vhold, phold` (instead of `vdone, pdone`).
8. `rowCommand`: remove case 0x12 (pattern loop) and 0x1d (X); `tickCommand`: remove 0x1e (panning slide); arpeggio: only `if (c.note == 0xfe) return;` (keep the instrument check as a guard, documented as unreachable with CONTRAST.XM).
9. Add `int sync() const { return sync_; }` (handle +0x50, what gmpGetInformation puts in info +0x14): the demo's cue. Position stays (info +0 / +8).

**gusdev.h / gusdev.cpp** (device)

10. Addresses: kRates 0x824452 → 0x39486, kVolTab 0x824478 → 0x394ac.
11. `init(int mode)`: `mono_ = 0` after `mono_ = mode & 1` (0x1f9d3).
12. `Voice`: add `int gf1pan = 0, surround = 0` (+0x44, +0x18).
13. `setPanning`: replace the throw with the stereo code of 5.1 (0x80 with the surround option off → treated as 0; the option is off, [0x69984] = 0), setting `everyVolume_ = 1`.
14. `play()`: after the frequency write, `if (r.flags & 0x40) { r.flags &= ~0x40; p_.w8(0x0c, r.gf1pan); }`; the frequency write in the read-back loop of 5.2 (the card models answer a read of index 1 with the value written, so it never repeats).
15. OpenChannels / Init / everything else: unchanged (12 channels → 14 voices → 44,100 Hz, reg 0x0e 0xcd).

**gf1.h / gf1.cpp**

16. Stereo: `gus::Synth` must keep reg 0x0c per voice and mix left / right with a pan law; Inside's gf1 (`inside/remake/src/gf1.cpp`, `pan` field, L = (15 - pan) / 15, R = pan / 15) has it. Every voice ends at pan 7 (L 8/15, R 7/15). Remove the "0x0c pan: always 8 (mono)" case.
17. The card's frame rate: 617,400 / 14 = 44,100 Hz (gf1 derives it from reg 0x0e already).

**music.h / music.cpp** (driver)

18. One part, CONTRAST.XM (a file of its own next to CONTRAST.EXE, read as the demo reads it), sync 34,049; the run: Detect **once**, Init (mode irrelevant), load (upload), then `Timer timer(kSync, 19, 11)` (tmrSyncScr at the retrace of refresh 19 after 11 interrupts of the 50 Hz timer) and midasPlayModule **before** the first interrupt (openChannels(12), playSong, setUpdRate(130 * 40)); the GMP ticks from interrupt 13. The demo ends at the tick that sets sync 13 (interrupt 68,024): CloseChannels and Close at that stamp (section 1); the song would restart at order 0 after 39,180 refreshes.
19. Report the sync value per tick with the position (the parts' waits, section 7), with the refresh from which the main line sees it.
20. Stereo output: write left and right separately.

**tools/test_music.cpp**: compare with `contrast/re/full.gus` (the format is the same: `stamp vN rXX val`, `g rXX`, `p220`) and `full.ticks` columns 2 and 3; the stamp-0 block has one Detect.

---------------------------------------------------------------------------------------------------------------

## 10. Open points

1. What a real GF1 returns when the frequency is read back through the write index 0x01 (5.2). If it is not the written value, the loop writes the frequency again after each 8-read delay until it is; MIDAS 0.50a was released with this, so it presumably ends on real cards. The capture's card ends it at once.
2. The capture's card does not model volume reads or ramps (as in Vivid: every ramp starts at 0x0500). The port's `answers='capture'` reproduces the capture; a remake should use a card model (Vivid's `gus::Hardware`).
3. The 0x80 surround path of SetPanning is read from the code only (CONTRAST.XM never gives the device 0x80, and the surround option is off). The envelope code (4.3) and the instrument byte's initialisation (4.4) are not exercised by the capture either, but `envtest.py` runs the original update and playRow in unicorn on made-up envelopes: 1,000 random envelope pairs x 250 ticks (sustain, loops, fadeout, key off, running past the end) give the same device calls and channel fields as the port.
4. Multi retrig (0x24108) is not ported (unreachable: the loader drops R).
