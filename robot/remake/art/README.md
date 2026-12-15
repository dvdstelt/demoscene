# You Am I You Am The Robot: redrawn pictures

The intro has three hand-made pictures, all credited to **der piipo** ("graphics" in the intro's info file):

- **the font**: 55 characters (A to Z, a to z, the full stop, æ and ø) in 32 x 20 cells of a 1760 x 22 sheet at code32 0x23fa of `RELIGION.EXE`, two bits per pixel (coverage 0..3), with the glyph table at 0xbb3a. The shared printer 0x3a304 lays it out for the captions of parts 1, 2 and 5 and the greetings and credits of parts 4 and 6 ([`../../re/notes-core.md`](../../re/notes-core.md), section 7);
- **the Orange logo**: the word "orange" with a stylised triangular A, a 1-bit 320 x 200 picture at 0x4b24a. Part 1 aims its particles at the logo's pixels and blurs it into its background; part 7 reads it as the height of its relief ([`../../re/notes-particles.md`](../../re/notes-particles.md) section 9, [`../../re/notes-texts.md`](../../re/notes-texts.md) section 13);
- **the rock texture**: 64 x 64 palette indices at 0x38708, a grey and brown stone surface with cracks, which main mirrors into a 256 x 256 map and the voxel part reads through its shade table ([`../../re/notes-voxel.md`](../../re/notes-voxel.md) sections 2 and 3).

These are the only pictures stored in the program. Every other texture and map is generated at run time by the intro's code from formulas, tables and seeds: the tunnels' light patterns and main's spot map (parts 2 and 5), the voxel landscape's height and colour maps (part 3, midpoint displacement from a seed, coloured from the rock texture), the boiling brown texture of the greetings and credits (parts 4 and 6, random dots blurred), and the relief's plasma and light map (part 7). The remake computes them from the same formulas, at the output resolution or filtered, so there is nothing else to redraw or upscale. The remake shows the pictures below by default; `--original-art` shows the original pixels, which it reads from `RELIGION.EXE`.

These are fan redraws and upscales made for this non-commercial tribute and under the same non-commercial terms as the rest of the repository (see [NOTICE.md](../../../NOTICE.md)). They are not Orange's work and not endorsed by them.

| picture | shows | where | attempts | fit |
|---|---|---|---|---|
| `font.png` | the font sheet, white letters on black, in the sheet's layout at the redraw's resolution (7079 x 96: 4.02 x 4.8 per original pixel) | the captions of the particles, tunnel and spotlight parts, the greetings and the credits | first | RMS 10.4, correlation 0.992 (whole upload); per glyph RMS 6.1 (c) to 14.5 (E) |
| `logo.png` | the Orange logo, white on black, covering the 320 x 200 frame (1447 x 1089) | the relief's height (part 7) and the background of the particles (part 1) | first | RMS 10.2, correlation 0.991; per letter group RMS 7.6 to 12.1 |
| `tex_rock.png` | the rock texture, 4x Real-ESRGAN upscale (256 x 256), not a redraw | the voxel landscape (part 3) | | every texel in place (output pixel 4x + k comes from texel x) |

## How they were made

The redraws follow [docs/redrawing-pictures.md](../../../docs/redrawing-pictures.md), with ChatGPT's image generation on 15 December 2026, one conversation per picture.

### The font

1. `python3 tools/align_art.py --upload font upload_font.png` wrote the upload (1800 x 1350, 4:3): the 55 glyphs in five rows with gaps (A..M, N..Z, a..m, n..z, then the full stop, æ and ø), grey levels 0, 85, 170 and 255 on black, at 5 x 6 per original pixel (the 320 x 200 screen at 4:3).
2. The prompt: a bitmap font from a 1996 MS-DOS demo, You Am I You Am The Robot by Orange, font by der piipo, 55 characters, each line 20 pixels high, white with four grey levels of anti-aliasing on black, scaled up with nearest-neighbour (5 x 6 per pixel); a faithful high-resolution redraw with exactly the same characters, letter for letter, the same font, every letter at the same position and size, the same stroke width, proportions and shapes; pure white letters with smooth, sharp anti-aliased edges on pure black; only the resolution and the detail change; do not add, remove or move anything, do not crop or zoom; a landscape 4:3 image, as large as possible. It returned 1448 x 1086 and was used as it came.
3. `python3 tools/align_art.py font font_r1.png` fitted the redraw onto the upload, first as a whole (scale 1.0000 x 1.0012 of the canvas, offset -0.16, -0.01 original pixels) and then each glyph in its own cell, and wrote `font.png` in the sheet's layout. Much of the residual is the original's grey edge pixels, which the redraw replaces with smooth edges.

The remake takes alpha = max(R, G, B) and draws the letters white with that coverage (`src/robot/text.cpp`), as the parts blend the font's levels towards white.

### The logo

1. `python3 tools/align_art.py --upload logo upload_logo.png` wrote the upload (1600 x 1200: the 320 x 200 picture at 5 x 6 per pixel), white on black.
2. The prompt: a 320x200 pixel picture from a 1996 MS-DOS demo, You Am I You Am The Robot by Orange, graphics by der piipo, the group's logo, the word "orange" in bold lower-case letters with a stylised triangular A, white on black, scaled up with nearest-neighbour; a faithful high-resolution redraw with the same composition, shapes, proportions and framing, every letter and every part of the stylised A at the same position and size, the same counters and gaps; pure white shapes with smooth, sharp edges on pure black, no grey, no shading, no outline; only the resolution and the detail change; do not add, remove or move anything, do not crop or zoom. It returned 1448 x 1086 and was used as it came.
3. `python3 tools/align_art.py logo logo_r1.png` fitted it as a whole (scale 1.0008 x 0.9971, offset -0.08, 0.18 original pixels) and then per group of touching letters ("o", "rAn", "g", "e"), and wrote `logo.png` in grey. The one shape the redraw leaves out is a 4 x 1 pixel stub on the right foot of the A, where it meets the n; part 7 blurs the logo (sigma about 1.7 pixels) before it reads it, and part 1 aims its particles at the original's pixels.

### The rock texture

A redraw would move the texture's pixels, and the voxel part reads it by palette index through its shade table, so it was upscaled instead (docs/redrawing-pictures.md section 8): `python tools/upscale_art.py realesr-general-x4v3.pth` decodes it through the part's palette 0x3970a, pads it with its mirrored edges (main mirrors it into its map), upscales it 4x with Real-ESRGAN's `realesr-general-x4v3` on the CPU and writes `tex_rock.png`. The voxel part keeps computing every colour from the original's indices and tables and adds the upscale's detail.

The raw downloads, the uploads and the comparison images are in `robot/re/art-raw/` (ignored by Git).
