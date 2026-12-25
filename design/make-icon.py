# stringBoard icon (12-25): glassHouse's shape (rounded tile, thin rim, white letters with a dark ink edge, Chelsea
# Market) but the tile is CORK: packed granules in warm tans, darker pits, a little grain, light from the top.
# Inputs: design/icon/ChelseaMarket-Regular.ttf (+ OFL_ChelseaMarket.txt)
# Writes: design/stringboard.ico (inside the exe via src/app.rc; rebuild after running this),
#         design/stringboard_icon.png (1024 master)
#   python design/make-icon.py [--preview sheet.png] [--seed N]
# The old red pushpin icon and its script are in design/icon_drafts/ (r0_*).
import argparse
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = Path(__file__).resolve().parent
SRC = HERE / 'icon'
SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]
S = 1024


def cork(seed):
    """Cork board: thousands of small irregular granules in mixed tans, packed tight, then pits and grain."""
    rng = np.random.default_rng(seed)
    img = Image.new('RGB', (S, S), (150, 102, 60))
    d = ImageDraw.Draw(img)
    tones = np.array([(196, 148, 96), (178, 128, 78), (160, 110, 64), (140, 94, 52), (210, 166, 114), (122, 80, 44)])
    weights = np.array([.24, .26, .2, .14, .1, .06])
    for count, lo, hi in ((5000, 16, 32), (14000, 8, 17), (22000, 3, 8)):     # big chunks, then filling, then crumbs
        for _ in range(count):
            x, y = rng.uniform(-20, S + 20, 2)
            r = rng.uniform(lo, hi)
            t = tones[rng.choice(len(tones), p=weights)] * rng.uniform(.9, 1.08)
            pts = []
            n = rng.integers(5, 9)
            a0 = rng.uniform(0, 6.283)
            for i in range(n):                                                  # lumpy polygon, not a circle
                a = a0 + i * 6.283 / n
                rr = r * rng.uniform(.6, 1.2)
                pts.append((x + rr * np.cos(a), y + rr * np.sin(a) * rng.uniform(.7, 1.0)))
            d.polygon(pts, fill=tuple(int(min(255, c)) for c in t))
    for _ in range(2600):                                                       # pits between granules
        x, y = rng.uniform(0, S, 2)
        r = rng.uniform(1.5, 5)
        d.ellipse((x - r, y - r * .8, x + r, y + r * .8), fill=(70, 42, 22))
    img = img.filter(ImageFilter.GaussianBlur(.9))
    a = np.asarray(img).astype(np.float32)
    a += rng.normal(0, 7, (S, S, 1))                                            # fine grain
    yy = np.linspace(0, 1, S)[:, None, None]
    xx = np.linspace(-1, 1, S)[None, :, None]
    a *= 1.08 - .2 * yy - .08 * xx * xx                                         # light from the top, darker corners
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).convert('RGBA')


def tile(img):
    """Same cut as glassHouse: rounded square, thin rim brighter at the top, plus a soft inner shade like a frame."""
    m = Image.new('L', (S * 2, S * 2), 0)
    ImageDraw.Draw(m).rounded_rectangle((48, 48, S * 2 - 48, S * 2 - 48), 380, fill=255)
    t = m.resize((S, S), Image.LANCZOS)
    inner = ImageChops.subtract(t, t.filter(ImageFilter.MinFilter(41)).filter(ImageFilter.GaussianBlur(22)))
    sh = Image.new('RGBA', (S, S), (40, 22, 10, 0))
    sh.putalpha(inner.point(lambda x: x * 110 // 255))
    img = Image.alpha_composite(img, sh)
    out = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    out.paste(img, (0, 0), t)
    ring = ImageChops.subtract(t, t.filter(ImageFilter.MinFilter(9)))
    grad = Image.linear_gradient('L').resize((S, S)).point(lambda x: 255 - x // 2)
    rim = Image.new('RGBA', (S, S), (255, 240, 220, 0))
    rim.putalpha(ImageChops.multiply(ring, grad).point(lambda x: x * 200 // 255))
    return Image.alpha_composite(out, rim)


def letters(img, text='sB', size_k=0.50, edge=14, shadow=170):
    """White letters, dark ink edge, soft shadow: glassHouse's recipe, the ink a warm near-black for the cork."""
    f = ImageFont.truetype(str(SRC / 'ChelseaMarket-Regular.ttf'), int(S * size_k))
    bb = ImageDraw.Draw(Image.new('L', (S, S))).textbbox((0, 0), text, font=f)
    x = (S - (bb[2] - bb[0])) / 2 - bb[0]
    y = (S - (bb[3] - bb[1])) / 2 - bb[1]
    m = Image.new('L', (S, S), 0)
    ImageDraw.Draw(m).text((x, y), text, font=f, fill=255)
    ring = m.filter(ImageFilter.MaxFilter(edge * 2 + 1))
    sh = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    sh.putalpha(ImageChops.offset(ring, 0, 12).filter(ImageFilter.GaussianBlur(18)).point(lambda v: v * shadow // 255))
    img = Image.alpha_composite(img, sh)
    img.paste(Image.new('RGBA', (S, S), (0x1e, 0x12, 0x0c, 255)), (0, 0), ring)
    img.paste(Image.new('RGBA', (S, S), (252, 250, 246, 255)), (0, 0), m)
    return img


def preview(big, path):
    sheet = Image.new('RGBA', (620, 400), (0, 0, 0, 255))
    for i, bg in enumerate([(0x1e, 0x1e, 0x1e, 255), (0xe4, 0xea, 0xf2, 255)]):
        x = i * 310
        sheet.paste(bg, (x, 0, x + 310, 400))
        sheet.alpha_composite(big.resize((256, 256), Image.LANCZOS), (x + 27, 16))
        xx = x + 22
        for s in (64, 48, 32, 16):
            sheet.alpha_composite(big.resize((s, s), Image.LANCZOS), (xx, 300 + (64 - s)))
            xx += s + 14
    sheet.save(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--preview', help='also write a preview sheet here')
    ap.add_argument('--seed', type=int, default=7)
    a = ap.parse_args()
    big = letters(tile(cork(a.seed)))
    big.save(HERE / 'stringboard_icon.png')
    frames = [big.resize((s, s), Image.LANCZOS) for s in SIZES]
    frames[-1].save(HERE / 'stringboard.ico', sizes=[(s, s) for s in SIZES], append_images=frames[:-1])
    if a.preview:
        preview(big, a.preview)
    print('made', HERE / 'stringboard.ico')


if __name__ == '__main__':
    main()
