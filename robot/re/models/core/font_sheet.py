"""der piipo's font at code32 0x23fa (before the start-up shift): 22 rows of 0x6e0 = 1760 bytes (the printer draws rows 0..19), values 0..3,
55 glyph cells of 32 columns; the glyph table 0xbb3a (pairs: character, width; 0 ends it) names cell k.

Writes (in models/core/):
  font_sheet_indexed.png  1760x20, the stored values 0..3 (as 0, 85, 170, 255)
  font_sheet_x4.png       x4, levels as grey, cell borders blue, each glyph's width red
  font_glyphs.png         the glyphs as the printer cuts them (width columns of each cell), x4, with labels
  font_levels.png         x8 crops of a few glyphs, level 1 red, 2 green, 3 white
and prints the glyph table, per-glyph statistics (ink extent, empty columns) and level counts.
"""
import os
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
img = open(os.path.join(RE, 'unpacked', 'religion.bin'), 'rb').read()
B = 0xec0
font = np.frombuffer(img[B + 0x23fa:B + 0x23fa + 0x9740], np.uint8).reshape(22, 1760).copy()
tab = []
a = 0xbb3a
while img[B + a]:
    tab.append((img[B + a], img[B + a + 1]))
    a += 2
print('glyph table: %d entries' % len(tab))
names = {0x84: 'a-umlaut (CP437 0x84)', 0x94: 'o-umlaut (CP437 0x94)'}
print('levels in the whole sheet:', {v: int((font == v).sum()) for v in range(4)})
rows = []
for k, (c, w) in enumerate(tab):
    cell = font[:, k * 32:(k + 1) * 32]
    ink = np.nonzero(cell.any(axis=0))[0]
    inkr = np.nonzero(cell.any(axis=1))[0]
    x0, x1 = (int(ink[0]), int(ink[-1])) if len(ink) else (-1, -1)
    y0, y1 = (int(inkr[0]), int(inkr[-1])) if len(inkr) else (-1, -1)
    outside = int(cell[:, w:].astype(bool).sum())
    lv = [int((cell[:, :w] == v).sum()) for v in (1, 2, 3)]
    rows.append((k, c, w, x0, x1, y0, y1, outside, lv))
    print('cell %2d %-24s width %2d  ink columns %2d..%2d rows %2d..%2d  ink beyond width %d  levels 1/2/3 %s' % (
        k, repr(chr(c)) if c < 128 else names[c], w, x0, x1, y0, y1, outside, lv))
# unused cells
used = len(tab)
print('cells beyond the table (%d..54): ink %d' % (used, int(font[:, used * 32:].astype(bool).sum())))

grey = (font.astype(np.uint16) * 85).astype(np.uint8)
Image.fromarray(grey).save(os.path.join(HERE, 'font_sheet_indexed.png'))
S = 4
big = np.repeat(np.repeat(grey, S, 0), S, 1)
rgb = np.stack([big] * 3, -1)
for k, (c, w) in enumerate(tab):
    rgb[:, k * 32 * S, :] = (0, 0, 255)
    rgb[:, min((k * 32 + w) * S, rgb.shape[1] - 1), :] = (255, 0, 0)
Image.fromarray(rgb).save(os.path.join(HERE, 'font_sheet_x4.png'))
# glyphs cut out, laid out in rows with labels
cols = 14
cw, ch = 32 * S + 8, 22 * S + 22
sheet = Image.new('RGB', (cols * cw, ((len(tab) + cols - 1) // cols) * ch), (40, 40, 60))
d = ImageDraw.Draw(sheet)
for k, (c, w) in enumerate(tab):
    g = grey[:, k * 32:k * 32 + w]
    gi = Image.fromarray(np.repeat(np.repeat(g, S, 0), S, 1))
    x, y = (k % cols) * cw + 4, (k // cols) * ch + 18
    sheet.paste(gi, (x, y))
    lab = chr(c) if c < 128 else ('a:' if c == 0x84 else 'o:')
    d.text((x, y - 15), '%s w%d' % (lab, w), fill=(255, 255, 0))
sheet.save(os.path.join(HERE, 'font_glyphs.png'))
# false colours x8 for a few glyphs
pick = [k for k, (c, w) in enumerate(tab) if chr(c) in 'ARagos.' or c in (0x84, 0x94)]
pal = np.array([(0, 0, 0), (255, 60, 60), (60, 220, 60), (255, 255, 255)], np.uint8)
parts = []
for k in pick:
    c, w = tab[k]
    g = pal[font[:, k * 32:k * 32 + w]]
    g = np.repeat(np.repeat(g, 8, 0), 8, 1)
    parts.append(g)
    parts.append(np.full((176, 8, 3), 80, np.uint8))
Image.fromarray(np.concatenate(parts, 1)).save(os.path.join(HERE, 'font_levels.png'))
