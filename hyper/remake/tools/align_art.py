"""Fits a high-resolution redraw of one of Hyperventilation's pictures onto the original and writes art/NAME.png.

    python3 tools/align_art.py --upload NAME OUT.png          the nearest-neighbour picture to give the image generator
    python3 tools/align_art.py NAME REDRAW.png [--match]      fit the redraw and write art/NAME.png (or art/<name>.png
                                                              for each picture of a group)
    python3 tools/align_art.py --sheet OUT.jpg NAME [NAME ..] comparison sheet: original | redraw
(inside the toolbox: numpy + PIL). The fit is Contrast's (contrast/remake/tools/align_art.py).

NAME is a picture of PICTURES below or a group of GROUPS: a PNG of Hyper.dat (read with hyper/re/files.py from
hyper/original/Hyper.dat; true colour, or a palette picture through its own 8-bit palette), on the 320x200 screen at
4:3, so one original pixel is 1.2 times as tall as wide.

- opaque pictures (purple): uploaded as they are, written as RGB;
- lettering (the credit names): white letters anti-aliased with a grey ramp on black; uploaded white on black,
  written as a grey coverage mask (L) covering the picture's whole frame, white the ramp's top;
- groups (names): the pictures of one lettering style stacked in one upload, so that they come back in one style;
  each is fitted on its own in its part of the redraw.

The fit maps redraw pixel coordinates (x, y) to original pixel coordinates (u, v): u = sx * x + tx, v = sy * y + ty,
comparing both in the original's grid (the redraw area-averaged into it, both blurred so that detail the original
does not have does not count): a brute-force search over scale and offset, then Nelder-Mead with less and less blur.
It prints the residual (RMS of the colour difference 0..255 in the original's grid, plain and with a 1-pixel blur,
the share of pixels where one picture is background and the other is not, and the correlation of the detail).
--match gives the redraw the original's colour distribution per channel (quantile matching in the original's grid);
--colours S takes the colours from the original instead, at the scale of a Gaussian of S original pixels, and keeps
only the redraw's finer detail: redraw + (original - redraw in the original's grid), both blurred by S and sampled
back into the redraw's pixels (for a redraw whose shapes fit but whose colours drifted);
lettering is always levelled so that its letters are the ramp's white and its background black.

Options:
  --range R         search offsets up to R original pixels and scales up to 1 +- R/100 (default 12)
  --uniform         one scale for x and y
  --match           match the colours to the original's
  --colours S       take the colours from the original at the scale of S original pixels (for example 1.5)
  --out FILE        output (default ../art/NAME.png next to this script)
  --art DIR         where to write a group's pictures and read them for --sheet (default ../art)
"""
import argparse
import io
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.join(HERE, '..', '..', 're')
sys.path.insert(0, RE)
import files  # noqa: E402

ART = os.path.join(HERE, '..', 'art')
SCREEN_ASPECT = 1.2
KEY = np.array([0.0, 0.0, 255.0])

# name: the Hyper.dat file, what it shows (for the prompt); text: lettering; key: the transparent index
PICTURES = {
    'purple': dict(file='purple.png', what='a digitally painted portrait of a pale, green-skinned woman with dark '
                   'hair, dark red eyes and red lips, black curling strands around her head, a stormy sky with '
                   'lightning, fires and red smoke on dark water at the right'),
}
for _n, _f, _t in [('mrsex', 'mrsex.PNG', 'MR.SEX'), ('gurdan', 'gurdan.PNG', 'GURDAN'),
                   ('mistral', 'mistral.PNG', 'MISTRAL'), ('mike', 'mike.PNG', 'MIKE'), ('jate', 'JATE.PNG', 'JATE'),
                   ('yolque', 'yolque.PNG', 'YOLQUE'), ('lebeau', 'lebeau.PNG', 'LEBEAU'), ('and', 'and.PNG', 'X')]:
    PICTURES[_n] = dict(file=_f, text=True, what='the credit name "%s" in white squared stencil-like capitals' % _t)
# the photographs the writer shows over the parts (notes-writer.md) and the parts' backgrounds (notes-scenes-a.md,
# notes-scenes-b.md)
PHOTOS = {
    'lasit': ('LASIT.PNG', 'a close-up of four smiling people in winter clothes, a man with fair hair at the left, a '
              'blonde woman and a woman with dark auburn hair in the middle, a bearded man with sunglasses at the '
              'right, against a pale sky'),
    'abba': ('ABBA.PNG', 'a band of four on stage in shiny blue and white costumes, arms raised, before a large sign of '
             'light bulbs on black'),
    'folio': ('FOLIO.PNG', 'four people standing in a row, wrapped in pieces of crumpled silver foil, against a plain '
              'orange studio background'),
    'lavalla1': ('LAVALLA1.PNG', 'two women singing on a dark stage at the right, in white and gold costumes, in yellow '
                 'stage light; the left half is black'),
    'lavalla2': ('LAVALLA2.PNG', 'two women on stage in long gold-patterned capes and white suits, a red-haired woman '
                 'singing at the left, a blonde woman at the right, red and blue stage smoke behind them'),
    'lavalla3': ('LAVALLA3.PNG', 'a woman singing on a stage at the far left, in blue stage light and smoke; the rest '
                 'of the picture is black'),
    'lavalla4': ('LAVALLA4.PNG', 'two women on stage, a dark-haired woman singing into a microphone and a blonde woman '
                 'with a raised arm in a white feather boa, a drum kit and blue-green stage light behind them'),
    'skenenp2': ('skenenp2.PNG', 'two cut-out photographs of a person in a long green knitted cardigan, at the left and '
                 'at the right edge; the middle is pure black'),
    'abba41-2': ('Abba41-2.PNG', 'four people in white robes with blue trim, sitting close together before a pale '
                 'cream wallpaper with blue leaves'),
    'abba45': ('abba45.PNG', 'four people in white satin jumpsuits on black, two men standing at the left and right, '
               'two women in front between them'),
    'raita': ('raita.png', 'a person in a striped knitted sweater, blurred, against a flat pink background'),
    'keltanai': ('keltanai.png', 'a person sitting, in a light green knitted coat with dark stripes, against a flat '
                 'yellow background at the left'),
    'metanain': ('metanain.png', 'a person in an orange knitted sweater and white trousers, at the lower right, on '
                 'pure black'),
}
for _n, (_f, _t) in PHOTOS.items():
    PICTURES[_n] = dict(file=_f, photo=True, what=_t)
# the titles: photographs of embossed label tape on black (scanned, with faint streaks in the black)
for _n, _f, _t in [('bytelogo', 'bytelogo.PNG', 'a strip of white embossed label tape with the word BYTERAPERS, '
                    'slightly tilted, on black'),
                   ('hyperven', 'hyperven.PNG', 'a strip of white embossed label tape with the word '
                    'HYPERVENTILATION, slightly tilted, on a black background with faint grey streaks'),
                   ('code', 'code.PNG', 'two pieces of turquoise embossed label tape, ABBA and LOVE, tilted, on a '
                    'black background with faint streaks'),
                   ('gfx', 'gfx.PNG', 'two pieces of orange-brown embossed label tape, NUDITY and TRIP, tilted, on '
                    'black'),
                   ('musa', 'musa.PNG', 'three pieces of yellow embossed label tape, SMOKIN\', ABBA and SKINS, going '
                    'down diagonally, on a black background with faint streaks')]:
    PICTURES[_n] = dict(file=_f, what=_t)
# The groups: members stacked with `gap` rows between them and around them, at `x` from the left (or centred, x
# None), the canvas padded with the background to the shown aspect (width / height at 4:3) if `aspect` is set.
GROUPS = {'names': dict(members=['mrsex', 'gurdan', 'mistral', 'mike', 'jate', 'yolque', 'lebeau', 'and'], gap=10,
                        x=12, aspect=None),
          'tapes': dict(members=['bytelogo', 'hyperven'], gap=10, x=None, aspect=None),
          'tapes2': dict(members=['gfx', 'musa'], gap=10, x=None, aspect=None)}

_bin = None


def decode_png(name):
    """(indices (h, w) or None, the picture (h, w, 3) 0..255)"""
    im = Image.open(io.BytesIO(files.read(PICTURES[name]['file'])))
    if im.mode == 'P':
        p = np.zeros((256, 3))
        q = np.array(im.getpalette()[:768], np.float64).reshape(-1, 3)
        p[:len(q)] = q
        px = np.array(im)
        return px, p[px]
    return None, np.array(im.convert('RGB'), np.float64)


def spec(name):
    if name not in PICTURES and name not in GROUPS:
        sys.exit('unknown picture %s (one of %s)' % (name, ', '.join(list(PICTURES) + list(GROUPS))))
    return PICTURES.get(name, {})


def keyed(name):
    return spec(name).get('key') is not None


def background(name):
    return KEY if keyed(name) else np.zeros(3)


def composite(name, rgb, alpha):
    return rgb * alpha[..., None] + background(name) * (1 - alpha[..., None])


def load_original(name):
    """RGB (h, w, 3) 0..255 (black where transparent) and alpha (h, w) 0 or 1. Lettering: its background index (the
    most frequent) black."""
    s = spec(name)
    px, rgb = decode_png(name)
    if s.get('text') and px is not None:
        bgi = np.bincount(px.ravel()).argmax()
        rgb = rgb.copy()
        rgb[px == bgi] = 0
        return rgb, np.ones(px.shape)
    if keyed(name):
        alpha = (px != s['key']).astype(np.float64)
        return rgb * alpha[..., None], alpha
    return rgb, np.ones(rgb.shape[:2])


def canvas_layout(name):
    """The upload's canvas: [(member, x offset, y offset)], width, height in original pixels."""
    if name in GROUPS:
        g = GROUPS[name]
        members, gap = g['members'], g['gap']
        sizes = [load_original(n)[1].shape for n in members]
        CW = max(w for _, w in sizes) + (2 * g['x'] if g['x'] is not None else 0)
        content = sum(h for h, _ in sizes) + gap * (len(members) + 1)
        CH = content if g['aspect'] is None else max(content, int(round(CW / g['aspect'] / SCREEN_ASPECT)))
        y = (CH - content) // 2 + gap
        rows = []
        for n, (h, w) in zip(members, sizes):
            rows.append((n, g['x'] if g['x'] is not None else (CW - w) // 2, y))
            y += h + gap
        return rows, CW, CH
    h, w = load_original(name)[1].shape
    aspect = spec(name).get('aspect')
    if aspect is None:
        return [(name, 0, 0)], w, h
    CW = max(w, int(round(h * SCREEN_ASPECT * aspect)))
    CH = max(h, int(round(CW / aspect / SCREEN_ASPECT)))
    return [(name, (CW - w) // 2, (CH - h) // 2)], CW, CH


def upload_scale(cw):
    k = max(1, int(round(1000.0 / (5 * cw))))
    return 5 * k, 6 * k



# ---- keyed pictures (Vivid Experiment's)

def unmix(img, key=KEY, t=0.0):
    """Keyed redraw (h, w, 3) -> colour (h, w, 3) and alpha (h, w) (Inside's align_art.py): the distance from the key
    along the key's direction (for blue: B - (R + G) / 2) is (1 - a) times the key's own. With t > 0 the picture has
    colours of its own along that direction (up to t): those pixels are opaque, and an edge pixel is a mix of the key
    and the colour of the opaque pixels around it (their mean distance, a Gaussian of 4 pixels)."""
    kd = key[2] - (key[0] + key[1]) / 2.0
    d = img[..., 2] - (img[..., 0] + img[..., 1]) / 2.0
    if t > 0:
        solid = (d < t).astype(np.float64)
        w = blur(solid[..., None], 4.0)[..., 0]
        dc = np.where(w > 1e-3, blur((d * solid)[..., None], 4.0)[..., 0] / np.maximum(w, 1e-3), 0.0)
        dc = np.minimum(dc, t)
        a = np.where(solid > 0, 1.0, np.clip((kd - d) / (kd - dc), 0.0, 1.0))
    else:
        a = np.clip(1.0 - d / kd, 0.0, 1.0)
    a = np.clip((a - 0.03) / 0.94, 0.0, 1.0)
    c = np.where(a[..., None] > 1e-3, (img - (1 - a[..., None]) * key) / np.maximum(a[..., None], 1e-3), 0.0)
    return np.clip(c, 0, 255), a


def despill_bleed(c, a):
    """A keyed redraw's colour, ready for filtering with straight alpha: where the picture is partly transparent its
    blue is held to max(R, G) (the generator's key that is left in hair and edges), and the transparent pixels take
    the colour of the opaque ones near them (a normalised Gaussian of 3 pixels, repeated outwards), so that a filtered
    or mipmapped read of the edge mixes in the picture's own colours, not black."""
    c = c.copy()
    edge = (a > 0.0) & (a < 0.98)
    c[..., 2] = np.where(edge, np.minimum(c[..., 2], np.maximum(c[..., 0], c[..., 1])), c[..., 2])
    w = a.copy()
    acc = c * a[..., None]
    out = c.copy()
    filled = a > 0.5
    for _ in range(6):
        wb = blur(w[..., None], 3.0)[..., 0]
        cb = blur(acc, 3.0) / np.maximum(wb, 1e-6)[..., None]
        new = (~filled) & (wb > 1e-3)
        out[new] = cb[new]
        filled |= new
        w = np.where(filled, 1.0, 0.0)
        acc = out * w[..., None]
    t = np.clip(a * 2.0, 0.0, 1.0)[..., None]   # partly transparent pixels keep their own colour
    return c * t + out * (1 - t)


# ---- fitting (as DOPE's and 303's)

def gauss_kernel(sigma):
    r = max(1, int(np.ceil(3 * sigma)))
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    return k / k.sum()


def blur(img, sigma):
    """Separable Gaussian blur of an (h, w, c) array, edges extended."""
    if sigma <= 0:
        return img
    k = gauss_kernel(sigma)
    r = len(k) // 2
    p = np.pad(img, ((r, r), (0, 0), (0, 0)), mode='edge')
    img = sum(k[i] * p[i:i + img.shape[0]] for i in range(len(k)))
    p = np.pad(img, ((0, 0), (r, r), (0, 0)), mode='edge')
    return sum(k[i] * p[:, i:i + img.shape[1]] for i in range(len(k)))


def box_down(img, f):
    h, w = img.shape[0] // f * f, img.shape[1] // f * f
    return img[:h, :w].reshape(h // f, f, w // f, f, -1).mean(axis=(1, 3))


def bilinear(img, x, y, fill):
    """Samples img (h, w, 3; pixel i covers [i, i+1)) at continuous coordinates x, y; outside gives fill."""
    h, w = img.shape[:2]
    xs, ys = x - 0.5, y - 0.5
    x0, y0 = np.floor(xs).astype(int), np.floor(ys).astype(int)
    fx, fy = (xs - x0)[..., None], (ys - y0)[..., None]
    pad = np.empty((h + 2, w + 2, 3))
    pad[:] = fill
    pad[1:-1, 1:-1] = img
    x0c, y0c = np.clip(x0 + 1, 0, w + 1), np.clip(y0 + 1, 0, h + 1)
    x1c, y1c = np.clip(x0 + 2, 0, w + 1), np.clip(y0 + 2, 0, h + 1)
    out = (pad[y0c, x0c] * (1 - fx) * (1 - fy) + pad[y0c, x1c] * fx * (1 - fy) +
           pad[y1c, x0c] * (1 - fx) * fy + pad[y1c, x1c] * fx * fy)
    outside = (x < 0) | (y < 0) | (x >= w) | (y >= h)
    out[outside] = fill
    return out


class Fit:
    def __init__(self, orig, bg, redraw):
        self.orig, self.bg = orig, bg
        self.H, self.W = orig.shape[:2]
        self.redraw = redraw
        self.cache = {}

    def prepare(self, sx):
        # Pre-reduce the redraw so that about two of its pixels fall on one original pixel.
        f = max(1, int(np.floor(1.0 / sx / 2.0)))
        if getattr(self, 'f', None) != f:
            self.f = f
            self.small = box_down(self.redraw, f)

    def sample(self, sx, sy, tx, ty, u, v):
        x = (u - tx) / sx / self.f
        y = (v - ty) / sy / self.f
        return bilinear(self.small, x[None, :].repeat(len(v), 0), y[:, None].repeat(len(u), 1), self.bg)

    def warp(self, p, ss=2):
        """The redraw in the original's grid for p = (sx, sy, tx, ty), area-averaged over ss x ss samples."""
        u = (np.arange(self.W * ss) + 0.5) / ss
        v = (np.arange(self.H * ss) + 0.5) / ss
        return box_down(self.sample(*p, u, v), ss)

    def orig_blurred(self, sigma):
        if sigma not in self.cache:
            self.cache[sigma] = blur(self.orig, sigma)
        return self.cache[sigma]

    def cost(self, p, sigma):
        d = blur(self.warp(p), sigma) - self.orig_blurred(sigma)
        return float(np.mean(d * d))

    def residual(self, p):
        warped = self.warp(p, ss=4)
        rms = np.sqrt(np.mean((warped - self.orig) ** 2))
        rms1 = np.sqrt(np.mean((blur(warped, 1.0) - blur(self.orig, 1.0)) ** 2))
        fg_o = np.abs(self.orig - self.bg).max(axis=2) > 24
        fg_r = np.abs(warped - self.bg).max(axis=2) > 24
        # Correlation of the detail band (Gaussian 1 minus Gaussian 4 pixels: the pictures are small) of the
        # brightness: 1 when every shape is where the original has it.
        lo, lw = self.orig.mean(axis=2, keepdims=True), warped.mean(axis=2, keepdims=True)
        do, dw = blur(lo, 1.0) - blur(lo, 4.0), blur(lw, 1.0) - blur(lw, 4.0)
        corr = float(np.corrcoef(do.ravel(), dw.ravel())[0, 1]) if do.std() > 0 and dw.std() > 0 else 0.0
        return rms, rms1, float(np.mean(fg_o != fg_r)) * 100, corr


def coarse_search(fit, p0, rng, uniform):
    """Brute force over scale (and aspect) around p0 (scaled about the frame's centre) and offset, blurred."""
    W, H = fit.W, fit.H
    q = 2  # coarse cell in original pixels
    ob = box_down(blur(fit.orig, 0.75 * q), q)
    best = (np.inf, None)
    scales = 1 + np.arange(-rng, rng + 1, 2.0) / 100.0
    aspects = [1.0] if uniform else 1 + np.arange(-6, 6.1, 2) / 100.0
    m = int(np.ceil(rng / q))
    sx0, sy0, tx0, ty0 = p0
    xc, yc = (W / 2 - tx0) / sx0, (H / 2 - ty0) / sy0  # redraw point on the frame's centre
    fit.prepare(sx0)
    for s in scales:
        for a in aspects:
            sx, sy = sx0 * s, sy0 * s * a
            tx, ty = W / 2 - sx * xc, H / 2 - sy * yc
            # The redraw on a canvas larger than the frame by m cells on every side, one sample per pixel.
            u = np.arange(W + 2 * m * q) + 0.5 - m * q
            v = np.arange(H + 2 * m * q) + 0.5 - m * q
            img = box_down(blur(fit.sample(sx, sy, tx, ty, u, v), 0.75 * q), q)  # one cell = q pixels
            for dy in range(0, 2 * m + 1):
                for dx in range(0, 2 * m + 1):
                    win = img[dy:dy + H // q, dx:dx + W // q]
                    c = np.mean((win - ob[:win.shape[0], :win.shape[1]]) ** 2)
                    if c < best[0]:
                        # Shifting the window right by dx cells moves the redraw left.
                        best = (c, (sx, sy, tx - (dx - m) * q, ty - (dy - m) * q))
    return best[1]


def nelder_mead(f, x0, steps, iters=300, tol=1e-6):
    n = len(x0)
    pts = [np.array(x0, float)]
    for i in range(n):
        p = np.array(x0, float)
        p[i] += steps[i]
        pts.append(p)
    vals = [f(p) for p in pts]
    for _ in range(iters):
        order = np.argsort(vals)
        pts, vals = [pts[i] for i in order], [vals[i] for i in order]
        if abs(vals[-1] - vals[0]) <= tol * (abs(vals[0]) + 1e-12):
            break
        c = np.mean(pts[:-1], axis=0)
        xr = c + (c - pts[-1])
        fr = f(xr)
        if fr < vals[0]:
            xe = c + 2 * (c - pts[-1])
            fe = f(xe)
            pts[-1], vals[-1] = (xe, fe) if fe < fr else (xr, fr)
        elif fr < vals[-2]:
            pts[-1], vals[-1] = xr, fr
        else:
            xc = c + 0.5 * (pts[-1] - c)
            fc = f(xc)
            if fc < vals[-1]:
                pts[-1], vals[-1] = xc, fc
            else:
                for i in range(1, len(pts)):
                    pts[i] = pts[0] + 0.5 * (pts[i] - pts[0])
                    vals[i] = f(pts[i])
    i = int(np.argmin(vals))
    return pts[i]


def refine(fit, p, uniform, sigmas=(2.0, 1.0, 0.6)):
    sx, sy, tx, ty = p
    fit.prepare(sx)
    for sigma in sigmas:
        if uniform:
            def f(q):
                return fit.cost((sx * np.exp(q[0]), sy * np.exp(q[0]), tx + q[1], ty + q[2]), sigma)
            q = nelder_mead(f, [0, 0, 0], [0.01, 0.5, 0.5])
            sx, sy, tx, ty = sx * np.exp(q[0]), sy * np.exp(q[0]), tx + q[1], ty + q[2]
        else:
            def f(q):
                return fit.cost((sx * np.exp(q[0]), sy * np.exp(q[0] + q[1]), tx + q[2], ty + q[3]), sigma)
            q = nelder_mead(f, [0, 0, 0, 0], [0.01, 0.005, 0.5, 0.5])
            sx, sy = sx * np.exp(q[0]), sy * np.exp(q[0] + q[1])
            tx, ty = tx + q[2], ty + q[3]
    return sx, sy, tx, ty


def fit_picture(orig, bg, red, p0, rng, uniform):
    fit = Fit(orig, bg, red)
    p = refine(fit, coarse_search(fit, p0, rng, uniform), uniform)
    return p, fit.residual(p), fit.residual(p0)


def render(img, size, p, scale_uv, fill, origin=(0.0, 0.0)):
    """Resamples img (PIL) so that output pixel (X, Y) shows original coordinates (u0 + X * su, v0 + Y * sv)."""
    sx, sy, tx, ty = p
    su, sv = scale_uv
    u0, v0 = origin
    return img.transform(size, Image.AFFINE, (su / sx, 0, (u0 - tx) / sx, 0, sv / sy, (v0 - ty) / sy),
                         resample=Image.BICUBIC, fillcolor=fill)


def report(p, res, res0, p0):
    sx, sy, tx, ty = p
    rel, rely = sx / p0[0], sy / p0[1]
    print('  scale %.4f x %.4f of canvas-filling (sx %.5f, sy %.5f original px per redraw px, pixel aspect %.4f), '
          'offset (%.2f, %.2f) original px (canvas-filling: %.2f, %.2f)'
          % (rel, rely, sx, sy, sy * SCREEN_ASPECT / sx, tx, ty, p0[2], p0[3]))
    print('  residual: RMS %.1f, blurred 1 px %.1f, background mismatch %.2f %%, detail correlation %.3f   '
          '(redraw just stretched to the canvas: %.1f, %.1f, %.2f %%, %.3f)' % (res + res0))




def colour_match(orig, alpha, red, p):
    """Per channel, a monotone curve that gives the redraw the original's distribution (quantile matching in the
    original's grid, where the original is opaque)."""
    fit = Fit(orig, np.zeros(3), red)
    fit.prepare(p[0])
    w = fit.warp(p, ss=4)
    mask = alpha > 0.5
    out = red.copy()
    q = np.linspace(0, 100, 257)
    for ch in range(3):
        xr = np.percentile(blur(w[..., ch:ch + 1], 0.5)[..., 0][mask], q)
        xo = np.percentile(blur(orig[..., ch:ch + 1], 0.5)[..., 0][mask], q)
        xr = np.maximum.accumulate(xr) + np.arange(len(xr)) * 1e-6
        out[..., ch] = np.interp(red[..., ch], xr, xo)
    return out


def colour_transfer(orig, red, p, sigma):
    """The original's colours below the scale of a Gaussian of sigma original pixels, the redraw's detail above it:
    red + up(blur(orig) - blur(warp(red))), where warp puts the redraw in the original's grid (area-averaged) and up
    samples the original's grid back at the redraw's pixel centres."""
    fit = Fit(orig, np.zeros(3), red)
    fit.prepare(p[0])
    diff = blur(orig, sigma) - blur(fit.warp(p, ss=4), sigma)
    sx, sy, tx, ty = p
    h, w = red.shape[:2]
    u = sx * (np.arange(w) + 0.5) + tx
    v = sy * (np.arange(h) + 0.5) + ty
    up = bilinear(diff, u[None, :].repeat(h, 0), v[:, None].repeat(w, 1), np.zeros(3))
    return np.clip(red + up, 0, 255)


def level_text(red):
    """Lettering: grey, its background 0 and its letters' inside 255 (the ramp's top): the median brightness of the
    dark pixels and the 90th percentile of the light ones."""
    g = red.mean(axis=2)
    lo = np.percentile(g[g < 128], 50) if (g < 128).any() else 0.0
    hi = np.percentile(g[g >= 128], 90) if (g >= 128).any() else 255.0
    g = np.clip((g - lo) / max(hi - lo, 1.0) * 255.0, 0, 255)
    return np.repeat(g[..., None], 3, axis=2)


def write_redraw(name, red, p, W, H, out_path=None, art=ART):
    """The redraw resampled to cover the original's frame, at the redraw's own resolution; lettering as a grey
    coverage mask, greets as RGBA."""
    s = spec(name)
    img = Image.fromarray(np.clip(np.round(red), 0, 255).astype(np.uint8))
    k_out = 1.0 / p[0]
    ow, oh = int(round(W * k_out)), int(round(H * SCREEN_ASPECT * k_out))
    out = render(img, (ow, oh), p, (W / ow, H / oh), tuple(int(c) for c in background(name)))
    if keyed(name):
        c, al = unmix(np.asarray(out, np.float64), KEY, s.get('key_t', 0.0))
        c = despill_bleed(c, al)
        out = Image.fromarray(np.clip(np.round(np.concatenate([c, al[..., None] * 255.0], axis=2)), 0, 255)
                              .astype(np.uint8), 'RGBA')
    if s.get('text'):
        out = out.convert('L')
    out_path = out_path or os.path.join(art, name + '.png')
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    out.save(out_path, optimize=True)
    print('  -> %s %dx%d %s (%.0f kB)' % (os.path.relpath(out_path), out.size[0], out.size[1], out.mode,
                                         os.path.getsize(out_path) / 1000))


def fit_one(name, red, p0, a):
    rgb, alpha = load_original(name)
    orig = composite(name, rgb, alpha)
    bg = background(name)
    H, W = alpha.shape
    if spec(name).get('text'):
        red = level_text(red)
    fit = Fit(orig, bg, red)
    p = refine(fit, coarse_search(fit, p0, a.range, a.uniform), a.uniform)
    res, res0 = fit.residual(p), fit.residual(p0)
    print('%s: picture %dx%d' % (name, W, H))
    report(p, res, res0, p0)
    if a.match and not spec(name).get('text'):
        if keyed(name):
            c, al = unmix(red, KEY, spec(name).get('key_t', 0.0))
            red = colour_match(orig, alpha, c, p) * al[..., None] + KEY * (1 - al[..., None])
        else:
            red = colour_match(orig, alpha, red, p)
        fm = Fit(orig, bg, red)
        fm.prepare(p[0])
        print('  after the colour match: residual %.1f / %.1f / %.2f %% / %.3f' % fm.residual(p))
    if a.colours and not spec(name).get('text'):
        red = colour_transfer(orig, red, p, a.colours)
        fm = Fit(orig, bg, red)
        fm.prepare(p[0])
        print('  after the colour transfer: residual %.1f / %.1f / %.2f %% / %.3f' % fm.residual(p))
    return red, p, W, H


def normalise_key(red, t=0.0):
    """Measure the generator's key on the redraw's border and put the picture on the exact KEY."""
    h, w = red.shape[:2]
    b = max(2, min(h, w) // 50)
    border = np.concatenate([red[:b].reshape(-1, 3), red[-b:].reshape(-1, 3), red[:, :b].reshape(-1, 3),
                             red[:, -b:].reshape(-1, 3)])
    d = border[:, 2] - (border[:, 0] + border[:, 1]) / 2.0
    key = np.median(border[d > np.percentile(d, 50)], axis=0)
    c, a = unmix(red, key, t)
    return c * a[..., None] + KEY * (1 - a[..., None]), key


def align(a):
    red = np.asarray(Image.open(a.redraw).convert('RGB'), np.float64)
    if a.name not in GROUPS and keyed(a.name):
        red, key = normalise_key(red, spec(a.name).get('key_t', 0.0))
        print("%s: the redraw's key colour %.1f, %.1f, %.1f" % ((a.name,) + tuple(key)))
    rw, rh = red.shape[1], red.shape[0]
    rows, CW, CH = canvas_layout(a.name)
    for n, ox, oy in rows:
        # the redraw maps onto the canvas; this picture starts at canvas (ox, oy)
        p0 = (CW / rw, CH / rh, -float(ox), -float(oy))
        red_n, p, W, H = fit_one(n, red, p0, a)
        write_redraw(n, red_n, p, W, H, a.out if len(rows) == 1 else None, a.art)


def upload(a):
    rows, CW, CH = canvas_layout(a.name)
    c = np.zeros((CH, CW, 3))
    c[:] = background(rows[0][0])
    for n, ox, oy in rows:
        rgb, alpha = load_original(n)
        h, w = alpha.shape
        c[oy:oy + h, ox:ox + w] = composite(n, rgb, alpha)
    what = '; '.join(spec(n)['what'] for n, _, _ in rows)
    fx, fy = upload_scale(CW)
    img = Image.fromarray(np.round(c).astype(np.uint8))
    img.resize((CW * fx, CH * fy), Image.NEAREST).save(a.redraw)
    print('%s: %dx%d (%dx%d original px, %dx%d per pixel); it shows %s'
          % (a.redraw, CW * fx, CH * fy, CW, CH, fx, fy, what))


def sheet(a):
    try:
        font = ImageFont.truetype('DejaVuSans-Bold.ttf', 16)
    except OSError:
        font = ImageFont.load_default()
    WIDTH = 1600
    rows = []
    names = []
    for n in a.names:
        names += GROUPS[n]['members'] if n in GROUPS else [n]
    for name in names:
        rgb, alpha = load_original(name)
        H, W = alpha.shape
        shown = Image.fromarray(np.round(rgb * alpha[..., None] + 60 * (1 - alpha[..., None])).astype(np.uint8))
        pw = WIDTH // 2
        ph = int(round(pw * H * SCREEN_ASPECT / W))
        pair = Image.new('RGB', (WIDTH, ph), (40, 40, 40))
        pair.paste(shown.resize((pw, ph), Image.NEAREST), (0, 0))
        art = os.path.join(a.art, name + '.png')
        if os.path.exists(art):
            r = Image.open(art)
            r = Image.alpha_composite(Image.new('RGBA', r.size, (60, 60, 60, 255)), r.convert('RGBA')).convert('RGB')
            pair.paste(r.resize((pw, ph), Image.LANCZOS), (pw, 0))
        d = ImageDraw.Draw(pair)
        d.text((6, 4), '%s: original | redraw' % name, fill=(255, 255, 0), font=font, stroke_width=2,
               stroke_fill=(0, 0, 0))
        rows.append(pair)
    out = Image.new('RGB', (WIDTH, sum(r.size[1] + 6 for r in rows)), (40, 40, 40))
    y = 0
    for r in rows:
        out.paste(r, (0, y))
        y += r.size[1] + 6
    out.save(a.sheet, quality=90)
    print('%s: %d rows, %dx%d' % (a.sheet, len(rows), out.size[0], out.size[1]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('name', nargs='?')
    ap.add_argument('rest', nargs='*')
    ap.add_argument('--out')
    ap.add_argument('--art', default=ART)
    ap.add_argument('--uniform', action='store_true')
    ap.add_argument('--range', type=float, default=12)
    ap.add_argument('--match', action='store_true')
    ap.add_argument('--colours', type=float, default=0.0)
    ap.add_argument('--sheet')
    ap.add_argument('--upload', action='store_true')
    a = ap.parse_args()
    if a.sheet:
        a.names = [x for x in [a.name] + a.rest if x] or list(PICTURES)
        sheet(a)
    elif a.name and len(a.rest) == 1:
        a.redraw = a.rest[0]
        spec(a.name)
        upload(a) if a.upload else align(a)
    else:
        ap.print_help()
        sys.exit(1)


if __name__ == '__main__':
    main()
