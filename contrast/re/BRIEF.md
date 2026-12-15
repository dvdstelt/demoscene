# Reverse-engineering CONTRAST.EXE: shared brief for decompiling one scope

## Goal

*Contrast* (Oxygene, Saturne Party 1996 PC demo, final version; code Oxbab, 3D graphics Spiral and Mon, soundtrack Clawz of Impact; MIDAS Sound System 0.50a by Sahara Surfers; DOS/4GW) will be remade in C++20 / SDL3 / OpenGL 3.3, like the other remakes in this repository. The remake renders at any resolution in true colour: "the same as the original, but much sharper". For that it needs the exact algorithms. Your job: decompile the routines in your scope into readable pseudo-C with every constant, so that someone who has not seen the assembly can port them. You are read-only on everything except your own notes file and your own models directory.

## Read first

- `contrast/re/NOTES.md`: the program, `CONTRAST.BIN`'s files, main's flow, **the clock** (MIDAS's screen-synchronised timer, the refresh counter [0x44e20] at 70.086 Hz), the music position, the shared helpers, the code map.
- `contrast/re/PARTS.md` (when it exists): the timeline (refreshes, music positions, what is on screen).
- `AGENTS.md` (repository root): the rules. Nothing from the original may be copied into the remake's source, so for every static table, picture, palette, mesh, string or parameter say where it is (address in the image, or archive file name, offset, size, format) so the remake can read it at run time.
- For the style of the result, look at `vividexp/re/notes-generic.md`, `vividexp/re/notes-bump.md` or `inside/re/notes-engine.md` (Watcom C programs too).

## Files and tools (all in `contrast/re`, run inside the toolbox container)

- `unpacked/contrast_img.bin`: the program from 0x10000 (object 1: code to 0x2d2e9; object 2 at 0x30000: data to 0x3ae09, then the BSS to the stack top 0x6aac0). **Addresses are linear addresses** = the program's near pointers = addresses in the emulator and in snapshots. `unpacked/files/` holds `CONTRAST.BIN`'s files extracted (`python3 files.py --extract unpacked/files`).
- `rep.py` (capstone):
  ```
  cd contrast/re
  toolbox run -c acme303 python3 rep.py func 0x11720     # recursive-descent listing (follows jumps, stops at ret)
  toolbox run -c acme303 python3 rep.py dis 0x11720 40   # linear listing
  toolbox run -c acme303 python3 rep.py calls 0x104c4    # call sites
  toolbox run -c acme303 python3 rep.py xref 0x44e20     # code/data containing this 32-bit value
  toolbox run -c acme303 python3 rep.py funcs | str | ints | ports
  ```
  In Python (`import rep`): `rep.rd(a, n)`, `rep.rd16/rd32/rdf/rdd(a)`, `rep.cstr(a)`, `rep.dis`, `rep.func`. The listing annotates float / double constants (`; =0.005`), strings and BSS addresses (`; bss`).
- `files.py`: `CONTRAST.BIN`. `import files; files.entries(data)` → [(name, offset, size)].
- **The code is Watcom C** (register calling convention: arguments in EAX, EDX, EBX, ECX, then on the stack; some routines are `__cdecl` with every argument on the stack; floats and doubles go on the stack) plus hand-written assembler (inner loops, MIDAS). Watch for the FPU's rounding mode and for Watcom's float → int conversions (0x1f3d0 is called before many `fistp`: find out whether it truncates or rounds and say so).
- Shared helpers (the core scope describes them; use them by what goes in and out): 0x104c4 file by name → open file positioned at the file, size in [0x44e24], then `fread` (0x1a52e); 0x10490 arena allocation; 0x11340 GIF loader; the palette helpers 0x10ee0 (set all), 0x10f30 (set one), 0x10f64 / 0x11070 / 0x110fc (fades); 0x10254 clear the back buffer [0x44e38], 0x101ef / 0x10450 copy it to the screen, 0x10208 copy and clear; 0x102cb wait for the next refresh; the refresh counter [0x44e20] (+1 per screen refresh, 70.086 Hz; parts reset it); 0x1de08 the music position (info block: +0 order position, +8 row); the sine tables at 0x3ae0c (sin) and 0x40e0c (cos), 4096 entries × 32768; the last keyboard scan code [0x44e51].
- **Say where your part draws**: straight into VGA memory at 0xa0000, or into the back buffer [0x44e38] that is copied (when, and whether it waits for the retrace). **Say whether it overwrites every pixel of the frame**, and what it would show otherwise (stale pixels, the previous part).
- Dynamic analysis: `run_contrast.py` runs the demo headless in unicorn (see its docstring). Snapshots (pickle: `'mem'` = 64 MB from linear 0, `'ctx'`, `'st'`, `'gus'`, `'dma'`, `'eip'`) are in `contrast/re/snaps/f<frame>.snap`, taken at the first screen refresh after each part's routine starts (`full.parts` lists the parts with their frames). Unpickling needs unicorn imported, so run inside the toolbox. Read generated tables, textures, meshes and the loaded module straight from `snap['mem']`. To run on from a snapshot with your own hooks, COPY `run_contrast.py` into your models directory and edit the copy (never the shared one; a copy anywhere below `contrast/re` finds `unpacked/` by itself):
  ```
  toolbox run -c acme303 python3 <models>/run_contrast.py --load --snap snaps/f3398.snap --out <models>/runs/x --frames 3600
  ```
  (`--frames` is the absolute frame to stop at.) The emulator runs about 5 screen refreshes per second of wall time. Do not start runs of the whole demo.
- Reference capture: `full.*` (the whole demo, at 100 M instructions per second). **It is being written while you start**: it is complete when `full.log` ends with "ended at frame". `.frames` (24-byte header `CNTRFRM1`, then per screen refresh (70.086 Hz) the 64,000 bytes of VGA memory and the 768-byte DAC palette; record k = refresh k = program time (k + 1) / 70.086 s), `.ticks` (per refresh: frame, program time, music order, row, the refresh counter [0x44e20], part, 0, timer interrupts, main EIP), `.parts` (each part with the frame it started at), `.gus` (GUS writes, stamped with the number of timer interrupts so far), `.dram` (GUS memory at the end). In Python: `from sheet import open_frames, rgb, indexed, read_ticks`. `toolbox run -c acme303 python3 sheet.py full.frames <out.jpg> f1 f2 ...` makes a contact sheet (then Read it).
- Do NOT modify anything in `contrast/re` except your own notes file and your models directory. Scratch files and your Python models go in `contrast/re/models/<scope>/` (keep the models: they are the record of how a finding was checked; add a short README.md there listing them). Large generated files (dumps, `.npy`, images, runs) stay out of Git: put them in `contrast/re/models/<scope>/runs/` or `dump/`.

## Time bases (state one for every animated variable: this decides how it is ported)

- **Refresh counter** [0x44e20] (70.086 Hz, +1 per screen refresh in the timer interrupt): give the formula of every variable computed from it, and its origin (where the part resets it).
- **Per drawn frame**: anything stepped once per frame the main line draws, without reading the counter, is frame-rate dependent: name it, say how it is stepped, and say what it looks like. The capture runs at 100 M instructions per second; give the frame rate your part reaches there (frames drawn per refresh, from `full.ticks`: the counter's values at the frames the part draws).
- **Music position**: order / row from 0x1de08; parts may wait for positions or end at one. Give every such use.
- **Random numbers**: name the generator, its seed and when it is called, so the remake can replay the sequence.

## Colours: 8 bits through a palette

Everything is drawn in 256 colours. The remake draws true colour: a pixel's colour is the palette entry of its index, as the DAC shows it (6-bit value v → v / 63). So for every drawn pixel say how its index is made: straight from a picture, through a table (what the table's two inputs are: the `.cpl` files are 64 × 256 tables), additive or saturating index arithmetic, palette ranges. The remake will evaluate the same mapping with continuous inputs (filtered textures, continuous shades interpolated between the table's levels). Say which palette is active and which palette effects the part runs itself (fades, flashes, writes to the DAC). If a table is computed from a palette (a shade or blend table made by nearest-colour search), give the formula it approximates.

## Pictures

The remake shows faithful high-resolution redraws of hand-drawn pictures by default and the original pixels on request (`AGENTS.md`, "Redrawn pictures"); generated textures, maps and anything an effect reads through palette indices or tables stay computed from the original. So for every picture or texture your scope uses, say:
- **drawn, rendered, or generated**;
- its file, size, palette, and how it is used: where on screen, at what size, blend or transparency (which index is transparent), whether an effect reads it through palette indices or tables (then a redraw would have to keep its indices: say so), whether it is mapped on 3D geometry;
- for text pictures: the look of the letters and where they are placed.

## Output: `contrast/re/notes-<scope>.md`

Per routine or effect:
1. what it draws, in one or two sentences, with its frames / music positions (`full.parts`, `full.ticks`);
2. pseudo-C of the algorithm with exact constants (fixed-point formats spelled out), including how buffers and textures are addressed and how the pixel's index is made (above), and the formulas for every generated table, texture or mesh. Procedural generators must be described precisely enough to regenerate them at a higher resolution. Say which data is static (address, or archive file, size, format);
3. the time base of every animated variable (above);
4. rendering shortcuts that a high-resolution remake should evaluate exactly instead (low-resolution grids and interpolation, lookup tables, integer steps, nearest-neighbour texture reads, palette quantisation, 8-bit blends), with what they approximate; and the grain that must stay (noise, dither and texture patterns are drawn one cell per original pixel in the remake: say which patterns those are);
5. whether the part overwrites the whole frame;
6. **how the part ends** (a refresh count, a music position, a key) and what it leaves on screen and in the palette for the next part;
7. what you could not determine (mark guesses as guesses).

Check your reading against the capture: a Python model of the routine that reproduces a captured frame (or a table in a snapshot) exactly is the best proof; say which ones you verified and how closely.

Your final message: summarise the key findings in under 300 words and give the notes path.

## Scopes (who does what)

| scope | routines | notes file |
|---|---|---|
| core | main 0x10564 (every step); the clock: MIDAS's timer as the demo uses it (0x1cd80 .. 0x1d485, `tmrGetScrSync` 0x1d0f6, `tmrSyncScr` 0x1d363, the routine 0x10790; when the counter changes relative to the retrace and to the music tick); the archive 0x104c4, the arena 0x10490; **the GIF decoder 0x11340** (all its arguments; what it writes: indices, palette, size; 87a / 89a, interlace, transparency, the LZW details a C++ port needs); the palette helpers 0x10ee0, 0x10f30, 0x10f64, 0x11070, 0x110fc (16.8 arithmetic, rounding, when the DAC is written relative to the retrace); the buffers 0x10254 / 0x101ef / 0x10450 / 0x10208, 0x102cb; the tables 0x107ac (every table it builds); the keyboard 0x10422 and what the parts do with [0x44e51]; the music position 0x1de08. And from `full.ticks` / `full.parts`: **write `contrast/re/PARTS.md`**: per part its first and last refresh, the music position at both, what ends it, what is on screen (a contact sheet per part), and the exact relation between program time, refreshes, the counter and the music position; say what the remake should take as its time 0 and how a part's start relates to the music | notes-core.md, PARTS.md |
| music | MIDAS 0.50a as this demo uses it: the XM loader 0x1badc (CONTRAST.XM: the song, speed, tempo, effects used), the XM player 0x1de38 .. 0x1f0cc (every effect, envelopes, auto-vibrato, what it gives the sound device), the GUS device 0x1f8d5 .. 0x20b68 (sample upload through port 0x327, voices, frequency (with its read-back loop 0x20d00), volume and ramps, panning, loops, voice stops), the timer's music tempo (0x1cd80 ..: tick period from the BPM, sharing the interrupt with the screen sync). **Vivid Experiment uses an earlier MIDAS 0.5a, decompiled in `vividexp/re/notes-music.md` and ported register-exact in `vividexp/remake/src/xmplay.*`, `gusdev.*`, `gf1.*`, `music.*` (checked by `vividexp/remake/tools/test_music.cpp`)**: compare routine by routine and write down every difference (structure offsets, tables, behaviour), so that port can be adapted. Deliver a Python player (or a list of changes to Vivid's port, verified by a Python model) that reproduces `full.gus` (order of writes and values, stamped by timer interrupt) and the order / row columns of `full.ticks` from CONTRAST.XM, and the exact time of every player tick in timer interrupts and refreshes | notes-music.md |
| intro | part 1 0x11720 (with 0x11fb7, 0x12141, 0x122cd, 0x12459, 0x1261e): `oxygene.gif`, `textdeb5.gif`, the `textdeb*.bin` palettes, the twirl; part 2 0x127f0 (with 0x12f58, 0x13047): the bump mapping (`bump2.gif`, `bumpecla.gif`), the palettes `bump3..5.bin`, `cpalcred.bin`, the credit names `oxbab`, `spiral`, `mon`, `clawz` | notes-intro.md |
| engine | the 3D engine shared by parts 3, 5, 7, 8 and 9: 0x13210 .. 0x15bd0 and 0x1716f .. 0x184a0, 0x10e40, 0x100b5: **the `.3dm` format** (objects, vertices, faces, mapping coordinates, materials, the animation: keyframes or per-frame data, cameras, lights), transforms, the camera and projection, clipping, sorting, every rasterizer (flat, Gouraud, texture, environment / reflection mapping, through the `.cpl` 64 × 256 tables: what their two inputs are), the screen distortion 0x100b5. Describe the engine by its entry points with what goes in and out; the parts' own code belongs to `scenes` | notes-engine.md |
| scenes | the 3D parts' own code: part 3 0x15bd0 (`scenebis.3dm`, `scene2.gif`, `scene2.cpl`), part 5 0x16130 (`cirk4.3dm`, `ref01`), part 7 0x16644 with 0x169b0, 0x1421c, 0x145f4 (`line3.3dm`, `bump9.gif`), part 8 0x16a7c (`poto4.3dm`, `centre`), part 9 0x16cf0 (`meduse2.3dm`, `meduse`, the names `oxyge`, `tank`, `contr`): what each sets up, which engine calls it makes with which parameters per frame, its time base (which frame of the animation is shown at which refresh), backgrounds, overlays, palettes, fades, how it ends. Use the engine's entry points by what goes in and out (the engine scope describes their inside; read `notes-engine.md` when it appears) | notes-scenes.md |
| 2d | part 4 0x184a0 (with 0x18b38, 0x10010, 0x10064: `final.gif`, `fond3.gif`, `fond7.gif`, `greets.gif`, the pixel tables at 0x62a7c .. 0x62a9c) and part 6 0x18ba0 (with 0x194a0 .. 0x19c45: `bobz.bin`, `boite21.gif`, `rip3.gif`, the flowers `debut*.3dm`, `fleur*.3dm`, `final.3dm`: how this part reads these `.3dm` files; if it uses the 3D engine's format, say which parts of the format it reads) | notes-2d.md |

The part scopes call into the core helpers: describe those calls by what goes in and what comes out. Where the routine lists above are incomplete, follow the calls: everything a part's routines call that is not shared belongs to the part.
