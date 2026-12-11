"""Untile Xenos 2D-tiled 32bpp textures (raw dumps from neon.exe) into PNGs; Xenia's Tiled2D address formula.
Usage: python untile.py <out.png> <width> <height> <layer.bin> [...]  (several inputs make a contact sheet;
the second row is each layer's alpha)"""
import sys
from PIL import Image

from untile_lib import untile

out, w, h = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
imgs = [untile(open(f, 'rb').read(), w, h) for f in sys.argv[4:]]
sheet = Image.new('RGB', (w * len(imgs), h * 2))
for i, im in enumerate(imgs):
    sheet.paste(im.convert('RGB'), (i * w, 0))
    sheet.paste(im.getchannel('A').convert('RGB'), (i * w, h))
sheet.save(out)
print('saved', out)
