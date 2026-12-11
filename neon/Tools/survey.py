"""Survey Neon's block in the recompiled dashboard: functions, sizes, calls, strings.
usage: python survey.py <generated dir> <dash_base.bin> <out.txt>"""
import sys, re, glob, collections

gen, img_path, out_path = sys.argv[1:4]
B = 0x92000000
img = open(img_path, 'rb').read()
LO, HI = 0x92437000, 0x92450F00

def cstr(a):
    o = a - B
    if o < 0 or o >= len(img): return None
    e = img.find(b'\0', o, o + 200)
    if e <= o: return None
    s = img[o:e]
    if len(s) < 4 or not all(32 <= c < 127 or c in (9, 10, 13) for c in s): return None
    return s.decode()

funcs = {}  # addr -> dict
cur = None
lis = {}
for path in sorted(glob.glob(gen + '/neon_recomp.*.cpp')):
    for line in open(path, encoding='utf-8', errors='replace'):
        m = re.match(r'DEFINE_REX_FUNC\(sub_([0-9A-F]+)\)', line)
        if m:
            a = int(m.group(1), 16)
            cur = funcs.setdefault(a, dict(n=0, calls=collections.Counter(), strs=[], vmx=0, fp=0, bctrl=0))
            lis = {}
            continue
        if cur is None: continue
        m = re.match(r'\s*// (\S+)\s*(.*)', line)
        if not m: continue
        op, args = m.group(1), m.group(2)
        cur['n'] += 1
        if op == 'bl':
            cur['calls'][int(args.split(',')[-1], 16)] += 1
        elif op == 'bctrl':
            cur['bctrl'] += 1
        elif op.startswith('v') or op in ('lvx', 'stvx', 'lvx128', 'stvx128', 'lvlx', 'lvrx'):
            cur['vmx'] += 1
        elif op.startswith('f') or op in ('lfs', 'stfs', 'lfd', 'stfd'):
            cur['fp'] += 1
        a = args.replace(' ', '').split(',')
        if op == 'lis' and len(a) == 2:
            lis[a[0]] = int(a[1], 0) << 16
        elif op in ('addi', 'ori') and len(a) == 3 and a[1] in lis:
            v = (lis[a[1]] + (int(a[2], 0) if op == 'addi' else int(a[2], 0))) & 0xFFFFFFFF
            s = cstr(v)
            if s: cur['strs'].append(s)

neon = {a: f for a, f in funcs.items() if LO <= a < HI}
o = open(out_path, 'w', encoding='utf-8')
tot = sum(f['n'] for f in neon.values())
o.write(f'functions in block: {len(neon)}, instructions: {tot}, vmx: {sum(f["vmx"] for f in neon.values())}, '
        f'fp: {sum(f["fp"] for f in neon.values())}\n\n')
outside = collections.Counter(); out_by = collections.defaultdict(set)
for a, f in neon.items():
    for t, k in f['calls'].items():
        if not (LO <= t < HI):
            outside[t] += k; out_by[t].add(a)
o.write('calls OUT of the block (target, call sites, callers):\n')
for t, k in sorted(outside.items()):
    o.write(f'  {t:08X} {k:4d} {len(out_by[t]):3d}  {", ".join(f"{c:08X}" for c in sorted(out_by[t])[:6])}\n')
o.write('\nper function: addr instrs vmx fp bctrl #callees strings\n')
for a in sorted(neon):
    f = neon[a]
    ss = ' | '.join(dict.fromkeys(s.replace('\n', '\\n')[:50] for s in f['strs']))[:300]
    o.write(f'{a:08X} {f["n"]:5d} {f["vmx"]:4d} {f["fp"]:4d} {f["bctrl"]:3d} {len(f["calls"]):3d}  {ss}\n')
