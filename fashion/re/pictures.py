"""Every picture, texture and map the remake reads from FASHION.EXE, by overlay file and address, and a tool that decodes them.

usage (in fashion/re, inside the toolbox, after unpack.py):
    python3 -B pictures.py [NAME ...]          writes dump/pictures/NAME.png (all without a name) in the colours the demo shows
    python3 -B pictures.py --sheet OUT.png     all of them small on one sheet

../remake/tools/align_art.py (redraws) and ../remake/tools/upscale_art.py (upscales) import PICTURES and decode() from here.

An entry: name: dict(
    file    overlay file number (a part's addresses are near pointers: file offset - 0x20), or None for main's image
    at      address of the pixels (one byte each, a palette index)
    w, h    size in pixels;  stride: bytes from one line to the next (default w)
    palette (file, address, first index) of a 6-bit palette, or a list of them; or None for a level map
    pcx     True: `at` is the start of a PCX file (header, run-length coded lines) instead of the pixels
    keep    (first, last): only these indices are drawn, the others are black
    mask    True: lettering whose colours the demo applies itself; the redraw is a grey coverage mask
    use     'redraw'  drawn as it is, hand-drawn: a faithful redraw art/NAME.png
            'colour'  a texture read through the engine: a 4x upscale art/tex_NAME.jpg
            'level'   its indices are the quantity (levels 0..255): a 4x upscale art/tex_NAME.png, 16-bit grey
            'plain'   neither (say why in doc)
    pad     how the upscaler continues it past its edges: 'wrap', 'reflect' or 'edge'
    aspect  height of a pixel / its width where the picture is shown as it is (1.2 for 320x200, 0.9375 for 320x256 at 4:3)
    doc     what it shows and where the demo uses it)
"""
import argparse
import os
import struct

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
UNPACKED = os.path.join(HERE, 'unpacked')
PICTURES = {}

# ---- part 03: the logo
P03 = [(3, 0x17254, 0)]
PICTURES['p03_metal'] = dict(file=3, at=0x27254, w=256, h=195, palette=P03, use='colour', pad='reflect',
                             doc='the environment map of the metal emblem: brushed, coloured metal')
PICTURES['p03_plate'] = dict(file=3, at=0x33854, w=256, h=195, palette=P03, use='colour', pad='reflect',
                             doc='the environment map of the pink plate')
PICTURES['p03_name'] = dict(file=3, at=0x17554 + 128 * 320 + 48, stride=320, w=224, h=64, palette=P03, keep=(0xe0, 0xff),
                            use='redraw', aspect=1.2, doc='the group name, white hand lettering with a grey shadow on black: the part of the title '
                                'picture 0x17554 (320x200) below the emblem, colours 0xe0..')

# ---- part 04
P04_TEXT = [(4, 0x15280, 0xf0)]
for _name, _at, _doc in (('jace', 0x152b0, '"JACE *CODING"'), ('balance', 0x19130, '"BALANCE*CODING"'),
                         ('danny', 0x1cfb0, '"DANNY *GRAPHS"'), ('lowlife', 0x20e30, '"LOWLIFE*GRAPHS"'),
                         ('rogue', 0x24fb0, '"ROGUE *MUSIC"'), ('jenkins', 0x28e30, '"JENKINS*MUSIC"')):
    PICTURES['p04_text_' + _name] = dict(file=4, at=_at, w=320, h=50, palette=P04_TEXT, key=0, use='redraw', aspect=1.2,
                                         doc='a credit in red, embossed brush lettering, ' + _doc + ': rows 75..124 of the '
                                             'screen, over the moving picture; index 0 is transparent')
PICTURES['p04_map'] = dict(file=4, at=0x34cb0, w=256, h=195, palette=None, use='level', pad='edge',
                           doc='the environment map of the turning object: a cracked, veined stone ball, levels 1..60; the '
                               'palette (4, 0x349b0) runs from teal (0) to black (60)')

# ---- part 05
PICTURES['p05_girl'] = dict(file=5, at=0x8fd8, w=320, h=256, palette=[(5, 0x8cd8, 0)], use='redraw', aspect=0.9375,
                            doc='a painted girl with long red curls, seen to the hip: a hat with blue, white and dark grey '
                                'stripes and a small patch, an open green coat with a daisy patch over red, a blue cord, one hand '
                                'on her hip, a soft white outline, on magenta; part 06 wipes the same picture away')

# ---- part 06
PICTURES['p06_map'] = dict(file=6, at=0x110fc, w=256, h=195, palette=None, use='level', pad='edge',
                           doc='the environment map of the 250 shards: a ball with a bright spot, levels 0..63; they only use '
                               'texels 128..147 of both axes; the palette (6, 0x10afc) runs from black to pale teal')

# ---- part 07
PICTURES['p07_hair'] = dict(file=7, at=0x163e0, w=256, h=195, palette=None, use='level', pad='edge',
                            doc='the environment map of the brown blob: grey noise with a bright spot in an ellipse on black, '
                                'levels 0..63 of the ramp palette 0x160e0 (black, brown, pink white). Looks generated. The engine '
                                'reads 186x186 of it, and the feedback draws the noise out into hairs')

# ---- part 08
PICTURES['p08_glow'] = dict(file=8, at=0x10da4, w=256, h=195, palette=None, use='level', pad='reflect',
                            doc='the environment map of the three lights: a soft, slightly cloudy glow, levels 0..63. '
                                'Looks generated. The engine reads 186x186 of it; the program makes the palettes itself (0x10351)')

# ---- part 09
P09 = [(9, 0x4518c, 0)]
PICTURES['p09_background'] = dict(file=9, at=0x3578c, w=320, h=200, palette=P09, use='redraw', aspect=1.2,
                                  doc='golden curls of hair, painted, in two corners of a plain purple picture (colours 160..178): '
                                      'the background behind the head, revealed by squares that grow')
PICTURES['p09_head'] = dict(file=9, at=0x4548c, w=256, h=195, palette=P09, use='colour', pad='reflect',
                            doc='the environment map of the head: teal to white (colours 0..155); the engine reads 186x186 of it')

# ---- part 10
P10 = [(10, 0x161f8, 0)]
PICTURES['p10_rock'] = dict(file=10, at=0x164f8, w=256, h=195, palette=P10, use='colour', pad='reflect',
                            doc='the environment map of the flesh-coloured rock; the engine reads 186x186 of it')

# ---- the picture between parts 10 and 11 ("sys")
PSYS = [(11, 0x8263, 0)]                                       # part 11 loads the palette and fades the picture in and out
PICTURES['sys_picture'] = dict(file=2, at=0, w=640, h=512, palette=PSYS, use='plain', aspect=1.0,
                               doc='a painting, signed Danny: two adult models with tattoo-like body paint (a dragon, a carp), '
                                   'artistic nudity. Shown with its original pixels, without a redraw or an upscale. In the '
                                   '640x480 mode only the lines 25..504 of the 512 are on the screen (main 0x17f0e skips '
                                   '0x3e80 bytes)')
PICTURES['sys_picture_low'] = dict(file=1, at=0, w=360, h=480, palette=PSYS, use='plain', aspect=0.5625,
                                   doc='the same picture for machines without VESA (360x480 unchained); the remake does not use it')

# ---- part 11
PICTURES['p11_waves'] = dict(file=11, at=0x12a10, w=256, h=195, palette=None, use='level', pad='reflect',
                             doc='the environment map of the inside view: waves of light on water, levels 1..63 of the ramp '
                                 'palette 0x12710 (black, blue, teal, near white); the engine reads 186x186 of it and the '
                                 'feedback works on the levels')
PICTURES['p11_boots'] = dict(file=11, at=0x1f010, w=320, h=200, palette=[(11, 0x1ed10, 0)], use='redraw', aspect=1.2,
                             doc='a pair of laced boots seen from the front, a photograph in brown duotone, cut out with a soft '
                                 'white edge on a plain salmon ground; shown whole, then the program zooms into the pixel '
                                 '(212, 54), which is black')

# ---- part 12
PICTURES['p12_light'] = dict(file=12, at=0x2fc30, w=256, h=195, palette=None, use='level', pad='reflect',
                             doc='the environment map of the tunnel: one round, dithered glow, levels 0..15 of the ramp palette '
                                 '0x23330 (black, purple, blue, white)')
PICTURES['p12_clouds'] = dict(file=12, at=0x23630, w=256, h=195, palette=[(12, 0x23330, 0)], use='plain',
                              doc='a cloud texture for the tunnel, levels 0..15. All texture coordinates of the object are 0, so '
                                  'the program reads only its first texel (1), which it adds to the light')

# ---- part 13
P13_SHAFT = [(13, 0x5f788, 0)]
PICTURES['p13_gold'] = dict(file=13, at=0x2ae88, w=256, h=195, palette=[(13, 0x2ad08, 128)], use='colour', pad='reflect',
                            doc="the wasp's environment map: polished gold")
PICTURES['p13_glass'] = dict(file=13, at=0x37c28, stride=320, w=240, h=240, palette=[(13, 0x373c8, 192)], use='plain',
                             doc='the texture of the splinters: the 240 x 240 pixels at (32, 6) of p13_picture in 64 colours of '
                             'its own; shown with its original pixels, like p13_picture')
PICTURES['p13_picture'] = dict(file=13, at=0x4b788, w=320, h=256, palette=[(13, 0x4b488, 0)], use='plain', aspect=0.9375,
                               doc='a green woman under a blue sky, hand-drawn, shown whole at the end of the part in the '
                               '320x256 mode; shown with its original pixels')
for _k in range(8):
    PICTURES['p13_shaft%d' % _k] = dict(file=13, at=0x5fa88 + _k * 64000, w=320, h=200, palette=P13_SHAFT, use='colour', pad='edge',
                                        aspect=1.2, doc='the shaft with the turning fan at its end, rendered, picture %d of '
                                        'a loop of 8, a new one every refresh: upscale all eight alike, or the grain flickers. The '
                                        'demo mixes the palette with 20/256 white; the scene does that, not the picture' % _k)
PICTURES['p13_font'] = dict(file=13, at=0xdca88, w=212, h=16, palette=P13_SHAFT, use='redraw', aspect=1.2,
                            doc="the counter's letters, '1234567890faces', grey serifs on black, 15 pixels per digit and 62 for "
                            'the word: keep the letters where they are')

# ---- part 14
P14 = [(14, 0x3c85c, 0), (14, 0x48ed4, 0x28), (14, 0x554ec, 0x30), (14, 0x61bac, 0x70), (14, 0x6e29c, 0xc0)]
PICTURES['p14_metal'] = dict(file=14, at=0x3cb5c, w=256, h=195, palette=P14, use='colour', pad='edge',
                             doc='the environment map of the wheel\'s spokes: a grey metal ball, colours 0..0x27')
PICTURES['p14_stones'] = dict(file=14, at=0x4915c, w=256, h=195, palette=P14, use='colour', pad='reflect',
                              doc='the cobblestones of the floor (texels 13..182 are used), colours 0x28..0x2f')
PICTURES['p14_wood'] = dict(file=14, at=0x5575c, w=256, h=195, palette=P14, use='colour', pad='edge',
                            doc='the environment map of the wooden wheel and its hub, colours 0x30..0x6f')
PICTURES['p14_wall'] = dict(file=14, at=0x61d5c, w=256, h=195, palette=P14, use='colour', pad='edge',
                            doc='the grey plaster of the wall with the windows, texture coordinates in the file, colours 0x70..0xbf')
PICTURES['p14_dome'] = dict(file=14, at=0x6e35c, w=256, h=195, palette=P14, use='colour', pad='edge',
                            doc='the environment map of the ceiling and the dome in the wheel: brown plaster, colours 0xc0..0xff')
PICTURES['p14_boy'] = dict(file=14, at=0x2885c, w=320, h=256, palette=[(14, 0xa2df, 0)], use='plain', aspect=0.9375,
                           doc='the picture at the end of part 14: the drawing of end_00 (the background is 62/63 instead of '
                               'white and the letters LD are paler), so the remake shows the art of end_00')

# ---- the end part: PCX files in overlay file 15, main's palette
END = dict(file=15, pcx=True, w=320, h=256, palette=[(None, 0x1e556, 0)], pad='edge', aspect=0.9375)
PICTURES['end_00'] = dict(END, at=0x00000, use='redraw',
                          doc='a boy in a blue sweater that is far too large for him looks at us, on white, 320x256; the first '
                              'picture of the end part, and the last one of part 14')
PICTURES['end_01'] = dict(END, at=0x03ae4, use='redraw',
                          doc='end_00 with closed eyes: 72 pixels in x 149..175, y 28..47 differ, the rest is the same')
for _n, _at in enumerate((0x075c7, 0x0ad25, 0x0e32c, 0x11841, 0x1494f, 0x17948, 0x1a7cd, 0x1d21f, 0x1eee4, 0x20b34, 0x22aeb,
                          0x24a54), 2):
    PICTURES['end_%02d' % _n] = dict(END, at=_at, use='colour',
                                     doc='the boy sinks into his sweater and falls on his back: 12 pictures, each 87 ms on screen')
PICTURES['end_40'] = dict(END, at=0x7ce30, use='redraw',
                          doc='the last picture: the sweater lies flat with the soles of the shoes in front of it, above it the '
                              'lettering "FASHION for men by", below it "Logic Design". Pictures 14 to 39 are this one with '
                              'the lettering still fading in or being written, so the remake makes them from it')

_images = {}


def image(file):
    """main's 32-bit segment (None) or an overlay file; a part's image starts after its 32-byte header"""
    if file not in _images:
        if file is None:
            _images[file] = open(os.path.join(UNPACKED, 'fashion_img.bin'), 'rb').read()
        else:
            d = open(os.path.join(UNPACKED, 'files', '%02d.bin' % file), 'rb').read()
            _images[file] = d[0x20:] if d[:2] == b'LD' else d
    return _images[file]


def palette(entries):
    """256 x 3 floats 0..1"""
    pal = np.zeros((256, 3))
    for file, at, first in entries:
        d = np.frombuffer(image(file), np.uint8)[at:at + 3 * (256 - first)]
        n = len(d) // 3
        pal[first:first + n] = (d[:3 * n].reshape(-1, 3) & 63) / 63.0
    return pal


def pcx(p):
    d, at, px = image(p['file']), p['at'] + 0x80, bytearray()
    while len(px) < p['w'] * p['h']:
        run, value = (d[at] & 0x3f, d[at + 1]) if d[at] >= 0xc0 else (1, d[at])
        at += 2 if d[at] >= 0xc0 else 1
        px += bytes([value]) * run
    return np.frombuffer(bytes(px[:p['w'] * p['h']]), np.uint8).reshape(p['h'], p['w'])


def indices(p):
    if p.get('pcx'):
        return pcx(p)
    s = p.get('stride', p['w'])
    d = np.frombuffer(image(p['file']), np.uint8)[p['at']:p['at'] + s * p['h']]
    if len(d) < s * p['h']:
        d = np.concatenate([d, np.zeros(s * p['h'] - len(d), np.uint8)])
    return d.reshape(p['h'], s)[:, :p['w']]


def decode(name):
    """(h, w, 3) floats 0..1: the picture in its colours; a level map as grey index / 255"""
    p = PICTURES[name]
    idx = indices(p)
    if 'keep' in p:
        idx = np.where((idx >= p['keep'][0]) & (idx <= p['keep'][1]), idx, 0)
    if p['palette'] is None:
        return np.repeat(idx[..., None] / 255.0, 3, axis=2)
    return palette(p['palette'])[idx]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('names', nargs='*')
    ap.add_argument('--sheet')
    a = ap.parse_args()
    names = a.names or list(PICTURES)
    out = os.path.join(HERE, 'dump', 'pictures')
    os.makedirs(out, exist_ok=True)
    ims = {n: Image.fromarray((decode(n) * 255 + 0.5).astype(np.uint8)) for n in names}
    if a.sheet:
        from PIL import ImageDraw
        cols, cell = 6, 200
        rows = (len(ims) + cols - 1) // cols
        sheet = Image.new('RGB', (cols * cell, rows * (cell + 12)), (40, 40, 40))
        d = ImageDraw.Draw(sheet)
        for i, (n, im) in enumerate(ims.items()):
            im.thumbnail((cell - 4, cell - 4))
            x, y = i % cols * cell, i // cols * (cell + 12)
            sheet.paste(im, (x, y + 12))
            d.text((x, y), '%s %dx%d %s' % (n, PICTURES[n]['w'], PICTURES[n]['h'], PICTURES[n]['use']), fill=(255, 255, 0))
        sheet.save(a.sheet)
        return
    for n, im in ims.items():
        im.save(os.path.join(out, n + '.png'))
        print(n, im.size, PICTURES[n]['use'])


if __name__ == '__main__':
    main()
