"""Launcher panel art (3:4, 1200 x 1600 PNG) for the Lightsynth Collection launcher, from scans in Art\\
and screenshots of the programs themselves (programs without cover art get panels made from the program).
Output: Art\\panels\\<id>.png (Art\\panels\\ is made here: not in git).

python -I tools/launcher_art.py [--sheet out.png]

  psy   Art\\psychedelia.jpg (already 3:4)
  csp   Art\\colourspace_k7.jpg, cropped to 3:4
  cst   logs\\art\\cst_1300.bmp: tripatron\\build\\tripatron.exe --program=YAK.PRG --window --window-size=1600x1000
        --frames=2010 --music=logs\\test120.wav --press=100:glt:5 --rshot=1300:logs\\art\\cst_1300.bmp (CRT++ as the
        window shows it, the title picture taken away by LT; the middle 3:4)
  trip  Art\\trip partial 3.png (the boxed copy photographed): its printed cover cut out of the photo
  vlm   logs\\art\\vlm_1800.bmp: build\\vlm.exe --headless --frames=1801 --music=logs\\test120.wav --cmd=300:random
        --shot=1800:logs\\art\\vlm_1800.bmp (a 326 x 240 Jaguar picture: a 3:4 cut, scaled up in whole pixels)
  vlm2  logs\art\vlm2_e76.bmp: build\vlm2.exe --headless --frames=200 --music=logs\test120.wav --effect=76
        --hd=1600x1200 --shot=200:logs\art\vlm2_e76.bmp (its high-resolution picture: the middle 3:4)
  show  the seven as slanting bands (show_panel)
  neon  logs\\art\\neon_23.png: a PrintWindow capture of neon.exe (neon\\Tools\\
        capture_window.ps1) 23 s into --neon_audio=logs\\test120.wav --neon_preset_seconds=4 --resolution_scale=1
        --fullscreen=false (the window frame and title bar cut off)
  nrev  logs\\art\\nrev_44.png: a full-screen shot (3840 x 2160) of Neon Rev 44 s after the launcher's
        --autostart=6 (scene 0 as Revolution starts it, no music), the 3:4 cut about its pink tornado
The ones made from screenshots get their title written on them (Bahnschrift, glowing), as the covers have theirs.
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
ART = os.path.join(ROOT, 'Art')
SHOTS = os.path.join(ROOT, 'logs', 'art')
OUT = os.path.join(ART, 'panels')
PW, PH = 1200, 1600


def fit34(im, cx=0.5, cy=0.5):
    """The largest 3:4 cut of im centred near (cx, cy), scaled to the panel."""
    w, h = im.size
    if w * 4 > h * 3:
        cw, ch = h * 3 // 4, h
    else:
        cw, ch = w, w * 4 // 3
    x = min(max(int(cx * w - cw / 2), 0), w - cw)
    y = min(max(int(cy * h - ch / 2), 0), h - ch)
    return im.crop((x, y, x + cw, y + ch)).resize((PW, PH), Image.LANCZOS)


def title(im, lines, colour):
    """The title at the top: white letters with a coloured glow over a dark fade."""
    im = im.convert('RGBA')
    fade = Image.new('RGBA', im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(fade)
    for y in range(520):
        d.line([(0, y), (PW, y)], fill=(0, 0, 0, int(200 * (1 - y / 520) ** 1.5)))
    im = Image.alpha_composite(im, fade)
    font_path = 'C:/Windows/Fonts/bahnschrift.ttf'
    text = Image.new('RGBA', im.size, (0, 0, 0, 0))
    td = ImageDraw.Draw(text)
    y = 70
    for s, size in lines:
        f = ImageFont.truetype(font_path, size)
        try:
            f.set_variation_by_name('Bold')
        except Exception:
            pass
        w = td.textlength(s, font=f)
        td.text(((PW - w) / 2, y), s, font=f, fill=(255, 255, 255, 255))
        y += int(size * 1.15)
    glow = Image.new('RGBA', im.size, colour + (0,))
    glow.putalpha(text.getchannel('A').filter(ImageFilter.GaussianBlur(18)))
    for _ in range(2):
        im = Image.alpha_composite(im, glow)
    return Image.alpha_composite(im, text).convert('RGB')


def show_panel(panels):
    """The Lightshow: the seven panels as slanting bands, soft-edged like a vision mixer's wipe, titled."""
    ids = ['psy', 'csp', 'cst', 'trip', 'vlm', 'vlm2', 'neon']
    im = Image.new('RGB', (PW, PH))
    span = PW + 0.45 * PH
    for i, k in enumerate(ids):
        mask = Image.new('L', (PW, PH), 0)
        d = ImageDraw.Draw(mask)
        x0, x1 = -0.45 * PH + span * i / len(ids), -0.45 * PH + span * (i + 1) / len(ids)
        d.polygon([(x0, PH), (x1, PH), (x1 + 0.45 * PH, 0), (x0 + 0.45 * PH, 0)], fill=255)
        im.paste(panels[k], (0, 0), mask.filter(ImageFilter.GaussianBlur(14)))
    return title(im, [('LIGHTSHOW', 190)], (215, 180, 255))


def make():
    out = {}
    out['psy'] = fit34(Image.open(os.path.join(ART, 'psychedelia.jpg')).convert('RGB'))
    out['csp'] = fit34(Image.open(os.path.join(ART, 'colourspace_k7.jpg')).convert('RGB'), cy=0.47)
    cst = Image.open(os.path.join(SHOTS, 'cst_1300.bmp')).convert('RGB')
    out['cst'] = title(fit34(cst), [('COLOURSPACE', 150), ('ST', 200)], (255, 85, 95))
    # the boxed copy: the printed cover inside the binder's sleeve
    trip = Image.open(os.path.join(ART, 'trip partial 3.png')).convert('RGB')
    out['trip'] = fit34(trip.crop((262, 108, 735, 780)), cy=0.47)
    vlm = Image.open(os.path.join(SHOTS, 'vlm_1800.bmp')).convert('RGB')
    vlm = vlm.crop((73, 0, 253, 240)).resize((PW, PH), Image.NEAREST)   # 180 x 240 -> whole pixels (x6.67 ~ ok)
    out['vlm'] = title(vlm, [('VIRTUAL', 150), ('LIGHT MACHINE', 120)], (120, 255, 140))
    vlm2 = Image.open(os.path.join(SHOTS, 'vlm2_e76.bmp')).convert('RGB')
    vlm2 = vlm2.crop((350, 0, 1250, 1200)).resize((PW, PH), Image.LANCZOS)   # the middle 3:4 of 1600 x 1200
    out['vlm2'] = title(vlm2, [('VLM-2', 230)], (60, 220, 200))
    neon = Image.open(os.path.join(SHOTS, 'neon_23.png')).convert('RGB')
    w, h = neon.size
    neon = neon.crop((13, 58, w - 13, h - 13))   # the window frame and title bar
    out['neon'] = title(fit34(neon), [('NEON', 220)], (80, 200, 255))
    out['show'] = show_panel(out)   # (the seven in the Lightshow: not Neon Rev)
    nrev = Image.open(os.path.join(SHOTS, 'nrev_44.png')).convert('RGB')
    out['nrev'] = title(fit34(nrev, cx=0.62), [('NEON REV', 170)], (190, 255, 70))
    os.makedirs(OUT, exist_ok=True)
    for k, im in out.items():
        im.save(os.path.join(OUT, k + '.png'))
        print('wrote', os.path.join(OUT, k + '.png'))
    return out


if __name__ == '__main__':
    panels = make()
    if '--sheet' in sys.argv:
        dst = sys.argv[sys.argv.index('--sheet') + 1]
        sheet = Image.new('RGB', (300 * len(panels), 400))
        for i, im in enumerate(panels.values()):
            sheet.paste(im.resize((300, 400)), (300 * i, 0))
        sheet.save(dst)
        print('sheet', dst)
