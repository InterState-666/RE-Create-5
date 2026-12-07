"""Draws the RE Create app icon (original artwork): flat hexagon badge, rack panel with a plus."""
import math, sys
from PIL import Image, ImageDraw

S = 4096            # supersampled canvas; final 1024
k = S / 1024
BLACK, ACCENT, GLYPH = (0, 0, 0, 255), (34, 195, 166, 255), (43, 43, 43, 255)

def hexagon(cx, cy, r):
    return [(cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a))) for a in range(-90, 270, 60)]

img = Image.new('RGBA', (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
c = S / 2

# outer black hexagon with rounded corners
R, rr = 500 * k, 70 * k
inner = hexagon(c, c, R - rr / math.cos(math.radians(30)))
d.polygon(inner, fill=BLACK)
for i in range(6):  # Minkowski sum with a disc = evenly rounded corners
    a, b = inner[i], inner[(i + 1) % 6]
    n = int(math.dist(a, b) / 4) + 1
    for j in range(n + 1):
        x, y = a[0] + (b[0] - a[0]) * j / n, a[1] + (b[1] - a[1]) * j / n
        d.ellipse([x - rr, y - rr, x + rr, y + rr], fill=BLACK)

# accent hexagon
d.polygon(hexagon(c, c, 352 * k), fill=ACCENT)

# circle outline
cr, cw = 205 * k, 40 * k
d.ellipse([c - cr, c - cr, c + cr, c + cr], outline=GLYPH, width=int(cw))

# rack unit: a wide panel with mounting ears and screw holes
pw, ph = 300 * k, 104 * k
d.rounded_rectangle([c - pw / 2, c - ph / 2, c + pw / 2, c + ph / 2], radius=14 * k, fill=GLYPH)
sr = 11 * k
for sx in (c - pw / 2 + 24 * k, c + pw / 2 - 24 * k):
    d.line([sx + (22 if sx < c else -22) * k, c - ph / 2 + 14 * k, sx + (22 if sx < c else -22) * k, c + ph / 2 - 14 * k], fill=ACCENT, width=int(6 * k))
    for sy in (c - 26 * k, c + 26 * k):
        d.ellipse([sx - sr, sy - sr, sx + sr, sy + sr], fill=ACCENT)
# plus ("create") in the middle of the panel
pl, pt = 40 * k, 20 * k
d.rounded_rectangle([c - pl, c - pt / 2, c + pl, c + pt / 2], radius=pt / 2, fill=ACCENT)
d.rounded_rectangle([c - pt / 2, c - pl, c + pt / 2, c + pl], radius=pt / 2, fill=ACCENT)

out = sys.argv[1]
icon = img.resize((1024, 1024), Image.LANCZOS)
icon.save(out + '.png')
icon.save(out + '.icns', sizes=[(16, 16), (32, 32), (64, 64), (128, 128), (256, 256), (512, 512), (1024, 1024)])
