"""Pairs Tools/same_layers.ps1's layers: the emulated resolves (layer_<address>.bin, by the order of the dumped
frame's resolve destinations in emu.log) with native's (layer_<id>.bmp, by the resolves in nat.log).
Rows: emulated colour, emulated alpha, native colour, native alpha -> <dir>\\layers.png"""
import os, re, sys
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
from untile_lib import untile

d = sys.argv[1]
emu_log = open(os.path.join(d, "emu.log"), encoding="utf-8", errors="replace").read()
dests = []
for a in re.findall(r"dest ([0-9A-F]{8}) 02000200", emu_log):   # 512x512 resolves, in draw order
    if not dests or dests[-1] != a:
        dests.append(a)
nat_log = open(os.path.join(d, "nat.log"), encoding="utf-8", errors="replace").read()
ids = re.findall(r"dump: resolve ([0-9A-F]+) ", nat_log)
ids = [i for i in ids if os.path.exists(os.path.join(d, f"layer_{i}.bmp"))]
n = max(len(dests), len(ids))
S = 200
sheet = Image.new("RGB", (n * S, 4 * S))
for k in range(n):
    if k < len(dests) and os.path.exists(p := os.path.join(d, f"layer_{dests[k]}.bin")):
        a = untile(open(p, "rb").read(), 512, 512)
        sheet.paste(a.convert("RGB").resize((S, S)), (k * S, 0))
        sheet.paste(a.getchannel("A").convert("RGB").resize((S, S)), (k * S, S))
    if k < len(ids):
        b = Image.open(os.path.join(d, f"layer_{ids[k]}.bmp"))
        sheet.paste(b.convert("RGB").resize((S, S)), (k * S, 2 * S))
        if b.mode == "RGBA":
            sheet.paste(b.getchannel("A").convert("RGB").resize((S, S)), (k * S, 3 * S))
sheet.save(os.path.join(d, "layers.png"))
print("emulated", dests, "native", ids)
