"""Untile Xenos 2D-tiled 32bpp textures (raw dumps from neon.exe) into PNGs; Xenia's Tiled2D address formula.
Usage: python untile.py <out.png> <width> <height> <layer.bin> [...]  (several inputs make a contact sheet)"""
import sys
from PIL import Image

def tiled_offset(x, y, width, log2_bpp=2):
    macro = ((y >> 5) * (width >> 5)) << (log2_bpp + 7)
    micro = ((y & 6) << 2) << log2_bpp
    row = macro + ((micro & ~0xF) << 1) + (micro & 0xF) + ((y & 8) << (3 + log2_bpp)) + ((y & 1) << 4)
    macro = (x >> 5) << (log2_bpp + 7)
    micro = (x & 7) << log2_bpp
    offset = row + (macro + ((micro & ~0xF) << 1) + (micro & 0xF))
    return (((offset & ~0x1FF) << 3) + ((offset & 0x1C0) << 2) + (offset & 0x3F) + ((y & 16) << 7) +
            (((((y & 8) >> 2) + (x >> 3)) & 3) << 6))

def untile(data, width, height):
    img = Image.new('RGB', (width, height))
    px = img.load()
    for y in range(height):
        for x in range(width):
            o = tiled_offset(x, y, width)
            b = data[o:o + 4]
            px[x, y] = (b[1], b[2], b[3]) if len(b) == 4 else (0, 0, 0)  # stored A R G B (big-endian word)
    return img

out, w, h = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
imgs = [untile(open(f, 'rb').read(), w, h) for f in sys.argv[4:]]
sheet = Image.new('RGB', (w * len(imgs), h))
for i, im in enumerate(imgs):
    sheet.paste(im, (i * w, 0))
sheet.save(out)
print('saved', out)
