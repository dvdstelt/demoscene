# Reverse-engineering RELIGION.EXE: shared brief for decompiling one scope

## Goal

*You Am I You Am The Robot* (Orange, The Gathering 1996 PC 64k intro, 1st place; code and music dune, graphics der piipo, project management lemming; PMODE by Tran, the player by Phantom) will be remade in C++20 / SDL3 / OpenGL 3.3, like the other remakes in this repository. The remake renders at any resolution in true colour: "the same as the original, but much sharper". For that it needs the exact algorithms. Your job: decompile the routines in your scope into readable pseudo-C with every constant, so that someone who has not seen the assembly can port them. You are read-only on everything except your own notes file and your own models directory.

Orange's previous intro, *The Sea Robot of Love* (KORSO2.EXE, The Party 1995), is already reverse engineered and remade in `okean/`. The two programs share Tran's PMODE build, the ProTracker player with its GUS driver and the parts' retrace timer (byte for byte, at other addresses); the parts are new code. Where your scope touches shared code, read okean's notes first (`okean/re/notes-core.md`, `okean/re/notes-music.md`) and say what is the same and what differs.

## Read first

- `robot/re/NOTES.md`: unpacking, the image layout, the runtime model, main's flow, **the two video modes**, the parts' common structure (set-up, the retrace timer and its callback, the main loop), the music overview, the headless run.
- `robot/re/PARTS.md`: the timeline (records, music positions, video modes, what is on screen) and the snapshots.
- `AGENTS.md` (repository root): the rules. Nothing from the original may be copied into the remake's source, so for every static table, palette, picture, mesh, string or parameter say where it is (code32 address, size, format) so the remake can read it at run time.
- For the style of the result, look at `okean/re/notes-core.md`, `okean/re/notes-landscapes.md` or `inside/re/notes-twirl.md`.

## Files and tools (all in `robot/re`, run inside the toolbox container)

- `unpacked/religion.bin`: the program. **Addresses are code32 offsets** (the program's near pointers): file offset = 0xec0 + address; in the emulator and in snapshots the linear address is 0x8fc0 + address.
- `rep.py` (capstone):
  ```
  cd robot/re
  toolbox run -c acme303 python3 rep.py code32 func 5b4bc     # recursive-descent listing (follows jumps, stops at ret)
  toolbox run -c acme303 python3 rep.py code32 calls 3a304    # call sites
  toolbox run -c acme303 python3 rep.py code32 xref 3d983     # instructions with this 32-bit value
  ```
  In Python: `import rep; v = rep.View('code32')`; `v.rd8/rd16/rd32(0xec0 + addr)`, `v.func(addr)`. `rep.py code32 dis ADDR N` stops early in some places; a linear listing is simplest with capstone directly on `v.img[0xec0 + a:]`.
- **The code is hand-written 32-bit assembly.** It modifies itself in places (addresses and constants patched into instructions by the part's own code, e.g. 0x5b6a0 writes into 0x5b8ce): read patched values from a snapshot or at run time, and say which instruction holds them so the remake can read the original immediate from the file and apply the same patch logic. Many branches are followed by four `nop`s (an assembler's alignment of forward jumps): ignore them. The parts are called with `push cs; call` and return with `retf`.
- Dynamic analysis: `run_robot.py` runs the intro headless in unicorn (its docstring and NOTES.md). Snapshots (pickle: `'mem'` = 16 MB from linear 0, `'vram'` (chain-4 modes) or the VGA planes in `'vga'['planes']` (mode X), `'pm'` the CPU context, `'st'`, `'pit'`, `'gus'`, `'voices'`) are in `robot/re/snaps/part_<entry>.snap`, taken where main calls each part, before its set-up. Unpickling needs unicorn imported, so run inside the toolbox. Read generated tables and buffers straight from `snap['mem']` (linear = 0x8fc0 + code32 address). To run on from a snapshot with your own hooks (trace a routine, dump a buffer at a given frame), COPY `run_robot.py` into your models directory and edit the copy (never the shared one; a copy anywhere below `robot/re` finds `unpacked/` by itself):
  ```
  toolbox run -c acme303 python3 <models>/run_robot.py --load snaps/part_5e143.snap --out <models>/x --frames 4500
  ```
  (`--frames` is the absolute record to stop at.) The emulator does about 0.8x real time in the chained parts and about 0.25x in the mode X parts (every planar write goes through Python). Do not start runs of the whole intro unless you really need one, and never write into `robot/re/full.*` or `robot/re/snaps/`.
- Reference capture: `full.frames` (32-byte header `ROBOTFR1`, then per refresh 8 bytes (<HHHH width, height, flags, 0>), the 768-byte DAC palette (6-bit values) and 320x240 bytes of indices, the visible picture in the top left: 320x200 in the chained mode, 320x240 in mode X; record k = refresh k), `full.ticks` (per refresh: frame, time, order, row, tick countdown, music ticks, part, CRTC start address latched for the refresh, start-address writes so far, timer IRQs so far, mode, EIP), `full.gus` (GUS writes, stamped by the timer-2 ticks served), `full.dram` (GUS memory). In Python: `from sheet import open_frames, frame` (and read `full.ticks` with numpy or by hand). `toolbox run -c acme303 python3 sheet.py full.frames <out.jpg> f1 f2 ...` (or `--every 0.5 --from 50 --to 60`) makes a contact sheet (then Read it).
- Do NOT modify anything in `robot/re` except your own notes file and your models directory. Scratch files and your Python models go in `robot/re/models/<scope>/` (keep the models: they are the record of how a finding was checked; add a short README.md there listing them). Large outputs (dumps, images) stay there too and are not committed.

## Video modes and records

The intro switches between two modes in main, between parts (NOTES.md "Video modes"):

- **mode A**: 320x200 chained (mode 13h addressing), CRTC timing 808 dots x 524 lines at 25.175 MHz = **59.46 Hz**;
- **mode B**: 320x240 mode X (unchained, four planes, 80 bytes per row), 800 dots x 527 lines = **59.71 Hz**; the parts in it draw into a back page and flip with the CRTC start address (0x0c/0x0d), which the VGA latches at the start of the vertical retrace.

So the length of a refresh depends on the part. Record k of `full.frames` is what video memory, the latched start address and the DAC hold at the end of refresh k (what the monitor shows during refresh k + 1). Give every clock in refreshes of the part's own mode and say which mode the part runs in.

## Time bases (state one for every animated variable: this decides how it is ported)

- **Retrace callback** (once per refresh, NOTES.md "The parts' common structure"): each part's callback, called from its IRQ 0 handler at the start of every vertical retrace. State it advances is stepped per refresh: give the recurrence and, where it is linear, the closed form in refreshes since the part's first callback.
- **Per drawn frame**: the part's main loop draws at most one frame per retrace. Anything that changes once per drawn frame without reading a counter the callback advances is frame-rate dependent: name it and say what it looks like on a slow machine (in the capture every refresh is drawn, or say if not).
- **Music position**: order `[0x3d985]`, row `[0x3d982]`, the row word `[0x3d983]` that the parts compare: every event that waits for a position (part end, colour change, caption, object change): the position, and what changes.
- **Random numbers**: name the generator (for example the one at `[0xaf8]` in part 1: `x = ror16(x + 0x9d, 7) ^ 0x9d`), its seed, whether it continues from the previous part, and how often it is called (per pixel, per particle, per frame), so the remake can replay or emulate it. For per-pixel noise, say what its statistics are, because a high-resolution remake will draw noise of the same look rather than the same 64,000 values.

Say also which record of the capture shows the result of which callback count: the order of the callback, the draw and the copy to video memory (or the flip) decides it.

## Colours: 8 bits through a palette

Everything is drawn in 256 colours. The remake draws true colour: a pixel's colour is the palette entry of its index, as the DAC shows it (6-bit value v -> v / 63). So for every drawn pixel say how its index is made: the background (blurred pictures, gradients, textures), the objects (single index, additive or saturating index arithmetic, brightness by depth, blur, how overlapping things combine, clipping), the text. Give the palette (static address or how it is built) and every palette change (fades, colour changes at music positions). The remake will evaluate the same mapping with continuous values, so say exactly what the index means (an intensity on a ramp? a texture value? which range?).

## Pictures, textures and text

The remake shows faithful high-resolution redraws of hand-drawn pictures by default and the original pixels on request (AGENTS.md, "Redrawn pictures"); generated textures and anything an effect reads through palette indices stay computed from the original, and hand-made textures read through tables may get a 4x upscale. For every picture, texture, font or bitmap your scope uses, say: hand-drawn (by der piipo) or generated; its address, size and format; its palette; how it is drawn (where, transparency, blending); for text, the exact strings with their addresses and positions on screen and the look of the letters.

## Output: `robot/re/notes-<scope>.md`

Per part or routine:
1. what it draws, in one or two sentences, with its records / music positions (PARTS.md);
2. pseudo-C of the algorithm with exact constants (fixed-point formats spelled out), including how buffers are addressed and how the pixel's index is made (above), and the formulas for every generated table or mesh. Procedural generators must be described precisely enough to regenerate them at a higher resolution. Say which data is static (address, size, format);
3. the time base of every animated variable (above), and every music-position event;
4. rendering shortcuts that a high-resolution remake should evaluate exactly instead (low-resolution grids and interpolation, lookup tables, integer steps, 1-pixel points and lines, palette quantisation, index arithmetic, box blurs), with what they approximate;
5. whether the part overwrites the whole frame;
6. what you could not determine (mark guesses as guesses).

Check your reading against the capture where you can: a Python model of the routine that reproduces a captured frame (or a table in a snapshot) exactly is the best proof; say which ones you verified and how closely. A model that reproduces whole frames of your part bit for bit (from a snapshot's state plus the callback count) is the goal for every part.

Your final message: summarise the key findings in under 300 words and give the notes path.
