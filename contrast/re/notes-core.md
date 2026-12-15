# CONTRAST.EXE: the core (main, archive, arena, GIF loader, palette, buffers, tables, keyboard, music position, clock)

This file covers main (0x10564) step by step, the archive `CONTRAST.BIN` (0x104c4), the arena (0x10490), the GIF loader (0x11340 with 0x11070 and 0x110fc), the palette helpers (0x10ee0, 0x10f30, 0x10f64), the buffer helpers (0x10254, 0x101ef / 0x10450, 0x10208, 0x102cb), the tables of 0x107ac, the keyboard (0x103d8, 0x10422, 0x10406), the music position (0x1de08) with the sync command, and the clock: MIDAS 0.50a's screen-synchronised timer (0x1cd80 .. 0x1d485) with the refresh routine 0x10790. Addresses are linear (NOTES.md). Record k of `full.frames` is the screen at program time (k + 1) / 70.086 s, i.e. what is displayed during refresh period k + 1, after the main line's work that started at the retrace of period k. The timeline of the parts is in PARTS.md.

**Verified.** `models/core/` (README.md there): the GIF port decodes all 32 GIFs of the archive to the same indices and palettes as PIL and as the program's own decode left in a snapshot (`gif.py`, `snapcheck.py`); the three tables of 0x107ac equal the formulas below in all 4096 entries (`snapcheck.py`); the fade-table arithmetic of 0x10f64 with the DAC write of 0x10ee0 gives the DAC of every record of part 1's first fade (records 46..172, all 64 steps; `palcheck.py`); the clock relations (counter change at line 389.54, main line resumes at line 412.00, player ticks, sync events, counter resets) come from instrumented runs (`run_core.py --events`, `runs/start.events`, `runs/p1.events`, `runs/p2.events`) and from `full.ticks` (`clock.py`); a model of the timer driven by the song's speed and tempo commands puts every row of the capture in the right record (`timer_model.py`).

## Summary for the remake

- **Time 0** is the retrace at which `tmrSyncScr` returns and `midasPlayModule` starts the module: program time 0.284188 s, the retrace of refresh period 19 (line 412). From there the free-running count [0x44e2c] = n at the retrace of period 19 + n, i.e. at t = n / 70.086 s, and record k shows refresh n = k - 19. The music player runs on the same timer from the same instant: ticks P = 0x71ca5f0 / (40 BPM) PIT clocks apart, except that a tick due while the screen interrupt waits for the retrace (lines 389.54 to 412) is taken just after the retrace; these delays add up to 1.14 s over the song, so the remake schedules ticks with the same rule (`models/core/timer_model.py`, which puts every row of the capture in the right record).
- **The refresh counter** [0x44e20] (the parts' clock, reset by every part) and [0x44e2c] (never reset) are incremented in MIDAS's timer interrupt at line 389.54 of each refresh (95 % of a refresh after the previous retrace start); the handler then spins until the retrace starts (line 412) with interrupts off, so the main line always sees a new count at the start of the vertical retrace. Every refresh is counted once; none is lost in the capture.
- **Parts end on music events, not on time.** The parts poll MIDAS's sync value, set by the XM effect `W` (0x20) in CONTRAST.XM: a part waits (tight loop) for its sync value, resets its counter and runs its frame loop for a fixed number of refreshes or until the next sync value. The sync events are listed in section 9; PARTS.md has the timeline.
- **The frame loop of every part**: wait for the next count (0x102cb, returns at a retrace start); DAC entry 0 black (0x10f30); palette for this refresh (0x10ee0, a step of a 64-step fade table); copy the back buffer to VGA memory (no retrace wait inside the copy); draw the next frame into the back buffer; step the animation once per refresh that passed (`[0x44e2c]` difference + 1); end test. The palette written after the wait is the one shown from that refresh on.
- **Palettes** are 8-bit per component in memory and written to the DAC as `v >> 2`. Fades are 64-entry tables `floor(src + s (dst - src) / 64)` for s = 0..63 (the table never reaches dst); parts index them with a counter (section 5).
- **GIF loader**: a minimal GIF87a reader around Steven Bennett's 1987 LZW decoder. It skips the screen descriptor, always reads a 256-entry colour table, skips exactly 5 bytes (no extension blocks), ignores the image flags (no interlace, no local table), and writes the indices row by row. All 32 GIFs of the archive fit these assumptions (all GIF87a, 256 colours, position 0,0, not interlaced, code size 8).
- **Tables**: 0x3ae0c = trunc(32768 cos(2 pi i / 4096)), 0x40e0c = trunc(32768 sin(2 pi i / 4096)) (int32), 0x3ee0c = trunc(sqrt(i)) (int16), i = 0..4095. The remake uses sin / cos / sqrt in float.
- **Keys**: Space (scan code 0x39) held makes DAC entry 0 dark blue (0, 0, 15) at the end of each frame: a raster-time bar for debugging, not part of the show. Esc (1) only skips the first section of part 4 and the last waits and the fade of part 9. Nothing else reacts to keys.

## 1. Main (0x10564)

```c
void main(void)
{
    midasSetDefaults();                        /* 0x1a0b8 */
    [0x69764] = 1;                             /* MIDAS option, read nowhere else */
    midasOutputMode /*[0x6975c]*/ = 1;         /* passed to the sound device's Init with the mix rate [0x69744] = 44100 */
    midasConfig();                             /* 0x1b2ac: the card / port / IRQ / DMA / rate / mode menus, on every start */
    midasInit();                               /* 0x19e18 */
    printf("Using %s\n%s, using port %X, IRQ %i and DMA %i\n", ...);   /* 0x1b5cd, fields of the sound device */
    xmLoadModule("contrast.xm", 1, 0, &module /*[0x44e30]*/);          /* 0x1badc, from disk (CONTRAST.XM) */
    makeTables();                              /* 0x107ac: cos, sqrt, sin (section 7) */
    setMode13h();                              /* 0x101d9: int 10h AX = 0x13 */
    [0x44e28] = tmrGetScrSync(&scrSync /*[0x44e44]*/);   /* 0x1d0f6; returns 0, [0x44e28] is read nowhere */
    screenBytes /*[0x44e4c]*/ = 64000;
    archive /*[0x44e1c]*/ = fopen("contrast.bin", "rb");  /* 0x1d61c; NOT checked: a missing file crashes in 0x104c4 */
    arena /*[0x44e18]*/ = malloc(0x400000);    /* 0x1d6b2; NULL -> fatal("erreur m\x82moire") (CP437 e-acute) */
    kbInstall();                               /* 0x103d8: IRQ 1 -> 0x10422 */
    tmrSyncScr(scrSync, 0x10790 /*preVR*/, 0 /*immVR*/, 0 /*inVR*/);   /* 0x1d363: returns at a retrace start */
    midasPlayModule(module, 0);                /* 0x1a1c8 */
    for each part p in 0x11720, 0x127f0, 0x15bd0, 0x184a0, 0x16130, 0x18ba0, 0x16644, 0x16a7c, 0x16cf0:
        { arenaCursor /*[0x44e40]*/ = arena; p(); }       /* the arena is reset, not cleared */
    midasStopModule(module);                   /* 0x1a2d8 */
    xmFreeModule(module);                      /* 0x1dbe8 */
    midasClose();                              /* 0x19f80 (restores the timer) */
    kbRemove();                                /* 0x10406 */
    setTextMode();                             /* 0x101d2: int 10h AX = 3 */
    FILE *f = openArchiveFile("contrast.txt"); /* 0x104c4 */
    for (int n = fileSize /*[0x44e24]*/; n > 0; n--) printf("%c", getc(f));   /* the end text, byte by byte */
    free(arena); fclose(archive);              /* 0x1f22f, 0x1f28d */
}
```

- In the capture: mode 13h at record 15, `tmrGetScrSync` measures during records 15..18, `tmrSyncScr` returns at the retrace of period 19 (program time 0.284188 s), `midasPlayModule` and part 1 follow at once (part 1's routine starts at 0.28419 s). The emulator's DAC is all black after the mode set (a real VGA BIOS loads its default palette, but VGA memory is cleared to index 0, which is black in both); the screen stays black until part 1's first drawn frame (record 48).
- **Nothing between the parts**: main only resets the arena cursor. What the screen and the DAC show while the next part loads is what the previous part left (PARTS.md).
- The end text is printed in text mode after the demo; it is not part of the show.
- Fatal errors, 0x1045c(msg): text mode, `fprintf(stderr, "%s\n", msg)` (0x19d05), `midasClose()`, `exit(-1)` (0x1a3c2); the keyboard handler is not removed. Messages: "erreur memoire" (malloc), "memoire" (arena full), a file name (not in the archive).

## 2. The archive (0x104c4) and the arena (0x10490)

```c
struct Entry { char name[16]; uint32 offset; uint32 size; };   /* 24 bytes; table at the start of CONTRAST.BIN */
uint32 fileSize;                                /* [0x44e24] */

FILE *openArchiveFile(char *name /*EAX*/)      /* 0x104c4; EDX (callers pass "rb") is ignored */
{
    for (char *c = name; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;   /* lowercased IN PLACE */
    fseek(archive, 0, SEEK_SET);                /* 0x1a432 */
    Entry e;
    for (int i = 1; ; i++) {
        fread(&e, 0x18, 1, archive);            /* 0x1a52e */
        if ((int16)i > 127) fatal(name);        /* reading the 128th entry: not found (entries 0..126 searched) */
        if (strcmp(name, e.name) == 0) break;   /* 0x1a700, case-sensitive; the archive's names are lowercase */
    }
    fseek(archive, 0, SEEK_SET);                /* redundant */
    fseek(archive, e.offset, SEEK_SET);
    fileSize = e.size;
    return archive;                             /* the one shared FILE, positioned at the file */
}
```

The caller reads with `fread` / `getc` from the shared stream; nothing stops a reader at the end of the entry (the GIF loader reads until its end code). The archive holds 59 files (NOTES.md); every name the program asks for is there.

```c
void *arenaAlloc(uint32 n /*EAX*/)             /* 0x10490 */
{
    uint8 *p = arenaCursor;                     /* [0x44e40] */
    arenaCursor += (n + 4) & ~3;                /* n rounded down to 4, plus 4: always 1..4 bytes of slack */
    if (arenaCursor > arena + 0x400000) fatal("memoire");
    return p;                                   /* NOT cleared */
}
```

Every part starts with the cursor at the arena's base and allocates its buffers in the same order each run, so **a buffer that a part does not clear holds what the previous part left at that address** (the arena itself comes from `malloc` once, contents undefined on the first use). Each part allocates its back buffer [0x44e38] among its first allocations (64,000 bytes, or a larger block used from an offset such as +0x1400 in part 2 and +0x280 in part 7, a margin for effects that read outside the screen) and clears it itself (a loop or 0x10254) before drawing.

## 3. The GIF loader (0x11340, 0x11070, 0x110fc)

```c
int gifLoad(char *name /*EAX*/, uint8 *pixels /*EDX*/, uint8 *palette /*EBX*/, uint16 *width /*ECX*/,
            uint16 *height /*stack, popped by the callee: ret 4*/)          /* 0x11340 */
{
    gifFile /*[0x46660]*/ = openArchiveFile(name);           /* never NULL (it exits instead) */
    uint8 buf[0x400];
    fread(buf, 1, 6, gifFile);
    if (strncmp(buf, "GIF", 3)) return 0;       /* 0x1f7bc; "87a" / "89a" not checked */
    fread(buf, 1, 7, gifFile);                  /* logical screen descriptor: ignored (size, flags, background) */
    for (int i = 0; i < 768; i += 3) {          /* always 256 entries, whatever the flags say */
        r = getc(gifFile); g = getc(gifFile); b = getc(gifFile);
        if (palette) { palette[i] = r; palette[i + 1] = g; palette[i + 2] = b; }   /* 8 bits, as stored */
    }
    fread(buf, 1, 5, gifFile);                  /* ',' left top: not checked; an extension block here would break it */
    int w = read16(), h = read16();             /* 0x11070: two getc, little-endian */
    if (width)  *width  = w;                    /* 16-bit stores */
    if (height) *height = h;
    if (!pixels) return 1;                      /* header and palette only */
    fread(buf, 1, 1, gifFile);                  /* image flags: ignored (no local colour table, no interlace) */
    int size = getc(gifFile);                   /* LZW minimum code size */
    if (size < 2 || size > 9) return 0;
    return lzwDecode(size, pixels);             /* below; returns 1 */
}
```

`lzwDecode` is Steven A. Bennett's public-domain GIF decoder (1987) with the output going straight to a linear buffer:

```c
int   currSize /*[0x46654]*/, topSlot /*[0x46658]*/, slot /*[0x4665c]*/, newCodes /*[0x46664]*/;
int   clearCode /*[0x46668]*/, endCode /*[0x4666c]*/;
int32 prefix[4096] /*0x46670*/;  uint8 suffix[4096] /*0x4a678*/;  uint8 stack[4097] /*0x4b679*/;

int lzwDecode(int size, uint8 *out)             /* inside 0x11340 */
{
    currSize = size + 1; topSlot = 1 << currSize;
    clearCode = 1 << size; endCode = clearCode + 1;
    newCodes = slot = clearCode + 2;
    nBitsLeft = 0; nAvailBytes = 0;             /* [0x30054], [0x30050]: the code reader is reset per picture */
    uint8 *sp = stack; int oc = 0, fc = 0, c, code;
    while ((c = getCode()) != endCode) {
        if (c == clearCode) {
            currSize = size + 1; slot = newCodes; topSlot = 1 << currSize;
            while ((c = getCode()) == clearCode) ;
            if (c == endCode) break;
            if (c >= slot) c = 0;               /* bad code */
            oc = fc = c;
            *out++ = c;
            continue;
        }
        code = c;
        if (code >= slot) { *sp++ = fc; code = oc; }       /* the KwKwK case */
        while (code >= newCodes) { *sp++ = suffix[code]; code = prefix[code]; }
        *sp++ = code;
        if (slot < topSlot) {                   /* a full table (4096) adds nothing; oc and fc then stay */
            suffix[slot] = fc = code;
            prefix[slot++] = oc;
            oc = c;
        }
        if (slot >= topSlot && currSize < 12) { topSlot <<= 1; currSize++; }
        while (sp > stack) *out++ = *--sp;      /* no bound: writes whatever the stream decodes */
    }
    return 1;
}

int getCode(void)                               /* 0x110fc */
{
    static uint8 block[257] /*0x4c67a*/, *bp /*[0x4a674]*/, b1 /*[0x4c77b]*/;
    if (nBitsLeft == 0) {
        if (nAvailBytes <= 0) {                 /* next data sub-block: length byte, then that many bytes */
            bp = block;
            nAvailBytes = getc(gifFile);
            for (int i = 0; i < nAvailBytes; i++) block[i] = getc(gifFile);
        }
        b1 = *bp++; nBitsLeft = 8; nAvailBytes--;
    }
    uint32 ret = b1 >> (8 - nBitsLeft);
    while (currSize > nBitsLeft) {
        if (nAvailBytes <= 0) { (same block refill) }
        b1 = *bp++; ret |= b1 << nBitsLeft; nBitsLeft += 8; nAvailBytes--;
    }
    nBitsLeft -= currSize;
    return ret & mask[currSize];                /* mask table 0x30058: 0, 1, 3, ..., 0xfff */
}
```

- **What it writes**: `pixels` gets the indices row by row, top to bottom, w bytes per row, exactly w × h bytes for every file of the archive (checked); `palette` gets the 768 bytes of the colour table, 8 bits per component (the DAC gets them `>> 2` through 0x10ee0); width and height as 16-bit values. The return value (1 / 0) is not tested by any caller.
- **The archive's GIFs** (`gif.py`): all 32 are GIF87a, a 256-entry global colour table, no extension blocks, one image at (0, 0) with the screen size, not interlaced, no local colour table, LZW code size 8. The port decodes each to the same indices and palette as PIL. `fond3.gif`, `fond7.gif` and `rip3.gif` have a grey-ramp colour table (PIL opens them as greyscale); that is only how the table looks, the loader treats them like the others.
- The reader uses Watcom's `getc` macro on the shared stream (opened "rb": no text translation; 0x0d and 0x1a only take the slow path 0x1f0cc, which returns them unchanged).
- Callers and arguments: part 1 `textdeb5.gif` (pixels and palette), `oxygene.gif` (pixels); part 2 `oxbab`, `spiral`, `mon`, `clawz`, `bumpecla` (pixels), `bump2.gif` (pixels and palette); the 3D engine (0x13aab) loads each material's texture named in the `.3dm` into a fresh 0x10000-byte arena block (pixels, width and height into stack variables, no palette); parts 3, 5, 7, 8, 9 call it for `scene2.gif`, `ref01.gif`, `bump9.gif`, `centre.gif`, `meduse.gif` with EDX = ECX = 0: **palette only** (into [0x4c7e8]), the pixels come through the engine's material loader; part 9 `oxyge`, `tank`, `contr` (pixels); part 4 `greets`, `final` (pixels and palette), `fond7`, `fond3` (pixels); part 6 `boite21` (pixels and palette), `rip3` (pixels). Which buffer each goes to is the part's business (the part notes).

## 4. The palette (0x10ee0, 0x10f30, 0x10f64)

```c
void setPalette(const uint8 *pal /*EAX*/)       /* 0x10ee0 */
{
    outb(0x3c8, 0);
    if (!pal) for (int i = 0; i < 768; i++) outb(0x3c9, 0);          /* all black */
    else      for (int i = 0; i < 768; i++) outb(0x3c9, pal[i] >> 2); /* 8-bit -> 6-bit, truncated */
}

void setColour(uint32 rgb /*EAX = 0xRRGGBB*/, uint8 index /*DL*/)   /* 0x10f30 */
{
    outb(0x3c8, index);
    outb(0x3c9, (rgb & 0xff0000) >> 18); outb(0x3c9, (rgb & 0xff00) >> 10); outb(0x3c9, (rgb & 0xff) >> 2);
}

void makeFade(const uint8 *src /*EAX*/, const uint8 *dst /*EDX*/, uint8 *out /*EBX*/)   /* 0x10f64 */
{
    int32 cur[768] /*0x45a54*/, delta[768] /*0x44e54*/;               /* 16.8 fixed point */
    for (int i = 0; i < 768; i++) {
        int s = src ? src[i] : 0, d = dst ? dst[i] : 0;             /* NULL = black */
        cur[i] = s << 8;
        delta[i] = (d - s) * 4;                 /* = ((d - s) << 8) / 64, exact */
    }
    for (int step = 0; step < 64; step++)       /* 64 palettes of 768 bytes: out = 49,152 bytes (parts allocate 0xc000) */
        for (int i = 0; i < 768; i++) { *out++ = cur[i] >> 8; cur[i] += delta[i]; }
}
```

- **The fade table**: `out[s][i] = floor(src[i] + s (dst[i] - src[i]) / 64)`, s = 0..63, 8 bits (no rounding; `sar` on non-negative values). Step 0 is src; **step 63 is 63/64 of the way, dst itself is not in the table**: a fade from black to 255 ends at 251 (DAC 62, not 63); a fade to black from 255 ends at 3 (DAC 0). Whether a part sets dst afterwards is the part's business.
- **What the DAC shows** at fade step s: `floor((src + s (dst - src) / 64) / 4)`, a 6-bit value shown as v / 63. Verified for all 64 steps of part 1's first fade (black to `textdeb.bin`, step = counter / 2): the DAC of each of the records 46..172 equals `table[counter / 2] >> 2` with the counter of that record (`palcheck.py`).
- **When**: none of the three waits for the retrace. The parts call 0x10ee0 (and 0x10f30) right after 0x102cb, i.e. at the start of the vertical retrace (line 412 of 449; the display is blank from line 400): 768 port writes take well under the 37 remaining blank lines (1.2 ms) on a 1996 PC, so **a palette written after the wait is the palette of the refresh that follows** (in the capture: of the same record k as the retrace of period k).
- **0x10f30 in every frame loop**: `setColour(0, 0)` right after the wait (DAC entry 0 black), and `setColour(0x3f, 0)` at the end of the frame when the last scan code is Space (entry 0 = (0, 0, 15), dark blue): the classic raster-time bar (the pixels of index 0 are blue from the end of the frame's work until the next retrace). Without Space, the black write matters only for a part whose palette entry 0 is not black and that does not rewrite the whole palette in that frame (part notes). The remake ignores the Space bar.
- Fades are not stepped by the core: parts choose the step from their counter (usually `counter` or `counter / 2`) and call `setPalette(table + 768 * step)` once per frame.

## 5. Buffers and the frame loop (0x10254, 0x101ef, 0x10450, 0x10208, 0x102cb)

| routine | what |
|---|---|
| 0x10254 | clear the back buffer [0x44e38]: 16,000 dwords of 0 (`rep stosd`) |
| 0x101ef | copy the back buffer to VGA memory 0xa0000 ([0x44e4c] / 4 = 16,000 dwords, `rep movsd`); no retrace wait |
| 0x10450 | 0x101ef with EBX, ECX, EDX saved |
| 0x10208 | copy the back buffer to VGA memory and clear it, dword by dword; no retrace wait |
| 0x102cb | `int c = counter; while (counter == c);` on [0x44e20]: returns when the timer interrupt has counted the next refresh, i.e. at the next retrace start (section 10); always waits for a new count, even if counts passed while the frame was drawn |
| unused | 0x101e0 (wait for the retrace start), 0x10232 (copy ESI to the back buffer), 0x10247 and the per-part copies 0x11f9c, 0x12f3c, 0x16114, 0x18b1c, 0x19484 (increment both counters), 0x102db / 0x1026a / 0x10379 / 0x103b7 (an own retrace-synchronised timer: measures the refresh with the PIT, programs `count / 2 - 0x50`, its handler counts [0x44e20]; never installed), 0x101be (mouse check) |

The back buffer is 320 × 200 bytes, one byte per pixel (index), row by row. Every part draws into its back buffer and copies it to VGA memory once per frame (parts 3 and 5 also swap the pointer [0x44e38] between two buffers, the part notes). The copy starts right after the retrace: on a fast card it ends in the blank (the capture's records always show whole frames); on a slow ISA card it races the beam (a tear for one refresh). The remake shows whole frames.

**The frame loop**, the same skeleton in every part (the part notes give each one's work):

```c
counter = 0;                                    /* [0x44e20]: before the loop, or at a sync edge inside it */
do {
    waitRefresh();                              /* 0x102cb: returns at a retrace start */
    frameStart /*[0x44e14]*/ = count2;          /* [0x44e2c], never reset */
    setColour(0, 0);                            /* entry 0 black */
    ... music position, sync tests ...         /* 0x1de08 */
    setPalette(fade + 768 * f(counter));        /* the palette of this refresh */
    copy the back buffer to VGA memory;         /* the frame drawn in the previous iteration */
    draw the next frame into the back buffer;
    int n = count2 - frameStart + 1;            /* refreshes since this frame started, plus one */
    while (n--) step the animation;             /* once per refresh: frame-rate independent */
    if (lastScanCode == 0x39) setColour(0x3f, 0);
} while (!end condition on counter / sync / phase);
```

With frames starting at counts c0, c1, c2, ... the steps done before frame i draws are c_i - c0 (n of frame j is c_(j+1) - c_j when no count is lost), and frame i's picture is copied to the screen at the start of frame i + 1. So **the picture shown from the retrace with count c_(i+1) shows the animation state of count c_i** (one refresh earlier at the full frame rate), while the palette written at that retrace is the one for count c_(i+1): the palette leads the picture by one frame. A step is lost only if the count changes between the computation of n and the entry of 0x102cb (a few instructions; not seen in the capture). The part notes say where a part departs from this skeleton.

## 6. The tables (0x107ac) and float to integer conversion (0x1f3d0)

```c
int32 cosT[4096] /*0x3ae0c*/; int16 sqrtT[4096] /*0x3ee0c*/; int32 sinT[4096] /*0x40e0c*/;

void makeTables(void)                           /* 0x107ac */
{
    for (int16 i = 0; i < 4096; i++) {
        double a = (double)(2 * i) * 3.14159265358979 /*0x3a25f*/ * (1.0 / 4096) /*0x3a267*/;
        cosT[i] = trunc(cos(a) * 32768.0);      /* fcos / fsin, then 0x1f3d0 and fistp */
        sinT[i] = trunc(sin(a) * 32768.0);
    }
    for (int16 i = 0; i < 4096; i++) sqrtT[i] = trunc(sqrt(i));        /* 0..63 */
}
```

- **0x3ae0c is the cosine and 0x40e0c the sine** (NOTES.md had them the other way round): the code keeps cos in st(0) after the `fcos` / `fsin` / `fxch` sequence and stores it first, to 0x3ae0c. Both are 1.15 fixed point in int32 (cosT[0] = 32768), index = angle in 4096ths of a turn. Checked against the snapshot in all 4096 entries of each table (`snapcheck.py`); rounding instead of truncation would differ in 1,956 entries of each.
- **0x1f3d0** sets the rounding-control bits of the FPU control word to "chop" (high byte 0x1f: also 64-bit precision), `frndint`, restores the control word: every `call 0x1f3d0; fistp` in the program **truncates toward zero**. The start-up (0x24782, run at time 0) loads control word 0x127f: 53-bit precision, round to nearest for all other arithmetic.
- For the remake: sin / cos / sqrt in float; the tables are a low-resolution shortcut (4096 steps, 15-bit, truncated).

## 7. The keyboard (0x103d8, 0x10422, 0x10406) and [0x44e51]

```c
void kbInstall(void) { save the IRQ 1 vector; DPMI 0205h: IRQ 1 (int 9) -> 0x10422; }   /* 0x103d8 */
void kbHandler(void) /* 0x10422 */ { lastScanCode /*[0x44e51]*/ = inb(0x60); acknowledge (port 0x61 bit 7 set, cleared); outb(0x20, 0x20); }
void kbRemove(void)  { restore the IRQ 1 vector; }                                       /* 0x10406 */
```

The handler does not chain to the BIOS (no key buffer, no Ctrl-Alt-Del during the demo). [0x44e51] holds the last byte from the keyboard: the make code while a key is held (typematic repeats), the break code (| 0x80) after release. It loads DS with the constant 2 (the LE object number, a selector fixup in the image).

| scan code | where | effect |
|---|---|---|
| 0x39 Space | the frame loop of every part (0x11f5f, 0x12eff, 0x160c5, 0x189e0, 0x165f2, 0x1906e, 0x192d4, 0x19458, 0x1697f, 0x16cc7, 0x16f97, 0x1893c, 0x18aee) | DAC entry 0 = (0, 0, 15) until the next frame's `setColour(0, 0)`: debug timing bar |
| 0x01 Esc | part 4 (0x18959) | ends the first section early (as if its counter had reached 1750) |
| 0x01 Esc | part 9 (0x170dc .. 0x17158) | skips the waits for sync 12 and 13 and the 128-refresh fade to black: the demo ends at once |

Esc cannot stop the demo anywhere else; the capture presses no key ([0x44e51] stays 0).

## 8. The music position (0x1de08) and the sync command

```c
int gmpGetInformation(GmpHandle *h, GmpInformation **info)   /* 0x1de08, cdecl; parts pass [0x69768] (= [0x698dc]) and &[0x44e3c] */
{
    GmpInformation *i = h->info /*h + 0x48*/;
    i->speed /*+0x10*/ = h->speed /*h + 0x24*/;
    i->tempo /*+0xc*/  = [0x698e4];            /* BPM */
    i->sync  /*+0x14*/ = h->sync /*h + 0x50*/;
    *info = i;
    return 0;
}
```

+0 position (order), +4 pattern, +8 row are written by the player itself when it plays a row (live values, also what `full.ticks` shows); +0xc, +0x10, +0x14 are copied at the call. **The parts read only +0x14, the sync value** (part 1 reads it every frame; the others in their wait loops and some in their frame loops); none reads the order or row.

**The sync value**: `midasPlayModule` sets it to -1 (0x1d920). The player's command handler 0x24474 (entry 28 of the three 58-entry command tables at 0x39be8, 0x39cd0, 0x39db8) sets `h->sync = parameter` and calls `h->syncCallback` (h + 0x4c, not set by the demo). In CONTRAST.XM it is the effect `W` (0x20), on tick 0 of its row (the sync changes in the same player interrupt as the row: `runs/p2.events`). The value stays until the next `W`. All `W` commands of the song (`xmscan.py 20`):

| order:row | value | used by |
|---|---|---|
| 1:24 / 1:25 .. 9:24 / 9:25 | 1, then 0 (pattern 8, 9, 37) | part 1: its section counter steps at each 1 to 0 edge (row 25) |
| 9:56 | 15 | part 2 waits for it |
| 10:24 / 10:25 | 2, 0 | part 2: section edge (2 to 0) |
| 12:20 / 12:21, 12:24 / 12:25 | 3, 0, 2, 0 | part 2: section edge at row 25 (the 3 is ignored) |
| 14, 16, 18 (same rows) | 3, 0, 2, 0 | part 2 as above (the last edge, 18:25, starts its final section) |
| 20:00 | 3 | part 3 waits for it |
| 42:00 | 4 | part 4 waits for it |
| 49:00, 51:00 | 5 | part 5 waits for 5 (its counter reaches 1 at record 16270, the record of 49:00) |
| 79:00 | 6 | part 6 waits for it |
| 86:61 | 7 | part 7 waits for it |
| 93:00, 113:00 | 8 | part 8 waits for 8 (the first one) |
| 115:00 | 9 | part 9: ends the 3D, shows `contr.gif` |
| 116:00 | 10 | part 9: shows `oxyge.gif` |
| 117:00 | 11 | part 9: shows `tank.gif` |
| 118:00 | 12 | part 9: fade to black over 128 refreshes |
| 118:32 | 13 | part 9 returns: the demo ends |

The wait loops are tight (`do gmpGetInformation(...); while (info->sync != X);`, no refresh wait inside): the main line leaves them right after the player interrupt that played the row (it resumes when the interrupt returns). Parts that reset their counter right after such a loop (2, 3, 4, 5, 6, 7, 8) therefore start counting at the player tick of that row; the first frame starts at the next retrace with the counter at 1 (the tick is never between line 389.5 and the retrace: section 9).

## 9. The clock

### MIDAS 0.50a's timer (0x1cd80 .. 0x1d485)

| address | routine |
|---|---|
| 0x1cd80 | PIT channel 0, mode 0 (one shot), count BX |
| 0x1cd8d | setNext: choose the next interrupt (below) |
| 0x1ce42 | the IRQ 0 handler |
| 0x1d0f6 | tmrGetScrSync(&sync): PIT mode 3 with count 0 started at a retrace start, latched at the next one, twice, until two measurements agree within 2; sync = 65536 - count (mode 3 counts by 2: sync = 2 x PIT clocks per refresh = 34,049 in the capture); returns 0 |
| 0x1d185 / 0x1d205 | tmrInit (handler installed, PIT stopped) / tmrClose |
| 0x1d22a / 0x1d2f2 | tmrPlaySD(device) / tmrStopSD |
| 0x1d31b / 0x1d34b | tmrPlay(routine, &handle): one of 16 player routines (0x3780a) / tmrStop |
| 0x1d363 | tmrSyncScr(sync, preVR, immVR, inVR) |
| 0x1d41f | tmrStopScrSync |
| 0x1d461 | tmrSetUpdRate(rate): P = 0x71ca5f0 / rate (= 1,193,180 / (rate / 100)); the player passes 40 x BPM |

State: [0x377fe] playCount, [0x37802] P, [0x3784a] playing, [0x3784e] in player, [0x3785a] scrCount, [0x3785e] S, [0x37862] Rm, [0x37866] preVR = 0x10790, [0x3786a] immVR = 0, [0x3786e] inVR = 0, [0x37872] screen sync on, [0x37876] in screen interrupt, [0x3787a] tempo flag, [0x3787e] mode (0 none, 1 player, 2 screen), [0x377fa] system count (chains the BIOS clock every 65,536 clocks).

```c
tmrSyncScr(sync, preVR, immVR, inVR):           /* 0x1d363 */
    S = scrCount = (950 * sync / 1000) >> 1;    /* 16,173 */
    Rm = (sync >> 1) - S;                       /* 851 */
    mode = 2; wait for the end of a retrace, then for a retrace start; PIT = S;
    if (playing && device->tempoPolled != 1) { P = playCount = S / 4; tempoFlag = 1; }   /* not for the GUS (its first field is 1) */

setNext():                                      /* 0x1cd8d, screen sync on and playing */
    if (playCount < 0) { playCount = 10; mode = 1; PIT = 10; }
    else if (playCount < scrCount) { mode = 1; PIT = playCount; }
    else { if (scrCount < 0) scrCount = 10; mode = 2; PIT = scrCount; }

IRQ 0, mode 2 (screen):                         /* 0x1ce83, interrupts off */
    wait while the retrace is active;           /* it is not: line 389.5 */
    preVR();                                    /* 0x10790: [0x44e20]++, [0x44e2c]++ */
    system += scrCount + Rm;
    playCount = tempoFlag ? P : playCount - (scrCount + Rm);
    scrCount = S;
    wait for the retrace start;                 /* line 412 */
    immVR (none); setNext(); sti; EOI; inVR (none); chain the BIOS clock if due

IRQ 0, mode 1 (player):                         /* 0x1cf6c */
    if (playCount >= 0) { scrCount -= playCount; system += playCount; }
    playCount = tempoFlag ? 0xffff : P;
    setNext(); sti; EOI;
    device->StartPlay(); device->Play(&callMP); if (callMP) the player routines (the GMP tick);
    if (P changed during the tick) { playCount = P; if (mode == 1) setNext(); }
```

This is the algorithm of Vivid Experiment's MIDAS (`vividexp/re/notes-music.md` 6.2) at new addresses, plus the tempo-flag branch, which the GUS does not take ([0x3787a] = 0 in the snapshots). The player's side (tick times, late ticks) is the music scope's.

### When the counter changes (measured: `run_core.py --events`, `runs/start.events`, `runs/p1.events`, `runs/p2.events`)

- **The screen interrupt comes at line 389.54 of every refresh** (S = 16,173 PIT clocks after the previous retrace start, 426.5 lines). The handler increments [0x44e20] and [0x44e2c] at once, then spins with interrupts off until the retrace starts at line 412.00; **the main line resumes at line 412.00**, so 0x102cb returns at the retrace start, 22.5 lines (0.71 ms) after the count changed.
- No player interrupt can come between line 389.54 and 412: the PIT is not armed while the screen handler waits; a tick due in that window is taken 10 PIT clocks after the retrace (line 412.26) and the delay is not made up. In the run over records 3398..3660: 194 player interrupts, 185 at P = 22,945 or 22,946 clocks after the previous one, 9 late ones (23,694).
- Every refresh after `tmrSyncScr` is counted exactly once: [0x44e2c] at record k is k - 19 (snapshot f3398: 3379); [0x44e20] steps by 1 every record except where a part resets it (`clock.py`: the resets in PARTS.md, nothing else).
- The first screen interrupt is at line 389.54 of period 20 (count 1); `tmrSyncScr` returned at the retrace of period 19 (PIT time 339,087 clocks, program time 0.284188 s), and `midasPlayModule` ran right after it. `midasPlayModule` sets the position to 0:0 and the sync to -1 at once; the first player interrupt after it comes 23,863 clocks later (P is still the 50 Hz default 0x5d37 then); from then on P = 22,945 (BPM 130: 0x71ca5f0 / 5200), and the position 0:1 appears at the eighth player interrupt, T0 + 184,482 clocks (`runs/p1.events`: interrupts at T0 + 23,863 + j x 22,945.5 until the first late one). The tick and row times are in notes-music.md.
- Program time: record k at (k + 1) / 70.086 s exactly (`full.ticks`, max deviation 5 us); one refresh = 17,024.6 PIT clocks = 449 lines of 37.92 clocks.

### What the remake should take as time

- **t = 0 at the module start** = the retrace at which `tmrSyncScr` returns = program time 0.284188 s = 19.9176 refresh periods. The refresh grid is t_n = n / 70.086 s (n = [0x44e2c], seen by the main line at the retrace); record k of the capture is the picture after the main line's work at t = (k - 19) / 70.086 s.
- The music player starts at t = 0 on the same timer. Its ticks come P = 0x71ca5f0 / (40 BPM) PIT clocks apart, except that a tick due between line 389.54 and the retrace start (line 412) is taken at line 412.26; the next one then comes P after that. `models/core/timer_model.py` runs this timer with the song's speed and tempo commands and gives every row the record it has in `full.ticks` (7,583 of 7,583 rows in the complete capture; PARTS.md). The tempo changes: BPM 130 (P 22,945) from 0:00, 160 (18,643) from 20:00, 145 (20,572) from 42:00, 160 from 49:00, 125 (23,863) from 79:00; speed 4 until 47:00, then changes between 3 and 28 (the order lengths: 345.6 refreshes for orders 0..19, 281.6 for orders 20..41, other values later). The song's last sync, 118:32, comes at t = 541.182 s (record 37,949).
- **Late ticks add up.** In the model 1,676 of the song's 30,952 ticks are late, and each by the same amount for a given P (749 clocks at P 22,945, 835 at 18,643, 685 at 20,572, 848 at 23,863: a late tick resets the tick phase to just after the retrace, so the next tick that reaches the window lands at the same place in it). Over the whole song the delays sum to 1,358,764 clocks = 79.8 refreshes = 1.14 s. A remake that plays ticks at exact multiples of P from t = 0 ends 1.14 s early against the original and against the parts' sync waits; it should schedule the ticks with this timer rule (or take the tick times from `timer_model.py`).
- A part's counter is a refresh count from the part's own origin: either the player tick of a sync row (wait loops) or a retrace (resets inside a frame loop). The remake evaluates part time as `(t - origin) * 70.086` refreshes, fractional where the original steps once per refresh; the integer counter of a frame starting at grid point n is the number of grid points after the origin (the part notes say which rule each part uses).
- Load times: part 9 starts without waiting for the music, so its origin is the end of part 8 plus its loading time; a part whose set-up runs past its sync row finds the value already set and starts late (part 6 in the capture: counter 1 at record 22784, 2 refreshes after W06). PARTS.md gives the capture's load times and how much time each set-up had to spare.

## 10. Rendering shortcuts and what to evaluate exactly

- **Palette**: 8-bit files shown through a 6-bit DAC (`v >> 2`): the picture colours are `(v >> 2) / 63` (keep this: it is how the original looks). Fades: `floor` in 8 bits then `>> 2` approximates `lerp(src, dst, s / 64)`; evaluate the lerp in float, with s fractional (the parts step it per refresh or per two refreshes), between the endpoint colours `(src >> 2) / 63` and `(dst >> 2) / 63`. The table stops at s = 63: whether the end colour is dst or 63/64 of the way is decided by the part (part notes).
- **Tables**: cos / sin as 4096-entry 1.15 truncated values, sqrt as integers: evaluate in float.
- **GIF pictures**: the indices are exact data; the remake reads them with the same rules (or any standard GIF decoder: the results are identical for this archive).
- The Space bar's blue entry 0 is a debug aid: not reproduced.
- No grain, dither or noise in this scope; no random numbers in the core.

## 11. Verification (`models/core/`)

- `gif.py`: the port of 0x11340; run as a script it lists every GIF's header fields and compares the decode with PIL: 32 / 32 identical, no extra pixels.
- `snapcheck.py snaps/f3398.snap`: cos, sin, sqrt tables equal the truncated formulas (4096 / 4096 each); `oxygene.gif` and `oxbab.gif` decoded by the program (still in the arena at part 2's start) equal the port's decode byte for byte; `textdeb5.gif`'s palette too (its pixels were already overwritten by part 2); the timer state (S 16,173, Rm 851, P 22,945, tempo flag 0, preVR 0x10790, sync 34,049).
- `palcheck.py`: part 1's first fade, records 46..172: DAC = `makeFade(NULL, textdeb.bin)[counter / 2] >> 2` in all 127 records.
- `clock.py`: counter steps and resets, order starts, program time per record.
- `timer_model.py`: the timer and player-tick schedule (section 9) against `full.ticks`: every row change in the same record.
- `run_core.py --events`: the timer and counter events in PIT clocks (screen interrupt line 389.54, main line wakes at 412.00, player interrupts, rows, sync values, counter resets).
- `xmscan.py`: CONTRAST.XM's order table and the effects used (0, 1, 2, 3, A, C, E, F and W); `xmscan.py 20` lists the sync commands.

## 12. Not determined, and corrections to NOTES.md

- NOTES.md: the sine and cosine tables are the other way round (0x3ae0c cos, 0x40e0c sin) and truncated, not rounded; 0x107ac also builds the square-root table 0x3ee0c. 0x11070 and 0x110fc are the GIF loader's 16-bit read and code reader, not palette helpers. All GIFs are GIF87a.
- [0x69764] is set to 1 by main and cleared by `midasSetDefaults`; nothing else reads it in this build (a MIDAS option without effect here). Its name is a guess.
- The second counter reset in part 2's frame loop (0x12d90) did not fire the emulator's write hook (`runs/p2.events` has only the first reset); the reset itself is visible in `full.ticks`. A unicorn hook quirk, not a program question.
- On real hardware the screen copy and the palette writes take part of the blank and the first displayed lines; the capture's whole frames assume a fast card. The remake ignores the difference.
