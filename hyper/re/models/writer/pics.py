"""Contact sheet of the writer's 43 pictures (runs/pics.jpg) and per-picture statistics."""
import io, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import files, rep
from PIL import Image, ImageDraw
import numpy as np

names = [rep.cstr(rep.rd32(0x454dec + 36 * i)) for i in range(43)]
sheet = Image.new('RGB', (6 * 330, 8 * 230), (40, 40, 40))
d = ImageDraw.Draw(sheet)
for i, n in enumerate(names):
    im = Image.open(io.BytesIO(files.read(n)))
    a = np.array(im)
    extra = ''
    if im.mode == 'P':
        extra = f'idx0 {np.mean(a == 0):.2f}'
    print(f'{i:2d} {n:13s} {im.mode:4s} {im.size[0]:3d}x{im.size[1]:3d} {extra}')
    x, y = (i % 6) * 330, (i // 6) * 230
    sheet.paste(im.convert('RGB'), (x + 5, y + 5))
    d.text((x + 5, y + 210), f'{i} {n}', fill=(255, 255, 0))
os.makedirs(os.path.join(HERE, 'runs'), exist_ok=True)
sheet.save(os.path.join(HERE, 'runs', 'pics.jpg'), quality=85)
