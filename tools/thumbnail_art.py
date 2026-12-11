"""The release video's YouTube thumbnail (1280 x 720): the collection's own lettering (src/pixfont.cpp's 5x7 font,
as the launcher and the Steam art draw it), a big 2.0, and the eight light synths' launcher panels in a row with
their names and years, over a full-screen shot of Neon Rev (logs\art\nrev_44.png, the shot its panel was cut from)
- only the collection's real art, no generated imagery.

    python tools/thumbnail_art.py [out.png]      (default Art\\youtube\\thumbnail_2.0.png)
Needs the panels from tools/launcher_art.py (Art\\panels\\). Fonts: Windows' Bahnschrift (the DIN look of the
panels' titles)."""
import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import steam_art as sa   # noqa: E402  (glow_text, framed, backdrop, hsl, ACCENT)

W, H = 1280, 720
SYNTHS = [   # id, name (lines), year + machine
    ('psy', ['PSYCHEDELIA'], '1984  C64'),
    ('csp', ['COLOURSPACE'], '1985  ATARI 800'),
    ('cst', ['COLOURSPACE', 'ST'], '1986  ATARI ST'),
    ('trip', ['TRIP-A-TRON'], '1988  ATARI ST'),
    ('vlm', ['VIRTUAL LIGHT', 'MACHINE'], '1995  JAGUAR CD'),
    ('vlm2', ['VLM-2'], '2000  NUON'),
    ('neon', ['NEON'], '2005  XBOX 360'),
    ('nrev', ['NEON REV'], '2010  PC'),
]
FONT = 'C:/Windows/Fonts/bahnschrift.ttf'
SHOT = os.path.join(sa.ROOT, 'logs', 'art', 'nrev_44.png')   # Neon Rev, full screen (3840 x 2160)


def background():
    """Neon Rev's picture, darkened: a little overall, more at the top left (the title) and toward the bottom
    (the names and the line under them), so the text reads; the vortex stays bright behind the 2.0."""
    if not os.path.exists(SHOT):
        return sa.backdrop(W, H, [g for g, _, _ in SYNTHS], dark=0.72)
    img = Image.open(SHOT).convert('RGBA').resize((W, H), Image.LANCZOS)
    shade = Image.new('L', (W, H), 0)
    px = shade.load()
    for y in range(H):
        for x in range(0, W, 4):
            a = 0.38                                                  # everywhere
            a += 0.30 * max(0.0, 1 - x / 760) * max(0.0, 1 - y / 300)  # behind the title
            a += 0.45 * max(0.0, (y - 380) / 340) ** 1.3               # names and the bottom line
            v = int(255 * min(0.9, a))
            for dx in range(4):
                px[x + dx, y] = v
    dark = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    dark.putalpha(shade)
    img.alpha_composite(dark)
    return img


def font(size, style):
    f = ImageFont.truetype(FONT, size)
    f.set_variation_by_name(style)
    return f


def centred(d, x, y, s, f, fill):
    w = d.textlength(s, font=f)
    d.text((x - w / 2, y), s, font=f, fill=fill)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(sa.ROOT, 'Art', 'youtube', 'thumbnail_2.0.png')
    img = background()

    # title block: LIGHTSYNTH / COLLECTION on the left, a big 2.0 on the right, both in the launcher's lettering
    unit = 11
    sa.glow_text(img, 'LIGHTSYNTH', 370, 30, unit, lambda i: sa.hsl(i * 36 + 100, 1, 0.62), 1.1)
    sa.glow_text(img, 'COLLECTION', 370, 30 + unit * 9, 7, sa.CYAN, 1.0)
    sa.glow_text(img, '2.0', 1005, 24, 25, (235, 215, 255), 1.5)
    d = ImageDraw.Draw(img)
    centred(d, 370, 198, 'EVERY LLAMASOFT LIGHT SYNTH  \u00b7  1984 \u2013 2010', font(27, b'SemiBold Condensed'),
            (225, 225, 235, 255))

    # the eight panels, framed in their accent colours, names and years under them
    pw, gap = 146, 10
    ph = pw * 4 // 3
    x0 = (W - (8 * pw + 7 * gap)) // 2
    y0 = 250
    name_f = font(27, b'Bold Condensed')
    year_f = font(20, b'SemiBold Condensed')
    for i, (gid, lines, year) in enumerate(SYNTHS):
        x = x0 + i * (pw + gap)
        sa.framed(img, gid, x, y0, pw, ph, glow=0.9)
        d = ImageDraw.Draw(img)
        col = sa.ACCENT[gid]
        ty = y0 + ph + 14
        for line in lines:
            centred(d, x + pw / 2, ty, line, name_f, col + (255,))
            ty += 28
        centred(d, x + pw / 2, y0 + ph + 14 + 2 * 28 + 2, year, year_f, (180, 180, 195, 255))

    # bottom line: what's new
    d.line([(W / 2 - 520, 612), (W / 2 + 520, 612)], fill=(255, 255, 255, 60), width=1)
    centred(d, W / 2, 628, 'NEON + BOTH VLMS NATIVE   \u00b7   NEON REV   \u00b7   COLOURSPACE ST   \u00b7   NEW MUSIC MODES',
            font(30, b'SemiBold Condensed'), (255, 255, 255, 240))

    os.makedirs(os.path.dirname(out), exist_ok=True)
    img.convert('RGB').save(out)
    print(out, img.size)


if __name__ == '__main__':
    main()
