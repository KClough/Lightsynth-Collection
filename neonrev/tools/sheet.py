# Revolution shots (tag) over the dashboard's neon.exe shots of the same presets.
import sys
from PIL import Image, ImageDraw
S = sys.argv[1]; tag = sys.argv[2]
rev = [21, 29, 37, 45, 53, 61]; dash = [2, 10, 18, 26, 34, 42]; pre = [3, 5, 7, 9, 11, 13]
W, H = 400, 225
out = Image.new('RGB', (W * 6, H * 2 + 20), 'black'); d = ImageDraw.Draw(out)
for i, (r, s, p) in enumerate(zip(rev, dash, pre)):
    try:
        a = Image.open(f'{S}/{tag}_{r}.png').convert('RGB').resize((W, H))
        out.paste(a, (i * W, 20))
    except FileNotFoundError:
        pass
    b = Image.open(f'C:/Lightsynth/neon/logs/revcmp-{s}.png').convert('RGB')
    bw, bh = b.size; tw = bh * 16 // 9
    if bw > tw: b = b.crop(((bw - tw) // 2, 0, (bw - tw) // 2 + tw, bh))
    out.paste(b.resize((W, H)), (i * W, 20 + H))
    d.text((i * W + 5, 3), f'preset {p}', fill='white')
out.save(f'{S}/sheet_{tag}.png')
