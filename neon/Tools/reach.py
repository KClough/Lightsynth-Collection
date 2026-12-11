r"""What native Neon's code reaches without the dashboard's start-up (NATIVE.md, step 2).

Roots: all of Neon's own block + every recompiled function native's sources name (native_driver.cpp, nd3d.cpp, ...),
every traced indirect call target after Neon's main started ("# main" in a --neon_trace_calls file; Tools\reach\
keeps native's), and nothing of the start-up. Functions native or our runtime hooks (REX_HOOK_RAW / REX_HOOK in
those sources) are ours: not descended into. Prints the reached functions outside Neon's block and the kernel / XAM
imports they call. Tools\lite.py uses reach() for generated\lite.

  python -I Tools/reach.py [trace file]... [--keep=<file>: the reached functions, as trim.py's keep.txt]
"""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
GEN = os.path.join(ROOT, 'generated', 'default')
NEON_CODE = (0x92437000, 0x92450F00)
NATIVE_SOURCES = ['native_driver.cpp', 'nd3d.cpp', 'neon_native.cpp', 'native_ui.cpp', 'nrender.cpp',
                  'lite_runtime.cpp']
TRACES = os.path.join(HERE, 'reach')

def read(p):
    with open(p, encoding='utf-8') as f: return f.read()

class Reach:
    pass

def reach(traces):
    r = Reach()
    init = read(os.path.join(GEN, 'neon_init.cpp'))
    r.maps = [(int(a, 16), n) for a, n in re.findall(r'\{ 0x([0-9A-F]+), (\w+) \}', init)]
    r.name_of = dict(r.maps); r.addr_of = {n: a for a, n in r.maps}
    r.starts = sorted(r.name_of)
    ident = re.compile(r'\b(?:__imp__)?([A-Za-z_]\w*)\b')
    imp = re.compile(r'\b__imp__(\w+)\b')
    r.calls, r.imports = {}, {}
    for f in sorted(os.listdir(GEN)):
        if not re.fullmatch(r'neon_recomp\.\d+\.cpp', f): continue
        for part in re.split(r'(?m)^(?=DEFINE_REX_FUNC\()', read(os.path.join(GEN, f))):
            m = re.match(r'DEFINE_REX_FUNC\((\w+)\) \{\n', part)
            if not m: continue
            body = part[:part.find('\n}\n') + 3][len(m.group(0)):]
            name = m.group(1)
            r.calls[name] = {c for c in ident.findall(body) if c in r.addr_of and c != name}
            r.imports[name] = set(imp.findall(body))

    src = os.path.join(ROOT, 'src')
    roots, r.hooked = set(), set()
    for f in NATIVE_SOURCES:
        if not os.path.exists(os.path.join(src, f)): continue
        text = read(os.path.join(src, f))
        r.hooked |= set(re.findall(r'REX_HOOK(?:_RAW)?\((\w+)', text))
        roots |= {c for c in ident.findall(text) if c in r.addr_of}
    roots |= {r.name_of[a] for a in r.starts if NEON_CODE[0] <= a < NEON_CODE[1]}
    for t in traces:
        lines = [l.strip() for l in open(t)]
        if '# main' in lines: lines = lines[lines.index('# main') + 1:]   # (only what Neon's own main reached)
        for line in lines:
            if line and not line.startswith('#') and int(line, 16) in r.name_of:
                roots.add(r.name_of[int(line, 16)])
    roots -= r.hooked

    r.keep, todo = set(), list(roots)
    while todo:
        n = todo.pop()
        if n in r.keep or n in r.hooked: continue
        r.keep.add(n)
        todo.extend(r.calls.get(n, set()) - r.keep)
    r.used_imports = sorted(set().union(*(r.imports.get(n, set()) for n in r.keep)))
    return r

def default_traces():
    return sorted(os.path.join(TRACES, f) for f in os.listdir(TRACES) if f.endswith('.txt')) \
        if os.path.isdir(TRACES) else []

def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--keep=')]
    keep_out = next((a[7:] for a in sys.argv[1:] if a.startswith('--keep=')), None)
    r = reach(args or default_traces())
    outside = sorted((r.addr_of[n], n) for n in r.keep if not (NEON_CODE[0] <= r.addr_of[n] < NEON_CODE[1]))
    inside = len(r.keep) - len(outside)
    print(f'hooked: {len(r.hooked)}; reached: {len(r.keep)} ({inside} in Neon\'s block, {len(outside)} outside)')
    for a, n in outside:
        callers = sorted(c for c in r.keep if n in r.calls.get(c, ()))
        print(f'  {a:08X} {n:<16} calls {len(r.calls.get(n, ()))}, imports {sorted(r.imports.get(n, ()))}  <- '
              f'{", ".join(callers[:4])}{" ..." if len(callers) > 4 else ""}')
    if keep_out:   # address, end, name per reached function (as trim.py's keep.txt)
        ends = {a: (r.starts[i + 1] if i + 1 < len(r.starts) else a + 4) for i, a in enumerate(r.starts)}
        with open(keep_out, 'w', newline='\n') as k:
            for n in sorted(r.keep, key=lambda n: r.addr_of[n]):
                k.write(f'{r.addr_of[n]:08X} {ends[r.addr_of[n]]:08X} {n}\n')
    print(f'imports reached: {len(r.used_imports)}: {r.used_imports}')

if __name__ == '__main__':
    main()
