# Redrawn pictures and upscaled textures

High-resolution redraws of the pictures *Fashion* shows as they are, made from the original pictures. The remake shows them by default; `--original-art` shows the original pixels. They are faithful to the original: the same composition, pose, letters, proportions, framing and colours, with only the resolution and the detail changed. They are derived from the work of Logic Design's graphicians, Danny and Lowlife, and stay under the same non-commercial terms as the rest of this project (see [NOTICE.md](../../../NOTICE.md)). The recipe is [docs/redrawing-pictures.md](../../../docs/redrawing-pictures.md).

`tools/align_art.py --upload NAME OUT.png` makes the picture to upload: the original's pixels in their colours, scaled up with nearest-neighbour to the 4:3 screen, with a group of letterings stacked in one picture. `tools/align_art.py NAME REDRAW.png` fits the redraw onto the original (a scale in x and y and an offset) and writes it here, covering exactly the original's frame. The numbers below are its residual: the RMS colour difference (0..255) in the original's grid, the share of pixels where one picture is background and the other is not, and the correlation of the detail (1.000 = every shape in place).

## Which pictures keep their original pixels

- **The painting between parts 10 and 11** (`sys_picture`, 640 × 480) and **the picture at the end of part 13** (`p13_picture`, with `p13_glass`, its copy in 64 colours for the splinters): both show nude figures, and no redraw or upscale of them was made. The remake shows their own pixels, filtered.
- `p12_clouds`, a texture of part 12 of which the program reads one texel only.

## The pictures

All made on 22 December 2026 in ChatGPT, one conversation per upload, and every one is the first picture it made. `--colours S` keeps the redraw's detail but takes everything coarser than a Gaussian of S original pixels from the original's colours; `--white 236` makes the almost white paper of the end part pure white.

| file | original | shows | made | fit |
|---|---|---|---|---|
| `p03_name.png` | part 03, 224 × 64 of the 320 × 200 title | "Logic Design" in white brush lettering with a grey shadow on black | as it came | RMS 13.5, background 1.71 %, correlation 0.990 |
| `p04_text_jace.png`, `p04_text_balance.png`, `p04_text_danny.png`, `p04_text_lowlife.png`, `p04_text_jenkins.png`, `p04_text_rogue.png` | part 04, 320 × 50 each | the credits: red, glossy brush letters that look like metal | one upload of all six on pure blue (group `p04_text`), which stands for transparency: the redraws have an alpha channel | RMS 16.5 / 18.4 / 17.6 / 19.8 / 17.6 / 16.6, background 4.37 / 5.73 / 5.14 / 6.11 / 5.23 / 4.49 %, correlation 0.944 / 0.944 / 0.947 / 0.950 / 0.953 / 0.949 |
| `p05_girl.png` | part 05, 320 × 256 | a girl with red curls, a tall knitted hat and a green coat, on magenta | `--range 2 --colours 3` | RMS 9.5, background 0.02 %, correlation 0.975 |
| `p09_background.png` | part 09, 320 × 200 | golden curls in two corners of a dark purple picture | `--range 2 --colours 1.5` | RMS 3.3, background 0.00 %, correlation 0.987 |
| `p11_boots.png` | part 11, 320 × 200 | a pair of laced boots in brown and gold on salmon | `--range 3 --colours 3` | RMS 13.0, background 0.38 %, correlation 0.973 |
| `p13_font.png` | part 13, 212 × 16 | the letters of the counter, "1234567890faces", grey serifs on black | the strip is too long for an image generator, so it was uploaded in three rows (group `p13_font_rows`: 12345, 67890, faces); each row is fitted on its own and the tool joins them again; `--range 4` | per row: RMS 19.1 / 24.5 / 20.8, background 5.50 / 8.42 / 5.34 %, correlation 0.988 / 0.973 / 0.986 |
| `end_00.png` | the end part's picture 0, 320 × 256, also the last picture of part 14 | a small boy in a dark blue sweater that is far too large for him, on white | `--range 2 --colours 3 --white 236` | RMS 6.6, background 0.43 %, correlation 0.971 |
| `end_01.png` | picture 1: the same, but he blinks (72 pixels differ) | the boy with closed eyes | asked for in the conversation of `end_00`, with the same options and `--patch end_00 147,27,176,48`: only the rectangle around the eyes comes from this redraw, the rest is `end_00.png`, so nothing else moves when he blinks | before the patch: RMS 6.9, background 0.52 %, correlation 0.967 |
| `end_40.png` | picture 40, the last one | "FASHION for men by Logic Design", with the sweater flat on the floor | `--range 2 --colours 3 --white 236` | RMS 10.8, background 0.10 %, correlation 0.983 |

## The prompts

Every prompt says what the picture is ("This is a 320x256 pixel picture from a 1996 MS-DOS demo, Fashion by Logic Design, pixel art by Danny and Lowlife, scaled up, shown at 4:3:"), then what it shows, part by part, and then:

"Please make a faithful high-resolution redraw: the same composition, pose, proportions, clothes, face, look and framing, every part at the same position and size in the frame, the same colours, the same perfectly flat (colour) background; only the resolution and the detail change: clean, sharp detail instead of pixels. Do not add, remove or move anything, do not crop or zoom. A landscape 4:3 image, as large as you can make it."

- **The boots** asked for "a sharp, detailed photograph of exactly this picture", with "every lace, eyelet, seam and highlight at the same position and size in the frame", and to remove the pixelation and the dithering.
- **The letterings** quoted their text and asked for "exactly the same text, letter for letter, the same letter shapes". The credits added: "The flat pure blue (#0000FF) stands for transparency: keep it perfectly flat, with no shadow, glow or outline on it."
- **The counter's letters** asked for "clean, smooth, sharp vector-like outlines", one flat grey and a flat black background.
- **The closed eyes**: "The demo has a second picture of the same boy, in which he blinks: it is identical in every way, except that both eyes are closed. Please make that one: your redraw above, exactly the same in every part, with only his eyelids closed, in the same skin colour as around the eyes. Do not change, add, remove or move anything else, do not crop or zoom."

## The upscaled textures

What the parts read as a texture, an environment map or a map of light levels is not redrawn, because a redraw would move its pixels. It is upscaled 4× with Real-ESRGAN's `realesr-general-x4v3` model (BSD-3-Clause, <https://github.com/xinntao/Real-ESRGAN>), which keeps every pixel where it is. `tools/upscale_art.py` decodes a picture by its address (`fashion/re/pictures.py`), pads it with its own repeated, wrapped or mirrored edges, upscales it on the CPU and writes `tex_<name>.jpg`, or `tex_<name>.png` for a map of levels (16-bit grey). The model changes the colours a little, so the tool adds the difference between the original and the upscale, blurred by 1.5 texels: the mean colour of every place stays the original's. (With the exact mean per texel the stair steps of the original came back.)

| upscales | the originals | used by |
|---|---|---|
| `tex_p03_metal`, `tex_p03_plate` | the environment maps of the logo and of the plate | part 03 |
| `tex_p04_map` | the light levels of the map behind the credits | part 04 |
| `tex_p06_map` | the light levels of the splinters | part 06 |
| `tex_p07_hair` | the light levels of the first object with a trail | part 07 |
| `tex_p08_glow` | the light levels of the three coloured objects | part 08 |
| `tex_p09_head` | the environment map of the metal head | part 09 |
| `tex_p10_rock` | the environment map of the rock | part 10 |
| `tex_p11_waves` | the light levels of the inside view, like light on water | part 11 |
| `tex_p12_light` | the light levels of the tunnel | part 12 |
| `tex_p13_gold`, `tex_p13_shaft0` .. `tex_p13_shaft7` | the environment map of the wasp, and the shaft with its fan, a loop of eight rendered pictures | part 13 |
| `tex_p14_metal`, `tex_p14_stones`, `tex_p14_wood`, `tex_p14_wall`, `tex_p14_dome` | the environment map of the wheel and the textures of the room | part 14 |
| `tex_end_02` .. `tex_end_13` | the pictures in which the boy sinks into his sweater and falls | the end part |

The last row is an exception to the rule: these twelve are pictures of their own. Each is on screen for a few refreshes of a movement, and twelve separate redraws would not agree with each other from one picture to the next. The upscales do.
