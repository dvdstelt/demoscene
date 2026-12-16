# Making of the Hyperventilation remake

Hyperventilation went straight to the executable, like the remakes before it, and followed the way of working in [../../docs/how-it-was-made.md](../../docs/how-it-was-made.md): decompile every routine, model it in Python against the original running in an emulator, then port it and compare the port with a capture of the original.

## Loading the program

`HYPER.exe` is a Watcom C++ program packed by PMODE/W 1.33: the extender's stub and kernel, then a `PMW1` program whose two objects and fixups are compressed. `re/unpack.py` decompresses them with a Python port of the extender's decompressor, checked against the extender's own code run in unicorn, loads the code at 0x400000 and the data at 0x450000 and applies the 15,396 offset fixups. The remake's `src/exe.cpp` does the same at start-up and checks the result by hash. `Hyper.dat` is an archive the program calls "(B)ZIP": a table of 104 names, offsets and sizes, every file stored as it is: PNG pictures (one BMP), 3D Studio scenes and a few files the demo does not use.

## Running it headless

`re/run_hyper.py` is Contrast's runner with Clone's VESA: unicorn runs the program at 300 million instructions per second of emulated time, without DOS or the extender, with PMODE/W's DPMI and DOS services, VBE 2.0 with a linear frame buffer and the 320 × 240 modes, the timer chip, the interrupt controller and a Gravis Ultrasound emulated in Python. The demo asks for a video mode in a text menu; the harness answers '1' (32-bit colour). The 320 × 240 modes are line-doubled 640 × 480 modes, so the screen refreshes at 59.94 Hz, not at the VGA's usual 70 Hz.

The capture holds 11,588 records, one per screen refresh, with the 320 × 240 screen, and beside them the music position, the script position and the part's counters at every refresh, every GUS register write and snapshots of the machine at every part's start-up (`--snap-script`). A scope's agent resumes at a snapshot and installs its own hooks (`--hooks`) to dump what its routines compute.

## Decompiling

Eight scopes were decompiled in parallel from a shared brief ([`re/BRIEF.md`](../re/BRIEF.md)): the core (main, the clock, the main loop and its script, the archive, the picture loaders and the video class), the music (MIDAS 0.7 beta 1's XM player and GUS device), the 3D engine (the 3D Studio loader, the keyframer, the camera, lights, particles and flares), the rasterizer (the polygon fillers and the sprite blits), the writer (the layer of photographs, cards and effects over the parts), two scopes of 3D parts and the 2D parts. Each scope wrote its routines as pseudo-C with every constant into `re/notes-<scope>.md` and checked a Python model of them against the emulator (`re/models/<scope>/`): the music against every register write, forcemap's picture against the capture's pixels, metamap's metaball field and particle emitter against a dump of the original's memory.

The core scope's clock set the timing. MIDAS 0.7 runs a screen-synchronised timer: an interrupt at line 490 of each 525-line refresh adds one to the demo's refresh counter. The main loop draws one picture per iteration, waits until the counter has moved, and after each frame runs the script entries whose song position the music has reached. Every part animates from its own counter (iterations since its start-up), so the whole demo follows the music.

## Porting

The framework is Contrast's in true colour: the clock in screen refreshes, render targets and the offline modes, without the palette. The new core library (`remake/src/hyper/`) works out every part's records from the script and the song's positions (`timeline.*`), and the framework draws the writer's layer and the end of frame over every part (`overlay.cpp`, `writer*`).

The music (MIDAS 0.7 beta 1's XM player and GUS device, on the GF1 model of the earlier remakes) came first: `tools/test_music` matches all 124,540 GUS register writes, the GUS memory and every music position of the capture.

Then the parts were ported from a shared brief ([`re/PORT.md`](../re/PORT.md)) in two rounds. First, in parallel: the writer's layer and the end of frame, the four 2D parts (forcemap, holemap, mulju, mefis) and the 3D engine with space2 and room3. Then four groups on the engine: dmoykk2, hallu and piikit2; meta1 and metamap; fil and blob; ball2 and tvfin. Each part was compared with the capture in side-by-side sheets and crops (`remake/tools/compare.py`; `--no-overlay` draws a part without the layer over it, to compare it with its Python model), checked for seeking and timed at 2560 × 1920.

- **The lights' reach.** room3's pillars stay dark in the original. The engine's test for which lights reach a mesh sums x² + y² + x² (z is left out, x is counted twice); with that distance the model's vertex colours match the original's, and the remake keeps it.
- **The engine's first users.** blob was the first part with the bump-displaced environment map, and tvfin the first with the screens that show the previous frame; both were checked against hooked runs of the original (its drawn polygons for blob, a captured previous frame fed to tvfin's screens). tvfin draws its screens by rendering the previous frame at the screen's size, five levels deep; the writer's blur and line jitter assumed a full-size frame and left the smaller screens dark until their copies were given the frame's own size.
- **A sprite that the model flattened.** hallu's comets looked like strings of bubbles: Real-ESRGAN had turned the 16 × 16 particle sprite, a cone, into a flat disc with steps. That sprite is interpolated instead.

## The capture's frame clock

At first the remake modelled a machine that draws a picture at every refresh. The original draws one whenever the previous one is done, and in the capture the heavy parts drew between 0.56 and 1.0 pictures per refresh. Everything the original steps once per picture therefore ran at another speed than in the capture: metamap's balls moved 1.8 times faster, holemap's camera ended 57 degrees ahead, and the particles and the writer's random picks drifted, so the writer had to be re-seeded with seeds measured at every part start. Half the part starts were also a record off, because the original reads the song's position after each picture, not at each refresh.

The other remakes replay their capture's frame steps where this matters (Inside's intro and water, Paper's flock, JIZZ's phases), and so does this one. A hook in the emulator logs every pass of the main loop (`re/models/core/hooks_clock.py`): the refresh counter it saw, the instant of its position read and the record from which the capture shows its picture. `remake/tools/frame_steps.py` checks the log against the capture and writes the 9,734 passes into `remake/src/hyper/frame_steps.h`, as values measured from the capture. The timeline runs the script in these passes, so all 19 runs start on the capture's record with its counters; what the original steps per picture is stepped at the same passes and blended between them; and the parts and the writer share one rand() sequence from the capture's seed, which matches the capture's at every pass. The mean difference from the capture over 95 records fell from 9.3 to 4.6.

With the balls in the right places, one difference was left in metamap: long texture streaks that radiate from a point, where the capture shows the texture's swirls at an even scale. metamap's start-up sets a flag in the metaball object that makes the texture's v run up the blob instead of around the x axis, and the port had missed it. The fine surface now also takes its texture coordinates from the original's coarse triangles, so the pole that remains looks as small as in the original.

## The redraws

Twenty-seven pictures were redrawn, all but one with ChatGPT, following [../../docs/redrawing-pictures.md](../../docs/redrawing-pictures.md); [`remake/art/README.md`](../remake/art/README.md) has the prompts and the fits.

- **Photographs.** Most of what the writer shows are scanned photographs of ABBA, at 320 × 200 in true colour. ChatGPT redrew eleven of them faithfully at the first attempt ("a sharp, detailed photograph of exactly this picture"), and the out-of-focus one when asked to keep it out of focus. It refused one (`Abba41-2.PNG`); that one was redrawn on Comfy Cloud with Qwen-Image-Edit, where the version without a style reference kept every person and fold in place but turned the cream wallpaper blue, because the prompt had described it wrongly. `align_art.py --colours` now takes the colours from the original below the scale of 1.5 original pixels and keeps the redraw's detail above it.
- **Lettering.** The credit names share a stencil-like typeface, so they went in one upload and came back in one style. The first attempt had strokes far too thick, with drips; the second was too thin and stair-stepped; the third, which asked for a stroke width between the two and the stencil breaks, was kept.
- **Label tape.** The titles and the credits' cards are photographs of embossed label tape. They were asked for as photographs, and came back right at the first attempt.
- **Not redrawn.** The cards with lines of songs are not given to an image generator: the project does not reproduce lyrics. The remake draws them smooth from their own pixels. The noise frames keep their grain.

## The upscales

`remake/tools/upscale_art.py` upscales 41 textures and maps 4× with Real-ESRGAN: the 3D scenes' textures and environment maps, the flare sprites, the 2D effects' textures, the field warps' textures and the bump map. The parts still compute every colour from the original's texels and add only the upscale's detail.

## Decisions

- **Clock.** The remake's time is the screen refresh of the capture, as a fraction: record k is on screen from program time (k + 1) / 59.94 s, and music time 0 is record 431. Each part's counter is evaluated at that fraction; what the original steps per picture follows the capture's pictures.
- **Pictures.** The photographs, the painting, the titles and the credits are redrawn; the cards with lines of songs are drawn smooth from their own pixels; textures, maps and sprites that the parts read get 4× upscales, and the parts still compute every colour from the original's texels.
- **Grids and tables.** Where the original computes a 2D effect at the corners of 8 × 8 blocks or looks a shade up in a 64-level table, the remake evaluates the function at every pixel and the shade as a continuous value. Mefis's halftone dots keep the original's cell size: they are the part's grain.
- **3D.** The engine draws with a depth buffer, perspective-correct filtered textures, multisampled edges and continuous shades and fog. The metaballs are smooth surfaces on a finer grid.
