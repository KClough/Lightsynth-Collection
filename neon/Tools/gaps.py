"""List code starts not covered by .pdata in dash.exe: each gap between .pdata functions, split at
terminators (blr / bctr / unconditional b) into chunks; a chunk start that isn't zero padding is a candidate."""
import sys, struct
sys.path.insert(0, __import__('os').path.dirname(__file__))
import pe
p = pe.PE(sys.argv[1]); B = 0x92000000; d = p.d
TEXT_END = 0x924559B0 + 0x284
def w(a): return struct.unpack_from('>I', d, a - B)[0]
def term(x): return x in (0x4E800020, 0x4E800420) or ((x >> 26) == 18 and (x & 1) == 0)
cands = []
fs = p.funcs
for i in range(len(fs)):
    end = fs[i][0] + fs[i][1]
    nxt = fs[i + 1][0] if i + 1 < len(fs) else TEXT_END
    a = end; start = True
    while a < nxt:
        x = w(a)
        if x == 0: start = True; a += 4; continue
        if start: cands.append(a); start = False
        if term(x): start = True
        a += 4
print(len(cands))
for c in cands: print(hex(c))
