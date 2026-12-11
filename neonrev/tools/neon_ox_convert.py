# Neon PC (Gridrunner Revolution helper, neon_ox): the dashboard's modules.ox for Revolution's version-0 reader.
# Usage: python -I tools/neon_ox_convert.py <dash modules.ox> <dash_base.bin (xextool -b)> <Revolution image dump> <out>
# each layer's 16 ints / 16 floats are offsets from
# the dashboard's per-type defaults (table 0x92473120: +832 ints, +1024 floats); Revolution's reader adds its own
# (table 0x53be30: +0x824, +0x8e4). Stored value becomes stored + dash default - Revolution default.
# Handlers whose units changed are scaled: TEXCON f12 (depth) / 4; CONTROL f0 (BPM, new) = Revolution's default.
import struct, sys
ox, dash, rev, out = sys.argv[1:5]
d = bytearray(open(ox, 'rb').read()); D = open(dash, 'rb').read(); R = open(rev, 'rb').read()
def dashdef(ty):
    p = struct.unpack_from('>I', D, 0x473120 + 4 * ty)[0] - 0x92000000
    return struct.unpack_from('>16i', D, p + 832), struct.unpack_from('>16f', D, p + 1024)
def revdef(ty):
    p = struct.unpack_from('<I', R, 0x13be30 + 4 * ty)[0] - 0x400000
    return struct.unpack_from('<16i', R, p + 0x824), struct.unpack_from('<16f', R, p + 0x8e4)
cnt = struct.unpack_from('>I', d, 0x48)[0]; r = 0; layers = 0
for preset in range(cnt - 1):
    o = 0x50 + r * 0x8c; r += 1
    n = 0
    for b in d[o:o + 0x40]:
        if b == 0xfe: break
        if b != 0xff: n += 1
    for k in range(n):
        lo = 0x50 + r * 0x8c; r += 1
        ty = struct.unpack_from('>I', d, lo)[0]
        di, df = dashdef(ty); ri, rf = revdef(ty)
        iv = struct.unpack_from('>16i', d, lo + 12); fv = struct.unpack_from('>16f', d, lo + 76)
        iv = [((a + b - c + 2**31) % 2**32) - 2**31 for a, b, c in zip(iv, di, ri)]
        fv = [a + b for a, b in zip(fv, df)]          # the dashboard's own value
        if ty == 7: fv[12] /= 4                         # TEXCON depth: Revolution's handler 0x420780 multiplies by 4
        if ty == 0: fv[0] = rf[0]                       # CONTROL f0 = Revolution's BPM (the dashboard has none, 0)
        fv = [a - c for a, c in zip(fv, rf)]
        struct.pack_into('>16i', d, lo + 12, *iv); struct.pack_into('>16f', d, lo + 76, *fv)
        layers += 1
open(out, 'wb').write(d); print('layers converted', layers, 'records', r)

# The dashboard's music routing per layer type (its type table +104: a count, then 60-byte groups: entry count, then
# 56-byte entries: kind at -4, word count at +0, 16 source words at +4, first parameter at +36 (16-bit)). Revolution's
# type tables have the same routing in a bigger layout (+0x90; 0xa0 / 0x8c) but mostly with no sources - its own
# presets bring theirs. Written as <out>.routes: "type kind first count w0 .. w15" (hex words) for the helper.
with open(out + '.routes', 'w') as rf_:
    n_routes = 0
    for ty in range(35):
        p = struct.unpack_from('>I', D, 0x473120 + 4 * ty)[0]
        if not 0x92000000 <= p < 0x92800000: continue
        b = p - 0x92000000
        n = struct.unpack_from('>i', D, b + 104)[0]
        for i in range(min(max(n, 0), 16)):
            o = b + 108 + 60 * i
            m = struct.unpack_from('>i', D, o)[0]
            for j in range(min(max(m, 0), 4)):
                e = o + 8 + 56 * j
                kind, cnt = struct.unpack_from('>ii', D, e - 4)
                if kind not in (2, 4, 9) or cnt <= 0: continue
                words = struct.unpack_from('>16H', D, e + 4); first = struct.unpack_from('>H', D, e + 36)[0]
                rf_.write(f"{ty} {kind} {first} {cnt} " + ' '.join(f'{w:x}' for w in words) + '\n'); n_routes += 1
print('routes', n_routes)
