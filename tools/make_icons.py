r"""The collection's program icons, drawn in code (our own art: no cover or screen art in them) -> res\icons\*.ico.

One per program, in its accent colour (src/ls_view.cpp kStyles, the menus' accents), each a small light synth in
the spirit of its launcher background: Psychedelia blocky four-way mirrored trails (C64 green), Colourspace
mirrored lightform rings (orange), Trip-A-Tron a spinning polygon star (gold), the VLM a spectrum ring (pink),
VLM-2 a flowing Lissajous figure of soft dots (teal into violet), Neon an inward tunnel (blue), Neon Rev a bent lime grid with a magenta ribbon, the launcher the five colours as one spiral. Drawn at 1024 px on a dark rounded
square, scaled down with a little extra glow for the small sizes; saved with 16-256 px images.

  python -I tools/make_icons.py      (needs Pillow)
"""
import math, os
from PIL import Image, ImageDraw, ImageFilter, ImageChops

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'res', 'icons')
S = 1024
SIZES = [16, 24, 32, 48, 64, 128, 256]

COL = {
    'psy': (102, 255, 128), 'csp': (255, 140, 51), 'trip': (255, 210, 60),
    'vlm': (255, 120, 220), 'vlm2': (60, 220, 200), 'neon': (80, 200, 255), 'show': (217, 178, 255),
    'nrev': (190, 255, 70),
}

def mix(c, k):   # towards white (k > 0) or black (k < 0)
    return tuple(int(v + (255 - v) * k) if k > 0 else int(v * (1 + k)) for v in c)

def base():
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((24, 24, S - 24, S - 24), radius=200, fill=(10, 8, 20, 255))
    return im

def glow(layer, radius):
    g = layer.filter(ImageFilter.GaussianBlur(radius))
    return ImageChops.add(g, layer)

def finish(art, name):
    im = base()
    art = glow(art, 26)
    mask = Image.new('L', (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle((24, 24, S - 24, S - 24), radius=200, fill=255)
    bg = im.copy()
    lit = ImageChops.add(bg.convert('RGB'), art.convert('RGB'))
    out = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    out.paste(lit, (0, 0), mask)
    # a thin rim in the program's colour keeps the shape at 16 px
    os.makedirs(OUT, exist_ok=True)
    images = []
    for size in SIZES:
        small = out.resize((size, size), Image.LANCZOS)
        if size <= 32:   # small: a touch brighter so the motif reads
            r, g, b, a = small.split()
            rgb = Image.merge('RGB', (r, g, b)).point(lambda v: min(255, int(v * 1.25)))
            small = Image.merge('RGBA', (*rgb.split(), a))
        images.append(small)
    path = os.path.join(OUT, name + '.ico')
    images[-1].save(path, format='ICO', sizes=[(s, s) for s in SIZES], append_images=images[:-1])
    out.resize((256, 256), Image.LANCZOS).save(os.path.join(OUT, name + '.png'))
    print('wrote', path)

def layer():
    return Image.new('RGB', (S, S), (0, 0, 0))

def psy():
    c = COL['psy']; im = layer(); d = ImageDraw.Draw(im)
    cell = 64; cx = cy = S // 2
    # a blocky trail spiralling out, mirrored four ways (Psychedelia's symmetry), fading in steps
    pts = []
    for i in range(26):
        a = i * 0.55; r = 40 + i * 13
        pts.append((round(r * math.cos(a) / cell), round(r * math.sin(a) / cell), i))
    for x, y, i in pts:
        k = 0.25 + 0.75 * (i / 25)
        col = tuple(int(v * k) for v in c)
        for sx in (1, -1):
            for sy in (1, -1):
                for xx, yy in ((x, y), (y, x)):
                    px = cx + sx * xx * cell - (cell // 2 if sx < 0 else -cell // 2) - cell // 2
                    py = cy + sy * yy * cell - (cell // 2 if sy < 0 else -cell // 2) - cell // 2
                    d.rectangle((px + 4, py + 4, px + cell - 4, py + cell - 4), fill=col)
    d.rectangle((cx - cell // 2 + 4, cy - cell // 2 + 4, cx + cell // 2 - 4, cy + cell // 2 - 4), fill=mix(c, 0.6))
    return im

def csp():
    c = COL['csp']; im = layer(); d = ImageDraw.Draw(im)
    cx = cy = S // 2
    # lightform rings: a ring of small rings, mirrored, growing outwards
    for ring, (r, n, rr, w, k) in enumerate([(330, 12, 58, 18, 0.55), (200, 8, 64, 22, 0.8), (70, 4, 52, 24, 1.0)]):
        for j in range(n):
            a = 2 * math.pi * j / n + ring * 0.3
            x, y = cx + r * math.cos(a), cy + r * math.sin(a)
            d.ellipse((x - rr, y - rr, x + rr, y + rr), outline=tuple(int(v * k) for v in c), width=w)
    d.ellipse((cx - 22, cy - 22, cx + 22, cy + 22), fill=mix(c, 0.6))
    return im

def trip():
    c = COL['trip']; im = layer(); d = ImageDraw.Draw(im)
    cx = cy = S // 2
    # a polygon star turning as it shrinks: the spirograph feedback
    for i in range(9):
        r = 400 - i * 40; rot = i * 0.16; k = 0.3 + 0.7 * (1 - i / 9) ** 0.5
        pts = []
        for j in range(10):
            a = rot + math.pi * j / 5 - math.pi / 2
            rr = r if j % 2 == 0 else r * 0.45
            pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
        d.line(pts + [pts[0]], fill=tuple(int(v * k) for v in (mix(c, 0.3) if i == 0 else c)), width=22 if i == 0 else 14,
               joint='curve')
    return im

def vlm():
    c = COL['vlm']; im = layer(); d = ImageDraw.Draw(im)
    cx = cy = S // 2
    # a spectrum ring: radial bars of varying length, a feedback ring inside
    n = 36
    for j in range(n):
        a = 2 * math.pi * j / n
        level = 0.35 + 0.65 * abs(math.sin(j * 1.7) * math.cos(j * 0.45))
        r0, r1 = 190, 190 + 220 * level
        k = 0.5 + 0.5 * level
        d.line((cx + r0 * math.cos(a), cy + r0 * math.sin(a), cx + r1 * math.cos(a), cy + r1 * math.sin(a)),
               fill=tuple(int(v * k) for v in c), width=30)
    for r, k in ((140, 0.9), (95, 0.6), (55, 0.4)):
        d.ellipse((cx - r, cy - r, cx + r, cy + r), outline=tuple(int(v * k) for v in mix(c, 0.2)), width=16)
    return im

def vlm2():
    c = COL['vlm2']; violet = (150, 110, 255); im = layer(); d = ImageDraw.Draw(im)
    cx = cy = S // 2
    # VLM-2's flowing lines: a 3:2 Lissajous figure drawn as a ribbon of soft dots, teal shading into violet, its
    # echo a little smaller and dimmer behind it (the feedback), a bright heart
    def figure(scale, k_all, width):
        n = 220
        pts = []
        for j in range(n + 1):
            t = 2 * math.pi * j / n
            pts.append((cx + 380 * scale * math.sin(3 * t + 0.5), cy + 330 * scale * math.sin(2 * t)))
        for j in range(n):
            u = 0.5 + 0.5 * math.sin(2 * math.pi * j / n)
            col = tuple(int((a + (b - a) * u) * k_all) for a, b in zip(c, violet))
            d.line((pts[j], pts[j + 1]), fill=col, width=width)
    figure(0.72, 0.35, 26)
    figure(1.0, 1.0, 46)
    d.ellipse((cx - 50, cy - 50, cx + 50, cy + 50), fill=mix(c, 0.75))
    return im

def neon():
    c = COL['neon']; im = layer(); d = ImageDraw.Draw(im)
    cx = cy = S // 2
    # an inward tunnel: rings closing in, rays out, a bright heart
    for i in range(8):
        r = 430 * (0.78 ** i); k = 0.35 + 0.65 * (1 - i / 8)
        d.ellipse((cx - r, cy - r * 0.82, cx + r, cy + r * 0.82), outline=tuple(int(v * k) for v in c),
                  width=max(6, int(22 * (0.85 ** i))))
    for j in range(16):
        a = 2 * math.pi * j / 16
        d.line((cx + 70 * math.cos(a), cy + 58 * math.sin(a), cx + 440 * math.cos(a), cy + 360 * math.sin(a)),
               fill=tuple(int(v * 0.35) for v in c), width=8)
    d.ellipse((cx - 46, cy - 40, cx + 46, cy + 40), fill=mix(c, 0.7))
    return im

def nrev():
    c = COL['nrev']; magenta = (255, 70, 200); im = layer(); d = ImageDraw.Draw(im)
    cx = cy = S // 2
    # Neon Rev: a Gridrunner grid seen in Neon's feedback - the lime grid and its echo a little smaller and dimmer
    # behind it, bent like its launcher background, a magenta ribbon sweeping through, a bright heart
    def grid(scale, k, width):
        span = 330 * scale
        for i in range(5):
            u = (i / 4 - 0.5) * 2
            pts_h, pts_v = [], []
            for j in range(41):
                v = (j / 40 - 0.5) * 2
                wob = 26 * scale * math.sin(v * 3.2 + i)
                pts_h.append((cx + v * span, cy + u * span + wob))
                pts_v.append((cx + u * span + wob, cy + v * span))
            col = tuple(int(x * k) for x in c)
            d.line(pts_h, fill=col, width=width)
            d.line(pts_v, fill=col, width=width)
    grid(0.7, 0.3, 14)
    grid(1.0, 0.85, 26)
    pts = [(cx + 400 * math.sin(1.3 * t), cy + 300 * math.sin(2.1 * t + 0.4))
           for t in (j / 120 * 2.4 - 1.2 for j in range(121))]
    for j in range(120):
        k = 0.35 + 0.65 * j / 120
        d.line((pts[j], pts[j + 1]), fill=tuple(int(x * k) for x in magenta), width=40)
    d.ellipse((cx - 44, cy - 44, cx + 44, cy + 44), fill=mix(c, 0.75))
    return im

def show():
    im = layer(); d = ImageDraw.Draw(im)
    cx = cy = S // 2
    # the five colours as one spiral of arcs: the Lightshow's mix, the launcher's front
    order = ['psy', 'csp', 'trip', 'vlm', 'neon']
    for i, key in enumerate(order):   # five blades of a pinwheel, one per program, all the same size
        start = i * 72 - 90
        for r, k in ((400, 1.0), (330, 0.75), (260, 0.5)):
            d.arc((cx - r, cy - r, cx + r, cy + r), start, start + 62, fill=tuple(int(v * k) for v in COL[key]),
                  width=52)
        a = math.radians(start + 31)
        d.line((cx + 120 * math.cos(a), cy + 120 * math.sin(a), cx + 200 * math.cos(a), cy + 200 * math.sin(a)),
               fill=tuple(int(v * 0.6) for v in COL[key]), width=28)
    d.ellipse((cx - 80, cy - 80, cx + 80, cy + 80), outline=mix(COL['show'], 0.4), width=24)
    d.ellipse((cx - 28, cy - 28, cx + 28, cy + 28), fill=(255, 255, 255))
    return im

if __name__ == '__main__':
    for name, fn in [('lightsynth', show), ('psychedelia', psy), ('colourspace', csp), ('tripatron', trip),
                     ('vlm', vlm), ('vlm2', vlm2), ('neon', neon), ('neonrev', nrev)]:
        finish(fn(), name)
    names = ['lightsynth', 'psychedelia', 'colourspace', 'tripatron', 'vlm', 'vlm2', 'neon', 'neonrev']
    sheet = Image.new('RGBA', (len(names) * 272 - 16, 256 + 16 + 64), (40, 40, 48, 255))
    for i, name in enumerate(names):
        big = Image.open(os.path.join(OUT, name + '.png'))
        sheet.paste(big, (i * 272, 0), big)
        ico = Image.open(os.path.join(OUT, name + '.ico'))
        for k, size in enumerate((16, 32, 48)):
            ico.size = (size, size)
            sm = ico.copy().convert('RGBA')
            sheet.paste(sm, (i * 272 + k * 60, 272), sm)
    sheet.save(os.path.join(OUT, 'sheet.png'))
