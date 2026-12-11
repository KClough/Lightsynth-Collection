"""Sheets of Tools/same_frame.ps1 / same_sweep.ps1's shots (<kind>_<preset>_<frame>.bmp).
Usage: python same_sheet.py <dir> <out.png> [per_page]
Each (preset, frame) is a cell with one picture per kind present (emu, nat, alpha) side by side; cells fill pages
of per_page (default: all on one page, one per row), 4 cells a row; pages after the first are <out>_<n>.png."""
import glob, os, re, sys
from PIL import Image, ImageDraw

d, out = sys.argv[1], sys.argv[2]
per_page = int(sys.argv[3]) if len(sys.argv) > 3 else 0
kinds = [k for k in ("emu", "nat", "alpha") if glob.glob(os.path.join(d, k + "_*.bmp"))]
keys = sorted({tuple(map(int, m.groups()))
               for f in glob.glob(os.path.join(d, "*_*_*.bmp"))
               if (m := re.match(r"[a-z]+_(\d+)_(\d+)\.bmp$", os.path.basename(f)))})
W, H = (480, 270) if not per_page else (320, 180)
across = 1 if not per_page else 4
cell_w, cell_h = len(kinds) * (W + 4) + 12, H + 18
pages = [keys] if not per_page else [keys[i:i + per_page] for i in range(0, len(keys), per_page)]
base, ext = os.path.splitext(out)
for n, page in enumerate(pages):
    rows = (len(page) + across - 1) // across
    sheet = Image.new("RGB", (across * cell_w, rows * cell_h), (40, 40, 40))
    draw = ImageDraw.Draw(sheet)
    for i, (p, f) in enumerate(page):
        x0, y = (i % across) * cell_w, (i // across) * cell_h
        for c, k in enumerate(kinds):
            x = x0 + c * (W + 4)
            draw.text((x + 4, y + 2), f"{k}  preset {p}  frame {f}", fill=(255, 255, 255))
            path = os.path.join(d, f"{k}_{p}_{f}.bmp")
            if os.path.exists(path):
                sheet.paste(Image.open(path).convert("RGB").resize((W, H), Image.LANCZOS), (x, y + 16))
    name = out if n == 0 else f"{base}_{n + 1}{ext}"
    sheet.save(name)
    print("saved", name)
