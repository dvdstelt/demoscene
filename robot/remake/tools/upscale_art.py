"""Upscales the voxel part's 64 x 64 rock texture 4x and writes art/tex_rock.png (see art/README.md).

    python tools/upscale_art.py MODEL.pth [--art DIR]

The texture at code32 0x38708 of RELIGION.EXE (64 x 64 palette indices 0..141, robot/re/notes-voxel.md sections 2
and 3.4) is hand-made. The voxel part does not show it as it is: main 0x3a51a doubles it and mirrors it four ways
into a 256 x 256 map, and the part's set-up reads each texel by palette index through the shade table, shading it by
the slope (notes-voxel.md 3.2, 3.4). A redraw would move its pixels; an upscaler keeps every pixel where it is
(output pixel 4x + k comes from the input around pixel x), so the remake still computes every colour from the
original's indices and tables and adds only the upscale's detail (src/scenes/voxel.cpp).

The texture is decoded through the part's palette 0x3970a (6-bit values / 63), padded with its own mirrored edges
(the map mirrors it, so its borders meet their mirror images), upscaled, cropped back and written as PNG
(256 x 256 RGB).

The model is Real-ESRGAN's realesr-general-x4v3 (BSD-3-Clause, https://github.com/xinntao/Real-ESRGAN):
https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesr-general-x4v3.pth
(sha256 8dc7edb9ac80ccdc30c3a5dca6616509367f05fbc184ad95b731f05bece96292). It runs on the CPU in about a second.
Needs PyTorch, spandrel, numpy and PIL, for example in a virtual environment in the toolbox:
python3 -m venv VENV; VENV/bin/pip install torch torchvision --index-url https://download.pytorch.org/whl/cpu;
VENV/bin/pip install spandrel numpy pillow. Reads robot/re/unpacked/religion.bin (robot/re/unpack.py).
"""
import argparse
import os

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
IMG = os.path.join(HERE, '..', '..', 're', 'unpacked', 'religion.bin')
ART = os.path.join(HERE, '..', 'art')
PAD = 16


def code32(a, n):
    d = open(IMG, 'rb').read()
    return d[0xec0 + a:0xec0 + a + n]


def texture():
    pal = np.frombuffer(code32(0x3970a, 768), np.uint8).reshape(256, 3).astype(np.float32) / 63.0
    return pal[np.frombuffer(code32(0x38708, 4096), np.uint8).reshape(64, 64)]


def upscale(model, img):
    import torch
    x = np.pad(img, ((PAD, PAD), (PAD, PAD), (0, 0)), mode='symmetric')
    t = torch.from_numpy(np.ascontiguousarray(x.transpose(2, 0, 1)))[None]
    with torch.inference_mode():
        y = model(t)[0].clamp(0, 1).numpy().transpose(1, 2, 0)
    return y[PAD * 4:-PAD * 4, PAD * 4:-PAD * 4]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('model')
    ap.add_argument('--art', default=ART)
    a = ap.parse_args()
    import spandrel
    model = spandrel.ModelLoader().load_from_file(a.model).model.eval()
    up = upscale(model, texture())
    os.makedirs(a.art, exist_ok=True)
    path = os.path.join(a.art, 'tex_rock.png')
    Image.fromarray((up * 255 + 0.5).astype(np.uint8)).save(path)
    print('wrote %s (%dx%d)' % (path, up.shape[1], up.shape[0]))


if __name__ == '__main__':
    main()
