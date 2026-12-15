# Making of the Contrast remake

Contrast went straight to the executable, like the remakes before it, and followed the way of working in [../../docs/how-it-was-made.md](../../docs/how-it-was-made.md): decompile every routine, model it in Python against the original running in an emulator, then port it and compare the port with a capture of the original.

## Loading the program

`CONTRAST.EXE` is a Watcom C program bound to DOS/4GW, in the LE format, without compression. `re/unpack.py` finds the program's own MZ stub behind the extender (the last MZ header whose `e_lfanew` points at an LE header), loads its two objects where DOS/4GW puts them (code at 0x10000, data at 0x30000) and applies the 32-bit fixups. The remake's `src/exe.cpp` does the same at start-up, in a few milliseconds. `CONTRAST.BIN` is a plain archive of 59 files with a table of names, offsets and sizes: GIF87a pictures, 768-byte palettes, `.cpl` shade tables, `.3dm` scenes and the sprites of part 6.

## Running it headless

The emulator harness is Vivid Experiment's with Contrast's addresses (`re/run_contrast.py`): unicorn runs the program at 100 million instructions per second of emulated time, without DOS or the extender, with the VGA, the timer chip, the interrupt controller and a Gravis Ultrasound emulated in Python. MIDAS 0.50a asks for the sound card in a menu on every start; the harness answers it with Enter. Its GUS device writes each voice's frequency and reads it back until it matches, so the emulated card answers register reads with the register's value. The capture holds 37,949 records, one per screen refresh, with the screen and the DAC, and beside them the music position at every player tick, every GUS register write, the GUS memory and a snapshot at every part; the whole demo took about three hours to capture. Each snapshot can resume the run at its part, so the decompiling of a part could start before the full capture had got there.

## Decompiling

Six scopes were decompiled in parallel from a shared brief ([`re/BRIEF.md`](../re/BRIEF.md)): the core (main, the clock, the archive, the GIF decoder and the shared helpers), the music (MIDAS's XM player and GUS device), the intro (parts 1 and 2), the 3D engine (the `.3dm` format, transforms, projection, lighting and the rasterizers), the 3D parts' own code (parts 3, 5, 7, 8 and 9) and the 2D parts (4 and 6). Each scope wrote its routines as pseudo-C with every constant into `re/notes-<scope>.md` and checked a Python model of them against the emulator: the twirl and the water against every frame of their parts (3,351 and 3,195 frames, bit-exact), MIDAS against every register write, the ball objects of part 6 against every third record of the capture (each record one model frame or a tear between two).

The core scope's clock was the key to the timing. MIDAS's timer runs the music player and a screen-synchronised interrupt on one timer chip; the interrupt comes just before each retrace and adds one to the demo's frame counter, and every part animates from that counter. Parts 2 to 8 wait for a sync command of the module (XM effect W) before they start or change section, and read it when their loops poll the music. With the timer modelled, the parts' first frames, their sections and every name of the credits fall on the capture's refreshes.

## Porting

The framework is Vivid Experiment's: the clock in screen refreshes, render targets, the palette texture and the offline modes. The new core library (`remake/src/contrast/`) reads the GIF pictures and palettes, and works out every part's records from the module's sync rows and the parts' end conditions (`timeline.*`).

Then the parts were ported from a shared brief ([`re/PORT.md`](../re/PORT.md)), in four groups: the music (MIDAS's player and GUS device on Vivid Experiment's GF1 model), the intro (the twirl and the water), the 2D parts (the metaballs and the ball objects) and the 3D engine with its five parts. `tools/test_music` matches all 163,462 GUS register writes, the GUS memory and all 37,928 music positions of the capture. Each part was compared with the capture in side-by-side sheets and crops (`remake/tools/compare.py`), checked for seeking (frames rendered after a seek forwards and after a seek backwards are identical) and timed at 2560 × 1920: a median of 3.0 ms per frame for the whole demo on an integrated GPU.

## The redraws

The maintainer asked for redraws after the port was done. Eleven pictures were redrawn with ChatGPT in five conversations, following [../../docs/redrawing-pictures.md](../../docs/redrawing-pictures.md); [`remake/art/README.md`](../remake/art/README.md) has the prompts and the fits.

- **Lettering in groups.** The logo and the four credit names share a typeface, and so do the three last words, so each group went in one upload (`remake/tools/align_art.py --upload intro` and `end`) and came back in one style; the tool fits each picture on its own in its part of the redraw. All eight came back right at the first attempt, every letter within a fraction of an original pixel (detail correlation 0.994 to 0.999).
- **Keeping the outline.** At first the letters of parts 1 and 2 were drawn as clean coverage. Over the bright parts of the twirl they almost disappeared: in the original the letters' anti-aliasing against black is drawn opaque, so the letters have a thin dark outline over the effect. The remake draws that outline from the redraw, opaque within 0.6 original pixels of a letter.
- **The greetings** were uploaded on the file's own blue, which the tool turns into alpha.
- **The painting and the background** came back faithful at the first attempt and were given the original's colours (`--match`). For the background ChatGPT offered two versions; the first keeps the shapes better.

## The upscales

After the redraws, the maintainer looked at the twirl at 1920 pixels wide and found it blotchy: its texture is 256 × 256 in 256 colours, and at the screen's edges the tunnel enlarges one texel to about 50 output pixels. The maintainer then asked for every texture to be upscaled, in this remake and in every remake to come. `remake/tools/upscale_art.py` (Inside's, with Contrast's files) upscales 27 pictures 4× with Real-ESRGAN in about 30 seconds on the CPU; [`remake/art/README.md`](../remake/art/README.md) lists them and how each part reads them.

- **One upscale per palette.** The twirl shows its texture through seven palettes that recolour each entry on its own, so the detail of one palette's upscale cannot be carried to another; each palette has its own upscale. The 3D textures each have one palette, their part's.
- **A fitted colour gain.** The water's colour goes through a light table (`cpalcred.bin`) and four palettes. The remake keeps computing it from bump2's indices and adds the upscale's detail through a 3 × 3 colour gain per light level: the least-squares fit of what the table and the record's palette make of each of bump2's colours, refitted every refresh as the palettes fade and cross-fade (64 small fits of 4 × 3 numbers over the 243 colours bump2 uses).
- **Names in capitals.** The 3D materials name their textures in capitals (`SCENE2.GIF`) and the archive ignores case, so the upscales are looked up the same way; part 5 also uses `ref05.gif`, which the material list in the notes had missed.
- **No smoothing.** The twirl's flat colour patches come from its stage palettes. A bilateral filter before the upscale turned them into gradients, but also flattened the strands into smooth shapes that looked painted, so the upscales are made from the textures as they are.

## Decisions

- **Clock.** The remake's time is the screen refresh, as a fraction. Everything the original counts in refreshes is evaluated at that fraction; the trails of part 7, which feed each frame into the next, are stepped once per refresh as in the original and replayed from the part's start after a seek backwards.
- **Load times.** The remake loads every part in no time. Where a part's motion starts after its loading (part 1, part 9 and the last section of part 4), the remake keeps the load time measured in the capture, so their motion is the capture's. The other parts wait for a sync command, so their loading does not show.
- **Fades.** The original's fade routine moves each colour 1/64 of the way per step and never reaches the target; the parts stop at step 63 of 64. The remake's fades are continuous and stop at the same place, so a part's last frames have the original's colours and not the full picture's.
- **Stereo.** MIDAS 0.50a runs the GUS in stereo and puts every voice at pan position 7, so the right channel is 7/8 of the left. The remake keeps that balance.
- **3D.** The original sorts faces and maps textures linearly in screen space; the remake uses a depth buffer and perspective-correct mapping, with filtered textures and anti-aliased edges. The engine can also map them linearly, as the original does (`Draw::affine`), which showed where the two differ. The `.cpl` shade tables are a brightness from 2/34 to 33/34, which the remake evaluates continuously.
- **Tables.** Where a table is a formula (the twirl's tunnel, the water's plane, the metaballs' falloff), the remake evaluates the formula per pixel. The integer rounding that made the twirl's speckled ring and the water's depth bands is gone.
- **Pictures.** The pictures that the parts draw as they are (the logo, the credit names, the greetings, the painting, part 6's background and the last words) are redrawn at high resolution; textures, maps and sprites that the parts read through tables get 4× upscales, and the parts still compute every colour from the original's indices.
