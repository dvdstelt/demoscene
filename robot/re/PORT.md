# You Am I You Am The Robot remake: shared brief for everyone writing code in `robot/remake`

*You Am I You Am The Robot* (Orange, The Gathering 1996 PC 64k intro; code and music dune, graphics der piipo) is remade in C++20 / SDL3 / OpenGL 3.3 core. The goal: **the same as the original, but much sharper**. Same motion, timing, composition, colours and music as the original, rendered at any resolution in true colour.

The original has been reverse engineered. Read before writing code:

- `robot/re/NOTES.md` (unpacking, layout, the parts' common structure), `PARTS.md` (the timeline);
- `robot/re/notes-core.md`, **section 5 above all** (the clocks: the two video modes, callbacks, which frame each record shows, part changes), section 6 and 7 (the captions and the printer);
- the notes of your part: `notes-particles.md`, `notes-tunnels.md`, `notes-voxel.md`, `notes-texts.md`. Every routine is pseudo-C with exact constants, and the Python models in `robot/re/models/<scope>/` reproduce the capture's frames byte for byte: they are the reference values;
- `AGENTS.md` in the repository root (the rules).

The intro shares its framework with The Sea Robot of Love (`okean/remake`): the same player, the same retrace timer, the same kind of part. `okean/remake/src/scenes/*.cpp` are complete ports in the same framework; look at them for the structure of a scene, the way state is stepped per callback and the GL helpers they use.

## The framework (read the headers)

- `src/demo.h`: `Scene` (`init`, `render(ctx, r)`), `REGISTER_SCENE`, `Ctx`, `TickStepper`, `Steps`, `PictureDraw`.
- `src/schedule.h`, `src/timeline.cpp`: when the parts start and end, computed from the song and the parts' exit rules (notes-core.md 5.6). `src/music.h`: the soundtrack and the player's positions.
- `src/robot/core.h`: `robot::Sine` (main's table 0x39e92 with the original's interpolated read `S(p)`, for state that must stay integer-exact) and `robot::sinS(p)` (the continuous curve 32767 sin(2π p / 65536)); `robot::palette(exe, addr, n)` (6-bit DAC values as floats v / 63); the generators `robot::stepRor13` ([0x40008]: parts 4 and 6) and `robot::stepRor11` (the voxel terrain, part 7).
- `src/robot/text.h`: `robot::Font` (`ctx.shared<robot::Font>()`): `printerString(addr)` (the string the printer 0x3a304 prints for a pointer value), `width`, `centredX`, and `draw(c, s, y, alpha, color, x0)`, which draws a line of der piipo's font laid out as the printer does, white with opacity coverage x alpha. For the original's look: alpha = (63 / 64) (T / 256) with T the part's text fade, colour = white times what the part multiplies the whole palette by after the text's blend. The font is a picture (`font`): the redraw by default, the original pixels with `--original-art`.
- `src/pictures.h`: `c.picture("logo")` (the Orange logo 0x4b24a, 320 x 200, white on black, or its redraw), `c.drawPicture(pic, {...})`; `c.picture("font")`.
- `src/exe.h`: `c.exe->u8/u16/s16/u32/s32/span/bytes/cstr(addr)` by code32 address.

## Screens

Parts 1, 4, 6 and 7 run in mode A (320 x 200), parts 2, 3 and 5 in mode X (320 x 240). Both are shown at 4:3. `c.vgaH` is the current part's number of rows (200 or 240) and VGA coordinates are x 0..320, y 0..c.vgaH over the whole frame; `c.vgaProj()`, `c.rect`, `c.drawTexture`, the picture and text helpers and the shared vertex shader `kImageVS` (uniform `vgah`) all use it.

## Time

`render(c, r)` gets `r` = a fractional record number of `robot/re/full.frames`: record k is the picture at the end of refresh k (the monitor shows it during refresh k + 1). Refreshes are not equally long (mode A 16.818 ms, mode X 16.747 ms); `c.programTime(r)` gives the program time of the start of refresh r. The cue of a part runs from the refresh in which main calls it (`cue->enter`) to its exit refresh (`cue->end`); the framework shows the set-up records (`enter` .. `start - 1`) as the capture does, so a scene only draws `r >= c.start` (`c.start` = F, the refresh of the part's first callback).

| clock | in the remake |
|---|---|
| callbacks done before the frame record r shows: record F + n shows the frame drawn after n callbacks (notes-core 5.3, 5.6 rule 6) | `c.callbacks(r)` = r - F: evaluate the motion continuously at this n; state the original steps per callback with `TickStepper` (replay from the part's start, deterministic), blended by the fraction |
| the palette | the frame's own palette (state after n callbacks). The capture's DAC is one frame ahead (part 7: two), so a fade in the capture leads the remake's by one record: compare with that in mind |
| the music position callback c sees (c = 1, 2, ... in refresh F + c - 1 at the retrace: line 442 in mode A, 490 in mode X) | `c.positionAtCallback(c)`, `c.callbackTime(c)` |
| the music position the frame after callback n reads (right after the retrace wait) | `c.positionAtDraw(n)` |
| the record of the capture that shows the same frame | `c.captureRecord(r)`: the same part and callback count (the capture loses two ticks to emulator delays, so from part 5 on it runs one or two records behind the remake) |

The capture misses a retrace now and then (notes-core 5.3, "Missed retraces"; part 7 draws only every second refresh and tears): the remake draws every refresh with n = r - F and never tears. In parts 1, 4, 5, 6 and 7 record F still shows the previous content (black) and the first frame drawn is n = 1; a scene may draw n in [0, 1) if n = 0 looks like the capture's record F (usually black through its fade).

## Fidelity rules

- Keep: timing, motion paths, camera, composition, colours, random sequences (replay the original's generator from its seed), the captions' layout and fades, and the visible quirks that belong to the look (each notes file lists them). Say in your report which quirks you kept and dropped.
- Evaluate exactly instead of copying low-resolution shortcuts: table lookups (sine, cosine, reciprocal, shade ramps) become continuous float maths where the notes give the formula; 8.8 steps, integer projections and truncations become floats; palette fades are continuous (no 6-bit truncation); per-pixel tables (the tunnel table, the spot map, the light map) are evaluated from their formula per output pixel; repeated box blurs become Gaussians of the same variance; dots and lines become resolution-scaled, anti-aliased shapes; nearest-neighbour reads become filtered reads.
- Drop artefacts that only exist because of 320 x 200 / 8 bit: wrapping sums, stale rows, truncation steps, aliasing, the one-row shifts of mirrored halves. Never change what a viewer would describe as the content.
- State the original keeps in wrapping integers that feeds the picture (part 1's chaos game) is stepped with the same integer arithmetic; only what is drawn from it is evaluated in floats.
- Nothing from the original may be copied into the source: read every table, palette, picture, string and coefficient from the exe by address at run time. Code constants (multipliers, loop counts, addresses, offsets, increments, seeds that are immediates) may appear in the source, and so may values measured from the capture.

## Checking your work

- Build in your own folder: `cmake -S robot/remake -B robot/remake/build-<you> -G Ninja && cmake --build robot/remake/build-<you>` (inside the toolbox: `toolbox run -c acme303 ...`); `-DROBOT_PARTS="particles;voxel"` builds only some parts. Zero warnings with g++ `-Wall`. Delete the folder when you are done.
- `robot-remake --capshots R1,R2,... --shotdir DIR --shotsize 960x720` renders the frames that records R of the capture show (`--refshots` renders the remake's own records); `python3 tools/compare.py OUT.jpg --shots DIR --score R1 R2 ...` puts them next to the capture (`--crop X,Y,W,H` to zoom; it knows each record's height). Look at the images: composition, motion phase, colours, fades, captions.
- Seeking: render the same records in different orders (e.g. `--refshots 3000,2400,3000`) and check the PNGs are identical.
- Speed: `robot-remake --bench T0,T1 --shotsize 2560x1920` (program time in seconds, 0 = the music's start; `--cues` prints each part's start) over your part: the target is 60+ fps (under 16 ms per frame) on a mid-range GPU; this machine's GPU is integrated, so aim lower and report the numbers. Start-up (all parts' `init`) must stay well under 2 s in total.
- Do not edit shared files (`demo.*`, `robot/*`, `schedule.*`, `timeline.cpp`, `main.cpp`, `music.*`, `pictures.*`, `CMakeLists.txt`) or another agent's scenes. If you need a change in shared code, put a helper in your own scene file and describe the change you would make in your report. Do not commit; do not run git commands that change anything.

## The scenes

| scene | part | mode | notes |
|---|---|---|---|
| `particles` | 0x5b4bc (set-up 0x5b359) | A | notes-particles.md, notes-core.md 6.1 |
| `tunnel` | 0x5e143 | X | notes-tunnels.md 0 and 1, notes-core.md 6.2 |
| `voxel` | 0x63069 (set-up 0x62fad) | X | notes-voxel.md |
| `greetings` | 0x61640 | A | notes-texts.md 1 to 9 |
| `spotlight` | 0x675a5 | X | notes-tunnels.md 0 and 2, notes-core.md 6.3 |
| `credits` | 0x6a942 | A | notes-texts.md 1 to 9 (part 4's code at +0x9302) |
| `relief` | 0x6b3a4 (set-ups 0x6aff0, 0x6afb2, 0x6b34a) | A | notes-texts.md 10 to 12 |
