# Hyper: main, clock, script, files, pictures and video (core scope)

Main (0x400034), the clock (MIDAS's display-synchronised timer and the refresh counters), the main loop and the script, the sync values, the part helpers, keyboard, `delay`, `rand`, the progress display, the archive and the file routines, the picture decoders and `beBITMAP`, the zlib inside, the video class `beVESA` (vtable 0x4531f4) and its end of frame, and a code map of the whole program. The timeline of the capture is in [PARTS.md](PARTS.md).

Models and tools are in `models/core/` (README there). All addresses are in the unpacked image (`unpacked/hyper_img.bin`, base 0x400000). Floats are single precision unless noted; the FPU runs with control word 0x1c7f during the demo (24-bit precision, rounding toward zero), so every `fistp` truncates.

## Summary for the remake

- **One picture per main-loop iteration.** Main waits for the refresh counter [0x45dba0] to change, calls the part's frame routine, which draws a 320 x 200 picture into a 32-bit buffer (0x00RRGGBB), the engine's end of frame applies the frame-wide effects and copies the picture into one of three VESA pages, and the page is shown from the next retrace. Then the script entries that are due run. The 320 x 200 picture sits in a 320 x 240 mode with 20 black lines above and below; the remake shows the 320 x 200 picture at 4:3.
- **Time.** The counters count screen refreshes (59.94 Hz in the capture, the line-doubled 640 x 480 timing of the 320 x 240 VESA modes). [0x45dba0] counts from the start of the music, [0x45db9c] from the moment the current part set its routine; [0x498944] = refreshes since the last iteration x (1/70) is the parts' "seconds". The music runs on its own clock in the same timer interrupt (one player tick about every 21,933 PIT clocks = 18.382 ms, speed 3, tempo 136; notes-music.md has the exact tick times). The script runs by music position (order x 64 + row).
- **Time 0.** Take t = 0 at the display start of record 431 of the capture (program time 432 / 59.94048 = 7.20715 s), the moment `sheet.py` and `frames2mp4.py` already use: the first record with a music position. Then: the first player tick of the song is at t = 0.01889 s, the tick that plays order 0 row 0 at t = 0.05565 s, [0x45dba0] becomes n at t = (n - 0.0667) / 59.94 s, and the picture drawn in the iteration that saw [0x45dba0] = c is on screen from t = (c + 1) / 59.94 s if the part keeps up with the refresh (otherwise later). Details in "The clock".
- **Length.** 15 effects in 19 runs from 0:00 to 50:60 (hallu, piikit2, mefis and ball2 run twice; PARTS.md). The script's last entries run at 50:60 (record 11,582, t = 186.02 s): the last part ends, the routines are cleared and the end marker leads to shut down (`delay(100)`, text mode in period 11,588, t = 186.12 s). From record 11,434 (50:16, t = 183.57 s) the screen is a white fade with a lyric card that no longer changes. The capture's model machine calls a frame routine 9,729 times in the 11,150 refreshes from 0:00 to the end.
- **Frame-wide effects** (end of frame 0x40c6fc, in this order): a horizontal box blur of random radius (the sync values 0x10 .. 0x1f and the script's 0x401210 start it), a saturating add of a white level to R, G and B (flash: 0x4011d0 / 0x4011e4 from the script, decaying by 0.96 or 0.8 per refresh; plus a scene's brightness offset), and a vertical line jitter (each line shows a random nearby source line; 0x401260 from the script). Also a camera "zoom pulse" for the next frame (field of view x 1 - 0.004 (0.1 z)^2). All three are driven by counters that drop by the refreshes elapsed, and blur and jitter use `rand()`.
- **Random numbers.** `rand()` is Watcom's LCG; `srand(time(0))` at start-up. In the capture the seed is 0x3582a201 (13 June 1998 12:00:01 local time, EST5EDT); one `rand()` (the loading message) happens before the music starts. The end of frame calls `rand()` once per frame while the blur runs and 200 times per frame while the jitter runs, so the parts' random sequences depend on how many frames were drawn: the original is not reproducible frame by frame, even on one machine.
- **Pictures.** All pictures are PNG (8-bit palette or 24-bit RGB) except `lens.png`, which is a BMP. The loader gives 8-bit pictures as indices plus 256 palette entries 0x00RRGGBB, and 24-bit pictures as packed B, G, R bytes; the parts convert the 24-bit ones to 32-bit B, G, R, 0. No transparency, no gamma: the decoded pixels equal any PNG decoder's output (checked for the 43 writer pictures). The remake can read the files with stb_image.
- **The "top secret" video mode does not exist**: 'S' in the menu only prints a joke message. The video modes differ only in the final pixel conversion (32 / 24 bits exact, 16 / 15 bits by truncation to 5:6:5 / 5:5:5); the remake renders the 32-bit picture.

## Main (0x400034)

1. 0x4097d0: three 4096-entry tables for fast float maths, indexed by 12 mantissa bits (0x48c140: mantissa and exponent offset of 1/x; 0x490140: 1/sqrt(x); 0x494140: sqrt(x), for x in [1, 4)); engine and raster scope.
2. Prints the banner (0x450004, " Byterapers inc. - ..."). Command line: `-c` sets [0x45db90] = 1 (manual sound set-up), `-pos N` sets [0x45db94] = N (`atoi` 0x40eb95).
3. Registers the exit handler 0x4012d4 (0x409ac0, `atexit`-like). Allocates the 1 MB "Temp" buffer (0x409c20(0x100000): pointer [0x4981c8], size [0x4981cc]; 0x409c8c(n) returns it or fails with "not enough temporarily memory.").
4. Opens `hyper.dat` (0x409cb0, below), 0x40a42c (MIDAS start-up), `srand(time(0))` (0x40b14d, 0x40b1a6).
5. Sound: without `-c` prints " Autodetecting soundcard... (use -c for manual configuration)." and calls 0x40a4c8 (MIDAS autodetection); if that fails, or with `-c`, the set-up menus 0x40bccc (`mconfig.c`).
6. FPU: 0x40c010 saves the control word in [0x4982e8] (restored at exit by 0x40c038) and sets rounding toward zero (`or 0xc00`); main then clears the precision bits (`and 0xfcff`: 24 bits). Several parts set the same again (0x402fda, 0x404470, 0x407dc0).
7. Engine: `new` 0x68 bytes, constructor 0x40c18c (the video class, below) → [0x45db60]. The flare and particle system: `new` 0x40, 0x40db00(engine) → [0x45db64] (engine scope).
8. The loading message: 0x40e4a0(engine, [0x454d1c + 4 * (rand() % 3)], 0x12): "Adjusting moon position:", "Downloading porno:" or "Filtering ground radiation:" with an 18-step bar. The capture's seed gives the first.
9. The flare system loads `glow.png` (0x40e290), `lens.png` (0x40e244), `particle.png` (0x40e2dc), then progress step 1.
10. The 17 initialisers, each followed by a progress step (NOTES.md has the files each loads): 0x40659c, 0x405030, 0x40409c, 0x401ea0, 0x403dd0, 0x40213c, 0x401390, 0x402e00, 0x404af4, 0x406270, 0x408020, 0x408540, 0x40727c, 0x4079d0, 0x404350, 0x407c90, 0x408b60.
11. Keyboard: `new` 1 byte, 0x40e740 installs the IRQ 1 handler 0x40e7d0 → [0x45db6c] and [0x4988d0].
12. The menu (below). Then `delay(500)`, engine vtable +0x04 (set mode: edx = 1, the 320 x 240 entry of the mode table; ebx = bits), 0x40e370 (flare system: sizes for the mode), [0x45db88] = engine vtable +0x6c(0) = 0 (no "immediate" retrace callback), `delay(2000)`.
13. MIDAS: [0x45dbcc] = `MIDASgetDisplayRefreshRate()` (0x40a408 → 0x41dff0, measured with the PIT; 59,940 mHz in the capture; 0 is replaced by 0xe86c = 59,500), `MIDASinit` (0x40a4e4), `MIDASloadModule("hypermmx.xm")` (0x40a94c) → [0x45db8c] (failure: fatal, with the Finnish message at [0x454d28] and an English one), `MIDASsetTimerCallbacks(rate, 1, preVR 0x400e80, immVR 0, inVR 0x400e94)` (0x40a7fc → `tmrSyncScr` 0x41e2e4: preVR in [0x56a7a0], immVR in [0x56a78c], inVR in [0x56a784]), `MIDASplayModule(module, 0)` (0x40aa44; the play handle stays inside MIDAS), `MIDASsetMusicSyncCallback(0x400d2c)` (0x40b108), [0x45db68] = 1 (a module plays).
14. With `-pos N`: `MIDASsetPosition(N)` (0x40b01c), and the script index skips every entry with order < N without running it (so the parts set up by earlier entries are missing: a debugging aid).
15. 0x40e584 sets [0x455a78] = 3; [0x45dba4] = 0; the main loop.

### The menu (0x40031d .. 0x4004e0)

Prints " Select your favourite video mode:" and "1. 320x240x32b", "2. 320x240x24b", "3. 320x240x16b", "4. 320x240x15b", "S. Top secret videomode", "0. Textmode". Loop: wait until the keyboard handler's "any key" byte [0x498810] is set; then by the pressed-key table (0x498818 + scan code): '1' → 32 bits (" Using 320x240x32bits mode."), '2' → 24, '3' → 16, '4' → 15; 'S' prints "Cannot find secret mode! (maybe it's too secret)" once per press (a latch in edi) and goes on waiting; '0' or Esc → shut down (0x4012d4) and return 0. There is no secret mode anywhere in the program.

### Shut down (0x4012d4)

If a module plays ([0x45db68]): stop it (0x40a838) and free it (0x40abe8); `MIDASclose` (0x40acf8, 0x40a688); `delay(100)`; [0x45db88] = 0, [0x45db60] = 0; 0x4012bc (clears the part routines); the engine's destructor (vtable +0x00 with 2: prints "'Vittu mullon paha olo.'", restores text mode); restores the FPU control word (0x40c038); frees Temp (0x409c68); closes the archive (0x409dcc); the flare system's destructor (0x40dcfc); deletes the keyboard object (0x40e79c restores the old IRQ 1 vector). Reached from the main loop (end of script or Esc), the menu, and through the exit handler after a fatal error.

### Unused copies

0x4009a0 (the main loop), 0x400d5c (a script runner that returns a count), 0x400eec (the initialisation and progress steps) and 0x4011a0 / 0x4011b8 (vtable +0x80 with 0.96 / 0.8: a black flash) and 0x4011f8 (zoom pulse 140) are never called; main has its own inlined copies of the first three.

## The clock

### MIDAS's display-synchronised timer

`tmrSyncScr` programs the timer chip so that one interrupt comes just before every vertical retrace, and the music player's ticks are counted down in the same chip. With rate = 59,940 mHz: the refresh period is 1,193,182,000 / rate = 19,906 PIT clocks; the screen interrupt fires 965/1000 of it after the last retrace start ([0x56a76c] = 19,209 clocks), 697 clocks (about 18 lines) before the retrace. The interrupt routine 0x41db58 (state [0x56a764] = 2, screen interrupt):

1. waits until the display is not in a retrace, calls preVR (0x400e80);
2. waits for the retrace start (bit 3 of port 0x3da), calls immVR (none here);
3. reprograms the PIT (0x41d92c: the next interrupt is the nearer of the player countdown [0x56a7a4] and the next screen interrupt [0x56a760]; state 1 if the player comes first), acknowledges or chains the BIOS timer;
4. runs every player tick that fell due (while [0x56a7a4] < 0: 0x41da90 (the sound device's play, then each registered music player, `gmpPlay` 0x41f28c), [0x56a7a4] += [0x56a794]);
5. calls inVR (0x400e94).

A player interrupt (state 1, 0x41dd83) runs one tick between two screen interrupts. The tick period [0x56a794] = 21,933 PIT clocks (1,193,182 x 2.5 / 136: tempo 136), 54.401 ticks per second.

preVR 0x400e80: calls [0x45db88] if set (never: it stays 0).

inVR 0x400e94: `[0x45db9c]++; [0x45dba0]++; [0x45dba4]++;` engine vtable +0x84 (0x40d67c, an empty function: the page flip is not here); calls the per-refresh routine [0x45dbb4] if one is set.

The music callback 0x400d2c (called by the player when the song gives a sync value, in the timer interrupt): `[0x45dbc8] = value; [0x45dbc0] = [0x45dba0]; [0x45dbc4] = 1;` only the last value before main looks is kept.

| counter | changes | meaning |
|---|---|---|
| [0x45dba0] | +1 in inVR, at the retrace start | refreshes since the timer callbacks were set, just before the music started |
| [0x45db9c] | +1 in inVR; 0 when a part sets its routine (0x40128c, 0x40129c) | refreshes since the part started (when hallu, piikit2 or ball2 is set up again, its counter counts from its first start, the time in between included: PARTS.md) |
| [0x45dba4] | +1 in inVR | same as [0x45dba0]; only main's dead row-length code reads it |
| [0x498948] | at each iteration's start | refreshes since the previous iteration (1 when the part keeps up) |
| [0x498944] | same | [0x498948] x 0.0142857143 (1/70, double constant 0x45024c): the parts' seconds |
| [0x45db78], [0x45db80] | at each iteration's start | music order position and row (from `MIDASgetPlayStatus`) |
| [0x4988e4], engine +0x04 | end of frame | frames drawn |

### Measured in the capture

`models/core/events.py` logs every callback, player tick, frame routine call, end of frame, page flip and script entry with its refresh period and line (line 0 = first visible line; the retrace starts at line 490; record k of `full.*` is taken at the start of period k + 1). From runs at the start and from the snapshots f432 and f2236:

- preVR at line 471.6, inVR at line 490.0 of every period: the counters change at the retrace start.
- Main wakes up in inVR's period at line 490 (or at once, if the counter already changed while it drew), calls the frame routine; end of frame and `4F07` follow when the drawing is done (space2: line 286 of the next period; forcemap: line 297 to 344). The flip sets the display start at once (BL = 0), so the new page is shown from the next retrace: the picture drawn from the inVR of period p (line 490) is flipped in period p + 1, latched at that period's retrace and recorded in record p + 1 (taken at the start of period p + 2), if the part finishes within the period.
- So **record k shows the picture of the iteration that saw [0x45dba0] = R(k) - 1**, where R(k) is the ticks file's refresh2 column (and [0x45db9c] = refresh(k) - 1), when the part keeps up; when a frame takes longer, the record shows an older picture (refresh2 - 2 or less), and a picture that finishes after the next inVR but before the following retrace replaces its predecessor before that one was ever shown.
- Music start: `MIDASplayModule` runs during period 431 (record 430 has no music position, record 431 has order 0 row 0). The first player tick of the song is at period 433 line 69.4, then about one every 578.4 lines (21,933 PIT clocks; the timer counts from each retrace, and a tick that falls into the 697 clocks between a screen interrupt and its retrace comes just after the retrace: notes-music.md has the exact tick times). The song (`Hypermmx.xm`: speed 3, tempo 136; order 0 = pattern 45) plays row 0 at the third tick (period 435 line 176.3), where the song's first sync value (0x1c, effect W) calls the music callback; row 1 follows three ticks later (period 438 line 336.7). The first two ticks of a song do not play a row (MIDAS counts up to the speed first; music scope).
- The first iteration (inVR of period 432, [0x45dba0] = 1) has no frame routine yet: main calls the engine's end of frame on the empty buffer, then runs script entries 0 and 1 (0:00: space2's start-up and the writer). The first frame routine call is in the next iteration ([0x45dba0] = 2, [0x45db9c] = 1), shown in record 434.
- In program time (record k shown from (k + 1) / 59.94048 s): inVR n at (431 + n + 490/525) / 59.94048 s; the first song tick at 7.22604 s, row 0 at 7.26280 s. Relative to t = 0 at 432 / 59.94048 = 7.20715 s: [0x45dba0] = n from t = (n - 0.0667) / 59.94048, first tick t = 0.01889 s, row 0 t = 0.05565 s, picture of iteration c on screen from t = (c + 1) / 59.94048 when the part keeps up. Tick j of the song (j = 0 the first) is at about t = 0.01889 + j x 21,933 / 1,193,182 s (0.0183819 s; the exact times, a little later on average, come from the timer model in notes-music.md); at the start (speed 3) row r of order 0 is read at tick 2 + 3r. The song changes speed and tempo in orders 33 and 34 and order 0 has only 32 rows (pattern break), so other positions come from the music scope's player or from `full.ticks`.
- The music position an iteration uses is read at its start, **before** the wait: in practice just after the previous iteration's flip, while the part keeps up some 200 lines before the inVR. A row reached by a tick between that read and the inVR is seen one iteration later. The script entries an iteration runs come after its frame, so their effect is drawn from the next iteration on. In the capture: the row 1:00 arrives at period 541 line 91; the iteration that read it (started 542 line 93) runs entry 2 after its frame (543 line 230), and the next frame is the first with the effect. Because these reads depend on how long frames take, the original's script effects can come one refresh earlier or later on another machine. The remake takes every pass's read instant from the capture (`full.clock`, made with `models/core/hooks_clock.py`; `remake/src/hyper/frame_steps.h`), so its entries run in the capture's passes.

### Time base summary for the parts

A part sees: [0x45db9c] (refreshes since its routine was set, integer), [0x45dba0], [0x498948] / [0x498944] (refreshes and 1/70 "seconds" since the last frame), and the music position. On a 59.94 Hz screen the parts that integrate [0x498944] run at 59.94 / 70 of the speed their authors intended; the capture and the remake take 59.94 Hz.

## The main loop (0x4004e4 .. 0x400660) and the script

```c
edi = [0x45dba0];                      // at entry
for (;;) {
    if (key[0x01]) break;              // Esc ([0x498819]); '0' is not checked here
    MIDASgetPlayStatus(&st);           // 0x40afac -> gmpGetInformation 0x41f2f0
    [0x45db78] = st.position; [0x45db7c] = st.pattern; [0x45db80] = st.row; [0x45db84] = st.syncInfo;
    if (st.row != [0x45dbac]) {        // dead: [0x45dbb0] is never read
        [0x45dbb0] = [0x45dba4] - [0x45dba8]; [0x45dba8] = [0x45dba4]; [0x45dbac] = st.row;
    }
    if ([0x45dbc4]) sync_handler();    // 0x4007af, below
    while ([0x45dba0] == edi) ;        // wait for the next retrace start
    [0x498948] = [0x45dba0] - edi;
    [0x498944] = (float)([0x498948] * 0.0142857143);
    edi = [0x45dba0];
    if ([0x45dbb8]) [0x45dbb8]();      // the part's frame routine (draws and calls end of frame)
    else engine->vtable[0x2c]();       // end of frame only
    pos = [0x45db78] * 64 + [0x45db80];
    while (script[i].order * 64 + script[i].row <= pos) {      // i = [0x45db98]
        switch (script[i].type) {      // jump table 0x400024
        case 0: script[i].routine(); break;
        case 1: script[i].routine(a1); break;
        case 2: script[i].routine(a1, a2); break;
        case 3: script[i].routine(a1, a2, a3); break;
        default: fatal("error in script!");
        }
        i++;
        if (script[i].routine == 0) { [0x45db70] |= 1; break; }   // the end marker (order 1000)
    }
    if ([0x45db70] & 1) break;
}
shutdown();                            // 0x4012d4
```

The script is 168 entries of 28 bytes at 0x453aa0 (`int order, row, type; void (*routine)(); int a1, a2, a3`), then the end marker. Several entries can run in one iteration; they run in table order. Other readers of the position: 0x407584 and 0x407f0e (parts).

## Sync values (0x4007af, table 0x400010)

Called at an iteration's start when the music callback left a value. `e` = refreshes since the value arrived.

```c
if ([0x45dbbc]) [0x45dbbc](v);                  // a sync hook: nothing sets it (0x4012bc clears it), always 0
if (v != -1) {
    e = [0x45dba0] - [0x45dbc0];
    switch (v >> 4) {                           // values < 0 or > 0x4f: nothing
    case 0: L = (v & 8) ? 45 : 20;  flash(9, L - e, L, v & 7);  break;          // 0x00 .. 0x0f
    case 1: n = (v < 0x1a ? 2 * v - 30 : 25 * (v - 26) + 20) * 4 - e;            // 0x10 .. 0x1f
            if (n > 0) { blur_and_zoom(n);                                     // 0x401210
                         if ([0x45db74]) engine->vtable[0x8c](n); }            // again the zoom pulse
            break;
    case 2: if (v < 0x2a) flash(10, 15 - e, 15, v - 0x1f);                     // 0x20 .. 0x29
            else          flash(10, 70 - e, 70, 25 * (v - 0x2a) + 20);         // 0x2a .. 0x2f
            break;
    case 3: flash(11, 50 - e, 50, v - 0x2f); break;                            // 0x30 .. 0x3f
    case 4: flash(12, 50 - e, 50, v - 0x3f); break;                            // 0x40 .. 0x4f
    }
}
[0x45dbc4] = 0;
```

`flash` is the writer's 0x4056d0 (eax = command 9 .. 12, edx = refreshes left, ebx = length, ecx = parameter; writer scope). Range 1 gives n = 8 .. 80 for 0x10 .. 0x19 and 80, 180, 280, .. 580 for 0x1a .. 0x1f; the song starts with 0x1c (blur 280 - e).

## Part helpers (0x4011a0 .. 0x4012d4)

| routine | does |
|---|---|
| 0x4011d0 | white flash: engine vtable +0x7c(0.96) (level 255, x 0.96 per refresh) |
| 0x4011e4 | white flash: vtable +0x7c(0.8) |
| 0x401210(n) | blur: vtable +0x90(n) (engine +0x1c = n); if [0x45db74]: zoom pulse vtable +0x8c(n) (engine +0x18 = n) |
| 0x401248 / 0x401254 | [0x45db74] = 1 / 0 (the blur also pulses the zoom) |
| 0x401260(n) | line jitter: vtable +0x74(n) (engine +0x20 = n) |
| 0x401274(f) | [0x45dbb4] = f, without resetting [0x45db9c] (never called) |
| 0x40127c(f) | the same as 0x40129c (never called) |
| 0x40128c(f) | [0x45dbb4] = f; [0x45db9c] = 0 |
| 0x40129c(f) | [0x45dbb8] = f (frame routine); [0x45db9c] = 0 |
| 0x4012ac / 0x4012b4 | return [0x45dbb4] / [0x45dbb8] (never called) |
| 0x4012bc | [0x45dbb4] = [0x45dbb8] = [0x45dbbc] = 0 |
| 0x4012d4 | shut down (above) |

Every part's start-up routine calls 0x40128c (with 0 or its per-refresh routine) and then 0x40129c(frame routine), so [0x45db9c] starts at 0 in the iteration that runs the script entry and is 1 (or more, if that iteration's frame was slow) in the part's first frame.

## Keyboard, delay, random numbers, progress

- **Keyboard** 0x40e7d0 (IRQ 1, installed by 0x40e740 with `_dos_getvect` / `_dos_setvect` 0x426fa2 / 0x426fd2, reference count [0x498898]): `c = inp(0x60); key[c & 0x7f] = !(c & 0x80); [0x498810] = !(c & 0x80); outp(0x20, 0x20);` the BIOS handler is not chained. key = 0x498818 (Esc [0x498819], '1' .. '4' [0x49881a .. 0x49881d], '0' [0x498823], 'S' [0x498837]).
- **delay(ms)** 0x40eb3a: busy loops calibrated against DOS's clock (int 21h 2Ch) by 0x40ea94 (loops per millisecond in [0x455ab0]).
- **rand** 0x40b182: `seed = seed * 0x41c64e6d + 0x3039; return (seed >> 16) & 0x7fff;` seed dword 0x4557f4. **srand** 0x40b1a6 stores the seed. **time** 0x40b14d: DOS date and time through `mktime` with Watcom's default time zone (EST5EDT, +4 h in June), seconds rounded up when the hundredths are 50 or more. The capture's clock 12:00:00 local gives seed 897,753,601 (0x3582a201; `models/core/seed.py` steps the generator back from a snapshot to confirm: 1 call before the music, 4,341 calls by record 3917).
- **Progress** (0x40e4a0 sets message [+0x54], steps [+0x58], done [+0x5c] = 0, phase [+0x60] = -1; 0x40e4b8(edx) draws): edx = 1 adds a step (phase 0); edx = 0 advances the phase and counts a step when the phase reaches 2 (not used: main always passes 1). Prints `" \xfe " message " ["`, then for each step `'o'` if done, the phase character from ".oO" at the current one, `' '` after it, then `"]\r"` in text mode. 18 steps: the flare system and the 17 initialisers.

## Files: the archive and the file routines

`hyper.dat` (0x409cb0, `ifstream`, opened with mode 0x101): a 16-byte header at 0x4981e4 (version 0x102, else "wrong bzip version."; magic "(B)ZIP", else "(B)ZIP file required."; count → [0x498238]), then count x 48-byte directory entries → [0x4981f4] (name, offset at +0x20, stored size at +0x28). `files.py` reads the same.

A file object (0x409ecc opens, 0x1020 bytes): +0x00 stream, +0x04 start offset, +0x08 bytes read, +0x0c directory index, +0x10 size, +0x14 flags (1 open, 2 in the archive), +0x18 / +0x1c buffer position / fill, +0x20 a 4 KB buffer. Open:

1. the archive, by name without regard to case (`stricmp` 0x41d817);
2. the disk: the name as given, then `"data/" + name` (0x40a040);
3. if the name has at least 5 characters, its last three replaced by "png", and steps 1 and 2 again;
4. fatal "error while reading file '...'".

So a file in the archive wins over a file on disk. Readers: 0x40a1f4 byte, 0x40a240 n bytes, 0x40a260 int32, 0x40a27c float, 0x40a298 int16 (the upper 16 bits of the result are not cleared), 0x40a320 size, 0x40a18c the whole file into `malloc`ed memory. The module is loaded by MIDAS from disk (`hypermmx.xm` next to the program), not from the archive.

Fatal errors: 0x409bb4(msg, msg2) prints "BE: FATAL ERROR:" and exits with 255; 0x409ae0 "unable to allocate memory." / "undefined file error."; 0x409b48 "error while reading file '...'". `operator new` 0x40c049 retries through a new-handler; `malloc` 0x418bf3, `free` 0x418bf8, `operator delete` 0x40ebec.

## Pictures

### beBITMAP

| offset | field |
|---|---|
| +0x00 | width |
| +0x04 | height |
| +0x08 | width x height |
| +0x0c | type (table 0x455bf0) |
| +0x10 | bits per pixel |
| +0x14 | pixels (rows top to bottom, no padding) |
| +0x18 | palette: 256 dwords 0x00RRGGBB (bytes B, G, R, 0) for palette types |
| +0x1c | allocation mode (1 = pixels on a 64 KB boundary, for the texture code) |
| +0x20 | the raw allocation |
| +0x24 | loaded (byte) |

Types (0x455bf0, 24 bytes each: bits, R, G, B, A bits, palette flag at +0x14): 0 1-bit, 1 4-bit palette, 2 8-bit palette, 3 8-bit alpha / grey, 4 8-bit 3:3:2, 5 16-bit 5:5:5:1, 6 16-bit 5:6:5, 7 24-bit, 8 32-bit 8:8:8:8.

### Loading (0x416114(bmp, name, mode))

Reads the whole file into Temp ("beBITMAP: file X is too big for the Temp!") and picks the decoder by signature: PNG (0x41693c), "BM" (0x4162e0), 0x0a (PCX 0x4165fc, "DecodePCX: PCX V3.0+ required"), else "Unrecognized image format".

**PNG** 0x41693c: IHDR must be the first chunk (13 bytes). Colour type 0 depth 8 → type 3, depth 1 → type 0; type 2 depth 8 → type 7; type 3 depth 8 → type 2, depth 4 → type 1; type 6 depth 8 → type 8; anything else "Unsupported PNG-image format!". Ancillary chunks are skipped (no gAMA, cHRM, tRNS: no transparency, no gamma). For palette types a PLTE must follow with exactly 0x300 bytes (0x30 for 4 bits), else "Missing or corrupted PNG PLTE-chunk!"; the palette is stored B, G, R, 0. The IDAT chunks are inflated with zlib into Temp behind the file; the stream must end with Z_STREAM_END ("PNG image data stream corrupted!"). Filters 0 .. 4 (None, Sub, Up, Average, Paeth; others "Filter type not supported!"). Bytes per row = width x (bpp >> 3), which is wrong for 1 and 4 bits (none in the demo); interlacing is not supported and not checked (none in the demo). For the types without a palette the decoder swaps bytes 0 and 2 of every pixel, so 24-bit pictures are stored as packed B, G, R (an 8-bit grey picture would be shifted by this: none in the demo). The chunk CRCs are not checked (the program has no CRC-32 table); zlib checks its own Adler-32.

**BMP** 0x4162e0: offset to the bits at +0x0a, width +0x12, height +0x16, bits +0x1c, compression +0x1e. 24 bits → type 7, 8 → type 2, 4 → type 1, else type 0. The palette (256 entries for 8 bits, 16 for 4) is copied from offset 0x36 as B, G, R, 0 (assumes a 40-byte header and a full palette). Rows are stored bottom-up with 4-byte padding and are turned top-down. Compression 0 (none), 1 (RLE8) and 2 (RLE4); the RLE "delta" escape fails ("DecodeBMP: delta not supported!"), other compressions "DecodeBMP: Unknown compression type". Only `lens.png` (an 8-bit 32 x 32 BMP with a .png name) uses it.

**PCX** 0x4165fc: version 3 or later; not used by the demo.

**What the demo's files are** (`models/core/imgformats.py`): every PNG is 8-bit palette or 24-bit RGB with 8 bits per channel, not interlaced; gAMA and cHRM chunks are present in many and ignored. 24-bit: ABBA, Abba41-2, abba45, FOLIO, keltanai, LASIT, LAVALLA1 .. 4, metanain, PHOTO, purple, raita, skenenp2, tokavek, youjust (320 x 200), Orionmos (256 x 256), RAKO (16 x 16), RUOHO (64 x 64). Everything else (the lyric and credit cards, logos, noise frames Roskaa1 .. 7, textures and maps) is 8-bit palette.

### Conversion and resampling (0x41704c(bmp, w, h, type))

w = 0 or h = 0 keeps the size, type -1 keeps the type; nothing happens if all are equal; types outside -1 .. 8 fail ("beBITMAP: unknown bitmap type requested for resampling!"; out of memory "saatana muisti loppu!"). Callers: the writer (0x405073, 0x4050e4, 0x405108) and 0x402b20, 0x4072e6, 0x407a0e, 0x407cce, all with the picture's own size (320 x 200) and type 8, so only the type conversion is used: 24-bit B, G, R becomes 32-bit B, G, R, 0 (as a dword 0x00RRGGBB, the frame buffer's format). Checked in snapshot f432 (`models/core/bitmaps.py`): the writer's 43 pictures are identical to the PNGs decoded by PIL (the 24-bit ones as B, G, R, 0, the palette ones as the same indices and palette). Palette to 32-bit and the resampling filter are not used and not described. Other bitmap routines (0x4179e0, 0x417bd4 "invalid gridnumber", 0x417d0c .. 0x417db4 small accessors) belong to the texture code (engine / raster scopes).

### zlib

zlib 1.0.4's inflate (" inflate 1.0.4 Copyright 1995-1996 Mark Adler" at 0x45d000, version strings "1.0.4" at 0x451a95 (the PNG decoder's `inflateInit_` argument), 0x4526dc, 0x452b80): `inflateInit2_` 0x42c0dc, `inflateInit_` 0x42c210, `inflate` 0x42c25c (0x42c0dc .. 0x42c7a0), `inflate_blocks` 0x437f38 and its helpers around 0x438dd0, `inflate_codes` 0x44573c, `inflate_trees_bits` / `_dynamic` 0x4466ac / 0x4466fc, `inflate_fast` 0x44c3b0. All error strings are zlib's. Nothing changed as far as can be seen: the decoded pictures equal a standard decoder's output; the code was not compared instruction by instruction. No deflate.

## The video class (beVESA, vtable 0x4531f4)

The engine object (0x68 bytes, [0x45db60]) derives from `beRASTER` (vtable 0x453154, stubs 0x40d880 .. 0x40dab0). Fields:

| offset | field |
|---|---|
| +0x04 | frames drawn |
| +0x08 | 1 |
| +0x0c | flash decay per refresh (float) |
| +0x10 | flash level (float, -255 .. 255) |
| +0x14 | brightness offset (float, from the scene) |
| +0x18 | zoom pulse counter (refreshes) |
| +0x1c | blur counter (refreshes) |
| +0x20 | line jitter counter (refreshes) |
| +0x24, +0x28 | fade table range f0, f1 (floats) |
| +0x2c | flags |
| +0x30 | pixel format: 0 15-bit, 1 16, 2 24, 3 32 |
| +0x34 | mode index (1) |
| +0x38 | clear colour 0x00RRGGBB (set by vtable +0x44; the constructor sets black) |
| +0x3c, +0x40 | the two 320 x 240 x 4 byte draw buffers (0x4b000 bytes each; the picture is the first 320 x 200 x 4) |
| +0x4c | the z-buffer block (0x4b000 bytes; the 16-bit 320 x 200 z-buffer is the 0x1f400 bytes from byte 0x6400 on, [0x4988e8]) |
| +0x50 | current draw buffer (0 / 1) |
| +0x54, +0x58, +0x5c, +0x60 | progress message, steps, done, phase |
| +0x64 | vtable |

### Constructor 0x40c18c

Prints " Initializing rasterizer (VESA)". Flags through vtable +0x58 (0x40e5a4: sets or clears bits in +0x2c; bit 0x02 sets [0x455a78] = 3 / 0, 0x04 / 0x08 bits of [0x4988d4], 0x20 [0x4989e8], 0x40 [0x4988d8] = -1 / 0): 0x01 on, 0x02 off, 0x04 off, 0x08 on, 0x10 on, 0x20 off, 0x40 on (raster and engine scopes read them). Clear colour black. Allocates +0x4c, +0x3c, +0x40 (`malloc` 0x4b000 each, zeroed). The VBE object (0x22b bytes, 0x425070 → [0x4987f8]; detection 0x425478 "VBE2" / "VESA") must report VBE 2.0 or later ("perkele! (Requires VBE 2.0)"). Projection defaults [0x498994] = 1.3333, [0x498998] = 0.75, [0x49899c] = 320, [0x4989a0] = 240, [0x4989a4] = 240 (set mode replaces them, below). 0x40e834 builds tables for the raster:

| table | contents |
|---|---|
| 0x4b9218 | float 1/n, n = 0 .. 319 (n = 0 gives infinity) |
| 0x4a0a18 | [k][v], k = 0 .. 7, v = 0 .. 255: (v x 32k) >> 8 = v x k / 8 |
| 0x4a1218 | [i][j][m], i = 0 .. 7, j, m = 0 .. 63: (i x j + (8 - i) x m) / 2 (an 8-step blend of two 6-bit values, x 4) |
| 0x498a18 | [k][v], k = 0 .. 63: min(255, (v x 4k) >> 8) |
| 0x49ca18 | [k][v], k = 0 .. 63: min(255, (v x 8k) >> 8) |
| 0x4a9218 | [a][b], a, b = 0 .. 255: (a x b) >> 8 |

(0x498a18 .. 0x4a8a18 is cleared first.) Also clipping-plane constants +-sqrt(0.5) at 0x4989b8 .. 0x4989dc, [0x4558e8] = 1, +0x04 = 0, +0x08 = 1, +0x0c .. +0x20 = 0, and the fade tables through +0x48 (white, f0 = 0, f1 = 1.0).

### Vtable

| entry | routine | does |
|---|---|---|
| +0x00 | 0x40c42c | destructor: text mode, prints "'Vittu mullon paha olo.'" |
| +0x04 | 0x40c4ac | set mode (below) |
| +0x08, +0x0c | | return 0 |
| +0x10 | 0x40d8e0 | current draw buffer: [+0x3c + 4 x [+0x50]] |
| +0x14 | 0x40d8f0 | the other draw buffer |
| +0x18 | 0x40d900 | [+0x4c] (z-buffer block) |
| +0x1c | | returns 0 |
| +0x2c | 0x40c6fc | **end of frame** (below) |
| +0x30 | 0x40cb24 | fill the current 320 x 200 buffer with [+0x38] (0x418db5, 0x3e800 bytes) |
| +0x34 | 0x40cb44 | begin a 3D frame: the z-buffer [0x4988e8] = 0xff bytes, 0x1f400 bytes; does not clear the colour |
| +0x38 | | returns |
| +0x44 | 0x40d6ec | [+0x38] = r << 16 \| g << 8 \| b |
| +0x48 | 0x40d714 | fade tables 0x4b9718 (R), 0x4bd718 (G), 0x4c1718 (B), 64 x 256 bytes: T[i][v] = trunc(v + (c - v) x (f0 + i x (f1 - f0) x 0.015873)); [+0x24] = f0, [+0x28] = f1 |
| +0x4c, +0x50 | | return [+0x24], [+0x28] |
| +0x54 | 0x40d818 | [0x4989f0], [0x455a94] = the two arguments |
| +0x58 | 0x40e5a4 | flags (above) |
| +0x5c | 0x40e58c | test a flag |
| +0x60 | 0x425d48 | polygon (raster) |
| +0x64 | 0x40cb68 | rotated and scaled sprite: the quad clipped against the clip rectangle (Sutherland-Hodgman), drawn as triangles 0x425560 or with 0x425738 if [sprite + 0x2c] (raster scope) |
| +0x68 | 0x40e6a8 | z-buffer visibility of a point (x, y, z x [0x498968]; z >> 6 against the 16-bit z-buffer): the flares |
| +0x6c | 0x40caa0 | "immediate" triple-buffer mode ([0x4982fc]; returns callback 0x40cacc): main passes 0, not used |
| +0x70 | 0x40d66c | display start line offset [0x498308] (0 .. 39): never called |
| +0x74 | 0x40da40 | [+0x20] = n (line jitter) |
| +0x78 | 0x40d80c | [+0x14] = float (brightness offset; called by the scene 0x4142f5 with a value clamped to 255) |
| +0x7c | 0x40d680 | if rate < 1.0: [+0x0c] = rate; [+0x10] = 255 (white flash) |
| +0x80 | 0x40d6ac | the same with -255 (only from the dead 0x4011a0 / 0x4011b8) |
| +0x84 | 0x40d67c | empty (called by inVR) |
| +0x88 | 0x40d6d8 | [+0x10] = level, [+0x0c] = 1.0 (never called) |
| +0x8c | 0x40daa0 | [+0x18] = n (zoom pulse) |
| +0x90 | 0x40dab0 | [+0x1c] = n (blur) |

Entries +0x20 .. +0x28, +0x3c, +0x40 are `beRASTER` stubs. Call sites of every entry (`models/core/vcalls.py`): +0x2c from main and every part, +0x34 / +0x44 / +0x58 from the parts, +0x48, +0x70 and +0x88 never.

### Set mode (0x40c4ac)

bits 15 → format 0, 16 → 1, 24 → 2, 32 → 3. Mode table 0x4558ec (32 bytes per entry: width, height, float clip right, clip bottom, centre x, centre y, aspect, int picture offset in pixels); entry 1 = 320 x 240, clip 320, 200, centre 159.5, 99.5, aspect 1.0, offset 0x1900 (20 lines). Sets the clip rectangle [-0.5, 319.5] x [-0.5, 199.5], [0x4989a8] = 320, [0x4989ac] = 240, the projection [0x498994] = 1.6, [0x498998] = 0.625, centre [0x49899c] = 159.5, [0x4989a0] = 99.5 (checked in snapshot f432, `models/core/snapinfo.py`). Finds and sets the VBE mode (0x425274, 0x425328; "screen mode not supported", "screen depth is not supported."; the capture uses 0x4140 = 0x140 with the linear frame buffer bit), the three pages [0x4982f0 + 4k] = LFB + offset x bytes per pixel + k x 320 x 240 x bytes per pixel, clears 0xe1000 bytes of video memory, display start line 0, and gives the raster its targets (0x425540).

### End of frame (0x40c6fc)

```c
[0x4988e4]++; this->frames++;
src = this->current();                                  // vtable +0x10, 320 x 200 x 0x00RRGGBB
dst = page[[0x4558e8]];                                 // the page to write (0, 1, 2)
dt = [0x498948];                                        // refreshes since the last iteration
if (this->blur > 4) {                                   // +0x1c
    r = rand() % (this->blur / 4);
    hblur(src, r, 320, 200);                            // 0x426d00 -> 0x42cbcd per line
    this->blur -= dt;
}
if (dt > 0) this->flash *= pow(this->decay, dt);        // +0x10, +0x0c
this->flash = clamp(this->flash, -255, 255);
this->zoom -= dt; this->jitter -= dt;                   // +0x18, +0x20
z = this->zoom;
[0x455a88] = (z > 0 && z < 140) ? 1 - (0.1 * z) * (0.1 * z) * 0.005 * 0.8 : 1.0;
level = this->bright + this->flash;                     // +0x14 + +0x10
if (fabs(level) > 2) { n = (int)fabs(level); mode = level >= 0 ? ADD : SUB; v = mode == ADD ? n : -n; }
else mode = PLAIN;
conv = converters[this->format][mode];                  // table 0x45596c
if (this->jitter > 0) {
    y0 = -(this->jitter >> 1);
    for (y = y0; y != y0 + 200; y++) {
        sy = clamp(y + rand() % this->jitter, 0, 199);
        conv(dst, src + sy * 320, 320, v);  dst += pitch; // pitch 1280 / 960 / 640 / 640 bytes
    }
} else {
    this->jitter = 0;
    conv(dst, src, 64000, v);
}
this->cur ^= 1;                                         // +0x50: the next frame draws into the other buffer
[0x4558e8] = ([0x4558e8] + 1) % 3;
[0x498300] = ([0x498300] + 1) % 3;                      // the page just written
vbe_4f07(BL = 0, CX = 0, DX = {0, 240, 480}[[0x498300]] + [0x498308]);   // 0x4254fc
raster_targets(this->current(), this->other());         // 0x425540
```

- The horizontal blur (0x426d00 per line 0x42cbcd, in place, per channel, a running sum over a saved copy of the line): out[x] = trunc(sum of the pixels in [x - r, x + r] clipped to the line x 1/count), the reciprocal a float (1/(2r + 1) in [0x45abd8] for full windows, the table 0x4b9218 at the line's ends), multiplied in 24-bit precision and truncated, so an exact average can come out one lower. r = 0 does nothing. It runs while the counter is above 4, with a new random radius 0 .. counter/4 - 1 every frame. Started by the sync values 0x10 .. 0x1f and 0x401210 from the script.
- The level is added to R, G and B with saturation at 255 (ADD; converters below). SUB passes -n to the subtracting converters, which subtract (-n) << 16 from red and (256 - n) & 0xff from green and blue with saturation at 0: red becomes 0, green and blue drop by 256 - n. That is a bug, reachable only with a negative level: the only negative flash setter (+0x80) is dead code, so only a negative brightness offset from a scene could get there (engine scope: 0x4142f5). With a level above 255 (flash plus brightness) red saturates but green and blue add n & 0xff.
- The flash: `0x4011d0` / `0x4011e4` set level 255 and decay 0.96 / 0.8; the level after k refreshes is 255 x decay^k (only while dt > 0; the clamp keeps it at most 255), and it adds while |level| > 2 (0.96: 119 refreshes, 0.8: 22).
- The zoom pulse changes [0x455a88], which the camera multiplies into its field of view (0x4151e9, 0x4153ab: `fov' = fov x [0x455a88]`, then 1 / tan(fov' / 2)); it applies to the next frame. With z = 64 the factor is 0.836.
- The jitter: every output line y (0 .. 199) shows source line clamp(y - jitter/2 + rand() % jitter, 0, 199); the counter drops by dt per frame. 200 `rand()` calls per frame.
- The page flip is immediate (VBE 4F07 with BL = 0, not "during retrace"): real hardware latches the new start address at the next retrace, so the frame is shown from the next refresh. Three pages: the page just written is shown, the next frame goes to the following page, so the page on screen is never drawn into.
- The end of frame does not clear the colour buffers; a part clears with vtable +0x30 or draws over the whole picture. Because the two draw buffers alternate, vtable +0x14 returns the previous frame's picture (for feedback effects; called at 0x4024c8 and by the raster).

### Pixel conversion (0x40c0ac .. 0x40c17c, table 0x45596c; code 0x424a2c .. 0x425049)

| format | pitch | plain | add | sub |
|---|---|---|---|---|
| 15-bit | 640 | 0x40c0ac → 0x424ab8 | 0x40c10c → 0x424d04 | 0x40c14c → 0x424fa5 |
| 16-bit | 640 | 0x40c0c0 → 0x424a69 | 0x40c11c → 0x424c5e | 0x40c15c → 0x424f01 |
| 24-bit | 960 | 0x40c0d4 → 0x424a2c | 0x40c12c → 0x424b64 | 0x40c16c → 0x424e07 |
| 32-bit | 1280 | 0x40c0e8 (copy) | 0x40c13c → 0x424b07 | 0x40c17c → 0x424daa |

32 bits: the dword as is (the X byte stays 0, or 0xff after an add). 24 bits: B, G, R. 16 bits: (r >> 3) << 11 \| (g >> 2) << 5 \| b >> 3. 15 bits: (r >> 3) << 10 \| (g >> 3) << 5 \| b >> 3. Truncation, no dithering, two pixels per step.

## Code map

By Watcom object module where the strings or the link order tell; the scopes' notes have the routines (notes-engine.md section 1 for the engine).

| range | module / what |
|---|---|
| 0x400000 .. 0x400034 | main's jump tables (sync 0x400010, script 0x400024) |
| 0x400034 .. 0x400ee0 | main (0x400034), the menu (0x40031d), the main loop (0x4004e4), the sync handling (0x4007af), unused copies (0x4009a0, 0x400d5c), the music callback 0x400d2c, the timer callbacks 0x400e80 / 0x400e94 |
| 0x400eec .. 0x401390 | the unused initialisation copy 0x400eec, the part helpers 0x4011a0 .. 0x4012bc, shut down 0x4012d4 |
| 0x401390 .. 0x401ea0 | hallu |
| 0x401ea0 .. 0x40213c | room3 |
| 0x40213c .. 0x402e00 | piikit2 |
| 0x402e00 .. 0x403dd0 | holemap |
| 0x403dd0 .. 0x40409c | space2 |
| 0x40409c .. 0x404350 | morph |
| 0x404350 .. 0x404af4 | tvfin |
| 0x404af4 .. 0x405030 | mulju |
| 0x405030 .. 0x406270 | the writer |
| 0x406270 .. 0x40659c | forcemap |
| 0x40659c .. 0x40727c | metamap and bump |
| 0x40727c .. 0x4079d0 | meta1 |
| 0x4079d0 .. 0x407c90 | dmoykk2 |
| 0x407c90 .. 0x408020 | ball2 |
| 0x408020 .. 0x408540 | fil |
| 0x408540 .. 0x408b60 | blob |
| 0x408b60 .. 0x4097d0 | mefis (0x408d20 is 1956 bytes; its pixel loop 0x4094c4 is called from 0x409294) |
| 0x4097d0 .. 0x409ac0 | fast-maths tables 0x4097d0; `ostream << char *` 0x409997 (62 callers), `<< int` 0x409a10; static constructor 0x40992a |
| 0x409ac0 .. 0x40a3a0 | "BE:" errors 0x409ac0 .. 0x409bb4, Temp 0x409c20 .. 0x409c8c, the archive and file objects 0x409cb0 .. 0x40a3a0 |
| 0x40a3a0 .. 0x40b14d | MIDAS's DLL interface (`midasdll.c`, "0.7.b1") |
| 0x40b14d .. 0x40b1c0 | `time`, `rand`, `srand` |
| 0x40b1c0 .. 0x40c010 | sound set-up menus (`mconfig.c`) |
| 0x40c010 .. 0x40c18c | FPU control word 0x40c010 / 0x40c038, `operator new` 0x40c049, the converter thunks 0x40c0ac .. 0x40c17c |
| 0x40c18c .. 0x40dab0 | the video class beVESA (and beRASTER stubs 0x40d880 .. 0x40dab0) |
| 0x40db00 .. 0x40e740 | the flare and particle system (engine), progress 0x40e4a0 / 0x40e4b8, 0x40e584, flags 0x40e58c / 0x40e5a4, z test 0x40e6a8 |
| 0x40e740 .. 0x40ebf8 | keyboard 0x40e740 .. 0x40e820, raster tables 0x40e834, `delay` 0x40ea94 / 0x40eb3a, `atoi` 0x40eb95, `operator delete` 0x40ebec |
| 0x40ebf8 .. 0x40ef23 | Watcom start-up (the program's entry point 0x40ebf8, "WATCOM C/C++32 Run-Time system") |
| 0x40ef23 .. 0x416114 | the engine: 3DS loader, maths, particles, scene, camera, mesh geometry (notes-engine.md) |
| 0x416114 .. 0x418530 | beBITMAP: load 0x416114, BMP 0x4162e0, PCX 0x4165fc, PNG 0x41693c, convert 0x41704c, grids and accessors 0x4179e0 .. 0x418530 |
| 0x418530 .. 0x419470 | small classes, `malloc` / `free` 0x418bf3 / 0x418bf8, fills 0x418db5 |
| 0x419470 .. 0x41aae0 | material constructor 0x419470 (engine), the metaballs beISO 0x419550 .. 0x41aae0 (vtable 0x453514; scenes-a) |
| 0x41aae0 .. 0x41ce20 | keyframe tracks (engine) |
| 0x41ce20 .. 0x41d89d | maths (`log2` 0x41ce9d, `pow` 0x41ceca), file streams (`open` 0x41d704, `read` 0x41d74d, `stricmp` 0x41d817) |
| 0x41d89d .. 0x4247f4 | MIDAS: `dostimer.c` (0x41d92c .. 0x41e470; interrupt 0x41db58), `errors.c` 0x41e4e0, `midas.c` 0x41e524, `gmplayer.c` (0x41f0d0 .., `gmpPlay` 0x41f28c, `gmpGetInformation` 0x41f2f0), `file.c`, `loadxm.c` 0x421520, `loads3m.c` 0x422928, `loadmod.c` 0x4239a8, `mmem.c` |
| 0x4247f4 .. 0x425070 | hex printing 0x4247f4, the pixel converters 0x424a2c .. 0x425049 |
| 0x425070 .. 0x425560 | VBE (0x425070 object, 0x425274 find mode, 0x425328 set mode, 0x425478 detect, 0x4254fc display start, 0x425540 raster targets) |
| 0x425560 .. 0x426d00 | raster: triangles 0x425560, sprites 0x425738, polygon 0x425d48 (raster scope) |
| 0x426d00 .. 0x42c0dc | blur 0x426d00, Watcom run-time (`putc` 0x426efe, `_dos_getvect` 0x426fa2, `_dos_setvect` 0x426fd2, `free` 0x427974), beCLIPPER 0x427000 .., beLIGHT, beMESH, beSPLINEMESH (engine) |
| 0x42c0dc .. 0x42c7a0 | zlib `inflateInit2_`, `inflateInit_`, `inflate` |
| 0x42c7a0 .. 0x42f955 | the blur line 0x42cbcd, textures 0x42cee4 .. 0x42d540 (engine), mesh traversal and transforms 0x42d8e4 .. 0x42e2ff, run-time |
| 0x42f955 .. 0x433ab8 | MIDAS sound devices: "Gravis Ultrasound Sound Device v4.10" (structure 0x45bd18, `ULTRASND` 0x431564), `gusmix.c`, `nosound.c`, `gmpcmds.c` (0x432a59), Sound Blaster (`BLASTER` 0x433379), `rawfile.c`, `dsm.c`, `mixsd.c`, `dma.c`, `sbirq.c` |
| 0x433ab8 .. 0x44e2d8 | Watcom C and C++ run-time (pure virtual 0x4372fa, DPMI selectors 0x437320, file structures 0x439bdf, number formatting 0x44d82f, abort 0x44d994) with the rest of zlib's inflate: `inflate_blocks` 0x437f38, 0x438dd0, `inflate_codes` 0x44573c, `inflate_trees` 0x4466ac, `inflate_fast` 0x44c3b0 |

The order of the strings in the data object follows the link order: `midasdll.c`, `mconfig.c`, beBITMAP, `errors.c`, `dostimer.c`, `midas.c`, `mglobals.c`, `gmplayer.c`, `file.c`, `loadxm.c`, `loads3m.c`, `loadmod.c`, `mmem.c`, VBE, `gusmix.c`, `nosound.c`, `gmpcmds.c`, `rawfile.c`, zlib, `dsm.c`, `mixsd.c`, `dma.c`, `sbirq.c`. `models/core/codemap.py` lists every call target with its callers and strings (`runs/codemap.txt`).

## Verification

- Snapshot f432 (`models/core/snapinfo.py`): FPU control word 0x1c7f; engine fields, projection, pages, counters and seed as above.
- `models/core/bitmaps.py`: the 43 writer pictures in f432 equal the PNGs decoded by PIL.
- `models/core/seed.py`: the generator in f432 is one step after seed 0x3582a201 = time(0) at 12:00:01 local on 13 June 1998.
- `models/core/events.py` runs from the start (to record 445) and from f432 and f2236: the clock events above.
- `models/core/vcalls.py`: the call sites of every vtable entry.
- `models/core/parts.py`: the timeline in PARTS.md from `full.ticks`, `full.script` and `full.frames`; in every record k >= 431 of `full.ticks` [0x45dba0] = k - 431 (no refresh lost).

## Not determined

- The palette-to-32-bit path and the resampling filter of 0x41704c (not used by the demo).
- Whether a scene ever passes a negative brightness offset (vtable +0x78 from 0x4142f5): engine scope; only then would the SUB bug show.
- Which refresh rate the authors' machines gave the 320 x 240 modes (the 1/70 suggests they expected 70 Hz); real cards ran these modes at 60 Hz or more.
- zlib was not compared instruction by instruction with the 1.0.4 source.

## Corrections to NOTES.md

- The timer callbacks: `MIDASsetTimerCallbacks(rate, 1, preVR 0x400e80, immVR 0, inVR 0x400e94)`. 0x400e94 (the counters, the per-refresh routine) runs in the retrace (inVR, after the player ticks that fell due), 0x400e80 just before it (it calls [0x45db88], which is 0). The engine's vtable +0x84 called there is empty: the page flip happens at the end of each frame with VBE 4F07 BL = 0, not in the timer.
- The file routines look in the archive first, then on disk ("data/" second), then retry with the extension "png".
- The projection values 1.3333 / 0.75 / 320 / 240 are only the constructor's defaults; set mode makes them 1.6, 0.625, 159.5, 99.5 (320 x 200 picture).
- The "top secret" mode is only a message. The main loop quits on Esc only ('0' works in the menu).
- 0x401210 is not a shake: it starts the blur (and, after 0x401248, the zoom pulse); 0x401260 starts the line jitter.
- The script is read by the position read at the iteration's start; its entries run after the frame.
