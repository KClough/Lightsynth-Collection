"""The launcher's ALSO BY LLAMASOFT panel art: each game's wide picture and a cover made of them all.
(The Tempest Collection's MORE LLAMASOFT art, C:\\Tempest2k\\tools\\more_art.py, with our list.)

python -I tools/more_art.py [--download] [--sheet out.png]

  --download   fetch the Steam games' store headers (460 x 215, public store images) into Art\\more_src\\
               (<appid>_header.jpg; files already there are kept)

Inputs (Art\\more_src\\, copied the first time from where they came from, so later runs need nothing else):
  the Steam headers and our other collections' wide pictures from the Tempest Collection's art\\more_src\\
  (C:\\Tempest2k\\art\\more_src: <appid>_header.jpg, minotaur_project_wide.png, openminotaur_wide.png - Frogacuda's
  title screen - and llamasoft_st_wide.png), and the Tempest Collection's own wide Steam capsule
  (C:\\Tempest2k\\art\\steam\\wide_capsule_920x430.png) as tempest_wide.png.
Outputs (Art\\panels\\ is made here: not in git; the package copies Art\\panels\\*.png):
  Art\\panels\\more.png          the panel's cover (3:4, 1200 x 1600): the wide pictures as a wall
  Art\\panels\\more_<key>.png    each one's wide picture (the list rows; key = ls_launcher.cpp kMore's key)
"""
import os
import shutil
import sys
import urllib.request

from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
SRC = os.path.join(ROOT, 'Art', 'more_src')
OUT = os.path.join(ROOT, 'Art', 'panels')
TEMPEST_SRC = r'C:\Tempest2k\art\more_src'
PANEL_W, PANEL_H = 1200, 1600

# key, Steam app (None = a free one on GitHub), where its picture first comes from - in the launcher's list order
ITEMS = [
    ('gridrunner_revolution', '27810', None),
    ('minotaur_arcade', '906110', None),
    ('polybius', '906120', None),
    ('moose_life', '1342740', None),
    ('akka_arrh', '2005680', None),
    ('jeff_minter_story', '2236680', None),
    ('i_robot', '2932910', None),
    ('tempest', None, r'C:\Tempest2k\art\steam\wide_capsule_920x430.png'),
    ('minotaur_project', None, None),
    ('openminotaur', None, None),
    ('llamasoft_st', None, None),
]


def src_path(key, app):
    return os.path.join(SRC, f'{app}_header.jpg' if app else f'{key}_wide.png')


def first_source(key, app, ours):
    """Where a missing input is copied from: our own path, else the Tempest Collection's more_src."""
    if ours:
        return ours
    return os.path.join(TEMPEST_SRC, os.path.basename(src_path(key, app)))


def download():
    os.makedirs(SRC, exist_ok=True)
    for key, app, _ in ITEMS:
        if not app or os.path.exists(src_path(key, app)):
            continue
        url = f'https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/{app}/header.jpg'
        print('fetch', url)
        with urllib.request.urlopen(url, timeout=30) as r:
            data = r.read()
        with open(src_path(key, app), 'wb') as f:
            f.write(data)


def main():
    os.makedirs(SRC, exist_ok=True)
    for key, app, ours in ITEMS:
        p, first = src_path(key, app), first_source(key, app, ours)
        if not os.path.exists(p) and os.path.exists(first):
            shutil.copyfile(first, p)
    if '--download' in sys.argv:
        download()
    os.makedirs(OUT, exist_ok=True)
    wides = []
    for key, app, _ in ITEMS:
        p = src_path(key, app)
        if not os.path.exists(p):
            print('missing', p, '(run with --download, or check C:\\Tempest2k\\art)')
            continue
        im = Image.open(p).convert('RGB')
        # one size for every row picture: 920 x 430 (Steam's wide capsule; the 460 x 215 headers are doubled)
        im = im.resize((920, 430), Image.LANCZOS)
        im.save(os.path.join(OUT, f'more_{key}.png'))
        wides.append(im)
    # the cover: a dark panel, the pictures in two staggered columns (the second half a row lower)
    cover = Image.new('RGB', (PANEL_W, PANEL_H), (8, 6, 14))
    gap = 28
    cw = (PANEL_W - 3 * gap) // 2
    ch = round(cw * 430 / 920)
    for i, im in enumerate(wides):
        col, row = i % 2, i // 2
        x = gap + col * (cw + gap)
        y = 70 + row * (ch + gap) + (ch // 2 if col else 0)
        if y >= PANEL_H:   # (the last ones run into the bottom fade)
            continue
        cover.paste(im.resize((cw, ch), Image.LANCZOS), (x, y))
    # a soft fade at the bottom (the launcher's reflection reads the bottom third)
    fade = Image.new('L', (1, PANEL_H))
    for y in range(PANEL_H):
        fade.putpixel((0, y), int(255 * max(0.0, (y - PANEL_H * 0.82) / (PANEL_H * 0.18)) ** 1.5))
    cover = Image.composite(Image.new('RGB', cover.size, (8, 6, 14)), cover, fade.resize(cover.size))
    cover.save(os.path.join(OUT, 'more.png'))
    print(f'{len(wides)} pictures -> {OUT}\\more*.png')
    if '--sheet' in sys.argv:
        out = sys.argv[sys.argv.index('--sheet') + 1]
        sheet = Image.new('RGB', (PANEL_W // 2 + 20 + 184, PANEL_H // 2), (0, 0, 0))
        sheet.paste(cover.resize((PANEL_W // 2, PANEL_H // 2)), (0, 0))
        for i, im in enumerate(wides):
            sheet.paste(im.resize((184, 86)), (PANEL_W // 2 + 20, i * 72))
        sheet.save(out)


if __name__ == '__main__':
    main()
