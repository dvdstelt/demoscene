"""Upscales Fashion's textures and maps 4x and writes ../art/tex_NAME.jpg or .png (see art/README.md).

    python -B tools/upscale_art.py MODEL.pth [NAME ..]      (all 'colour' and 'level' entries of ../re/pictures.py without a name)
    python -B tools/upscale_art.py --sheet OUT.jpg [NAME ..]  (the originals next to their upscales, a crop of each)

These pictures are not drawn as they are: the 3D engine maps them on its objects as environment maps and textures, and the
2D effects read maps by index. A redraw would move their pixels; an upscaler keeps every pixel where it is (output pixel
4x + k comes from the input around pixel x). The upscale's colours are then set back to the original's: the difference between
each texel and the upscale's mean over it, blurred by a Gaussian of 1.5 texels, is added. (Without the blur the upscale takes
the original's stair steps back.) Each picture is decoded in the colours the demo shows it in, padded as pictures.py says, upscaled and
cropped back. Colour pictures are written as JPEG (quality 95, no chroma subsampling), level maps as 16-bit grey PNG,
65535 * level / 255.

The model is Real-ESRGAN's realesr-general-x4v3 (BSD-3-Clause, https://github.com/xinntao/Real-ESRGAN):
https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesr-general-x4v3.pth
(sha256 8dc7edb9ac80ccdc30c3a5dca6616509367f05fbc184ad95b731f05bece96292). It runs on the CPU in about a second per
256 x 256 texture. Needs PyTorch, spandrel, numpy and PIL, for example in a virtual environment in the toolbox:
python3 -m venv --system-site-packages VENV; VENV/bin/pip install torch torchvision --index-url
https://download.pytorch.org/whl/cpu; VENV/bin/pip install spandrel. fashion/re/unpack.py must have run.
"""
import argparse
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 're'))
from pictures import PICTURES, decode  # noqa: E402

ART = os.path.join(HERE, '..', 'art')
PAD = 16
SCALE = 4


def textures():
    return [n for n, p in PICTURES.items() if p['use'] in ('colour', 'level')]


def upscale(model, img, pad):
    import torch
    x = np.pad(img.astype(np.float32), ((PAD, PAD), (PAD, PAD), (0, 0)), mode=pad)
    t = torch.from_numpy(np.ascontiguousarray(x.transpose(2, 0, 1)))[None]
    with torch.inference_mode():
        y = model(t)[0].clamp(0, 1).numpy().transpose(1, 2, 0)
    return y[PAD * SCALE:-PAD * SCALE, PAD * SCALE:-PAD * SCALE]


def cubic(img, pad):
    x = np.pad(img.astype(np.float32), ((PAD, PAD), (PAD, PAD), (0, 0)), mode=pad)
    h, w = x.shape[:2]
    y = np.stack([np.array(Image.fromarray(x[..., k]).resize((w * SCALE, h * SCALE), Image.BICUBIC))
                  for k in range(3)], axis=2)
    return y[PAD * SCALE:-PAD * SCALE, PAD * SCALE:-PAD * SCALE]


def blur(img, sigma):
    r = int(4 * sigma)
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    k /= k.sum()
    x = np.pad(img, ((r, r), (r, r), (0, 0)), mode='edge')
    x = np.apply_along_axis(lambda v: np.convolve(v, k, 'valid'), 0, x)
    return np.apply_along_axis(lambda v: np.convolve(v, k, 'valid'), 1, x)


def make(model, name):
    p = PICTURES[name]
    src = decode(name)
    pad = p.get('pad', 'edge')
    y = cubic(src, pad) if p.get('method') == 'cubic' else upscale(model, src, pad)
    h, w = src.shape[:2]
    if y.shape[:2] != (h * SCALE, w * SCALE):
        sys.exit('%s: the upscale is %dx%d' % (name, y.shape[1], y.shape[0]))
    mean = y.reshape(h, SCALE, w, SCALE, 3).mean(axis=(1, 3))
    return np.clip(y + cubic(blur(src - mean, 1.5), pad), 0, 1)


def path_of(name):
    return os.path.join(ART, 'tex_%s.%s' % (name, 'png' if PICTURES[name]['use'] == 'level' else 'jpg'))


def save(name, y):
    path = path_of(name)
    if PICTURES[name]['use'] == 'level':
        img = Image.fromarray(np.round(np.clip(y.mean(axis=2), 0, 1) * 65535).astype(np.uint16))
        img.save(path, optimize=True)
    else:
        img = Image.fromarray(np.round(y * 255).astype(np.uint8), 'RGB')
        img.save(path, quality=95, subsampling=0, optimize=True)
    print('%s: %dx%d -> %s (%.0f kB)' % (name, img.size[0], img.size[1], os.path.relpath(path),
                                         os.path.getsize(path) / 1000), flush=True)


def sheet(out, names):
    """for each picture, a crop of the original (nearest, 4x) next to the same crop of its upscale"""
    tiles = []
    for name in names:
        src = decode(name)
        up = np.array(Image.open(path_of(name))).astype(np.float32)
        up = np.repeat((up / 65535.0)[..., None], 3, axis=2) if up.ndim == 2 else up[..., :3] / 255.0
        h, w = src.shape[:2]
        c = min(64, h, w)
        y0, x0 = h // 2 - c // 2, w // 2 - c // 2
        a = np.repeat(np.repeat(src[y0:y0 + c, x0:x0 + c], 4, 0), 4, 1)
        b = up[4 * y0:4 * y0 + 4 * c, 4 * x0:4 * x0 + 4 * c]
        full = np.zeros((260, 520, 3))
        full[:4 * c, :4 * c] = a
        full[:4 * c, 260:260 + 4 * c] = b
        tiles.append(full)
    blank = [np.zeros((260, 520, 3))]
    rows = [np.concatenate(tiles[i:i + 3] + blank * (3 - len(tiles[i:i + 3])), axis=1) for i in range(0, len(tiles), 3)]
    Image.fromarray(np.round(np.clip(np.concatenate(rows), 0, 1) * 255).astype(np.uint8)).save(out, quality=90)
    print('wrote', out)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('model', nargs='?')
    ap.add_argument('names', nargs='*')
    ap.add_argument('--sheet')
    a = ap.parse_args()
    if a.sheet:
        sheet(a.sheet, ([a.model] if a.model else []) + a.names or textures())
        return
    names = a.names or textures()
    for n in names:
        if n not in textures():
            sys.exit('%s is not a texture of pictures.py (one of %s)' % (n, ', '.join(textures())))
    import torch
    from spandrel import ModelLoader
    torch.set_num_threads(min(os.cpu_count() or 4, 8))
    model = ModelLoader().load_from_file(a.model).model.eval()
    os.makedirs(ART, exist_ok=True)
    for n in names:
        save(n, make(model, n))


if __name__ == '__main__':
    main()
