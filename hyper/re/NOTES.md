# HYPER.exe: overview

*Hyperventilation* by Byterapers Inc (Remedy '98, 2nd in the PC demo competition). Code Mr.Sex and Gurdan, graphics Mistral, Mike and Jate, music Yolk and Legend of CNCD; MIDAS Sound System 0.7 beta 1 (1997) by Housemarque. This file is the map: how the program is stored, how it runs and where its parts are. The `notes-*.md` files have the routines. Some of the addresses below are provisional (marked "?"); the scope notes correct them.

Addresses are linear addresses of the running program (`unpacked/hyper_img.bin` from 0x400000, as PMODE/W and `run_hyper.py` load it): address A is at offset A - 0x400000 of the file.

## The program

`HYPER.exe` (276,269 bytes) is a PMODE/W v1.33 executable (Charles Scheffold and Thomas Pytel): the extender's MZ stub and kernel, then at file offset 0x2d00 a `PMW1` program (header version 1.30) of a Watcom C/C++ program (run-time of 1995; the demo is C++: the engine's classes are called `beVESA`, `beRASTER`, `beSCENE`, `beCAMERA`, `beMESH`, `beLIGHT`, `beSPLINE`, `beSPLINEMESH`, `beQUAT`, `beBITMAP`, `beISO`, `bePARTICLE_SYSTEM`, `beTXTBLOCK`). The program's objects are compressed with PMODE/W's LZ compression in 12 streams. `unpack.py` decompresses them (a Python port of the extender's decompressor at kernel offset 0x254b, checked by running the extender's own code in unicorn) and applies the fixups:

| object | loaded at | size | contents |
|---|---|---|---|
| 1 | 0x400000 | 0x4e2d8 | code (the demo, the engine, MIDAS, zlib 1.0.4, Watcom's run-time) |
| 2 | 0x450000 | 0x15dec0 | initialised data to 0x45db4c (strings, the script, the sprite table, vtables, MIDAS's device structures), then the BSS and the stack (top 0x5adec0) |

15,396 32-bit offset fixups, no selector fixups. Entry 0x40ebf8 (Watcom start-up). The image is 1,760,960 bytes, sha256 `601373300716ad9702bc4763a841974752a33811dcb1355e35c316712896ab0b`.

No instruction needs more than a 486 with an FPU: there is no MMX, CPUID or RDTSC in the code. "mmx" in the music's file name is only a name.

## Hyper.dat

An archive the program calls "(B)ZIP" (0x409cb0 opens it; `files.py` lists and extracts it): the magic `(B)ZIP\0\0`, u16 version 0x0102, u16 0, u32 count (104), then 48-byte entries `char name[32]; uint32 offset; uint32 size; uint32 stored; uint32 0` (offsets from the start of the file; every file is stored, `stored == size`), the data from 0x1390. Names keep their letter case (`ABBA.PNG`, `abba45.PNG`, `Glow.PNG`), and the program looks them up without regard to case. The program first tries a file on disk (as named, then under `data/`), then the archive.

| kind | files |
|---|---|
| photographs, 320 x 200 true colour PNG | `ABBA`, `Abba41-2`, `abba45`, `LASIT`, `LAVALLA1..4`, `FOLIO`, `PHOTO`, `keltanai`, `metanain`, `raita`, `skenenp2`, `tokavek`, `purple` |
| text and title pictures, palette PNG | the song-lyric cards `SOS`, `SOS2`, `gone`, `gone2`, `itused`, `iwish`, `thelove`, `whathap`, `when`, `youjust`, `beauty`, `love`; the credits `code`, `gfx`, `musa`, `and`, `mrsex`, `gurdan`, `mistral`, `mike`, `jate`, `yolque`, `lebeau`; `bytelogo`, `hyperven` |
| noise frames | `Roskaa1..7` |
| textures and maps (64 to 256 pixels) | `0FLOOR`, `0IKKUNA`, `0REUNA`, `6`, `Ball`, `Ballmid`, `blob`, `Bump`, `Doom`, `ENVGREEN`, `ENVI2`, `ENVPLANE`, `FIL`, `FORCEMAO`, `forcemap`, `Glow`, `HISSI`, `holemap0`, `holemap1`, `isomap`, `KUVIO`, `laatta`, `LATTIA`, `MARMORI2`, `MEFIS`, `metaenv0`, `metamap0`, `MORBUMP`, `MORENV`, `MORMAP`, `MOYKYENV`, `MOYKYMAP`, `mulju00a`, `mulju00b`, `Orionmos`, `Particle`, `PLATE`, `PYLVAS`, `RAKO`, `RUOHO`, `SEINA`, `SEINA2`; `lens.png` is a BMP |
| 3D Studio scenes (`.3DS`) | `0ROOM3`, `BALL2`, `DMOYKK2`, `HALLU`, `META1`, `MORPH`, `MORPH2`, `PIIKIT2`, `SPACE2`, `TVFIN`; `PALLO.PNG` is a 3DS file too |
| other | `data.lst` (a list of names), `3DS.BAK` |

The lyric cards are pictures of song lyrics: never transcribe their text anywhere.

## Main (0x400034)

1. Arguments: `-c` (MIDAS's manual sound set-up) and `-pos N` ([0x45db94]: start the script at position N, for testing).
2. Opens `hyper.dat` (0x409cb0); `srand(time(0))` (0x4000e8).
3. The engine object [0x45db60] (0x68 bytes, constructor 0x40c18c, `beVESA`, vtable 0x4531f4 of 37 entries: +0x4 set the video mode, +0x2c end the frame, +0x34 begin the frame, +0x58 set flag bits, +0x6c, +0x84 flip, called in the retrace) and the flare system [0x45db64] (0x40 bytes, constructor 0x40db00; `glow.png`, `lens.png`, `particle.png`).
4. Prints one of three loading messages (`rand() % 3`, table 0x454d1c) and runs the 17 initialisers, each followed by the progress routine 0x40e4b8:

| initialiser | loads |
|---|---|
| 0x40659c | `metamap0.png`, `metaenv0.png`, `bump.png` |
| 0x405030 | the writer: the 43 sprite pictures (photos, lyric cards, credits, noise frames); "layermask must be indexed map of 256-colors" |
| 0x40409c | `morph.3ds` |
| 0x401ea0 | `0room3.3ds` |
| 0x403dd0 | `space2.3ds` |
| 0x40213c | `piikit2.3ds` |
| 0x401390 | `hallu.3ds` |
| 0x402e00 | `holemap0.png`, `holemap1.png` |
| 0x404af4 | `mulju00a.png`, `mulju00b.png` |
| 0x406270 | `forcemap.png` |
| 0x408020 | `morph.3ds`, `fil.png` |
| 0x408540 | `morph2.3ds`, `blob.png` |
| 0x40727c | `meta1.3ds`, `isomap.png`, `envi2.png`, `metanain.png` |
| 0x4079d0 | `dmoykk2.3ds`, `keltanai.png` |
| 0x404350 | `tvfin.3ds` |
| 0x407c90 | `ball2.3ds`, `raita.png` |
| 0x408b60 | `mefis.png`, `forcemao.png` |

   The 3DS files name their own textures (materials).
5. The video mode menu (0x40031d): 1 = 320 x 240 32-bit, 2 = 24-bit, 3 = 16-bit, 4 = 15-bit, S = a "top secret" mode that only prints a joke message, 0 or Esc = quit (in the demo itself only Esc quits). VBE 2.0 with a linear frame buffer is required. Waits for a key (the keyboard handler 0x40e7d0 on IRQ 1 keeps a table of pressed keys by scan code at 0x498818: [0x498819] Esc, [0x49881a] '1', [0x49881b] '2', [0x49881c] '3', [0x49881d] '4', [0x498823] '0', [0x498837] 'S').
6. `delay(500)`, sets the mode (vtable +0x4), `delay(2000)`.
7. MIDAS: set-up, `MIDASinit`, the display-synchronised timer (below), loads `hypermmx.xm` from disk (a Finnish and an English error message if it is missing), plays it.
8. The main loop (below) until the script ends or Esc / '0'; then 0x4012d4 (shut down).

## Video

The engine draws in 32-bit colour into 320 x 240 buffers (0x4b000 bytes each). The demo's picture is 320 x 200 in the middle of the screen (from offset 0x6400: 20 black lines above and below); the projection uses 1.3333, 0.75, 320 and 240. The engine converts the frame to the mode's pixel format when it copies it to the screen and flips pages with VBE function 4F07 in the retrace (vtable +0x84 from the timer callback). The remake shows the 320 x 200 picture at 4:3.

## Clock

MIDAS 0.7's timer runs synchronised to the display: 0x40a7fc calls `MIDASsetTimerCallbacks(rate, 1, preVR 0x400e80, immVR 0, inVR 0x400e94)`, with rate = `MIDASgetDisplayRefreshRate()` in [0x45dbcc] (mHz; 59,500 if MIDAS measures 0). inVR (in the retrace, after the player ticks that fell due) adds 1 to [0x45db9c] (refreshes since the current part's routine was set), [0x45dba0] (refreshes since the start) and [0x45dba4], calls the engine's vtable +0x84 (empty: the page flip is VBE 4F07 at the end of each frame) and the per-refresh routine [0x45dbb4] if one is set. preVR (just before it) calls [0x45db88], which is 0. notes-core.md has the details. The music player runs in the same timer interrupt at the module's tempo.

**The demo's clock is the screen refresh.** The 320 x 240 VESA modes are line-doubled 640 x 480 modes, which refresh at 59.94 Hz (25.175 MHz / (800 x 525)); the headless run emulates that rate. The program converts refreshes to seconds with 1/70 ([0x498944] = refreshes x 0.0142857143), so its authors expected 70 Hz: on a 60 Hz screen the parts that use [0x498944] run at 60/70 of their intended speed, and the music, which runs on its own tempo, does not change. The remake takes the 59.94 Hz of the capture (README, "Known differences").

## The main loop (0x4004e4 .. 0x400660)

Per iteration:
1. `MIDASgetPlayStatus` (0x40afac) → [0x45db50..0x45db5c] → [0x45db78] order position, [0x45db7c] pattern, [0x45db80] row, [0x45db84] sync value. When the row changed, [0x45dbb0] = refreshes since the last row change.
2. If a sync value arrived ([0x45dbc4] set by the music callback 0x400d2c, value in [0x45dbc8], refresh in [0x45dbc0]), 0x4007af handles it: calls [0x45dbbc] with it if set, then by `sync >> 4` (table 0x400010) the writer's noise, glitch blur and sprite shakes (0x4056d0) or the frame blur (0x401210), whose length takes off the refreshes since the sync came (notes-core.md, notes-writer.md).
3. Waits until [0x45dba0] changes; [0x498948] = refreshes since the last iteration, [0x498944] = that / 70 (seconds as the authors thought).
4. Calls the frame routine [0x45dbb8] (if none: only the engine's end of frame, vtable +0x2c).
5. Runs every script entry whose `order * 64 + row` is at or before the current position (index [0x45db98]).

Parts set their routines with 0x40128c (per-refresh routine [0x45dbb4]), 0x40129c (frame routine [0x45dbb8]); both reset [0x45db9c] to 0. 0x4012bc clears both and [0x45dbbc].

## The script (0x453aa0)

168 entries of 28 bytes `int order, row, type; void *routine; int arg1, arg2, arg3`, ended by order 1000. Type 0 calls `routine()`, 1 `routine(arg1)`, 2 `routine(arg1, arg2)`, 3 `routine(arg1, arg2, arg3)` (jump table 0x400024). Most type-3 entries call the writer 0x4052c4 (sprite commands: 1 add sprite arg2, 2 remove, 3 to the front, 4 fade in over arg3 refreshes, 5 fade out, 6 / 7 flash colour arg2 for arg3 refreshes, 8 stop the flash, 9 .. 13 parameters; jump table 0x405290; 43 sprites in the 36-byte table at 0x454dfc). The other entries start the parts:

| entry | order:row | routine |
|---|---|---|
| 0 | 0:00 | 0x403dec (space2) |
| 40, 41 | 9:00 | 0x404020, 0x40629c |
| 45 .. 47 | 13:00 | 0x4062f4, 0x4011d0, 0x401ebc (room3) |
| 52 .. 55 | 16:60 | 0x401248, 0x4020c0, 0x407a28 (dmoykk2) |
| 56 .. 63, 80 .. 86 | 17:16 .. 20:48, 29:48 .. 32:48 | 0x401210(64) every 32 rows (0x401210(128) at 32:48) |
| 64 | 20:63 | 0x407c60 |
| 65 .. 68 | 21:00 | 0x401254, 0x4011e4, 0x401260(64), 0x4013ac (hallu) |
| 69 | 24:00 | 0x402178 (piikit2) |
| 70 | 25:00 | 0x401634 |
| 71 .. 73 | 27:00 | 0x4022ac, 0x402424 (twice) |
| 74 .. 77 | 29:00 | 0x401878, 0x4024fc, 0x401248, 0x407318 (meta1) |
| 88, 89 | 33:00 | 0x407640, 0x402e50 (holemap) |
| 102, 103, 105 | 34:56 | 0x402f7c, 0x408060 (fil), 0x4011d0 |
| 110, 111 | 35:58 | 0x4081d4, 0x404b44 (mulju) |
| 114, 115 | 37:02 | 0x404bac, 0x408c9c (mefis) |
| 118 | 37:58 | 0x408580 (morph2, blob) |
| 121, 122 | 39:00 | 0x4086fc, 0x407ce8 (ball2) |
| 123 | 40:00 | 0x408d0c |
| 125, 126 | 40:50 | 0x408d20, 0x407d9c |
| 129 .. 131 | 43:00 | 0x407fc0, 0x401254, 0x40436c (tvfin) |
| 155 .. 157 | 47:00 | 0x404628, 0x406620 (metamap, bump), 0x401248 |
| 166, 167 | 50:60 | 0x406a78, 0x4012bc (end) |

`PARTS.md` has the timeline from the capture.

## Random numbers

Watcom's `rand()` (0x40b182): `seed = seed * 0x41c64e6d + 0x3039; return (seed >> 16) & 0x7fff`, seed at 0x4557f4, seeded with `srand(time(0))` at start-up. About 55 calls in the parts: **the original differs from run to run**. The capture fixes the clock (13 June 1998, 12:00:00); the remake replays the generator from that seed.

## Code map (provisional)

| range | what |
|---|---|
| 0x400000 .. 0x400034 | jump tables of main |
| 0x400034 .. 0x400f00 | main, the menu, the sync handling, the timer callbacks (0x400e80, 0x400e94), the music callback 0x400d2c |
| 0x400f00 .. 0x409000 | the parts (by their initialisers above), the writer 0x405030 .. 0x406270 |
| 0x409000 .. 0x40a400 | iostreams, the archive (0x409cb0) |
| 0x40a400 .. 0x40b200 | MIDAS's DLL interface (`midasdll.c`), `rand` 0x40b182 |
| 0x40b200 .. 0x40ebf8 | the engine's video class (constructor 0x40c18c), the flare system 0x40db00 .. 0x40e740, progress 0x40e4b8, keyboard 0x40e7d0, `delay` 0x40eb3a |
| 0x40ebf8 | Watcom start-up |
| 0x40ef23 .. 0x41d000? | the engine: the 3DS loader 0x40ef23, the scene 0x4131d4 .. 0x41502c, PNG / BMP loading 0x416114 .. 0x417d4c, `malloc` / `free` 0x418bf3 / 0x418bf8, the metaballs (`beISO`) 0x419470 .. 0x419914 |
| 0x41d000? .. 0x42b000? | MIDAS (player `gmplayer.c`, `gmpGetInformation` 0x41f2f0, XM loader, timer `dostimer.c`, mixer) |
| 0x42b000? .. 0x42d000? | zlib 1.0.4 (inflate) |
| 0x42f955 .. 0x432000? | MIDAS's "Gravis Ultrasound Sound Device v4.10" (structure 0x45bce8, first function pointer at 0x45bd18; detection reads `ULTRASND` at 0x43156e) and the other sound devices |
| 0x432000? .. 0x44e2d8 | Watcom's C and C++ run-time |

## The headless run

`run_hyper.py` runs the program in unicorn without DOS or the extender (Contrast's runner with Clone's VESA): flat selectors, a fake VGA (retrace at 59.94 Hz: 525 lines, 480 visible, retrace at lines 490 .. 491), VBE 2.0 with a linear frame buffer at 0xe0000000 and the modes 0x140 .. 0x143 (320 x 240 at 32, 24, 16, 15 bits), timer chip, interrupt controller, keyboard (the menu gets '1': 32-bit), a GUS at 0x220 (`ULTRASND=220,1,1,11,11`; MIDAS pokes the samples into GUS memory through port 0x327, no DMA). `delay()` (0x40eb3a) lets the asked time pass in emulated time. DOS's clock is the emulated time from 12:00:00 on 13 June 1998. The CPU runs at 300 million instructions per second.
