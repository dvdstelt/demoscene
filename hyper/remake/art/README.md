# Redrawn pictures and upscaled textures

High-resolution redraws of the pictures *Hyperventilation* shows as they are, made from the original pictures. The remake shows them by default; `--original-art` shows the original pixels. They are faithful to the original: the same composition, letters, proportions, framing and colours, with only the resolution and the detail changed. They are derived from the work of Byterapers Inc's graphicians (the demo credits Mistral, Mike and Jate for its graphics) and from the published photographs of ABBA that the demo scanned, and stay under the same non-commercial terms as the rest of this project (see [NOTICE.md](../../../NOTICE.md)). The recipe is [docs/redrawing-pictures.md](../../../docs/redrawing-pictures.md).

`tools/align_art.py --upload NAME OUT.png` makes the picture to upload (the original's pixels, a palette picture through its own palette, scaled up with nearest-neighbour to the 4:3 screen, 5 × 6 per pixel; a group of letterings or titles stacked in one picture); `tools/align_art.py NAME REDRAW.png` fits the redraw onto the original (a scale in x and y and an offset) and writes it here, covering exactly the original's frame. The numbers below are its residual: the RMS colour difference (0..255) in the original's grid, the share of pixels where one picture is background and the other is not, and the correlation of the detail (1.000 = every shape in place). For the credit names, written as grey coverage masks, the RMS compares a mask with the original's colours and only the correlation says how well they fit.

What is not redrawn:

- **The lyric cards** (`beauty`, `love`, `whathap`, `iwish`, `itused`, `when`, `SOS`, `thelove`, `SOS2`, `gone`, `gone2`, `youjust`): they quote a song's lyrics, which this project does not reproduce, and they were not given to an image generator. The remake draws them smooth from their own pixels at run time (`src/hyper/writer*`).
- **The noise frames** `Roskaa1..7`: scanned video noise, the original's grain; drawn with one cell per original pixel.
- **Everything the parts read through palette indices, tables or as maps**: the 3D scenes' textures and environment maps, the 2D effects' textures, the bump map, the flare sprites. They are upscaled instead (below).
- `PHOTO.PNG` and `tokavek.PNG` are in Hyper.dat but the demo never shows them.

## The pictures

All made on 15 December 2026, in ChatGPT unless the row says otherwise; one conversation per upload. "First attempt" means the first picture ChatGPT made was kept. `--match` gives the redraw the original's colour distribution per channel.

| file | original | shows | made | fit |
|---|---|---|---|---|
| `purple.png` | `purple.png`, 320 × 200 | the writer's painting at 33:00: a pale, green-skinned woman with dark hair and red lips, black curling strands, a stormy sky with lightning and fires on dark water | first attempt; `--match` | RMS 11.0, background 2.18 %, correlation 0.947 |
| `mrsex.png`, `gurdan.png`, `mistral.png`, `mike.png`, `jate.png`, `yolque.png`, `lebeau.png`, `and.png` | the credit names, 85..157 × 24..27, and the sign between the music names, 21 × 24 | white capitals of a squared, stencil-like typeface on black, as grey coverage masks | one upload of all eight (group `names`); the third attempt in the same conversation: the first had strokes much too thick with drips and blobs, the second strokes too thin with stair-stepped edges and without the stencil breaks | correlation 0.946 / 0.948 / 0.954 / 0.936 / 0.965 / 0.961 / 0.949 / 0.974 |
| `bytelogo.png`, `hyperven.png` | the titles, 320 × 86 and 320 × 79 | photographs of white embossed label tape on black: "BYTERAPERS", and "HYPERVENTILATION" on a band of faint grey streaks | one upload of both (group `tapes`), first attempt, asked for "a sharp, detailed photograph" | RMS 11.0 / 16.8, background 1.47 / 12.33 % (the streaks in the black), correlation 0.988 / 0.966 |
| `code.png` | `code.PNG`, 320 × 135 | the code credits' card: turquoise label tape | first attempt | RMS 4.4, background 0.83 %, correlation 0.990 |
| `gfx.png`, `musa.png` | `gfx.PNG`, 259 × 82, `musa.PNG`, 231 × 157 | the graphics and music credits' cards: orange-brown and yellow label tape | one upload of both (group `tapes2`), first attempt | RMS 4.6 / 6.6, background 1.19 / 0.77 %, correlation 0.977 / 0.986 |
| `lasit.png` | `LASIT.PNG`, 320 × 200 | photograph: a close-up of the four in winter clothes against a pale sky | first attempt; `--match` | RMS 12.1, background 1.99 %, correlation 0.949 |
| `abba.png` | `ABBA.PNG` | photograph: the band on stage in blue and white costumes before a sign of light bulbs | first attempt; `--match` | RMS 18.5, background 4.34 %, correlation 0.963 |
| `folio.png` | `FOLIO.PNG` | photograph: the four wrapped in crumpled silver foil on orange | first attempt; `--match` | RMS 10.5, background 0.03 %, correlation 0.945 |
| `lavalla1.png` .. `lavalla4.png` | `LAVALLA1..4.PNG` | photographs: the two singers on stage (1 and 3 with large black areas) | first attempts; `--match` | RMS 15.2 / 15.9 / 8.3 / 12.8, background 2.23 / 4.63 / 1.34 / 5.32 %, correlation 0.924 / 0.947 / 0.955 / 0.943 |
| `skenenp2.png` | `skenenp2.PNG` | two cut-out photographs of a person in a striped green cardigan at the edges, black in the middle; the writer draws it with black as the transparent colour (sprite type 1), so the redraw keeps a pure black middle | first attempt; `--match` | RMS 10.5, background 3.17 %, correlation 0.974 |
| `abba41-2.png` | `Abba41-2.PNG` | photograph: the four in white robes with blue trim before a cream wallpaper with blue leaves | **Comfy Cloud** (ChatGPT refused the picture; see below) | RMS 9.2, background 0.17 %, correlation 0.993 |
| `abba45.png` | `abba45.PNG` | photograph: the four in white satin jumpsuits on black | first attempt; `--match` | RMS 10.7, background 0.66 %, correlation 0.976 |
| `raita.png` | `raita.png` | photograph, out of focus: a person in a striped sweater on pink (ball2's background) | first attempt, asked to stay as out of focus as it is; `--match` | RMS 3.9, background 0.91 %, correlation 0.979 |
| `keltanai.png` | `keltanai.png` | photograph: a person sitting in a light green knitted coat on yellow (dmoykk2's background) | first attempt; `--match` | RMS 8.3, background 0.54 %, correlation 0.954 |
| `metanain.png` | `metanain.png` | photograph: a person in an orange sweater and white trousers on black (meta1's background) | first attempt; `--match` | RMS 8.6, background 0.22 %, correlation 0.963 |

## The prompts

The photographs: "This is a 320x200 pixel photograph from the 1998 MS-DOS demo "Hyperventilation" by Byterapers Inc, scaled up with nearest-neighbour (pixels 5 wide and 6 tall, as the demo's 320x200 screen is shown at 4:3): (what it shows, the description in `tools/align_art.py`). Make a faithful high-resolution redraw of it, as a sharp, detailed photograph of exactly this picture: the same composition, poses, faces, proportions and framing, every part at exactly the same position and size in the frame, the same colours and the same lighting; only the resolution and the detail change: remove the pixelation, the colour banding and the scanning noise. Do not add, remove or move anything, do not crop or zoom. A landscape 4:3 image, as large as you can make it." The pictures with large black areas added "the black area exactly as it is"; `raita` asked for "a smooth, detailed photograph ... just as out of focus as it is ... do not sharpen it".

The titles and the credit cards: what the picture shows ("a strip of white embossed label tape with the word ..., slightly tilted, on black"), "They are photographs of real label tape. Make a faithful high-resolution redraw of it, as a sharp, detailed photograph of exactly this picture: the same layout, every piece at exactly the same position, size and angle, exactly the same letters, letter shapes and spacing as embossed into the tape, the same colours and lighting, the same faint streaks in the black; only the resolution and the detail change: remove the pixelation. Do not add, remove or move anything, do not crop or zoom."

The credit names: "... the credit names ... in white capitals of a squared, stencil-like typeface on black. Make a faithful high-resolution redraw of it: the same layout, every word at exactly the same position and size, exactly the same text letter for letter, the same typeface, letter shapes, the small gaps in the letters, stroke weight and letter spacing; pure white letters with smooth, crisp anti-aliased edges on a pure black background; only the resolution changes. Do not add, remove or move anything, do not crop or zoom; no shadows, glow, outlines or texture." The follow-ups in the same conversation asked for thin strokes of even width with square ends and the breaks where the original has them (second attempt), then for the stroke width between the two attempts, the stencil breaks and smooth edges without stair steps (third attempt, kept).

The painting: what it shows part by part, then the photographs' instructions with "a faithful high-resolution redraw" in place of "photograph".

## Comfy Cloud: `abba41-2`

ChatGPT refused `Abba41-2.PNG` (a content policy message, no picture). It was redrawn on [Comfy Cloud](https://cloud.comfy.org) with Qwen-Image-Edit-2511 as in the recipe, in one run of the free tier with two branches, seed 1303: [`re/comfyui/hyper-redraw-1.json`](../../re/comfyui/hyper-redraw-1.json). Picture 1 is the upload resized with Lanczos to 1408 × 1056 and blurred with a 1.2-pixel Gaussian; the reference is `abba45.png` (the redraw above) at 1024 × 768. The prompt: "Redraw Picture 1 as a sharp, detailed, high-resolution photograph: a 1970s studio photograph with natural skin, fine detail in the hair and the fabric and a little film grain[, in exactly the same photographic style as Picture 2. Picture 1 is a low-resolution scan of a photograph of the same four people as in Picture 2]. Keep everything in Picture 1 exactly as it is:" with the list of its parts, the same closing sentences as the ChatGPT prompts, and "Do not take the clothes, the poses or the black background from Picture 2"; the negative prompt "pixelated, pixel art, jagged edges, dithering, blurry, low resolution, jpeg artifacts, extra limbs, extra fingers, deformed faces, satin jumpsuits, black background".

- With the reference: the model made a new picture of the four sitting in a row, in the reference's framing (correlation 0.14); not used.
- Without the reference: every person, hand and fold in place (correlation 0.954), but the background came out pale blue, because the prompt described it as "a pale blue floral background" (the description in `align_art.py` was wrong; it is now corrected). Kept, with the colours taken from the original: `align_art.py --colours 1.5` replaces everything coarser than a Gaussian of 1.5 original pixels by the original's colours and keeps the redraw's finer detail. After that: RMS 9.2, correlation 0.993.

## How the parts use them

- **The photographs and the painting** are drawn by the writer as full-screen pictures, alpha-blended over the part, as the original blends its pixels (`src/hyper/writer*`). `skenenp2` is drawn with black as the transparent colour. `keltanai`, `metanain` and `raita` are the backgrounds of dmoykk2, meta1 and ball2.
- **The credit names and the titles' strips** are drawn by the writer through the original's sprite modes; for the names, the redraw's grey level stands for the original's index (the grey ramp), so the mode's maths stays the same. The label-tape cards are drawn in colour.

## The upscaled textures

The textures, maps and sprites the parts read through palettes, tables or as maps are not drawn as they are: the 3D engine maps its textures on the objects and environment-maps others, the flare system stamps its sprites, the 2D effects read their textures through 8 × 8 grids and shade tables, the field warps of fil and blob displace their textures, and the bump map gives heights. A redraw would move their pixels. They are upscaled 4× instead, with Real-ESRGAN's `realesr-general-x4v3` model (BSD-3-Clause, <https://github.com/xinntao/Real-ESRGAN>): it keeps every pixel where it is. `tools/upscale_art.py` decodes each one in the colours it is stored with (a palette picture through its own palette), pads it with its own wrapped (tiling textures) or repeated edges (sprites), upscales it on the CPU and writes `tex_<name>.jpg`, or `tex_<name>.png` for the bump map (16-bit grey, 65535 × level / 255). Made on 15 December 2026; `tools/upscale_art.py --sheet OUT.jpg NAME ..` puts a crop of each original next to its upscale.

| upscales | the originals | used by |
|---|---|---|
| `tex_0floor`, `tex_0ikkuna`, `tex_0reuna`, `tex_6`, `tex_ball`, `tex_ballmid`, `tex_doom`, `tex_envgreen`, `tex_envi2`, `tex_envplane`, `tex_hissi`, `tex_kuvio`, `tex_laatta`, `tex_lattia`, `tex_marmori2`, `tex_morenv`, `tex_mormap`, `tex_moykyenv`, `tex_moykymap`, `tex_orionmos`, `tex_plate`, `tex_pylvas`, `tex_rako`, `tex_ruoho`, `tex_seina`, `tex_seina2` | the 3D scenes' textures and environment maps (the materials of the .3DS files) | the 3D parts |
| `tex_glow`, `tex_particle`, `tex_lens` | the flare system's glow and particle sprites and the lens elements' mask (`lens.png` is a BMP) | the parts with light flares and particles |
| `tex_forcemap`, `tex_forcemao`, `tex_holemap0`, `tex_holemap1`, `tex_mulju00a`, `tex_mulju00b` | the 2D effects' textures; `MEFIS.PNG` is the same file as `forcemap.png`, so mefis uses forcemap's upscale | forcemap, holemap, mulju, mefis |
| `tex_isomap`, `tex_metamap0`, `tex_metaenv0` | the metaballs' textures and environment map | meta1, metamap |
| `tex_fil`, `tex_blob` | the field warps' textures | fil, blob |
| `tex_morbump` | the bump map (heights); `Bump.png` is the same file as `MORBUMP.PNG` | blob, metamap |

The remake still computes every colour from the original's texels as the original does and adds only the upscale's detail; `--original-art` turns the upscales off with the redraws.

The particle sprite is the exception: it is a 16 × 16 cone, a straight ramp of about 45 levels per texel up to a top of two texels. The model made it a flat disc with steps (9 % of its pixels at 250 or more, against 1 % in the original), which made hallu's comet look like a string of bubbles, so `tex_particle` is a bicubic 4× interpolation of the original, made by the same tool.
