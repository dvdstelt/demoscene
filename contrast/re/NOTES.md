# CONTRAST.EXE: overview

*Contrast* by Oxygene (Saturne Party 1996, PC demo; this is the final version of May 1996). Code Oxbab, 3D graphics Spiral and Mon, soundtrack Clawz of Impact, MIDAS Sound System 0.50a by Sahara Surfers. This file is the map: how the program is stored, how it runs and where its parts are. The `notes-*.md` files have the routines.

Addresses are linear addresses of the running program (`unpacked/contrast_img.bin` from 0x10000, as DOS/4GW and `run_contrast.py` load it): address A is at offset A - 0x10000 of the file.

## The program

`CONTRAST.EXE` (405,181 bytes) is a DOS/4GW Professional (Tenberry, 1995) bound executable. The extender's MZ stub and kernel come first; at file offset 0x2beb4 a second MZ stub starts, whose `e_lfanew` (0x2998) points at the LE header of the Watcom C/C++ program (run-time of 1994) at 0x2e84c. The LE's data-page offset counts from that second stub (pages at 0x3a0b4, to the end of the file). Nothing is compressed. `unpack.py` loads it as DOS/4GW does:

| object | loaded at | size | contents |
|---|---|---|---|
| 1 | 0x10000 | 0x1d2e9 | code (the demo, MIDAS, Watcom's run-time) |
| 2 | 0x30000 | 0x3aac0 | initialised data to 0x3ae09 (strings, tables, MIDAS's device structures), then the BSS and the stack (top 0x6aac0) |

5,678 32-bit offset fixups and 9 selector fixups. The selector fixups (`mov ax, 2` in the unused retrace timer 0x1026a and in the keyboard handler 0x10422) hold the LE object number in the image; DOS/4GW would put the data selector there. The image is 371,392 bytes, sha256 `6672184888bd4e75b712e430cc9259345451c4cfb406c41db3ca166ce22b19a0`.

## CONTRAST.BIN

59 files in one archive (`files.py` lists and extracts them): a table of 24-byte entries `char name[16]; uint32 offset; uint32 size` (offsets from the start of the file; the table is 0xc00 bytes, 128 entries, the rest empty), then the files. 0x104c4 opens a file by name: it lowercases the name, rewinds `CONTRAST.BIN` (kept open in [0x44e1c]), reads the 24-byte entries until the name matches (more than 127 → fatal error with the name), seeks to the file and returns the open file with its size in [0x44e24]; the caller reads it with Watcom's `fread`.

| kind | files |
|---|---|
| GIF87a pictures (8-bit, 256 colours, own palette) | 320 × 200: `boite21`, `bump9`, `final`, `fond3`, `fond7`, `rip3`; 320 × 86 `oxygene`; 320 × 32 `contr`, `oxyge`, `tank`; 160 × 32 `oxbab`, `spiral`, `mon`, `clawz` (the credit names); 128 × 200 `greets`; 256 × 256 textures and maps: `bump2`, `bumpecla`, `centre`, `centref`, `decor`, `fond`, `meduse`, `ref01`, `ref02`, `ref03`, `ref05`, `reflec`, `sc14b`, `scene2`, `scene3`, `textdeb5`, `torti` |
| `.bin` palettes (768 bytes, 8 bits per component; 0x10ee0 writes them as v >> 2) | `textdeb.bin`, `textdeb2..4`, `textdeb6`, `textdeb7`, `bump3..5` |
| `.cpl` / `cpalcred.bin` (16,384 bytes: 64 × 256 tables) | `scene2.cpl`, `ref01.cpl`, `centre.cpl`, `meduse.cpl`, `cpalcred.bin` |
| `.3dm` objects and animations (magic `3DM!`) | `scenebis`, `cirk4`, `line3`, `poto4`, `meduse2`, `debut`, `debut2`, `fleur`, `fleur2`, `fleur3`, `final` |
| other | `bobz.bin` (16,384 bytes), `contrast.txt` (the end text, printed after the demo) |

## Main (0x10564)

1. MIDAS: `midasSetDefaults` (0x1a0b8), then **`midasConfig` (0x1b2ac): the sound card menus run on every start** (card, port, IRQ, DMA, rate, mode, as the card needs; the headless run answers them with Enter: GUS, port 220), `midasInit` (0x19e18); prints "Using %s" and the device line.
2. `xmLoadModule("contrast.xm", 1, 0, &[0x44e30])` (0x1badc), from disk.
3. 0x107ac: the tables (4096 entries each, 2π / 4096 steps): cos at 0x3ae0c and sin at 0x40e0c (int32, × 32768, truncated toward zero), and trunc(sqrt(i)) at 0x3ee0c (int16) (notes-core.md section 6).
4. Mode 13h (0x101d9); `tmrGetScrSync(&[0x44e44])` (0x1d0f6); screen size [0x44e4c] = 64,000; opens `contrast.bin` ([0x44e1c]); allocates the 4 MB arena (0x400000 bytes, [0x44e18]); installs the keyboard handler 0x10422 (IRQ 1, the last scan code in [0x44e51]).
5. `tmrSyncScr([0x44e44], 0x10790, 0, 0)` (0x1d363): MIDAS's timer interrupt now comes just before each vertical retrace and calls 0x10790, which adds 1 to [0x44e20] and [0x44e2c].
6. `midasPlayModule([0x44e30], 0)` (0x1a1c8).
7. The nine parts, in this order, each called with the arena reset (the allocation cursor [0x44e40] = [0x44e18]):

| part | routine | uses |
|---|---|---|
| 1 | 0x11720 | `oxygene.gif`, `textdeb5.gif`, the `textdeb*.bin` palettes |
| 2 | 0x127f0 | `bump2.gif`, `bumpecla.gif`, `bump3..5.bin`, `cpalcred.bin`, the credit names `oxbab`, `spiral`, `mon`, `clawz` |
| 3 | 0x15bd0 | 3D: `scenebis.3dm`, `scene2.gif`, `scene2.cpl` |
| 4 | 0x184a0 | `final.gif`, `fond3.gif`, `fond7.gif`, `greets.gif` |
| 5 | 0x16130 | 3D: `cirk4.3dm`, `ref01.gif`, `ref01.cpl` |
| 6 | 0x18ba0 | `bobz.bin`, `boite21.gif`, `rip3.gif`, `debut.3dm`, `debut2.3dm`, `fleur*.3dm`, `final.3dm` |
| 7 | 0x16644 | 3D: `line3.3dm`, `bump9.gif` |
| 8 | 0x16a7c | 3D: `poto4.3dm`, `centre.gif`, `centre.cpl` |
| 9 | 0x16cf0 | 3D: `meduse2.3dm`, `meduse.gif`, `meduse.cpl`, `oxyge.gif`, `tank.gif`, `contr.gif` |

8. `midasStopModule`, `xmFreeModule`, `midasClose`, keyboard restored, text mode; prints `contrast.txt` from the archive.

## Clock

MIDAS's timer (IRQ 0, handler 0x1ce42) runs in its screen-synchronised mode, as in Vivid Experiment (`vividexp/re/notes-music.md` section 6): it programs the PIT so that an interrupt comes just before each vertical retrace, waits for the retrace inside the interrupt and calls the demo's routine; the music player runs in the same interrupt at the module's tempo. **The demo's clock is the screen refresh, 70.086 Hz**: [0x44e20] (and [0x44e2c]) count refreshes; parts reset [0x44e20] and wait for it with 0x102cb (wait until it changes).

The music: `CONTRAST.XM` (FastTracker 2.00, 12 channels, 93 patterns, 38 instruments, 119 orders, speed 4, BPM 130 at the start). The player's state is in the handle [0x698dc]; 0x1de08 (`gmpGetInformation`, called by every part) fills the info block [handle + 0x48]: +0 position, +4 pattern, +8 row (of the row read last), +0xc [0x698e4], +0x10 [handle + 0x24], +0x14 [handle + 0x50].

## Shared helpers

| address | what |
|---|---|
| 0x10490 | allocate EAX bytes from the arena ((n + 4) & ~3: always 1 to 4 bytes of slack), not cleared; fatal "memoire" if it runs past 4 MB |
| 0x104c4 | open a file of `CONTRAST.BIN` by name (above) |
| 0x1045c | fatal error: text mode, print the message, exit |
| 0x10254 | clear the back buffer [0x44e38] (64,000 bytes) |
| 0x101ef / 0x10450 | copy the back buffer to VGA memory |
| 0x10208 | copy the back buffer to VGA memory and clear it |
| 0x102cb | wait until the refresh counter [0x44e20] changes |
| 0x10ee0 | set the whole DAC from a 768-byte palette (8-bit components, written >> 2); NULL → black |
| 0x10f30 | set one DAC entry (EAX = 0xRRGGBB 8 bits per component, DL = index) |
| 0x10f64 | set up a palette fade between two palettes (16.8 fixed point in 0x45a54 / 0x44e54) |
| 0x11070, 0x110fc | the GIF loader's 16-bit read and LZW code reader |
| 0x11340 | load a GIF from the archive |
| 0x1de08 | the music position (above) |

## Code map

| range | what |
|---|---|
| 0x10010 .. 0x10564 | helpers: part 4's pixel tables (0x10010, 0x10064), a screen distortion used by parts 3 and 5 (0x100b5), video mode, buffers, an unused retrace timer (0x102db / 0x1026a), keyboard (0x103d8, 0x10422), the archive and the arena |
| 0x10564 .. 0x10790 | main; 0x10790 the refresh routine |
| 0x107ac .. 0x11720 | the cos, sin and sqrt tables, 0x10e40 (3D parts), the palette (0x10ee0 .. 0x10f64), the GIF loader (0x11070 .. 0x11720) |
| 0x11720 .. 0x127f0 | part 1 (with 0x11fb7, 0x12141, 0x122cd, 0x12459, 0x1261e) |
| 0x127f0 .. 0x13210 | part 2 (with 0x12f58, 0x13047) |
| 0x13210 .. 0x15bd0 | the 3D engine (0x1421c and 0x145f4 for part 7 only) |
| 0x15bd0 .. 0x1716f | parts 3, 5, 7 (with 0x169b0), 8, 9 |
| 0x1716f .. 0x184a0 | more of the 3D engine (0x1716f, 0x17855, 0x180d0; parts 3, 5, 8, 9) |
| 0x184a0 .. 0x18ba0 | part 4 (with 0x18b38) |
| 0x18ba0 .. 0x19d05 | part 6 (with 0x194a0 .. 0x19c45) |
| 0x19d05 .. 0x1de38 | MIDAS: API, file helpers (0x1a3c2 .. 0x1a700), configuration menus, the XM loader (0x1badc), the timer (0x1cd80 ..), the heap |
| 0x1de38 .. 0x1f0cc | MIDAS's XM player (GMP): play row 0x1e220, the period tables 0x37bbc / 0x37d6c, vibrato table 0x39ba8 |
| 0x1f0cc .. 0x1f8d5 | Watcom's run-time and start-up (0x1f3f0) |
| 0x1f8d5 .. 0x20b68 | MIDAS's "Gravis Ultrasound Sound Device v4.00" (structure at 0x3935c) |
| 0x20b68 .. 0x2d2e9 | the other sound devices (SB, PAS, WSS, no sound), Watcom's run-time (stdio, printf, math) |

## The headless run

`run_contrast.py` runs the program in unicorn without DOS or the extender (Vivid Experiment's runner with Contrast's addresses): fake VGA (DAC, retrace), timer chip, interrupt controller and a GUS at 0x220. The environment holds `ULTRASND=220,1,1,11,11`; the menus get Enter (GUS, port 220); MIDAS uses the GUS without IRQ and DMA (it pokes the samples into GUS memory through port 0x327). MIDAS 0.50a's GUS device writes the frequency (voice register 1) and reads it back through the write index until it matches (0x20d00); the emulated GUS answers such reads with the register's value. The CPU runs at 100 million instructions per second.
