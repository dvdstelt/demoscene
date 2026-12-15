# Scope "texts": the greetings (part 4, 0x61640), the credits (part 6, 0x6a942) and the "orange" relief (part 7, 0x6b3a4) with the end of the intro

The three last parts in mode A (320x200 chained, 808 x 524 lines = 59.46 Hz).

- **Part 4** (records 7594..9455, music 22:33..2b:00): the greetings in der piipo's 20-pixel font, eight names per page, centred, white letters faded in and out through palette banks over a brown, slowly boiling cloud texture. Page 1 "Amen CNCD Complex Halcyon Hirmu NoooN Parallax Stellar", page 2 "Coma Darkzone Jamm Karma MFX Sonic Clique Zuul Desing Xes".
- **Part 6** (records 11217..12073, music 33:00..36:58): the same code at +0x9302 with one page, "DUNE / DER PIIPO / LEMMING / the super jazz quartet", the same texture.
- **Part 7** (records 12074..14856, music 36:58..43:38, then main ends the program): the Orange logo (the picture 0x4b24a) as a relief in a height field of four phase-modulated cosines, bump-mapped with a 256x256 light map (environment-map lookup offset by the height gradient), a 248x200 window with black margins; grey ramp through three slowly changing channel gains; it fades in, and at order 0x3f fades the picture and the music's master volume out together; when the volume is 0 the part returns and main stops the music and exits.

Addresses are code32 offsets (file offset in `unpacked/religion.bin` = 0xec0 + address; linear in the run = 0x8fc0 + address). Buffers are named by their pointer: `[0xbbe4]` is the 64 KB buffer whose address is stored at 0xbbe4 (main's 0x3a474 allocates them contiguously in this order, each 64 KB aligned: `[0xbbf0]`, `[0xbbf4]`, `[0xbbf8]`, `[0xbbe0]`, `[0xbbe4]`, `[0xbbc8]`, `[0xbbdc]`, `[0xbbcc]`, `[0xbbd0]`, `[0xbbd4]`, `[0xbbd8]`, `[0xbbe8]`, `[0xbbec]` (512 KB), `[0xbbc4]`; in the run 0x110000, 0x120000, ... 0x1d0000, 0x250000). "Callback n" is the n-th call of the part's retrace callback; "state n" the variables after n callbacks (state 0 = the values in the file). Positions are order:row, order in hex, row in decimal. `S(a)` is the interpolated sine 0x61324 (copies 0x6134d, 0x6a626, 0x6a64f, 0x6ae5c): `i = (a >> 8) & 0xff, f = a & 0xff, S = t[i] + (((t[(i + 1) & 0xff] - t[i]) * f) >> 8)` (arithmetic shift) with `t` = the 256 signed words at 0x39e92 in the file, `t[i] = round(32767 sin(2 pi i / 256))` (checked: all 256 equal). `ror32` is a 32-bit rotate right.

Verified (models in `models/texts/`, README there; all from the snapshot where main calls the part plus the callback count):

| what | how | result |
|---|---|---|
| part 4, whole frames | `p4_model.py` (set-up, texture, warp, temporal filter, text, palette) driven by the draw schedule and the callback states of a probe run (`compare_p46.py p4`) | **records 7603..9455: 1853 of 1853 equal** (all 64,000 indices and all 768 DAC bytes); records 7594..7602 are black (no picture yet, DAC 0) |
| part 6, whole frames | the same model with part 6's addresses (`compare_p46.py p6`) | **records 11226..12073: 848 of 848 equal**; 11217..11225 black |
| part 4 / part 6 callbacks | `callbacks46.py`: the callback as a function of the music position | 1854 and 849 callback states equal to the probe (random state, both fades) |
| part 7 set-up | `check_p7_tables.py` | the light map `[0xbbf8]` and the generator state after 0x6aff0, the table 0x6b8c2 (0x6afb2), the logo height `[0xbbd8]` (0x6b34a): all equal |
| part 7, whole frames | `p7_model.py` with the event order of a probe run (`compare_p7.py`), including frames the capture shows half drawn | **records 12074..14856: 2783 of 2783 equal** (indices and DAC); 2780 callback states equal; 1151 records show a half-drawn frame whose split is the render loop's EDI at the record, 13 more (main line interrupted by the GUS handler) are explained by a split found by search |

---------------------------------------------------------------------------------------------------------------

## 1. Timeline

| records | music | what |
|---|---|---|
| 7594..7601 | 22:33.. | part 4's set-up: texture, two blurs, text page 1; the timer is installed at 7600. Black (main's black palette, video memory 0) |
| 7602 | 22:35 | callback 1 and the first draw (DAC: background fade 2/256, so still black); 7603 shows the first picture |
| 7602..7729 | ..23:08 | the background fades in, +2/256 per callback, full at callback 128 |
| 7701..7956 | 23:00..24:10 | page 1 fades in (+1/256 per callback from callback 100, full at callback 355) |
| 8139..8394 | 25:00..26:10 | page 1 fades out (-1/256 per callback) |
| 8578 | 27:00 | callback 977 sets the page flag; the next draw lays out page 2 |
| 8578..8833 | 27:00..28:10 | page 2 fades in |
| 9016..9271 | 29:00..2a:10 | page 2 fades out |
| 9383..9446 | 2a:43..2a:61 | the background fades out (-4/256 per callback, 64 callbacks) |
| 9454..9455 | 2b:00 | the part ends (order 0x2b); main calls part 5 (0x675a5) at record 9456 |
| 11217..11224 | 33:00 | part 6's set-up (the same texture, its one page) |
| 11225 | 33:02 | callback 1, first draw; 11226 shows the first picture |
| 11225..11435 | 33:02..33:63 | text and background fade in together, +1/256 per callback, **until order 0x34: they stop at 211/256** |
| 11874..12073 | 36:00..36:58 | both fade out, -1/256 per callback, to 11/256 at the end (not black) |
| 12073 | 36:58 | part 6 ends (order 0x36 and row >= 58); main clears video memory and calls part 7 |
| 12074..12076 | 36:58 | part 7's set-up; DAC written with the palette shifted by one byte (colour 0 = (0,0,1)) |
| 12077 | 36:59 | callback 1, first draw (fade 2/512: black); 12078 shows its top 20 rows, 12079 all of it |
| 12077..12332 | 36:59..38:05 | fade in, +2/512 per callback, full at callback 256 |
| 12074..13846 | 36:58..3e:63 | the relief at full brightness; the logo's relief depth goes from 0 (flat) at the start to its maximum at about record 13170 (3b:58) and back to 0 at about 14260 (40:56) |
| 13847..14856 | 3f:00..43:38 | fade out: every second callback the fade drops by 1/512 and the music's master volume is set to fade/8 (63 .. 0) |
| 14856 | 43:38 | the last record: the volume reached 0; the main loop ends after this draw, main sets order and row to 0, stops the GUS, switches to text mode (refresh 14857) and exits |

## 2. Static data, buffers, variables

| what | where | format / content |
|---|---|---|
| sine | 0x39e92, 256 words | `round(32767 sin(2 pi i / 256))`, read through `S(a)` |
| der piipo's font | 0x23fa, 20 rows of 0x6e0 bytes | 55 glyph cells of 32 pixels (glyph k at column 32 k); after main's 0x3a51a shifted left by 6 each pixel is 0x00, 0x40, 0x80 or 0xc0 (four levels: an anti-aliased edge); hand-drawn (core scope) |
| glyph table | 0xbb3a, (character, width) pairs, 0 ends | 55 glyphs: A..Z, a..z, '.', 0x84, 0x94; widths 4 (I, i, j, l) .. 25 (M, W, w); no space (any character not in the table advances 8 pixels) |
| part 4 strings | 0x61246..0x61323 | page 1 from 0x61246, page 2 from 0x612bf; format in section 5 |
| part 6 strings | 0x6a5da..0x6a625 | one page |
| brown palette | 0x60d07 (part 4) and 0x6a09b (part 6), 192 bytes each, identical | 64 6-bit RGB entries: a brown ramp from (7,4,0), (7,4,0), (8,5,0), (9,5,0) .. (33,25,16) at 31 .. (63,53,45) at 63 |
| DAC buffers | 0x60a04 (part 4), 0x69d98 (part 6) | byte 0 = the DAC start index (0), then 768 bytes written to the DAC every draw; the last byte (0x60d04 / 0x69d98 + 768) is never computed and stays 0 |
| row table | 0x606e4 (part 4), 0x69a78 (part 6) | dwords 320 i; the warp reads entries 0..2 |
| part 4 variables | 0x5eeac random state (0), 0x5eeb0 line destination, 0x5eeb4 string offset, 0x5eeb8 text fade (0), 0x5eebc..0x5eec8 four byte counters (unused), 0x5eecc phase (unused), 0x5eed0 / 0x5eed4 the frame read / the frame written, 0x5eed8 page pointer (0x61246), 0x5eedc background fade (0), 0x5eee0 end-of-page flag, 0x5eee4.. a sine table (unused; its scaled copies 0x5fee4, 0x602e4), 0x60d05 page flag (0) | values in the file in brackets |
| part 6 variables | 0x68240 random (0), 0x68244 line destination, 0x68248 string offset, 0x6824c text fade (0), 0x68250..0x6825c byte counters (unused), 0x68260 phase (unused), 0x68264 / 0x68268 frames, 0x6826c page pointer (0x6a5da), 0x68270 background fade (0), 0x68274 end-of-page flag, 0x68278.. the unused sine table (scaled copies 0x69278, 0x69678) | |
| the Orange logo | 0x4b24a, 320 x 200 bytes | values 0 and 255 only (a 1-bit picture), the lower-case word "orange" with the stylised "a", bounding box x 36..283, y 78..122; hand-drawn; copied to `[0xbbf4]` by part 1's set-up 0x5b359 (called by main before the music), which also uses it as the target shape of part 1's particles |
| grey palette | 0x6ce3e, 768 bytes | colour i = (i, i, i) for i = 0..63, black for 64..255 |
| part 7 tables | 0x6b8c2 (1024 dwords, built by 0x6afb2), 0x6cd3e (256 bytes, the ramp, rebuilt every draw), 0x6d13e (768 bytes, the scaled palette), 0x6d43e (256 bytes, the light curve, built by 0x6aff0) | sections 10..11 |
| part 7 variables | 0x6b8b6 (unused), 0x6b8ba brightness phase (0xffffc000), 0x6b8be relief slope (0), 0x6c8c2 / 0x6c8c6 light phases x / y (0), 0x6c8ca / 0x6c8ce / 0x6c8d2 phases (0xffffc000, 0xffffc000, 0xc000), 0x6c8d6 / 0x6c8da / 0x6c8de / 0x6c8e2 plasma phases (0), 0x6c8ee generator (continues from main's set-up), 0x6cc1e / 0x6cc22 / 0x6cc26 / 0x6cc2a / 0x6cc2e / 0x6cc32 colour phases (0xffffc000 each), 0x6cc36 fade (0), 0x6cc3a fade-out counter (0) | |

## 3. Parts 4 and 6: what is shared and what differs

Part 6 is part 4's code moved by +0x9302, with its own copies of all data and its own retrace timer copy:

| part 4 | part 6 | part 7 copy | routine |
|---|---|---|---|
| 0x61324, 0x6134d | 0x6a626, 0x6a64f | 0x6ae5c | `S(a)` (two identical copies) |
| 0x61376 / 0x6137e / 0x6137f, 0x613aa | 0x6a678 / 0x6a680 / 0x6a681, 0x6a6ac | 0x6ae85 / 0x6ae8d / 0x6ae8e, 0x6aeb9 | AdLib register write (port 0x388 / 0x389, with `in al, dx` delay loops of 7 and 30) |
| 0x613ae, 0x613ec | 0x6a6b0, 0x6a6ee | 0x6aebd, 0x6aefb | AdLib instrument set-up: never called |
| 0x61413 | 0x6a715 | 0x6af22 | AdLib channel 1 frequency (registers 0xa1 and 0xb1) from AX |
| 0x614ca | 0x6a7cc | (0x6afb2, different scaling) | a 1024-step sine recurrence into 0x5eee4 / 0x68278: unused by parts 4 and 6 |
| 0x61511 | 0x6a813 | (0x6b323 on `[0xbbd0]`) | in-place 4-neighbour blur of 0x40000 bytes from `[0xbbe4]` |
| 0x61538 | 0x6a83a | | page layout (calls the shared printer 0x3a304) |
| 0x615fa | 0x6a8fc | | scales the unused sine table into 0x5fee4 and 0x602e4 / 0x69278 and 0x69678 (never read) |
| 0x61640 | 0x6a942 | | the part: set-up and main loop |
| 0x6193d | 0x6ac37 | | the retrace callback |
| timer copy 0x5ed70 (install 0x5ed7c, restore 0x5edd0, measure 0x5edf7) | 0x68100 (0x6810c, 0x68160, 0x68187) | 0x6ad20 (0x6ad2c, 0x6ad80, 0x6ada7) | okean's retrace timer, NOTES.md |

Shared exactly: the texture generator and its seed (0), the blurs, the frame buffers and the warp (with random state 0 at the start: part 6 replays part 4's first frames; in the capture the texture bits of records 7603..7614 and 11226..11237 are equal; they diverge when part 6 skips the draw of refresh 11237), the temporal filter, the palette construction (with its off-by-one bytes), the printer and the layout (eight lines from row 16, 21 rows apart), the end test on Esc.

Differences:

| | part 4 | part 6 |
|---|---|---|
| pages | two (0x61246, 0x612bf); the callback sets `[0x60d05]` = 1 at order 0x27, the main loop then lays out page 2 | one (0x6a5da) |
| text fade `[t]` | +1 per callback in orders 0x23..0x24 and 0x27..0x28 (up to 256), -1 in 0x25..0x26 and 0x29..0x2a (down to 0) | +1 per callback while order < 0x34 (up to 256), -1 from order 0x36 while the background fade is > 0 |
| background fade `[b]` | +2 per callback while order <= 0x28 (up to 256); -4 per callback when order >= 0x2a and row > 42 (down to 0) | moves with the text fade: +1 while order < 0x34, -1 from order 0x36 |
| end | order >= 0x2b | order >= 0x37, or order >= 0x36 and row >= 58 |
| unused phase 0x5eecc | +0x87 per callback | not advanced |

## 4. The brown texture (set-up of both parts) and how it moves

Generated by the part itself (not by main's set-ups, not a picture). The set-up clears 0x40000 bytes from `[0xbbe4]` (the buffers `[0xbbe4]`, `[0xbbc8]`, `[0xbbdc]`, `[0xbbcc]`; call them T), scatters random 2x2 dots and blurs twice:

```c
uint32_t x = 0;                                     /* eax, a local seed: the same texture in both parts and on every loop */
for (p = 0; p < 0x40000; p++) {
    if ((x & 7) == 0) {                             /* tests the generator, not the position: 1 in 8 */
        uint8_t v = ror32(x, 16) & 0x3f;            /* bits 16..21: 0..63 */
        T[p] = T[p + 1] = T[p + 320] = T[p + 321] = v;    /* word writes at p and p + 320; later dots overwrite */
    }
    x = ror32(x ^ 0x5cc, 13) + 0x9d;
}
for (k = 0; k < 2; k++)                             /* 0x61511 twice */
    for (p = 0; p < 0x40000; p++)                   /* in place, ascending: T[p-1] and T[p-320] are already new */
        T[p] = (uint8_t)(T[p - 1] + T[p + 1] + T[p - 320] + T[p + 320]) >> 2;
```

The dots can reach 0x141 bytes into `[0xbbd0]`; the blur reads one row before T (the end of `[0xbbe0]`) and one row after it (the start of `[0xbbd0]`), whatever is there. The in-place 4-neighbour average has (without the truncation) a centred impulse response of variance 1 pixel² per axis per pass (`blur_response.py`), so two passes are close to a Gaussian of sigma 1.41 px (three passes, as for part 7's logo, 1.73 px); each pass also loses on average about 0.75 of a level to the truncation. Result in the first frame: values 0..44, mean 11.7, standard deviation 7.9, autocorrelation 0.83 / 0.52 / 0.26 / 0.11 at 1 / 2 / 3 / 4 pixels (both axes): small soft blobs.

The two frames: A = `[0xbbcc]` - 0x8000 (T + 0x28000, rows 512..716 of T) and B = `[0xbbd0]` - 0x8000 (T + 0x38000: half texture, half `[0xbbd0]`). A starts as the visible texture; B is overwritten by the first draw. A frame is 65,536 bytes (204.8 rows); rows 200..204 are processed but never shown.

Every draw **warps** the frame read into the frame written and swaps them (0x61859; part 6 0x6ab38):

```c
uint32_t r = rnd;                                   /* [0x5eeac] / [0x68240] as the callback left it */
for (i = 0; i < 16384; i++) {                       /* one dword (4 pixels) at a time */
    int dx = ((r & 0x1f) * 3) >> 5;                 /* 0, 1, 2 with 11, 11, 10 chances in 32 */
    int dy = (((r >> 16) & 0x1f) * 3) >> 5;
    int off = dx + rowtab[dy] - 0x141;              /* rowtab = 0x606e4: (dx - 1) + 320 (dy - 1) */
    dst32[i] = *(uint32_t *)(src + 4 * i + off);    /* unaligned read */
    r = ror32(r + 0x9d, 9) ^ 0x9d;
}
```

and then **filters** the frame just written (dst) in time into `[0xbbd4]` (cleared in the set-up) while copying to video memory (0x618b5), and swaps the frames (0x618fc):

```c
for (i = 0; i < 16000; i++) {                       /* 64,000 bytes */
    uint32_t a = ((3 * acc32[i] + dst32[i]) >> 2) & 0x3f3f3f3f;   /* per byte floor((3 acc + new) / 4) */
    acc32[i] = a;
    vram32[i] = a | text32[i];                      /* text = [0xbbd8], section 5 */
}
swap(src, dst);                                     /* [0x5eed0] <-> [0x5eed4] */
```

All bytes stay below 64 in practice, so the dword arithmetic is a per-byte `floor((3 acc + new) / 4)` (the model does the dword arithmetic and matches). Edges of the warp, exactly: reads before row 0 of A read the static texture above it (T rows 511..); reads past the end of A read the start of B, already written in this pass; reads before row 0 of B read the last 321 bytes of A, not yet written in this pass (two draws old); reads past the end of B read `[0xbbd0]` + 0x8000.. (never written by these parts, but not empty: part 1 left its trail buffer there, a texture of mean 13; the remake fills it with the static set-up texture, mean 11.7, which gives the same brightness in the top and bottom rows). Left and right there is no edge: pixel x - 1 of column 0 is the last pixel of the row above.

What it looks like: every 4x1 block jumps by -1, 0 or +1 pixel in x and y each draw, at random; the blocks scramble the blobs (the correlation of the shown texture with its first frame is 0.12 after 60 draws, 0.05 after 1200) while the statistics stay (shown texture mean 10.5, standard deviation 5.2 after the filter): a texture that boils in place, with a bias of 1/32 pixel per draw to the right and down (the +1 offsets have 10 chances, the -1 offsets 11), too small to read as motion. The temporal filter makes the picture fade in from black over the first few draws (the accumulator starts at 0) and smooths the frame-to-frame jitter.

Time base: **per drawn frame** (feedback) with the random state of the callback (per refresh). In the capture a draw is skipped when a player row tick coincides with the retrace (the GUS handler holds the main line past the 2-line retrace, so the loop waits for the next one): part 4 drew 1784 frames in 1854 refreshes (73 refreshes skipped), part 6 823 in 849 (26 skipped). The draw after a skip uses the random state two callbacks on. A machine that misses more retraces boils more slowly; the remake should step the warp once per refresh with state n.

Rendering shortcuts: none to evaluate differently in the simulation itself; it is a generated texture read through palette indices, so the remake should run it exactly at 320x200 (65,536-byte frames and the edge rules above; the cost is trivial) and show the 64-level result through bilinear filtering of the colours. A high-resolution re-implementation of the process would not look the same (the boiling depends on the 4-pixel blocks and the 1-pixel steps).

## 5. The text (printer 0x3a304, layout 0x61538 / 0x6a83a)

Strings are stored with a skipped byte in front: the printer starts at `[0xae8]` + 1; a string ends at the byte 1; the next string starts at that 1 (so the 1 is the next string's skipped byte); a page ends when the byte two after a terminating 1 is 2 (`1, x, 2`). The first string's skipped byte is 0xe0 at 0x61246 / 0x6a5da (the end of a preceding table).

```c
void layout(char *page) {                           /* 0x61538 */
    memset(text = [0xbbd8], 0, 64000);
    off = 0; [0xaf0] = 1 /* centre */; [0xaf4] = 0 /* no mode X output */;
    dst = text + 16 * 320;
    for (;;) {
        [0xae8] = page + off; printer();            /* 0x3a304: 320x20 line buffer 0xafa */
        memcpy(dst, line_afa, 320 * 20);
        do off++; while (page[off] != 1);           /* off = the terminating 1 */
        if (page[off + 2] == 2) break;
        dst += 21 * 320;
    }
}
void printer(void) {                                /* 0x3a304, shared with the mode X parts */
    memset(line_afa, 0, 320 * 20);
    x = 0;
    if ([0xaf0]) x = (320 - width(string)) >> 1;    /* width: glyph widths, 8 for any other character */
    for (c in string) {
        if (glyph k with width w exists) {          /* first match in 0xbb3a */
            for (row = 0; row < 20; row++)
                for (j = 0; j < w; j++) line_afa[row * 320 + x + j] |= font[row * 0x6e0 + 32 * k + j];
            x += w;
        } else x += 8;
    }
    if ([0xaf4] == 1) ...                           /* OR into the four mode X planes: not used here */
}
```

The letters are der piipo's font at its own size (20 rows, no scaling, no emboss); the "large letters" are the font as it is, spaced: part 4's names and part 6's names have a space between all letters (8 pixels). Lines (top row, left x, width; tops at 16 + 21 i):

| string address | row | x | w | text |
|---|---|---|---|---|
| 0x61247 | 16 | 114 | 91 | A m e n |
| 0x6124f | 37 | 117 | 86 | C N C D |
| 0x61257 | 58 | 87 | 146 | C o m p l e x |
| 0x61265 | 79 | 92 | 135 | H a l c y o n |
| 0x61273 | 100 | 113 | 94 | H i r m u |
| 0x6127d | 121 | 104 | 111 | N o o o N |
| 0x61287 | 142 | 89 | 142 | P a r a l l a x |
| 0x61297 | 163 | 102 | 116 | S t e l l a r |
| 0x612c0 | 16 | 116 | 88 | C o m a |
| 0x612c8 | 37 | 78 | 163 | D a r k z o n e |
| 0x612d8 | 58 | 116 | 88 | J a m m |
| 0x612e0 | 79 | 108 | 103 | K a r m a |
| 0x612ea | 100 | 124 | 71 | M F X |
| 0x612f0 | 121 | 55 | 209 | S o n i c (two spaces) C l i q u e |
| 0x61307 | 142 | 60 | 199 | Z u u l (two spaces) D e s i n g |
| 0x6131c | 163 | 129 | 61 | X e s |
| 0x6a5db, 0x6a5dd | 16, 37 | | | (a space: nothing) |
| 0x6a5df | 58 | 118 | 84 | D U N E |
| 0x6a5e7 | 79 | 83 | 153 | D E R (two spaces) P I I P O |
| 0x6a5f8 | 100 | 81 | 158 | L E M M I N G |
| 0x6a606 | 121 | | | (a space) |
| 0x6a608 | 142 | 34 | 252 | the super jazz quartet (not letter-spaced) |
| 0x6a61f | 163 | | | (a space) |

("Desing" is spelled so in the program.) The text buffer holds the font levels 0x00/0x40/0x80/0xc0, ORed over the texture: **index = texture (0..63) + 64 x font level (0..3)**, where 64 x level selects palette bank 1..3.

## 6. The palette of parts 4 and 6 (main loop 0x61759..0x61857)

Built every draw from the two fades of the callback state and written to the DAC before the warp:

```c
uint8_t d[769];                                     /* d[0] = 0x60a04, the start index (0); d[1 + k] = DAC byte k */
for (j = 0; j < 192; j++) d[1 + j] = (brown[j] * bgfade) >> 8;           /* bank 0: colours 0..63 */
for (k = 1; k <= 3; k++) {
    int m = (0x15 * k * textfade) >> 8;             /* 21 k / 64 at full fade: 21, 42, 63 */
    for (j = 0; j < 192; j++)                       /* reads d[j], writes d[192 k + j] */
        d[192 * k + j] = (d[j] * (0x40 - m) + 0x3f * m) >> 6;
}
out(0x3c8, d[0]); for (k = 0; k < 768; k++) out(0x3c9, d[1 + k]);
```

So colour 64 k + i = the background colour i moved towards white (63) by `m_k / 64`. The loops for banks 1..3 start one byte early (they read from the start-index byte): blue of colours 63, 127, 191 is the mix of 0 (the index byte) instead of colour 63's blue, and blue of colour 255 is never computed (it stays 0, the file's byte 0x60d04). Indices with texture value 63 do not occur in the capture (the texture stays at or below 46), so these four entries are never shown; the remake should use the intended mix.

The continuous version: background colour = `brown(v) * bg / 256` with v the texture value, text = coverage `a = level / 3` (four levels), colour = `bgcol + (63 - bgcol) * a * (63 / 64) * text / 256`, with brown(v) the 64-entry ramp at 0x60d07 (interpolate between entries for filtered values).

## 7. The callbacks of parts 4 and 6

`order` = `[0x3d986]`, the player's copy of the order index (equal to `[0x3d985]` at all 5483 callbacks of the three parts), `row` = the row word `[0x3d983]`.

```c
void callback4(void) {                              /* 0x6193d, once per refresh */
    rnd = ror32(rnd + 0x9d, 13) ^ 0x13e4c;          /* [0x5eeac] */
    [0x5eebc] += 1; [0x5eec0] += 0xfd; [0x5eec4] += 2; [0x5eec8] += 1;    /* bytes, unused */
    if (order >= 0x23 && order < 0x25 && text < 0x100) text++;           /* [0x5eeb8] */
    if (order >= 0x25 && order < 0x27 && text > 0) text--;
    if (flag != 2 && order == 0x27) flag = 1;                            /* [0x60d05] */
    if (order >= 0x27 && order < 0x29 && text < 0x100) text++;
    if (order >= 0x29 && order < 0x2b && text > 0) text--;
    if (order >= 0x2a && row > 0x2a && bg > 0) bg -= 4;                 /* [0x5eedc] */
    [0x5eecc] += 0x87;                                                   /* unused */
    if (order <= 0x28 && bg < 0x100) bg += 2;
    if (!gus) fake_clock();
}
void callback6(void) {                              /* 0x6ac37 */
    rnd = ror32(rnd + 0x9d, 13) ^ 0x13e4c;          /* [0x68240] */
    [0x68250] += 1; [0x68254] += 0xfd; [0x68258] += 2; [0x6825c] += 1;    /* unused */
    if (order < 0x34) { if (text < 0x100) text++; if (bg < 0x100) bg++; } /* [0x6824c], [0x68270] */
    if (order >= 0x36 && bg > 0) { bg--; text--; }
    if (!gus) fake_clock();
}
void fake_clock(void) {                             /* all three parts: the music position without a GUS */
    [0xbbac] += 0x40;
    if ([0xbbac] >= 0xe5) { [0xbbac] -= 0xe5; row = (row + 1) & 0x3f; if (row == 0) order++; }
}
```

The random state is `x_n = ror32(x_(n-1) + 0x9d, 13) ^ 0x13e4c` from x_0 = 0 (the file), so state n depends only on the callback count. The fades are linear in callbacks between the music positions of the timeline (section 1). In part 6 order 0x33 has only 211 callbacks, so text and background stop at 211/256: the text's brightest level only moves the background 51/64 of the way to white (50 on black, 58 on the brightest background), and the background stays at 82 %. Without a GUS the fake clock advances 64/229 rows per refresh (64 rows in 229 refreshes, against 221 with the music).

Without a GUS each draw also writes the next value of part 1's generator `[0xaf8]` (`x = ror16(x + 0x9d, 7) ^ 0x9d`, continuing) to AdLib channel 1's frequency registers (0xa1 = low byte, 0xb1 = high byte, which includes key-on): random notes on whatever instrument channel 1 has (these parts never set one up).

## 8. Parts 4 and 6 in the capture: which record shows what

Per refresh k: the callback runs at the start of the vertical retrace (line 442); the main loop waits for the retrace to start and end (line 444), computes the palette and writes the DAC (refresh k), warps, and copies to video memory at lines 25..93 of refresh k + 1. **Record k shows the picture drawn after callback k - 1 and the DAC of the draw after callback k**: the palette is one draw ahead of the picture. When a refresh's draw was skipped (section 4), the record repeats the previous picture with the previous DAC. The models take the draw schedule from the probe run.

Part 4 overwrites all 64,000 pixels every draw; so does part 6.

## 9. Unused code and data in parts 4 and 6

- 0x614ca / 0x6a7cc build a sine table by the recurrence `s[n] = ((s[n-1] * k) >> 23) - s[n-2]` (s[0] = 0x01000000, k = s[1] = 0x00fffec4: 2^24 cos(2 pi n / 1024)) and compact every fourth entry (reading 12 KB past the table); 0x615fa / 0x6a8fc scale 256 of them by `(S([0x5eecc]) >> 7) + 0x100` into 0x5fee4 (times 320) and 0x602e4. Nothing reads these tables.
- The byte counters of the callbacks, the phase 0x5eecc / 0x68260.
- `[0xae8]` = 0x61246 / 0x6a5da in the set-up, overwritten by the layout.
- The AdLib instrument routines (never called).
- The page flag `[0x60d05]` is never reset: with looping on ("2. yes looping"), part 4's second pass would start with page 2 and never switch (from the code; the capture runs without looping). Part 6's fades end at 11, so a second pass would start there.

---------------------------------------------------------------------------------------------------------------

## 10. Part 7: the set-ups

### 10.1 The light map (0x6aff0, called by main before the music)

256x256 bytes in `[0xbbf8]`, used as a torus by part 7 (16-bit addressing in a 64 KB-aligned buffer). Generated:

```c
for (row = 0; row < 256; row++) {                   /* first a 320 x 256 map: 81,920 bytes, 16,384 of them run into [0xbbe0] */
    int y = 2 * row - 256, yy = (y * y) >> 1;       /* 2 (row - 128)^2 */
    for (col = 0; col < 320; col++) {
        int x = col - 160, q = x * x + yy;
        int n = 0, o = 1; do { q -= o; n++; o += 2; } while (q > 0);   /* n = ceil(sqrt(x^2 + 2 (row-128)^2)), at least 1 */
        rnd = ror32(rnd + 0x9d, 11) ^ 0x9d;          /* [0x6c8ee]; its value (& 3) is not used */
        wide[row][col] = 255 - n;
    }
}
lm[row][c] = curve[wide[row][c + 32]];              /* columns 32..287: centre at (128, 128) */
curve[i] = min(255, (0x61c8c28 + 5 i (i-1) (i-2) (i-3) / 12) >> 22) >> 2;   /* 0x6d43e, by forward differences */
for (k = 0; k < 4; k++)                             /* in place, p ascending, all addresses mod 0x10000 */
    for (p = 0; p < 0xff4c; p++)
        lm[p] = (lm[p + 0x202] + lm[p - 0x202] + lm[p + 0x1fe] + lm[p - 0x1fe]) >> 2;   /* the four diagonal neighbours at (+-2, +-2) */
```

The curve is 6 up to i = 78, rises as a quartic and is 63 from i = 221 (a disc of radius 34 in x and 24 in y around the centre is 63, falling to 6 at radius 177). The blur writes `[edi - 0x202]` with the 16-bit EDI: for p >= 0xfdfe the result goes to `[0xbbf4]` + p (334 bytes past the logo picture, harmless) and the map's last 0x202 bytes keep their previous value. The truncating in-place blur also lowers the plateau by one level per pass: the light map has values 6..59, its plateau 59. Verified equal to the snapshot. The generator ends at 0xfa3b1c54 (as part 4's snapshot shows); part 7's callback advances it once per refresh, and nothing uses it.

### 10.2 The cosine table (0x6afb2, in part 7)

1024 dwords at 0x6b8c2: the recurrence of section 9 from s[0] = `[0x6b8c2]` = 0x01000000, k = s[1] = `[0x6b8c6]` = 0x00fffec4 (`s[n] = low32((s[n-1] * k) >> 23) - s[n-2]`), then `T[n] = (((s[n] >> 20) * 0x62) >> 8) << 1`: about `12.25 cos(2 pi n / 1024)`, even values -14..12 (the floors make it asymmetric). Verified.

### 10.3 The logo height (0x6b34a, in part 7)

Main has cleared video memory; part 7 sets `[0x3d99c]` (the player's master volume, okean's `[0x12b8c]`) to 63, builds the cosine table (10.2), clears 0x40000 bytes from `[0xbbcc]` (`[0xbbcc]`, `[0xbbd0]`, `[0xbbd4]`, `[0xbbd8]`), then:

```c
memcpy(B = [0xbbd0], [0xbbf4], 64000);              /* the logo picture 0x4b24a, 0 / 255 */
for (p = 0; p < 0x10000; p++) B[p] >>= 2;           /* 0 / 63 */
for (k = 0; k < 3; k++)                             /* 0x6b323, as 0x61511 over 0x10000 bytes, stride 320 */
    for (p = 0; p < 0x10000; p++) B[p] = (uint8_t)(B[p-1] + B[p+1] + B[p+320] + B[p-320]) >> 2;
for (r = 0; r < 200; r++) memcpy([0xbbd8] + 256 r, B + 320 r + 32, 256);   /* columns 32..287, 256 wide */
```

Values 0..60 (sigma about 1.73 px). Verified. Then the DAC is written once from 0x6ce3e with the index byte taken from the palette itself: index 0, then the 768 bytes from 0x6ce3f (the palette shifted by one byte; colour 0 = (0,0,1)); the first draw replaces it.

## 11. Part 7: one draw (main loop 0x6b3e8)

```c
do {
    wait_retrace_start(); wait_retrace_end();
    if (!gus) opl_random_note();                    /* as in part 4 */
    palette();                                      /* 11.1, written to the DAC */
    for (i = 0; i < 256; i++) ramp[i] = ((i * slope) >> 8) & 0xff;      /* 0x6cd3e; slope = [0x6b8be] */
    plasma();                                       /* 11.2, into h = [0xbbd4], 216 rows of 256 */
    normals();                                      /* 11.3, into n = [0xbbc4] */
    render();                                       /* 11.4, straight into video memory */
} while (volume != 0 && !esc);                      /* volume = [0x3d99c] */
timer_restore();
```

### 11.1 Palette (0x6b42c..0x6b595)

```c
int g[3], c = (S(ba) >> 6) + 0x400;                 /* ba = [0x6b8ba] */
g[0] = ((S([0x6cc1e]) + S([0x6cc2a])) >> 8) + 0x1e2;   /* red */
g[1] = ((S([0x6cc22]) + S([0x6cc2e])) >> 8) + 0x1e2;   /* green */
g[2] = ((S([0x6cc26]) + S([0x6cc32])) >> 8) + 0x1e2;   /* blue */
for (ch = 0; ch < 3; ch++) g[ch] = ((((g[ch] + c) * 0x15) >> 4) * fade) >> 9;   /* fade = [0x6cc36], 0..512 */
for (i = 0; i < 256; i++) for (ch = 0; ch < 3; ch++)
    dac[3 i + ch] = clamp((grey[3 i + ch] * g[ch]) >> 10, 0, 63);       /* grey = 0x6ce3e: i for i < 64 */
```

At full fade the gains run from 968 to 2982 (1976 in the middle): colour = index x gain / 1024 saturates at 63 for indices from 63 x 1024 / gain on (22 at the largest gain, 33 at the middle one, never at the smallest); with indices up to 59 the light's core is clipped white, the rest is grey tinted by the three gains, which drift independently (each the sum of two sines; plus a common brightness term with period 65536 / 0xaa = 385.5 refreshes, 6.5 s). Continuous version: `colour_ch = min(1, v / 63 * g_ch / 1024)` with v the light value.

### 11.2 The height field (0x6b205, first half)

```c
int b0 = [0x6c8d6], d0 = [0x6c8da], p0 = [0x6c8de], s0 = [0x6c8e2];    /* 0..0xffff */
for (y = 0; y < 216; y++) {
    int b = b0 + 5 y, d = d0 - 6 y, p = p0 - 8 y, s = s0 + 4 y;
    for (x = 0; x < 256; x++) {
        h[y][x] = (uint8_t)(T8[b] + T8[d] + T8[p] + T8[s] + ramp[L[y][x]]);   /* T8 = low byte of T; L = [0xbbd8] (0 below row 199) */
        b = (b + 7) & 0x3ff; d -= 5; p = (p - 6) & 0x3ff; s += 8;
        d += T[p]; s += T[b]; p -= T[b];            /* phase modulation, full signed dwords */
        b &= 0x3ff; d &= 0x3ff; p &= 0x3ff; s &= 0x3ff;
    }
}
```

The first pixel of a row reads T with the unmasked row-start phases (mostly outside the table, into the variables and beyond); column 0 is never used for a shown pixel (section 11.3), so the model and the remake use the phases mod 1024. In closed form along a row: `b(x) = b(0) + 7x`; `s(x) = s(0) + 8x + I(x)` and `p(x) = p(0) - 6x - I(x)` with `I(x) = sum_(j=1..x) T(b(0) + 7j)`; `d(x) = d(0) - 5x + sum_(j=1..x) T(p(j))`. Rows differ only by the linear start offsets (5, -6, -8, 4). So h is a sum of four cosines of amplitude 12 (total -56..48), two of them phase-modulated by the others, plus the logo relief `L * slope / 256` (0..112). The byte wrap of h does not matter (only differences of nearby pixels are used, and they stay within -128..127). A high-resolution remake evaluates the same per-row integrals with finer steps (the sums become integrals of `12.25 cos(2 pi u / 1024)` with the per-pixel steps scaled), and the logo term from a sharper redraw of the logo blurred by the equivalent Gaussian (sigma 1.73 original pixels) times the slope.

### 11.3 Normals (0x6b2be)

For h rows 8..207 (200 rows, all 256 columns), four pixels at a time:

```c
gx[x] = h[y][x - 2] - h[y][x + 2];    gy[x] = h[y - 2][x] - h[y + 2][x];
```

computed as dword subtractions of four packed bytes, so bytes 1..3 of each dword are one lower when the difference of the byte before them (with its own borrow) was negative (an error of -1: drop it), and stored as the word `gx + 256 gy` of two unsigned bytes in `[0xbbc4]` (512 bytes per row).

### 11.4 Render (0x6b5b9..0x6b64b)

```c
int base = ((((S([0x6c8c6]) >> 10) + 0x30) << 8) + (S([0x6c8c2]) >> 12) + 8) & 0xffff;   /* read after the plasma */
for (r = 0; r < 200; r++) for (c = 0; c < 248; c++)          /* video memory: row r, x = 36 + c */
    vram[320 r + 36 + c] = lm[(base + 256 r + c + gx[r][c + 4] + 256 gy[r][c + 4]) & 0xffff];
```

The pixel's index is the light map value at the screen position moved by the height gradient: an environment-map bump mapping, with the light map's bright disc as the light. The screen pixel (36 + c, r) uses the normal of h column c + 4, row r + 8. Because gx is an unsigned byte added into a 16-bit address, a negative gx also moves the lookup one light-map row down (+256); the remake should use the signed offsets (the light map is smooth, so the difference is a faint seam where gx changes sign). The lookup wraps around the 256x256 torus (the map is 6 at its borders, so it does not show).

The light: the bright disc (light map centre (128, 128)) appears where `r + yoff + gy = 128` and `c + 8 + xoff + gx = 128`, with `yoff = (S(c6) >> 10) + 48` (16..79) and `xoff = S(c2) >> 12` (-8..7): on a flat surface at screen y = 80 - S(c6) / 1024 (48..112) and x = 156 - S(c2) / 4096 (149..164); the slopes of the clouds and of the logo push the reflection around. c6 += 0x48 and c2 += 0x3f per callback from 0: the light starts in the centre, moves up first, with periods 910.2 refreshes (15.3 s) vertically and 1040.25 (17.5 s) horizontally.

**Why the margins are black**: main clears video memory (64 KB from 0xa0000, 0x3b0eb) just before calling the part, and the render writes only x = 36..283 (62 dwords per row, then skips 72 bytes); index 0 is black in every palette of the part. The window (62 dwords) lies inside the 256 columns of the light map, the height field and the normals, whose outer columns have no valid gradient (it needs two columns on each side; the render uses normal columns 4..251). The logo picture's bounding box is exactly x = 36..283, the window's width.

The part writes only the 248 x 200 window, and all of it every draw.

## 12. Part 7: the callback (0x6b67e), time bases, the end

```c
void callback7(void) {
    [0x6b8b6] = -((((S([0x6c8ca]) + S([0x6c8ce])) >> 7) + 0x201) * 0xc8 >> 10);   /* unused */
    slope = (((S([0x6c8d2]) >> 6) + 0x200) * 0x78) >> 8;      /* [0x6b8be], 0..479, from the phase before its step */
    [0x6c8c2] += 0x3f; [0x6c8c6] += 0x48;                     /* the light, x and y */
    [0x6c8ca] += 0x32; [0x6c8ce] += 0x32;                     /* only for the unused value */
    [0x6c8d2] += 0x1e;                                        /* the relief depth */
    [0x6c8d6] -= 1; [0x6c8da] -= 2; [0x6c8de] += 2; [0x6c8e2] -= 1;   /* the plasma's drift */
    (all nine & 0xffff)
    if (order >= 0x3f && ++cnt == 2) {                        /* cnt = [0x6cc3a] */
        cnt = 0;
        if (fade > 0) { fade--; volume = fade >> 3; }         /* [0x3d99c]: the music's master volume */
    }
    ba = (ba + 0xaa) & 0xffff;
    [0x6cc1e] += 0x88; [0x6cc26] += 0x3b; [0x6cc22] += 0x4a;
    [0x6cc2a] += 0x63; [0x6cc32] += 0x69; [0x6cc2e] += 0x73;   /* (& 0xffff) */
    if (order < 0x3d && fade < 0x200) fade += 2;
    rnd = ror32(rnd + 0x9d, 11) ^ 0x9d;                       /* [0x6c8ee], unused */
    if (!gus) fake_clock();
}
```

Everything is per refresh (state n is a closed form in n): light `c2 = 0x3f n`, `c6 = 0x48 n`; plasma `b0 = -n`, `d0 = -2n`, `p0 = 2n`, `s0 = -n` (mod 65536, used mod 1024: the clouds drift by 1 to 2 table steps per refresh against 5 to 8 per pixel, 0.2 to 0.4 pixels per refresh); relief `slope(n) = (((S(0xc000 + 0x1e (n - 1)) >> 6) + 0x200) * 0x78) >> 8` (0 at the start: the logo is flat and invisible, deepest at n = 1092, about record 13170, flat again at n = 2184, about 14260, period 2184.5 refreshes = 36.7 s); colour phases `0xc000 + rate n` with rates R 0x88 and 0x63, G 0x4a and 0x73, B 0x3b and 0x69, common brightness 0xaa; fade `2n` up to 512 (256 callbacks, 4.3 s), held from order 0x3d, and from order 0x3f one step down every second callback.

**The end**: from order 0x3f (record 13847) the fade falls from 512 to 7 in 1010 callbacks while the master volume follows it (63 at fade 511 .. 504, 0 at fade 7); the picture's gains are proportional to the fade, so picture and music fade together over 17 s. The main loop tests the volume after each draw and returns when it is 0 (after record 14856). Main then sets `[0x3d985]` and `[0x3d982]` (order and row) to 0, calls 0x3ed87 and the GUS driver's stop `[0x3d95c]`, and, with looping off (`[0xdc02]` = 0, the capture), wipes the module, sets text mode (refresh 14857 in the capture) and exits through PMODE. With looping on it goes back to the set-ups; part 7 then fades in from 7 again (its variables are not reset).

**Frame rate**: a draw takes about 1.3 refreshes in the run (100 M instructions per second; the plasma alone about 1.1 refreshes), so the loop draws every second refresh (1362 draws in 2780 refreshes; 57 times every third). Nothing is stepped per drawn frame, so a slower machine shows the same animation at a lower frame rate, a faster one the same at 60 frames per second.

**Which record shows what**: for a draw that starts after callback n in refresh k: palette, ramp and plasma use state n, the light position state n + 1 (the next callback comes during the plasma); the DAC changes in refresh k (record k); the render writes video memory from about line 510 of refresh k + 1 to line 75 of refresh k + 2, so **record k + 1 shows the new frame's first rows (about 20) over the previous frame and record k + 2 shows it whole** (tearing, because the part draws straight into video memory without a back buffer). The model applies the split from the render loop's EDI at the record.

Rendering shortcuts for the remake: the light map is a generated table read through indices: compute it exactly (256x256) and sample it bilinearly, or evaluate its formula and an equivalent blur (the in-place diagonal blur has a centred impulse response of variance 8 px² per axis per pass, 32 in all, sigma 5.7 light-map texels, `blur_response.py`; its plateau 59 instead of 63 comes from the truncation). Evaluate the plasma per pixel at the output resolution (11.2), the gradient as the derivative over the same original distance (4 original pixels between the samples), the lookup with signed offsets and filtering, the palette in floats (the clamp at 63 is part of the look: the white core). Drop the borrow errors, the gx row shift and the tearing; render every refresh with one state for all terms.

## 13. Pictures, textures and fonts

| what | address, size, format | made how | for the remake |
|---|---|---|---|
| der piipo's font | 0x23fa, 20 x 1760 bytes, 2 bits per pixel after 0x3a51a; glyph table 0xbb3a | hand-drawn (der piipo) | redraw candidate (shared with the other text parts: core scope); parts 4 and 6 show it at its own size with four coverage levels, through palette banks |
| the Orange logo | 0x4b24a, 320 x 200 bytes, 0 / 255 | hand-drawn (the group's logo; der piipo by the credits, unconfirmed) | part 7 reads it only as a height map through the ramp table (divided by 4, blurred, scaled), so by the redraw rules it is a 4x upscale candidate: a sharper mask of exactly the same shape gives a sharper relief; part 1 uses it too (its scope decides there) |
| brown texture | generated by each part's set-up (section 4), 0x40000 bytes | generated | compute exactly at 320x200, filter |
| brown palette | 0x60d07 = 0x6a09b, 192 bytes | static ramp | read from the file |
| light map | `[0xbbf8]`, 256x256, built by 0x6aff0 | generated | compute exactly |
| cosine table | 0x6b8c2, 1024 dwords, built by 0x6afb2 | generated | continuous 12.25 cos |
| grey palette | 0x6ce3e, 768 bytes | static ramp (i, i, i) | read from the file |

## 14. Open questions

- Whether the AdLib noise without a GUS gets an instrument from another part (these parts never call their instrument routines).
- The skipped draws in parts 4 and 6 and part 7's 2-refresh rhythm are properties of the emulated machine (100 M instructions per second, the GUS handler's length); on a real PC they depend on the CPU and the card.
- The texture value 63 (and so the miscomputed blue of colours 63, 127, 191, 255) never appears in the capture; whether it can appear later in a looped run was not checked.
