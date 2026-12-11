"""Steam library art for the Lightsynth Collection shortcut (LightsynthCollection.exe added to Steam as a non-Steam
game: the launcher's settings menu, "Add to Steam" / key S), made from the launcher's ingredients: the panels
(Art\\panels\\, tools/launcher_art.py), glowing panel edges in each program's colour (ls_view.cpp kStyles) and the
launcher's glowing 5x7 pixel lettering (read from src/pixfont.cpp). (The Tempest Collection's tools/steam_art.py,
with our panels and title.)

python -I tools/steam_art.py [out dir]      (default Art\\steam\\ - not in git, as all of Art\\; the package copies it
                                             to steam_art\\ next to the launcher)

  capsule_600x900.png      library grid (portrait; the Deck's main view)
  wide_capsule_920x430.png the "recent games" row
  hero_1920x620.png        the banner at the top of the game's page (no text: Steam puts the logo over it)
  logo.png                 transparent, over the hero
  icon_256.png             the launcher's pinwheel (res/icons/lightsynth.png)
"""
import math
import os
import re
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
PANELS = os.path.join(ROOT, 'Art', 'panels')
ORDER = ['psy', 'csp', 'cst', 'trip', 'vlm', 'vlm2', 'neon', 'nrev', 'show']   # the launcher's order (ALSO BY LLAMASOFT left out)
ACCENT = {'psy': (102, 255, 128), 'csp': (255, 140, 51), 'cst': (255, 85, 95), 'trip': (255, 210, 60), 'vlm': (255, 120, 220),
          'vlm2': (60, 220, 200), 'neon': (80, 200, 255), 'nrev': (190, 255, 70), 'show': (217, 178, 255)}
CYAN = (120, 200, 255)


def glyphs():
    src = open(os.path.join(ROOT, 'src', 'pixfont.cpp'), encoding='utf-8').read()
    g = {}
    for c, rows in re.findall(r"\{'(\\?.)', \"([.#]+)\"\}", src):
        g[c.replace('\\', '') or c] = rows.ljust(35, '.')[:35]
    return g


GLYPHS = glyphs()


def hsl(h, s=1.0, l=0.6):
    """ls_view Hsl: h in degrees -> RGB 0..255."""
    c = (1 - abs(2 * l - 1)) * s
    hp = (h % 360) / 60
    x = c * (1 - abs(hp % 2 - 1))
    r, g, b = [(c, x, 0), (x, c, 0), (0, c, x), (0, x, c), (x, 0, c), (c, 0, x)][int(hp) % 6]
    m = l - c / 2
    return tuple(int(255 * (v + m)) for v in (r, g, b))


def text_mask(s, unit):
    """The pixel text as an L mask (the launcher's 5x7 font, 6 units a letter)."""
    w = max(1, (len(s) * 6 - 1) * unit)
    m = Image.new('L', (w, 7 * unit), 0)
    d = ImageDraw.Draw(m)
    for i, ch in enumerate(s):
        rows = GLYPHS.get(ch)
        if not rows:
            continue
        for r in range(7):
            for k in range(5):
                if rows[r * 5 + k] == '#':
                    x, y = (i * 6 + k) * unit, r * unit
                    d.rectangle([x, y, x + int(unit * 0.92) - 1, y + int(unit * 0.92) - 1], fill=255)
    return m


def glow_text(img, s, cx, y, unit, col, glow=1.0):
    """Glowing pixel text centred at cx onto an RGBA image (the launcher's look: soft halo, pale core). col = one
    colour, or a function of the letter index (each letter its own)."""
    if callable(col):   # letter by letter, each in its colour
        width = (len(s) * 6 - 1) * unit
        x = cx - width / 2
        for i, ch in enumerate(s):
            glow_text(img, ch, x + i * 6 * unit + 2.5 * unit, y, unit, col(i), glow)
        return
    m = text_mask(s, unit)
    pad = unit * 6
    big = Image.new('L', (m.width + 2 * pad, m.height + 2 * pad), 0)
    big.paste(m, (pad, pad))
    x0, y0 = int(cx - m.width / 2) - pad, int(y) - pad
    halo = big.filter(ImageFilter.GaussianBlur(unit * 1.6)).point(lambda v: min(255, int(v * 1.6 * glow)))
    layer = Image.new('RGBA', big.size, col + (0,))
    layer.putalpha(halo)
    img.alpha_composite(layer, (x0, y0))
    core = tuple(min(255, int(c * 0.6 + 110)) for c in col)
    layer = Image.new('RGBA', big.size, core + (0,))
    layer.putalpha(big)
    img.alpha_composite(layer, (x0, y0))


def cover(gid, w, h):
    return Image.open(os.path.join(PANELS, gid + '.png')).convert('RGBA').resize((w, h), Image.LANCZOS)


def framed(img, gid, x, y, w, h, edge=None, glow=1.0):
    """A panel with the launcher's glowing edge in its program's colour."""
    col = ACCENT[gid]
    e = edge or max(2, w // 90)
    halo = Image.new('L', (w + 8 * e, h + 8 * e), 0)
    ImageDraw.Draw(halo).rectangle([4 * e, 4 * e, 4 * e + w - 1, 4 * e + h - 1], outline=255, width=e * 2)
    halo = halo.filter(ImageFilter.GaussianBlur(e * 2.2)).point(lambda v: min(255, int(v * 1.8 * glow)))
    layer = Image.new('RGBA', halo.size, col + (0,))
    layer.putalpha(halo)
    img.alpha_composite(layer, (x - 4 * e, y - 4 * e))
    img.alpha_composite(cover(gid, w, h), (x, y))
    ImageDraw.Draw(img).rectangle([x, y, x + w - 1, y + h - 1], outline=tuple(min(255, c // 2 + 128) for c in col) + (255,),
                                  width=max(1, e // 2))


def backdrop(w, h, gids, dark=0.55):
    """Blurred panels side by side, darkened, with a vignette: the launcher's backdrop."""
    bg = Image.new('RGBA', (w, h), (0, 0, 0, 255))
    n = len(gids)
    for i, gid in enumerate(gids):
        c = cover(gid, max(8, w // n + 2), h).filter(ImageFilter.GaussianBlur(max(w, h) / 40))
        bg.alpha_composite(c, (i * w // n, 0))
    bg = bg.filter(ImageFilter.GaussianBlur(max(w, h) / 60))
    bg.alpha_composite(Image.new('RGBA', (w, h), (0, 0, 0, int(255 * dark))))
    v = Image.new('L', (w, h), 0)
    px = v.load()
    for yy in range(0, h, 2):
        for xx in range(0, w, 2):
            d = math.hypot((xx - w / 2) / (w / 2), (yy - h / 2) / (h / 2)) / math.sqrt(2)
            a = int(255 * 0.85 * min(1, max(0, (d - 0.35) / 0.65)))
            for dy in (0, 1):
                for dx in (0, 1):
                    if xx + dx < w and yy + dy < h:
                        px[xx + dx, yy + dy] = a
    vl = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    vl.putalpha(v)
    bg.alpha_composite(vl)
    return bg


def reflection(img, gid, x, y, w, h, frac=0.3, alpha=0.22):
    c = cover(gid, w, h).transpose(Image.FLIP_TOP_BOTTOM).crop((0, 0, w, int(h * frac)))
    grad = Image.linear_gradient('L').resize((w, int(h * frac))).point(lambda v: int((255 - v) * alpha))
    c.putalpha(ImageChops.multiply(c.getchannel('A'), grad))
    img.alpha_composite(c, (x, y + h + max(2, w // 90)))


def title(img, cx, y, unit, glow=1.0):
    """'LIGHTSYNTH' - each letter its own hue, as the launcher's rainbow header - and 'COLLECTION' under it in cyan;
    returns the bottom."""
    glow_text(img, 'LIGHTSYNTH', cx, y, unit, lambda i: hsl(i * 36 + 100, 1, 0.62), glow)
    cy = int(y) + unit * 7 + unit * 3
    small = max(1, int(unit * 0.62))
    glow_text(img, 'COLLECTION', cx, cy, small, CYAN, glow)
    return cy + small * 7


def capsule(out):
    w, h = 600, 900
    img = backdrop(w, h, ['psy', 'trip', 'neon'])
    bottom = title(img, w // 2, 60, 9)
    cw, ch, gap = 156, 208, 14   # the nine panels in rows of 3, in the space under the title
    rows = [3, 3, 3]
    y0 = bottom + (h - bottom - (len(rows) * ch + (len(rows) - 1) * gap)) // 2
    i = 0
    for r, n in enumerate(rows):
        x0 = (w - n * cw - (n - 1) * gap) // 2
        for col in range(n):
            framed(img, ORDER[i], x0 + col * (cw + gap), y0 + r * (ch + gap), cw, ch)
            i += 1
    img.convert('RGB').save(os.path.join(out, 'capsule_600x900.png'))


def wide(out):
    w, h = 920, 430
    img = backdrop(w, h, ORDER)
    bottom = title(img, w // 2, 26, 7)
    n = len(ORDER)
    cw, ch, gap = 92, 123, 10   # (nine in a row)
    x0 = (w - n * cw - (n - 1) * gap) // 2
    y0 = bottom + (h - bottom - ch) // 2
    for i, gid in enumerate(ORDER):
        framed(img, gid, x0 + i * (cw + gap), y0, cw, ch)
    img.convert('RGB').save(os.path.join(out, 'wide_capsule_920x430.png'))


def hero(out):
    """The launcher's carousel as a banner: the nine panels, the middle one largest, reflections; no text."""
    w, h = 1920, 620
    img = backdrop(w, h, ORDER, dark=0.45)
    slots = []
    n = len(ORDER)
    for i, gid in enumerate(ORDER):
        d = abs(i - (n - 1) / 2)          # 9 panels: 0 .. 4
        sc = 1.0 - d * 0.1
        ch = int(350 * sc)   # (all nine inside the 1920, overlapping their neighbours a little)
        cw = int(ch * 0.75)
        cx = w / 2 + (i - (n - 1) / 2) * 205
        slots.append((d, gid, int(cx - cw / 2), int(250 - ch / 2 + 40), cw, ch))
    for d, gid, x, y, cw, ch in sorted(slots, reverse=True):
        reflection(img, gid, x, y, cw, ch)
        framed(img, gid, x, y, cw, ch, glow=1.0 - d * 0.18)
        img.alpha_composite(Image.new('RGBA', (cw, ch), (0, 0, 0, int(255 * min(0.45, d * 0.18)))), (x, y))
    img.convert('RGB').save(os.path.join(out, 'hero_1920x620.png'))


def logo(out):
    w, h = 1400, 400
    img = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    title(img, w // 2, 60, 20, glow=1.1)
    bbox = img.getchannel('A').point(lambda v: 255 if v > 4 else 0).getbbox()
    img.crop(bbox).save(os.path.join(out, 'logo.png'))


def icon(out):
    Image.open(os.path.join(ROOT, 'res', 'icons', 'lightsynth.png')).convert('RGBA').resize(
        (256, 256), Image.LANCZOS).save(os.path.join(out, 'icon_256.png'))


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'Art', 'steam')
    os.makedirs(out, exist_ok=True)
    missing = [g for g in ORDER if not os.path.exists(os.path.join(PANELS, g + '.png'))]
    if missing:
        sys.exit('no panels for %s: run tools/launcher_art.py first' % ', '.join(missing))
    for f in (capsule, wide, hero, logo, icon):
        f(out)
        print('made', f.__name__)
    print('->', out)


if __name__ == '__main__':
    main()
