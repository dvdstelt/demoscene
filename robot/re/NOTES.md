# You Am I You Am The Robot (Orange, The Gathering 1996): reverse-engineering notes

*You Am I You Am The Robot* is Orange's 64k intro for The Gathering 1996 (1st in the PC 64k intro competition), the fourth of Orange's robot intros (Robot 1994, Who Else Can Upgrade A Robot and The Sea Robot of Love 1995). Credits from its `INFO`: dune codes and makes the music, der piipo draws, lemming does the project management. The release is `korso100.zip` on scene.org; the program is `RELIGION.EXE`, dated 4 April 1996, "final version".

Addresses below are **code32 offsets**: offsets in PMODE's 32-bit segment, the program's own near pointers (file offset in `unpacked/religion.bin` = 0xec0 + offset; linear address in the headless run = 0x8fc0 + offset).

## Files and tools

| file | what |
|---|---|
| `unpack.py` | unpacks RELIGION.EXE (RNC ProPack method 1) twice, by running the packer's own stub in unicorn and with a Python decoder, and checks both give the same image: `unpacked/religion.bin`, `.exe`, `.txt` |
| `rep.py` | capstone helper: `rep.py code32 func ADDR`, `dis`, `calls`, `xref`, `funcs`, `str`, `ints`, `ports`; view `pmode` for the 16-bit kernel |
| `run_robot.py` | runs the intro headless (below) and records the capture `full.*` and the snapshots `snaps/part_<entry>.snap` |
| `sheet.py`, `frames2mp4.py` | contact sheets and a video of a capture |
| [PARTS.md](PARTS.md) | the timeline |
| [BRIEF.md](BRIEF.md) | the brief for the decompiling agents |
| `notes-*.md` | one per scope |

All four tools started as copies of okean's (`okean/re/`), changed for this program.

## Unpacking (RELIGION.EXE, 63,822 bytes)

One MZ executable packed with Rob Northen's ProPack (method 1, the DOS executable variant), the same format and stub as KORSO2.EXE and DOPE's parts: the load module starts with the 18-byte RNC header (`RNC\x01`, unpacked 451,582 bytes, packed 63,027, CRCs 0xe9cc / 0x29e1, 39 chunks) and the packer's 16-bit stub sits at the end (packed entry CS:IP 0f65:000c). The stub decompresses to the load segment, applies 20 relocations (all in PMODE's 16-bit kernel) and jumps to 0000:03d9 with SS:SP = 6e40:1c00.

sha256 of `religion.bin`: `3f1b4093ea9ede61b38d945b5752ba80cbfc41a9bb7f041848f338c9f10e30e4`.

## Layout of the unpacked image

- 0x0000..0x0ec0: Tran's PMODE 3.x 16-bit kernel, **byte for byte the build of KORSO2.EXE** except the relocated stack segment. code32 0x000..0x429, PMODE's 32-bit part, is identical too, apart from the jump to main at 0x28d (`jmp 0x3a725`). So okean's notes on PMODE's variables and services apply unchanged: `[0]`/`[4]` low heap, `[8]`/`[0xc]` extended heap, `[0x18]` code32a, `[0x28]` = 0xa6b get IRQ vector, `[0x2c]` = 0xa91 set IRQ vector, 0x2b9 getmem high, 0x346 real-mode IRQ pass-up stub, 0x3f3 exit, the real-mode register image for `int 33h` at 0xc4.
- code32 0x0afa..0x0d3a: a 320x20 line buffer of the text printer; 0x0ae4..0x0af8: the printer's and part 1's variables.
- code32 0x23fa..0xbb3a: **der piipo's font**, 20 rows of 0x6e0 (1760) bytes, two bits per pixel (0x3a51a shifts the 0x9740 bytes from 0x23fa left by 6 at start-up, so a pixel is 0x00/0x40/0x80/0xc0); the glyph table at 0xbb3a (pairs: character, width; 0 ends it). The printer 0x3a304 lays out a string into the line buffer and ORs it into the four planes of mode X.
- code32 0xbbc4..0xbbfe: main's buffer pointers (14 x 64 KB and 512 KB of extended memory from 0x3a474) and flags: `[0xbbfc]` Esc pressed, `[0xbbfd]` GUS chosen, `[0xbbfe]` not enough memory.
- code32 0xdc02: the loop flag; **0xdc03..0x38707: the music module**, a ProTracker MOD as a file (no title, 8 channels `8CHN`, 83 orders, 40 patterns, 16 samples, 91,848 bytes of samples). Main wipes it (0x2ab04 bytes from 0xdc03) before it exits.
- code32 0x38708..0x39708: a 64x64 texture (one byte per pixel); 0x3a51a mirrors it four ways into a 256x256 map. 0x39709: a 768-byte palette (main sets it before part 3).
- code32 0x39b0a..: the prompt strings and the out-of-memory message.
- code32 0x3a0e7..0x3a724: main's set-up routines (0x3a0e7, 0x3a259, 0x3a474 buffers, 0x3a51a tables, the prompts 0x3a653 / 0x3a689, 0x3a62d DOS print, 0x3a6dc music start, 0x3a713 black palette) and the shared text printer 0x3a304.
- code32 0x3a725..0x3b193: **main**.
- code32 0x3b224..0x3fa49: **the player and its GUS driver, the code of KORSO2.EXE's player** (okean 0x10414..0x14bd9) at +0x2ae10 (up to okean's 0x13cf0) and +0x2ae6f / +0x2ae70 after a 0x5f-byte insertion in the effect handlers (a new effect; notes-music.md). Its device table now names "Gravis UltraSound". Position: order `[0x3d985]`, row `[0x3d982]`, row word `[0x3d983]`, tick countdown `[0x3d981]`.
- code32 0x3fa50..0x3fd0a: the keyboard handler 0x3fc70 (IRQ 1: a table of held keys by scan code at 0x3fa58, ASCII tables at 0x3fb70), its install 0x3fce1 and restore 0x3fd0a.
- code32 0x3fd60..0x3fea0: the first part's copy of the retrace timer (okean's 0x14be0..0x14d1b at +0x2b180).
- the parts and their data, roughly 0x3fea0..0x6e3fe in the file (PARTS.md); each part has its own copy of the retrace timer right before its code.

## Runtime model

As in KORSO2.EXE: everything after PMODE's start-up is 32-bit code in code32 at ring 0, flat: `ds = es = fs = ss` = data (base code32a), `gs` = zero base. Video memory is reached as `0xa0000 - [0x18]`. Buffers come from PMODE's getmem. Interrupts: PMODE's set-IRQ-vector service installs protected-mode handlers: IRQ 1 (the keyboard, from the start), IRQ 0 (the timer; every part installs its own retrace timer) and the GUS IRQ (from `ULTRASND`), which drives the player.

## Main flow (0x3a725)

1. `sti`; 0x3fce1 installs the keyboard handler (IRQ 1). 0x3a689 prints (DOS function 9 through `int 33h`) "1. gus / 2. sb/nosound / esc for weenies" and waits for a held key: 1 sets `[0xbbfd]` = 1 (GUS), 2 sets 0, Esc sets `[0xbbfc]` = 1 and main ends.
2. Sixteen vertical retraces (text mode, 70 Hz), then 0x3a653 prints "1. no looping / 2. yes looping" and waits: `[0xdc02]` = 0 / 1. A key held through both prompts answers both.
3. Mode 13h (`int 10h` AX=0013h through `int 33h`), black palette (0x3a713), 0x3a474 takes 0x1a0000 bytes of extended memory: thirteen 64 KB buffers at `[0xbbf0]`, `[0xbbf4]`, `[0xbbf8]`, `[0xbbe0]`, `[0xbbe4]`, `[0xbbc8]`, `[0xbbdc]`, `[0xbbcc]`, `[0xbbd0]`, `[0xbbd4]`, `[0xbbd8]`, `[0xbbe8]`, `[0xbbec]` and 512 KB at `[0xbbc4]` (none left: "more memory! ..." and exit).
4. **The loop** (0x3a81c): 0x3a51a (the texture and other tables), clear `[0xbbd0]`, the set-ups 0x5b359, 0x6aff0, 0x62fad (far calls; tables of later parts), 0x3a6dc (if GUS: init the card, load the module, start the player), black palette.
5. The parts, each called with `push cs; call` after main has set its video mode, with an Esc test (`[0xbbfc]`) after each:
   - mode A, clear video memory: **0x5b4bc**;
   - mode B, clear: `[0xaec]` = 0x3e80 (the printer's line), **0x5e143**; clear, DAC from 0x39709, **0x63069**;
   - mode A, CRTC start 0: **0x61640**;
   - mode B, copy `[0xbbf0]` to `[0xbbc8]` (64 KB): **0x675a5**;
   - mode A, start 0: **0x6a942**; clear: **0x6b3a4**.
6. If GUS: 0x3ed87 and the driver's stop `call [0x3d95c]`. If no Esc and `[0xdc02]` = 1: back to 4.
7. Wipe the module, mode 3, 0x3fd0a restores the keyboard vector, PMODE's exit.

Without a GUS the parts run on their own clocks (the player's position stays 0; each callback has a fake music clock as in KORSO2.EXE). The SB choice of the prompt is "sb/nosound": `INFO` says the SB support was only tested under SBOS (the GUS's SB emulation).

## Video modes

Main sets the registers itself after mode 13h; both modes use the 25.175 MHz dot clock and 8-dot characters.

| | mode A (before 0x5b4bc, 0x61640, 0x6a942) | mode B (before 0x5e143, 0x675a5) |
|---|---|---|
| misc output | 63h (-hsync +vsync) | e3h (-hsync -vsync) |
| CRTC 00..09 | 60 4f 50 82 54 80 0a 3e 00 41 | 5f 4f 50 82 54 80 0d 3e 00 41 |
| CRTC 10..17 | ba 8c 8f 28 40 90 08 a3 | ea ac df 28 00 e7 06 e3 |
| sequencer 1 / 4 | 01 / 0e (chain-4) | 01 / 06 (unchained) |
| horizontal total | 101 characters = 808 dots | 100 characters = 800 dots |
| vertical total | 0x20a + 2 = **524 lines** | 0x20d + 2 = **527 lines** |
| shown | 400 lines = 200 rows doubled | 480 lines = 240 rows doubled |
| vertical retrace | from line 442 | from line 490 |
| refresh | 25.175 MHz / (808 x 524) = **59.46 Hz** | 25.175 MHz / (800 x 527) = **59.71 Hz** |
| addressing | 320x200, mode 13h (dword mode) | 320x240 mode X, 80 bytes per row (byte mode) |

Mode A is mode 13h with one more character per line and a 524-line frame instead of 449: about 60 Hz instead of 70. Mode B is the usual 320x240 mode X with two more lines in the frame than 640x480's 525. KORSO2.EXE's "50 Hz" mode (808 x 625, credited to liket there) has the same horizontal timing as mode A.

## The parts' common structure

As in KORSO2.EXE (okean/re/NOTES.md): each part has a set-up, its own copy of the retrace timer and a main loop. The timer copies are okean's 0x14bec..0x14d1b: the install at +0xc (0x3fd6c for the first part), the restore (+0x60), the frame measurement (+0x87), the handler (+0xd8), which keeps the PIT one-shot interrupt just ahead of the vertical retrace (+1 or -7 counts), waits for the retrace, reloads the count and calls the part's callback `call [timer + 0]`:

| part | timer copy | callback | mode |
|---|---|---|---|
| 0x5b4bc | 0x3fd60 | 0x5ba32 | A |
| 0x5e143 | 0x5bc60 | 0x5eaa9 | B |
| 0x63069 | 0x61b00 | 0x631b4 | B |
| 0x61640 | 0x5ed70 | 0x6193d | A |
| 0x675a5 | 0x63350 | 0x67e4c | B |
| 0x6a942 | 0x68100 | 0x6ac37 | A |
| 0x6b3a4 | 0x6ad20 | 0x6b67e | A |

The mode A parts draw into a buffer and copy it to video memory after the retrace; the mode B parts draw into the back page of video memory and flip with the CRTC start address `[0xbbb0]`. Every main loop ends at a music position and on Esc (`[0x3fa59]`, the held-key table entry of scan code 1), which sets `[0xbbfc]`.

## Music (notes-music.md)

The ProTracker player with its GUS driver of KORSO2.EXE (okean/re/notes-music.md), with one more effect. 16 GUS voices; the player ticks on GUS timer 2. Started by main (0x3a6dc) before the first part, stopped by main after the last.

## Running the original headless (run_robot.py)

As `okean/re/run_okean.py` (okean/re/NOTES.md "Running the original headless"), with these changes:

- the program's stack and low heap after its larger image (stack segment 6e40);
- `int 33h` AL=21h, AH=9 (DOS print string at DS:DX up to `$`) is emulated and logged, so the prompts show in the log;
- a keyboard: `--keys TIME:CODE,...` raises IRQ 1 with each scan code at its time and port 60h returns it. The default holds "1" from 0.02 to 0.40 s, which answers both prompts with 1 (GUS, no looping);
- the VGA model renders both modes (mode X through the planar memory model, with the start address latched at the vertical retrace), so a record is 320x200 or 320x240.

The environment has `ULTRASND=240,3,3,7,7`. The whole intro takes about 20 minutes to emulate.
