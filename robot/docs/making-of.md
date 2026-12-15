# Making of the remake of You Am I You Am The Robot

You Am I You Am The Robot is Orange's intro after The Sea Robot of Love, and its remake is built on that one's. The two programs share much of their code, so the work started from okean's tools and framework and went straight to the executable. [../../docs/how-it-was-made.md](../../docs/how-it-was-made.md) describes the general way of working.

## Unpacking

`RELIGION.EXE` is packed with Rob Northen's ProPack, the same packer and stub as `KORSO2.EXE`, so okean's unpacker worked with only its names changed: it runs the packer's own stub in the unicorn emulator, decodes the stream with an independent Python decoder, and checks that both give the same 451,582 bytes (`re/unpack.py`). Inside is the same build of Tran's PMODE, byte for byte, and one 32-bit assembly program. Comparing it with `KORSO2.EXE` showed what is shared: the module player and its GUS driver are okean's, moved by about 175 KB, with one effect added and two instructions changed; every part has its own copy of okean's retrace timer; the parts are new. The music module, an 8-channel MOD, sits inside the program as a file.

## Running it headless

`re/run_robot.py` is okean's harness with the new addresses: one 32-bit CPU in unicorn, PMODE's few services answered in Python, models of the VGA, the timer chip, the keyboard and the Gravis UltraSound, and interrupts that nest as on real hardware (the player still waits inside its timer interrupt for the card's volume ramps). The program asks two questions in text mode; the harness holds the key "1" through both (GUS, no looping). The whole intro took about 25 minutes to capture: 14,857 records, one per screen refresh, with every GUS register write, the GUS memory, the music position of every record and snapshots where each part starts.

The capture showed the first difference from okean at once: the intro runs in two screen modes of its own. Four parts use a 320 x 200 mode at 59.46 Hz (808 x 524 dots at 25.175 MHz), three a 320 x 240 mode X at 59.71 Hz (800 x 527 dots), and every part locks its timer to its mode's refresh. So a refresh is not one fixed length of time, and the remake's clock had to follow the modes.

## Decompiling

Six scopes were decompiled in parallel from a shared brief ([`re/BRIEF.md`](../re/BRIEF.md)): the core (main, the start-up tables, the timer, the clocks, the text printer and the font), the music, and four groups of parts (the particles; the two tunnels; the voxel landscape; the greetings, the credits and the relief). Each wrote a notes file with pseudo-C and every constant, and Python models that reproduce the capture. Every part's frames came out byte for byte from the part's starting values and its callback count, and the music model reproduces all 135,349 lines of the GUS register log and the GUS memory.

What came out:

- **The music decides when the parts change.** Every part ends at a music position (the last one when its fade-out has turned the master volume down to 0), and the next one's first callback follows after its set-up and its timer calibration. The core scope worked out the rule for every change; three of the six exits come one refresh later than the rule alone gives, because the exit row's own tick (an order start with many new notes) keeps the CPU in the GUS interrupt across the retrace, so the main loop misses it.
- **The capture lost two music ticks** to the emulator: at the starts of the greetings and the credits it delivered a held GUS interrupt only at the next overflow, and the card lost that one. The music scope showed that a real PC keeps them. On a PC's timing, though, the credits start a refresh earlier and two overflows fall into their timer calibration, so one is lost there anyway: the remake's song is one tick ahead of the capture's from 127 s on.
- **The particles are a chaos game.** 5,600 particles step through an iterated function system in wrapping 32-bit integers, the map's coefficients driven by the sine table, then morph to points sampled from the Orange logo.
- **The tunnels are two different ones.** The second part folds a cosine tunnel and flashes a word list; the fifth lights a smooth tunnel through a spot map that main builds at start-up.
- **The voxel landscape is generated** by midpoint displacement from a fixed seed, textured with the one hand-made texture in the program, a 64 x 64 rock, shaded by the slope through a table of nearest palette colours.
- **The greetings boil.** Their brown texture is random dots blurred twice, and every frame each 4-pixel block jumps a pixel at random and the result is averaged in time.
- **The last part is a bump map**: the Orange logo, blurred, as the height over a plasma of four cosines, lit through an environment map in grey, coloured by gains that drift.

## Porting

The framework is okean's, with the record clock rewritten for the two modes. `src/schedule.cpp` computes from the song when every music tick is served (the GUS timer's grid, the ticks the parts' calibrations hold and lose) and when every part starts and ends, from the parts' exit rules and the time the player's interrupt handler holds the CPU, which the music port measures from its model of the card. It gives the capture's part changes, except where the capture's two lost ticks moved them by a refresh. The music port reproduces the capture's register stream, GUS memory and positions exactly.

Five scopes ported the parts at the same time from a shared brief ([`re/PORT.md`](../re/PORT.md)): what a part steps once per refresh is stepped per callback and blended within a refresh, what the original computes per pixel at 320 x 200 is evaluated per output pixel, and every part was compared with the capture record by record (`--capshots` renders the frame a capture record shows). Some findings on the way:

- **The tunnel table has no seam.** The notes' formula for main's tunnel table left the angle 1.7 steps short of a full turn straight down from the centre. Comparing it with the table itself showed that the ring plotter reads x at an index that wraps a quarter turn later than y's, which closes the turn; the remake's formula has that offset and the notes were corrected.
- **The greetings' blur is not a Gaussian.** A Gaussian of the same variance looked flatter than the capture; the original's in-place recursive average, evaluated in floating point with its truncation's average loss subtracted, matches the capture's contrast and grain.
- **The landscape's colours come from the shade table.** A first version computed the colour as texture times light, clamped to the palette's range: its brightness matched the capture, but its colour variation was two thirds of the original's, because the table's nearest palette colours pull the rock towards grey-green, pink and red-brown. The remake now reads the table the part builds, at the continuous light, and the patches are back.
- **The relief's plasma is a set of integrals.** The original adds four cosines of drifting phases pixel by pixel through an integer table; the remake evaluates the same sums as integrals per output pixel, one of them through a Bessel expansion, with the table's mean kept because the clouds' shapes depend on it.
- **The particles' trails are stateless.** The original's trail buffer is feedback from frame to frame; the remake sums the last 20 frames with the same weights, each drawn at its own time, so seeking needs no history.
- **The capture lost one callback**, at refresh 3038 in the first part (the emulator's interrupt timing); `--capshots` pairs that part's later records one callback back.

## The redraws

The intro has three hand-made pictures, all by der piipo. The font, 55 characters with four levels of anti-aliasing, and the Orange logo were redrawn with ChatGPT's image generation from the original pixels, each in one attempt (`remake/tools/align_art.py` makes the upload and fits the redraw onto the original, glyph by glyph or letter by letter). The rock texture is read through the voxel part's shade table, so it was upscaled four times with Real-ESRGAN instead, which keeps every texel in place. [`remake/art/README.md`](../remake/art/README.md) has the prompts and the fits.

## Decisions

The main ones:

- **Clock.** The remake's time is the record, as a fraction, on the intro's own grid of refreshes in its two modes. The parts' motion is evaluated at the fractional callback count; nothing replays the capture.
- **A real PC's timing.** The music ticks and the part changes follow what a PC does, not the emulator's delays, so the last three parts start one or two refreshes earlier than in the capture.
- **One frame per refresh.** The original misses a retrace now and then, and its last part draws only every second refresh and tears; the remake draws every refresh.
