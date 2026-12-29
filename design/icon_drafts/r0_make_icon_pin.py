# stringBoard icon: a red pushpin with a strand of red yarn. Run: python make-icon.py
import math
from PIL import Image, ImageDraw, ImageFilter
S = 2048                      # draw big, shrink for smooth edges
k = S / 1024
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))

def P(x, y): return (x * k, y * k)

# yarn first (behind the pin): sags from the neck off to the right edge
yarn = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(yarn)
pts = []
x0, y0, x1, y1 = 470, 560, 1010, 600
for i in range(81):
    t = i / 80
    x = x0 + (x1 - x0) * t
    y = y0 + (y1 - y0) * t + 250 * math.sin(math.pi * t)
    pts.append(P(x, y))
d.line([(px + 10 * k, py + 16 * k) for px, py in pts], fill=(0, 0, 0, 90), width=int(30 * k), joint="curve")
d.line(pts, fill=(160, 40, 6, 255), width=int(30 * k), joint="curve")
d.line([(px, py - 5 * k) for px, py in pts], fill=(214, 82, 34, 255), width=int(10 * k), joint="curve")
yarn = yarn.filter(ImageFilter.GaussianBlur(1.2 * k))
img.alpha_composite(yarn)

# soft shadow of the pin on the board
sh = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ds = ImageDraw.Draw(sh)
ds.ellipse([*P(300, 760), *P(520, 860)], fill=(0, 0, 0, 120))
ds.polygon([P(250, 860), P(330, 790), P(500, 700), P(560, 760)], fill=(0, 0, 0, 70))
sh = sh.filter(ImageFilter.GaussianBlur(26 * k))
img.alpha_composite(sh)

# needle: head top-right, point bottom-left
d = ImageDraw.Draw(img)
d.line([P(470, 560), P(190, 880)], fill=(120, 124, 132, 255), width=int(30 * k))
d.line([P(478, 552), P(200, 870)], fill=(225, 228, 234, 255), width=int(11 * k))
d.polygon([P(190, 880), P(172, 910), P(206, 892)], fill=(120, 124, 132, 255))

# collar between needle and head
d.polygon([P(430, 520), P(520, 610), P(580, 560), P(490, 470)], fill=(140, 34, 0, 255))

# head: shaded sphere
cx, cy, r = 630, 370, 230
head = Image.new("RGBA", (S, S), (0, 0, 0, 0))
px = head.load()
lx, ly, lz = -0.45, -0.6, 0.66
n = math.sqrt(lx * lx + ly * ly + lz * lz); lx, ly, lz = lx / n, ly / n, lz / n
R = r * k; CX = cx * k; CY = cy * k
for yy in range(int(CY - R) - 2, int(CY + R) + 2):
    for xx in range(int(CX - R) - 2, int(CX + R) + 2):
        dx = (xx - CX) / R; dy = (yy - CY) / R
        q = dx * dx + dy * dy
        if q > 1: continue
        dz = math.sqrt(1 - q)
        diff = max(0.0, dx * lx + dy * ly + dz * lz)
        spec = max(0.0, dz * 2 * (dx * lx + dy * ly + dz * lz) - lz) ** 28
        base = (200, 58, 0)                       # DeadFolks red c83a00
        shade = 0.32 + 0.78 * diff
        c = [min(255, int(ch * shade + 255 * spec * 0.9)) for ch in base]
        a = 255 if q < 0.985 else int(255 * (1 - q) / 0.015)
        px[xx, yy] = (*c, a)
img.alpha_composite(head)

out = img.resize((1024, 1024), Image.LANCZOS)
out.save("stringboard_icon.png")
out.save("stringboard.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
out.resize((256, 256), Image.LANCZOS).save("stringboard_icon_256.png")
print("ok")
