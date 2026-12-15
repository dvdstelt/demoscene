# You Am I You Am The Robot: music (scope "music": the ProTracker player and its GUS driver)

Addresses are code32 offsets (file offset in `unpacked/religion.bin` = 0xec0 + offset; `rep.py code32`). "Interrupt n" is the numbering of `full.gus` (the number before each line) and of the `mtick` column of `full.ticks`: the n-th GUS timer-2 interrupt served. Main starts the player before the first one, so **player tick j = n** (1-based; tick 1 reads row 0:01). Times are emulated seconds of the capture (t = 0: the program start). okean means `okean/re/notes-music.md` and KORSO2.EXE (The Sea Robot of Love).

**The player is okean's, byte for byte, with one effect added.** Everything in okean's notes sections 2 to 7 and 9 to 12 holds here at the addresses of section 1, except what this file lists as different; this file gives the address map and describes every difference exactly.

Everything below was checked, not only read: `models/music/robotplay.py` (okeanplay.py moved to these addresses and changed where this file says; see the README there) builds from `unpacked/religion.bin` alone (the module is part of the program image)

- the GUS DRAM: identical to `full.dram` (all 1,048,576 bytes);
- the register / port write log from the GUS init to the stop: 135,349 lines, byte-identical to `full.gus` (with the capture's interrupt service times and the master volume of the parts' callbacks at the capture's refreshes);
- the music position (order index, row, tick countdown) of all 14,646 `full.ticks` records after the first timer interrupt and of the 211 before it.

With the interrupts at their hardware times (`--ideal`: every interrupt at its event, the capture's held-off timer interrupts kept) the 135,349 lines are again identical except for the times on the `irq` lines. With a real PC's timing instead (`--hw`, section 8.4: no emulator delays, so none of the capture's 2 lost overflows) only 6 volume writes in the last part's fade out differ. The song is rendered to a WAV through okean's GF1 model (`--wav`); there is no audio capture to compare it with.

---------------------------------------------------------------------------------------------------------------

## 0. Summary

- **Player**: okean's ProTracker player with its GUS driver (okean 0x10390..0x14bd9) at code32 0x3b1a0..0x3fa49. Of its 2,043 instructions 2 differ (the vibrato table address, section 2); one tick-effect handler is new: **E9x retrigger** (section 3), inserted as 0x5f bytes at 0x3eb09, which moves everything after it. Pan table and volume table differ (section 4). The detection no longer sets a no-GUS flag. Its device name reads "Gravis UltraSound".
- **Start**: main starts the music itself (0x3a6dc, section 5), with the master volume at 0, and sets the position back to 0:0 after the start, so the first tick reads row **0:01**: the module's row 0:00 is never played.
- **Module**: an 8-channel MOD (`8CHN`) inside the program at 0xdc03..0x38707, read in place: 83 orders, 40 patterns, 16 samples (91,848 bytes; 14 one-shots, 2 loops), uploaded unchanged to GUS DRAM 0..0x166c7.
- **The song**: speed 6, tempo 125 for rows 0:01..0:03 (D00 at 0:03), then **speed 3, tempo 132** from 1:00 on (F03 and F84, repeated with the same values up to order 18): 3 ticks of **19.2 ms** per row, 3.6864 s per order. The intro plays to 67:38 (12,807 ticks). Effects used: C, A, EA, EB, 1, 2, 9, D, F and E9x (19 retriggers); no vibrato, tone portamento, arpeggio or pan effects.
- **Timing**: GUS timer 2, (256 - count) x 320 us per tick: count 0xc2 (19.84 ms) from the init, 0xc4 (19.2 ms) from overflow 20. The parts' timer calibrations hold one tick off at each part start after the first (3.7 to 17.5 ms in this run); on a real PC none is lost in this run. The capture loses 2 overflows and holds one more tick for 11.4 ms, all three from the emulator (section 8).
- **Master volume**: 0 from main, faded in by the first part's callback (0 to 63 over 504 callbacks, 3.18..11.52 s), faded out by the last part's callback from order 63 on (63 to 0, 232.27..248.95 s), which then ends the intro (section 10).
- **Voices, pitch, ramps, volume law, the register stream, the GF1 model**: as okean (16 voices, 38,587.5 Hz, FC = round(Hz / 37), +31.7 cents; each new note ramped down and switched by the ramp IRQ while the timer handler waits; register select 0x09 read instead of 0x89).

---------------------------------------------------------------------------------------------------------------

## 1. Address map

The player sits at okean's address + **0x2ae10** up to okean's 0x13cf8, **+0x2ae6f** for okean 0x13cfe..0x142d5 (after the inserted E9x handler; okean's 5-byte `jmp 0x13732` at 0x13cf9 became the handler 0x3eb09..0x3eb6c) and **+0x2ae70** from okean's driver table 0x14310 on. In between, okean 0x142d6..0x1430f (the no-GUS flag, the detection 0x142d7, the pointer table 0x142f0 and the table copy 0x142f8) is 0x3f145..0x3f176 without the flag byte and the `mov` that set it (8 bytes), followed by zeros up to the driver table 0x3f180: detect 0x3f145, pointer table 0x3f157 = {0, 0x3f180}, table copy 0x3f15f. The driver table's pointers are the moved ones: detect 0x3f9bb, init 0x3f7a5, shutdown 0x3f73a, start 0x3f584, stop 0x3f5cb, upload signed 0x3f5f8 / unsigned 0x3f69d / delta 0x3f645, download 0x3f6ed, pan table 0x3f77c, name 0x3f1ad ("Gravis UltraSound").

### 1.1 Routines

| okean | here | what |
|---|---|---|
| 0x142d7 | 0x3f145 | detect: `call [0x3f180]` (0x3f9bb reads `ULTRASND=`), AL = 1 found / 0 not (section 5) |
| 0x142f8 | 0x3f15f | copies 45 bytes from the pointer `[0x3f157 + 4 AL]` (0 or the driver table 0x3f180) to 0x3d954 (`[0x3d958]` init, `[0x3d95c]` shutdown, `[0x3d960]` start) |
| 0x14935 | 0x3f7a5 | GUS init (16 voices: the immediate at 0x3f84b; DRAM probe; timer 2 at `[0x3f1fa]`) |
| 0x13f28 | 0x3ed97 | MOD load (ESI = 0xdc03); 0x1490c -> 0x3f77c pan table; 0x14788 -> 0x3f5f8 PIO upload; 0x13f91 -> 0x3ee00 stores 0xd87b50 |
| 0x13eb1 / 0x14714 | 0x3ed20 / 0x3f584 | start |
| 0x13f18 / 0x1475b | 0x3ed87 / 0x3f5cb | stop |
| 0x148ca | 0x3f73a | shutdown |
| 0x1443c | 0x3f2ac | GUS IRQ (patched word 0x14447 -> 0x3f2b7) |
| 0x144b2 | 0x3f322 | ramp path (flag 0x144b1 -> 0x3f321) |
| 0x14591 | 0x3f401 | timer path: tick, count (1,000,000 at 0x3f426), voice loop; busy wait 0x14646 -> 0x3f4b6 |
| 0x14663 | 0x3f4d3 | voice update (volume at 0x3f563) |
| 0x1343c | 0x3e24c | tick |
| 0x134f4 / 0x13640 / 0x13670 | 0x3e304 / 0x3e450 / 0x3e480 | row: one channel / noteless / volume byte and row effect |
| 0x13574, 0x13585 | 0x3e384, 0x3e395 | note period (x 0x20ab0) |
| 0x136de | 0x3e4ee | tick effects |
| 0x1374c / 0x13794 / 0x137d4 / 0x1381c | 0x3e55c / 0x3e5a4 / 0x3e5e4 / 0x3e62c | jump tables: row, row Exy, tick, tick Exy |
| 0x1385c / 0x1388a / 0x138c1 | 0x3e66c / 0x3e69a / 0x3e6d1 | F, D, 9 (row) |
| 0x138e3 / 0x13951 / 0x139bf | 0x3e6f3 / 0x3e761 / 0x3e7cf | 1, 2, 4 (tick; vibrato read at 0x3e7e9) |
| 0x13a30 / 0x13a5e / 0x13a95 / 0x13aec | 0x3e840 / 0x3e86e / 0x3e8a5 / 0x3e8fc | 4 (row), A (tick), 3 (tick), 3 (row) |
| 0x13b03 / 0x13b7f | 0x3e913 / 0x3e98f | 5, 6 (tick; vibrato read at 0x3e9d3) |
| 0x13c1a .. 0x13cee | 0x3ea2a .. 0x3eafe | E1, E2, EA, EB, B, EC (tick), ED (tick, row), EE: + 0x2ae10 |
| (0x13cf9: E9x does nothing) | **0x3eb09** | **E9x retrigger (tick)** (section 3) |
| 0x13cfe / 0x13d0a / 0x13d46 | 0x3eb6d / 0x3eb79 / 0x3ebb5 | E8, E5, E6 |
| 0x13da0 / 0x13db5 / 0x13e21 / 0x13e92 | 0x3ec0f / 0x3ec24 / 0x3ec90 / 0x3ed01 | arpeggio: row, period, period, tick |
| 0x14284 | 0x3f0f3 | volume-per-note table (written only, at 0x3ddc8) |
| 0x14b4b | 0x3f9bb | `ULTRASND=` parser |

### 1.2 Variables

| okean | here | what |
|---|---|---|
| 0x10390 / 0x103a8 / 0x103cc | 0x3b1a0 / 0x3b1b8 / 0x3b1dc | base-octave periods, C-2 rates, 36 ProTracker periods |
| 0x103c8 / 0x103ca | 0x3b1d8 / 0x3b1da | period limits (set by the load: 0xd60 / 0x1c0) |
| 0x10414 | 0x3b224 | 0xd87b50 |
| 0x1046e / 0x1046f / 0x10470 / 0x10472 / 0x10473 | 0x3b27e / 0x3b27f / 0x3b280 / 0x3b282 / 0x3b283 | speed, tempo, patterns, song length, channels |
| 0x10475 | 0x3b285 | order table (128 + 128 zero bytes) |
| 0x10575 | 0x3b385 | pan per voice (**different**, section 4) |
| 0x10c50 | 0x3ba60 | 31 instrument records of 0x50 bytes |
| 0x12b44 | 0x3d954 | copy of the driver table |
| 0x12b71 / 0x12b72 / 0x12b73 | 0x3d981 / 0x3d982 / 0x3d983 | tick countdown, row, row word (**the parts compare the row word**) |
| 0x12b75 / 0x12b76 | 0x3d985 / 0x3d986 | order index (**read by the parts**) / its copy, set when the order advances (**read by the last part**, section 10) |
| 0x12b77 / 0x12b78 / 0x12b79 | 0x3d987 / 0x3d988 / 0x3d989 | playing, pattern, pattern x 0x140 |
| 0x12b7d / 0x12b7e / 0x12b7f / 0x12b80 / 0x12b81 | 0x3d98d / 0x3d98e / 0x3d98f / 0x3d990 / 0x3d991 | break row, next row, pattern delay, loop row, loop count |
| 0x12b82 | 0x3d992 | arpeggio clamp (1) |
| 0x12b8c | 0x3d99c | **master volume** (63 in the image; main sets 0, section 10) |
| 0x12b90 / 0x12b91 | 0x3d9a0 / 0x3d9a1 | keep volume, channel counter |
| 0x12b98 | 0x3d9a8 | 16 channel records of 0x40 bytes |
| 0x12f98 | 0x3dda8 | the vibrato half sine 0, 24 .. 255 .. 24 (not read, section 2) |
| 0x12fb8 | 0x3ddc8 | volume-per-note table |
| 0x13438 | 0x3e248 | EAX at the tick call |
| 0x142d6 | (none) | no-GUS flag: gone |
| 0x1436c | 0x3f1dc | GUS base port (0x220 in the image, 0x240 from `ULTRASND`) |
| 0x14376 / 0x14377 / 0x1437f / 0x14381 | 0x3f1e6 / 0x3f1e7 / 0x3f1ef / 0x3f1f1 | DRAM banks, unused PIT value, 20, +20 per tick |
| 0x14385 | 0x3f1f5 | timer callback 0x2a0 (`ret`) or 0x3f401 |
| 0x14389 / 0x1438a | 0x3f1f9 / 0x3f1fa | IRQ, first timer count (0xc2) |
| 0x143a1 | 0x3f211 | register select restored at the end of the IRQ |
| 0x143a6 | 0x3f216 | IRQ latches (IRQ 7 -> 0x44) |
| 0x143ba | 0x3f22a | volume table (**different**, section 4) |

A byte comparison of the two images over the three ranges gives, apart from the moved addresses (absolute operands, the driver table, relative jumps across the insertion) and the two changed instructions, only the pan table and the volume table: the records (instrument 0x3ba60, channel 0x3d9a8), the globals between them and the driver variables 0x3f1dc.. hold okean's bytes.

---------------------------------------------------------------------------------------------------------------

## 2. The two changed instructions

4xx and 6xy read their "sine" with `mov al, [bx - 0x2258]` (an address-size prefix: 16-bit addressing) at 0x3e7e9 and 0x3e9d3: bx + 0xdda8 truncated to 16 bits, so code32 0xdda8..0xddc7, not the sine at 0x3dda8 (okean read 0x2f98 for its sine at 0x12f98; the same bug at the moved address, okean 9.5). Here these are 32 bytes of the module (the end of sample 14's header and the start of sample 15's name): `00 00 00 00 00 00 00 00 00 00 00 02 26 00 1f 00 00 00 01 00 00 ...` (zeros from byte 19). The song has no vibrato, so nothing reads them.

---------------------------------------------------------------------------------------------------------------

## 3. The new effect: E9y retrigger (0x3eb09, tick Exy table entry 9)

Called on the ticks between rows (not on the row: the row Exy table still ignores E9), for the channel record EDI:

```c
// 0x3eb09
if (y != C->tickcnt) return;          // +0x3d: ticks since the row (or since the last retrigger)
C->flags |= 0x0d;                     // +0x11: volume, frequency, (re)start the sample
C->tickcnt = 0;                       // so it repeats every y ticks
I = 0x3ba60 + (u8)(C->ins - 1) * 0x50;   // movzx ebx, byte [edi + 0x21]; dec bl
C->start = I->dram + C->offset;       // +0x04 = +0x40 + +0x24
C->end = C->start + I->len;           // +0x0c = start + +0x32
if (I->flags & 1) {                   // +0x31 loop
    C->lstart = I->ls + I->dram;      // +0x08
    C->end = I->le + I->dram;
    C->ctl |= 8;                      // +0x12
}
C->vol = min(I->vol, 63);             // +0x13 = +0x3e
```

Differences from the note path (okean 9.2): the one-shot end is start + offset + length (the note path: start + length - 1, without the offset), so a retriggered one-shot runs one byte further and a 9xx offset moves its end; the voice control is not cleared, so a loop bit stays; the pan, period and vibrato position are not touched. The instrument number is `[edi + 0x21] - 1`: after an instrument-only cell the stored number is already 0-based (okean 9.5), and the retrigger then uses the instrument below; with 0 stored it reads record 255 at 0x40a10, which lies in the particles' point table (0x4000c.., filled by their set-up 0x5b359 before the music starts, notes-particles.md). In this song all 19 retriggers are on channels whose stored number is 9 or 10 (instruments 9 and 10 after notes), so no record past the 31 is read. The ramp-down and switch then run as for a new note (okean 6, 7).

In the song: E91 x 8, E92 x 3, E95 x 2 in orders 50 and 51 (50:52 to 51:05, ticks 9583..9634), 19 restarts in the capture.

---------------------------------------------------------------------------------------------------------------

## 4. Changed data

- **Pan table 0x3b385** (32 u8, written to the voices by the load, okean 4.2): `6 8 6 8 6 8 6 8` for voices 0..7 (okean `3 7 7 7 7 8 6 c`), then `1 e e 1` six times (the same). As in okean 10.4 a note sets the record's pan to 7 without the pan flag and the update after the ramp compares it with the cached 7 (+0x20), so only E8x would write a pan; the song has none, and the capture has no pan write after the load (all 96 register 0x0c writes come before interrupt 1). The 8 channels stay at 6 / 8 (left / right of the centre 7.5) throughout.
- **Volume table 0x3f22a** (64 u16, register 9 for `vol x master >> 6`, and a 65th word that is never indexed, 0xf5f0 instead of 0xfff0): exactly okean's table x 246 / 256 (all 65 words, truncated): `69b4 99c0 b0d0 b4a8 .. f50a f585` instead of `6e00 a000 b800 bc00 .. ff00 ff80`. The GF1 volume is logarithmic, so this lowers loud entries more than soft ones: entry 63 is -3.4 dB below full scale (okean -0.1), 32 is -9.4 (okean -6.3), 8 is -22.1 (okean -19.2), 0 is -56.1 (okean -54.7). The low nibbles are no longer 0.
- Everything else of the player's data is the same in the image: periods, C-2 rates, records, timer count 0xc2 (0x3f1fa), IRQ latches (0x3f216), base 0x220 (0x3f1dc), arpeggio clamp 1, master volume 63.

---------------------------------------------------------------------------------------------------------------

## 5. Start and stop

```c
// main 0x3a845 -> 0x3a6dc (once per run of the loop 0x3a81c), if [0xbbfd] (the user chose "1. gus"):
[0x3d99c] = 0;                 // master volume 0 (the first part fades it in, section 10)
0x3f145();                     // detect: AL = 1 if ULTRASND was found, else 0 (no flag is set)
0x3f15f();                     // copy the driver table [0x3f157 + 4 AL]: AL = 0 copies from code32 0
call [0x3d958];                // = 0x3f7a5 GUS init: timer 2 starts (count 0xc2); [0x3f1f5] = 0x2a0
esi = 0xdc03; 0x3ed97();       // load (cli .. sti): pan table, tracks, upload
0x3ed20();                     // start: volumes 0, row 0x3f, order 0xff, ...; [0x3f1f5] = 0x3f401
// main 0x3a84a: 0x3a713 black palette (no cli); then 0x3a84f:
[0x3d982] = 0; [0x3d983] = (u16)0; [0x3d985] = 0; [0x3d986] = 0;
// then the mode set and the first part 0x5b4bc
```

The position reset leaves the row (0) unequal to the break row (0x3f), so the first tick advances the row to 1 of order 0: **row 0:00 is never played** (it has 8 notes of instrument 12 with C00). If a timer interrupt came between the start and 0x3a84f, its tick would read row 0:00 (row 0x3f is the break row, so the order advances from 0xff to 0 with row 0) and the reset would change nothing; in the capture the first overflow comes after the reset.

Without `ULTRASND` the detection returns AL = 0 and the table copy reads its source pointer 0: it copies code32 0..0x2c (PMODE's variables) over the driver table, and main then calls the dword at code32 4. okean set its no-GUS flag instead and skipped the music. So the "1. gus" choice needs the variable (not run).

```c
// main 0x3b100: after the last part 0x6b3a4 returns
if (![0xbbfc]) { [0x3d985] = 0; [0x3d982] = 0; }   // 0x3b112 (no Esc)
if ([0xbbfd]) { 0x3ed87(); call [0x3d95c]; }       // 0x3b12d: stop (voices to control 3), shutdown 0x3f73a
if (![0xbbfc] && [0xdc02]) goto 0x3a81c;           // looping: init, load and start again
// 0x3b152: wipe the module (0x2ab04 bytes from 0xdc03), text mode, exit
```

So the start differs from okean (where the first part's set-up called the start after three timer interrupts and the first tick read 0:00), the stop is okean's. Without a GUS (`[0xbbfd]` = 0) nothing of the player runs and the parts count their own position (the last part's callback at 0x6b86b..0x6b8ae: `[0xbbac]` += 0x40 per callback; each time it passes 0xe5, the row word `[0x3d983]` + 1 and, every 64 rows, the order copy `[0x3d986]` + 1).

On a real PC the load uploads 91,848 bytes by PIO with interrupts off (in the emulator it takes no time): the first overflows come during it, one is served at its `sti` with the callback still `ret` (before the start), the others are lost, and the first player tick is the first overflow after the start. In the capture the first overflow (3.023145 s) comes after the start, so it is tick 1.

---------------------------------------------------------------------------------------------------------------

## 6. What the song uses (`robotplay.py --info`)

Module: 8 channels, 40 patterns, song length 83 (restart byte 127, ignored). Orders: `19 20 14 0 15 14 13 16 17 0 18 1 1 1 1 1 1 1 2 3 32 32 32 4 4 4 5 6 6 6 6 6 6 6 6 7 7 7 7 8 8 8 9 21 22 23 24 25 26 23 10 11`, then `29 30 31 28` seven times (orders 52..79) and `39 30 31`.

Instruments (DRAM start, length, volume; all finetune 0, C-2 rate 8363): 1 "pasko" 0 2790 32, 2 "4" 0xae6 2098 32, 3 0x1318 3056 32, 4 0x1f08 3014 32, 5 0x2ace 1002 32, 6 0x2eb8 2148 32, 7 0x371c 2038 32, 8 0x3f12 946 32, 9 "6euu" 0x42c4 8170 64, 10 0x62ae 5848 28, 11 0x7986 5254 59, 12 0x8e0c 1346 34, 13 0x934e 6272 31, 14 0xabce 1100 31 (one-shots), 16 "riff3e" 0xb01a 284 64 (loop 0xb01a..0xb134), 17 "2h" 0xb136 46482 27 (loop 0xb136..0x1665c). Instrument 15 is empty. Samples 0..0x166c7 in DRAM.

The capture's 12,807 ticks read 4,266 rows: 0:01..0:03, 64 rows of each of orders 1..66, 67:00..67:38. Orders 68..82 are never reached. Cells in the rows read: C x 4597 (volume byte), EB x 1334, EA x 1332, 2 x 868, A x 88, 1 x 80, F x 22, E91 x 8, E92 x 3, E95 x 2, 9 x 2, D x 1; 31 notes without instrument; 12 notes with period 107, which is not among the load's 36 ProTracker periods: the search ends with k = 36 and stores note ((k / 12 + 3) << 4) + k % 12 + 1 = 0x61 (C of the octave after the table's last), which the note path turns back into period 107, so they play at the right pitch.

Speed and tempo: speed 6, tempo 125 (the load's) for 0:01..0:03; D00 at 0:03; **F03 and F84 at 1:00** (speed 3, tempo 132), repeated at 3:00, 6:00, 9:00, 11:00..18:00 (F03) and 2:16, 3:00, 4:00, 5:16, 6:00, 7:32, 8:00, 9:00, 10:32 (F84). Player tick (1-based) of row r of order o:

```c
j(0, r) = 1 + 6 (r - 1)            // r = 1..3
j(o, r) = 19 + 192 (o - 1) + 3 r   // o >= 1; the intro's last row 67:38 is tick 12805, the stop after tick 12807
```

---------------------------------------------------------------------------------------------------------------

## 7. Tempo and count

Tempo 125: 2T / 5 = 50, 1e6 / 50 / 320 = 62, count 0xc2: 19.84 ms. Tempo 132: 2T / 5 = 52 (52.8 truncated), 1e6 / 52 = 19230, / 320 = 60, count **0xc4: 19.2 ms** (52.08 Hz; the nominal 2.5 s / 132 = 18.94 ms). The count is written after every tick (okean 8.1); the GF1 reloads its counter at each overflow from the register as it is then, so the count written by the tick served at overflow k sets the period from overflow k + 1 to k + 2. Tick 19 (row 1:00) writes 0xc4 at overflow 19: overflows 1..20 are 19.84 ms apart, from 20 on 19.2 ms.

---------------------------------------------------------------------------------------------------------------

## 8. Tick times

### 8.1 The rule

```c
// t_init = the GUS init (capture: 3.003305 s, in refresh 210; the first part's first refresh is 211)
overflow(m) = t_init + 0.01984 m                       // m <= 20
            = t_init + 0.3968 + 0.0192 (m - 20)        // m >= 20 (in general: each period from the count, section 7)
event(n)    = overflow(n + L(n))                       // L(n): overflows lost before interrupt n
served(n)   = event(n), or the end of the window that holds it (8.4), plus the CPU's latency
```

Player tick n = interrupt n: the first tick is overflow 1 at t_init + 19.84 ms. The parts read the position (order `[0x3d985]`, row word `[0x3d983]`; the last part the order copy `[0x3d986]`), which changes at the tick that reads the row.

### 8.2 The capture

All 12,807 timer overflows of the capture lie on this grid (t_init = 3.003305). L(n) = 0 for n <= 6460, 1 for 6461..9626, 2 from 9627 on: the music ends 38.4 ms behind the GUS clock. 179 interrupts are served more than 1.5 us after their event: 21 ramp interrupts and 150 timer interrupts by 0.003..0.201 ms (the parts' IRQ 0 handler waits for the retrace and runs the part's callback with interrupts off), and 8 timer interrupts by more:

| interrupt | overflow | served | late | cause |
|---|---|---|---|---|
| 1 | 3.023145 | 3.023501 | 0.36 ms | not traced (0.4 ms before the first part's calibration `cli`) |
| 2477 | 50.574505 | 50.585934 | 11.43 ms | emulator: the first part's IRQ 0 came 6 lines after the retrace instead of in it (8.3) |
| 3467 | 69.582505 | 69.591603 | 9.10 ms | 5e143's calibration, served 3 us after the window end |
| 5007 | 99.150505 | 99.166403 | 15.90 ms | 63069's calibration, 3 us after the end |
| 6460 | 127.048105 | 127.067305 | 19.20 ms | 61640's calibration; the emulator served it at the next overflow, 1.67 ms after the window end, **which was lost** |
| 8085 | 158.267305 | 158.282186 | 14.88 ms | 675a5's calibration, 1.11 ms after the end (at the next refresh start) |
| 9626 | 187.854505 | 187.873705 | 19.20 ms | 6a942's calibration; served at the next overflow, 1.97 ms after the end, **which was lost** |
| 10372 | 202.196905 | 202.203199 | 6.29 ms | 6b3a4's calibration, 2.57 ms after the end (at the next refresh start) |

`run_robot.py` delivers an interrupt at the end of the time quantum in which it is raised, and a quantum ends at the next emulator event; polling the VGA status port fast-forwards to the next change of the retrace bits. After a calibration's `sti` the held interrupt therefore waits for the next event (3 us later after the mode B windows, the next refresh start, or the next GUS overflow), and when that is the next overflow, the overflow comes first and finds the status still set: lost. On a PC the held interrupt is served right after the `sti` and no overflow is lost in this run.

### 8.3 Interrupt 2477 (`models/music/runs/irq0.log`)

The first part's main loop waits for the retrace start (0x5b52a) and then for its end (0x5b52f) by polling 0x3da. Its retrace timer's IRQ 0 handler (0x3fe38, okean's) adds +1 to the PIT count when it finds no retrace and -7 when it does, so the PIT moves later by 1 count (0.84 us) per refresh until it fires inside the retrace (lines 442..444 in mode A). Refreshes 3034..3037: PIT out at lines 441.90, 441.92, 441.95, 441.98. Refresh 3038: the PIT should fire at about line 442.01, inside the retrace, while the main loop polls; the emulator fast-forwarded to the retrace start and end and delivered IRQ 0 at line 448.23, after the retrace. The handler, with interrupts off, then waited for the next retrace start (refresh 3039, line 442), and the GUS overflow at 50.574505 waited with it. On a PC IRQ 0 comes inside the retrace, the handler does not wait, and tick 2477 is on time.

### 8.4 The part starts: held ticks

Each part's set-up installs its copy of the retrace timer (+0x0c, the first part's 0x3fd6c: `cli`, IRQ 0 handler +0xd8, PIT mode 0 count 0x4100, `sti`) and calls its calibration (+0x87, 0x3fde7; okean's 0x14c67): `cli`; wait while in retrace; wait for a retrace start R1; PIT count 0; wait for the end of that retrace and the next start R2; read the PIT; count = -read - 0xc0; wait for the end of R2's retrace (2 lines); load the count; `sti`. A GUS overflow in the window [`cli`, R2 + 2 lines] is served at its end; a second one in the window would be lost. Retrace start: mode A line 442 of 524 (808-dot lines of 32.095 us), mode B line 490 of 527 (800 dots, 31.778 us); 2 lines long. Traced with `models/music/run_irq0.py --trace <copy + 0xc>,<copy + 0x87>,<copy + 0xd4>` from each part's snapshot (times within one emulator quantum):

| part (timer copy) | first refresh in the part | `cli` (refresh, line) | window end (R2 + 2 lines) | overflow held | late on a PC |
|---|---|---|---|---|---|
| 5b4bc (0x3fd60) | 211 | 3.023901 (211, 415) | 3.041641 (212, 444) | none (overflows 1 and 2 at 3.023145, 3.042985) | 0 |
| 5e143 (0x5bc60) | 4168 | 69.568505 (4168, 292) | 69.591600 (4169, 492) | 3467 at 69.582505 | 9.10 ms |
| 63069 (0x61b00) | 5933 | 99.133107 (5933, 498) | 99.166400 (5935, 492) | 5007 at 99.150505 | 15.90 ms |
| 61640 (0x5ed70) | 7594 | 127.036369 (7600, 56) | 127.065637 (7601, 444) | 6460 at 127.048105 | 17.53 ms |
| 675a5 (0x63350) | 9456 | 158.252492 (9456, 120) | 158.281074 (9457, 492) | 8086 at 158.267305 | 13.77 ms |
| 6a942 (0x68100) | 11217 | 187.840035 (11222, 504) | 187.871735 (11224, 444) | 9627 at 187.854505 | 17.23 ms |
| 6b3a4 (0x6ad20) | 12074 | 202.178705 (12075, 285) | 202.200632 (12076, 444) | 10374 at 202.196905 | 3.73 ms |

(First refresh: the first `full.ticks` record with the part. Overflow numbers on the rule's grid; they equal the tick numbers when nothing is lost.) R1 is the first retrace start after the `cli` (63069 and 6a942 enter after their refresh's retrace, so R1 is in the next refresh). 61640 and 6a942 do their own set-up work for 6 and 5 refreshes before they install the timer. The window is one to two refreshes plus 2 lines long (16.9..33.7 ms in mode A); with ticks every 19.2 ms it holds zero, one or two overflows depending on the phase, so a PC can lose one at a part start; with this run's phases it holds one at every start but the first and loses none. The music then stays on the GUS clock (L = 0 throughout).

`robotplay.py --hw` (HOLDS_HW = the windows above) gives 0 lost overflows, the same 135,349 log lines but for the irq times and 6 volume writes in the fade out: without the 2 lost overflows the player is 2 ticks ahead of the capture's from 187.9 s on, the last part's callback sees order 63 one refresh earlier, and the fade out starts 2 refreshes (33.6 ms) earlier (232.2374 instead of 232.2711 s).

---------------------------------------------------------------------------------------------------------------

## 9. The tick, the interrupt, the voices

As okean 6, 7, 9 and 10.1..10.4, with the effect of section 3, the pan of section 4 and this volume law: a channel's level is `table[vol x master >> 6]` with the table of section 4, written only when the channel's volume flag is set by the row or an effect, so a master change reaches a channel at its next volume write.

---------------------------------------------------------------------------------------------------------------

## 10. Master volume `[0x3d99c]`

Writers: main 0x3a6e9 (0), the first part's callback 0x5ba6f (+1), the second part's entry 0x5e143 and the last part's entry 0x6b3a4 (63), the last part's callback 0x6b7aa (level >> 3); read by the voice update 0x3f567 (`imul ebx, [0x3d99c]`), the first part's callback 0x5ba62 and the last part's main loop 0x6b64d.

```c
// the first part's callback 0x5ba32 (per refresh, mode A), at 0x5ba4f:
[0x3feb4] = ([0x3feb4] + 1) & 7;                  // 0 in the image
if ([0x3feb4] == 0 && [0x3d99c] != 63) [0x3d99c]++;
// -> 0 to 63 over 504 callbacks; capture: 63 steps from 3.1761 s to 11.5178 s (the callbacks at the retrace starts)

// the last part's callback 0x6b67e (per refresh, mode A):
if ((s8)[0x3d986] >= 0x3f) {                      // order copy 63 on
    if (++[0x6cc3a] == 2) {
        [0x6cc3a] = 0;
        if ((s32)[0x6cc36] > 0) { [0x6cc36]--; [0x3d99c] = [0x6cc36] >> 3; }
    }
}
if ((s8)[0x3d986] < 0x3d && [0x6cc36] < 0x200) [0x6cc36] += 2;   // level 0 in the image: 0x200 after 256 callbacks
// main loop 0x6b64d: leaves when [0x3d99c] == 0 (or on Esc); main then stops the music (section 5)
// -> 63 to 0 over 2 x 512 callbacks from level 0x200; capture: 63 steps from 232.2711 s to 248.9545 s
```

The second and the last part set 63 at their entry, which changes nothing in this run (the fade in has ended at 11.5 s; the fade out starts at 232 s). The model runs the callbacks at the capture's retrace starts (`full.ticks`: one in each refresh whose IRQ 0 count rises, at the refresh start + 442 or 490 lines), each seeing the position after the last tick served at or before it, and reproduces every volume write of `full.gus`. The music stops after the callback that reaches 0: in the capture the last timer interrupt, 12807, comes at 248.9489 s (overflow 12809), the callback of refresh 14856 (the last `full.ticks` record) sets 0 at 248.9545 s, and main then writes the stop.

---------------------------------------------------------------------------------------------------------------

## 11. Static data for the remake (read from religion.bin = file offset 0xec0 + code32; do not copy)

| what | code32 | format |
|---|---|---|
| module | 0xdc03..0x38707 (0x2ab04 bytes as main wipes them) | ProTracker MOD, `8CHN` |
| base-octave periods | 0x3b1a0 | 12 u16 |
| C-2 rates | 0x3b1b8 | 16 u16 |
| ProTracker periods (period -> note) | 0x3b1dc | 36 u16 |
| Amiga clock x 4 | 0x3b224 | u32 0xd87b50 |
| pan per voice | 0x3b385 | 32 u8 |
| instrument records (the retrigger may read record 255) | 0x3ba60 | 0x50 bytes each |
| channel records (start values) | 0x3d9a8 | 16 x 0x40 bytes |
| position in the image (countdown, row, order) | 0x3d981 / 0x3d982 / 0x3d985 | u8 (1, 0, 0) |
| arpeggio clamp flag | 0x3d992 | u8 (1) |
| master volume | 0x3d99c | u32 (63; main sets 0) |
| vibrato bytes as read (unused by the song) | 0xdda8 | 32 u8 |
| initial timer count | 0x3f1fa | u8 (0xc2) |
| IRQ latches | 0x3f216 | 16 u8 |
| volume table | 0x3f22a | 64 u16 |
| fade counters | 0x3feb4 (first part), 0x6cc36 / 0x6cc3a (last part) | u32 (0) |
| constants in code | 0x20ab0 (0x3e395 / 0x3eb91 / 0x3ec7c / 0x3ece8), 1000000 (0x3f426), 16 voices (0x3f84b), the others of okean 14 at + 0x2ae10 / 0x2ae6f / 0x2ae70 | |

The remake (`robot/remake/src/modplay.cpp`, `gf1.cpp`, `music.cpp`) needs: the load for the tracks, records and DRAM image; the tick with E9x; main's start and position reset; the voice loop and ramp path on the GF1 model; the tick times of section 8 (with each part's window); the master volume of section 10.

---------------------------------------------------------------------------------------------------------------

## 12. Open points

- What held interrupt 1 for 0.36 ms (section 8.2); it changes nothing audible.
- The parts' `cli` times in the remake: they come from each part's set-up (traced here in the capture); a part whose set-up takes another number of refreshes moves its window.
- On a PC the first tick depends on how long the load's PIO upload keeps interrupts off (section 5): the first overflow after the start, 0..19.84 ms after it.
- okean's open points on the GF1 (the read of register select 0x09, the ramp IRQ for a ramp that starts below its target, the timer semantics, the pan law) apply unchanged.
