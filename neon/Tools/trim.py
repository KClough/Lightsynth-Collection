r"""Trim the recompiled dashboard to the functions Neon needs (generated/default -> generated/trimmed).

The codegen recompiles all of dash.xex (13,000+ functions); Neon reaches a few hundred. Kept:
  - the roots: the C runtime's entry (the XEX entry point) and every recompiled function our src\ names;
  - functions called through a pointer, as recorded by --neon_trace_calls (src/trim_trace.cpp) - trace files;
  - functions whose address kept code builds in a register (lis + addi / ori): callbacks and thread starts handed
    to the runtime, which calls them without the dispatch table;
  - everything those call directly (the generated C++ calls by name), to a fixed point.
Everything else is left out of the trimmed sources, its dispatch mapping too: a call to one lands in the runtime's
ResolveIndirectFunction, which fails loudly.

Writes generated/trimmed/ (same file names, so neon_pch.h and the funcs headers are copied unchanged),
generated/trimmed/keep.txt (address, end, name per kept function) and generated/trimmed/neon_trim_data.cpp: the
left-out function starts (src/trim_trace.cpp's safety net), the kept code ranges and the SHA-256 of the
neon_core.xex they make (src/neon_core.cpp cuts the user's dash.xex the way Tools/neon_core.py does).

  python -I Tools/trim.py <dash.xex> <trace file>...
"""
import hashlib, os, re, shutil, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import neon_core

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC_GEN = os.path.join(ROOT, 'generated', 'default')
OUT_GEN = os.path.join(ROOT, 'generated', 'trimmed')
IMAGE_BASE = 0x92000000
ENTRY = 0x920A8848
NEON_CODE = (0x92437000, 0x92450F00)   # Neon's one block of code (neon\CLAUDE.md)

def read(p):
    with open(p, encoding='utf-8') as f: return f.read()

def write(p, s):
    with open(p, 'w', encoding='utf-8', newline='\n') as f: f.write(s)

def main():
    dash = open(sys.argv[1], 'rb').read()
    pe_off = struct.unpack_from('>I', dash, 8)[0]
    image = dash[pe_off:]   # stored as one uncompressed run (neon_core.build checks it)
    traces = sys.argv[2:]

    # mappings: address <-> name
    init = read(os.path.join(SRC_GEN, 'neon_init.cpp'))
    maps = [(int(a, 16), n) for a, n in re.findall(r'\{ 0x([0-9A-F]+), (\w+) \}', init)]
    name_of = dict(maps)
    addr_of = {n: a for a, n in maps}
    starts = sorted(name_of)
    code_base = int(re.search(r'REX_CODE_BASE (0x[0-9A-Fa-f]+)', read(os.path.join(SRC_GEN, 'neon_pch.h'))).group(1), 16)
    code_size = int(re.search(r'REX_CODE_SIZE (0x[0-9A-Fa-f]+)', read(os.path.join(SRC_GEN, 'neon_pch.h'))).group(1), 16)
    code_end = code_base + code_size
    end_of = {a: (starts[i + 1] if i + 1 < len(starts) else code_end) for i, a in enumerate(starts)}

    # function bodies and the names they call
    files = sorted(f for f in os.listdir(SRC_GEN) if re.fullmatch(r'neon_recomp\.\d+\.cpp', f))
    chunks = {}   # file -> list of (name or None, text)
    calls = {}
    ident = re.compile(r'\b(?:__imp__)?([A-Za-z_]\w*)\b')
    for f in files:
        text = read(os.path.join(SRC_GEN, f))
        parts = re.split(r'(?m)^(?=DEFINE_REX_FUNC\()', text)
        out = []
        for part in parts:
            m = re.match(r'DEFINE_REX_FUNC\((\w+)\) \{\n', part)
            if not m:
                out.append((None, part)); continue
            # the body ends at the first "}" alone at column 0; anything after it is top-level text
            end = part.find('\n}\n')
            body, rest = part[:end + 3], part[end + 3:]
            name = m.group(1)
            out.append((name, body))
            if rest.strip(): out.append((None, rest))
            calls[name] = {c for c in ident.findall(body[len(m.group(0)):]) if c in addr_of and c != name}
        chunks[f] = out
    missing = [n for n in addr_of if n not in calls]
    if missing: print(f'note: {len(missing)} mapped names without a body here (thunks?)', missing[:5])

    def fof(a):
        import bisect
        i = bisect.bisect_right(starts, a) - 1
        return starts[i] if i >= 0 and a < end_of[starts[i]] else None

    def u32(a): return struct.unpack_from('>I', image, a - IMAGE_BASE)[0]

    def constants(a):   # function starts built by lis rX,hi ; addi/ori rY,rX,lo within 8 instructions
        out = set(); e = end_of[a]
        for p in range(a, e, 4):
            w = u32(p)
            if w >> 26 != 15 or (w >> 16) & 31: continue
            r = (w >> 21) & 31; hi = (w & 0xFFFF) << 16
            for k in range(1, 9):
                if p + 4 * k >= e: break
                w2 = u32(p + 4 * k)
                if w2 >> 26 in (14, 24) and (w2 >> 16) & 31 == r:
                    lo = w2 & 0xFFFF
                    if w2 >> 26 == 14 and lo & 0x8000: lo -= 0x10000
                    t = (hi + lo) & 0xFFFFFFFF
                    if t in name_of: out.add(name_of[t])
        return out

    # roots
    roots = {name_of[ENTRY]}
    # all of Neon's own code (its pad and layer-editing paths too, whether or not a test pressed them)
    roots |= {name_of[a] for a in starts if NEON_CODE[0] <= a < NEON_CODE[1]}
    src = os.path.join(ROOT, 'src')
    for f in os.listdir(src):
        if f.endswith(('.cpp', '.h')):
            roots |= {c for c in ident.findall(read(os.path.join(src, f))) if c in addr_of}
    traced = set()
    for t in traces:
        for line in open(t):
            line = line.strip()
            if line:
                a = int(line, 16)
                if a in name_of: traced.add(name_of[a])
                else: print('trace: not a function start', line)
    print(f'roots: {len(roots)} from the entry + src\\, {len(traced)} traced')

    keep = set(); todo = list(roots | traced); by_const = set()
    while todo:
        n = todo.pop()
        if n in keep: continue
        keep.add(n)
        nxt = set(calls.get(n, ()))
        c = constants(addr_of[n]) - keep
        by_const |= c
        todo.extend((nxt | c) - keep)
    code = sum(end_of[addr_of[n]] - addr_of[n] for n in keep)
    print(f'kept {len(keep)} of {len(maps)} functions ({len(by_const)} reached by an address in code), '
          f'{code} of {code_size} code bytes')

    # write generated/trimmed
    os.makedirs(OUT_GEN, exist_ok=True)
    for f in os.listdir(SRC_GEN):
        if re.fullmatch(r'neon_funcs.*\.h|neon_pch\.h|neon_init\.h', f):
            shutil.copyfile(os.path.join(SRC_GEN, f), os.path.join(OUT_GEN, f))
    kept_files = []
    for f in files:
        parts = [t for n, t in chunks[f] if n is None or n in keep]
        if any(n in keep for n, _ in chunks[f]):
            write(os.path.join(OUT_GEN, f), ''.join(parts)); kept_files.append(f)
    def keep_line(line):
        m = re.search(r'\b(\w+) \}|SetFunction\(0x[0-9A-F]+, (\w+)\)', line)
        if not m: return True
        n = m.group(1) or m.group(2)
        return n in keep or n not in calls   # imports (runtime thunks, no body here) always stay
    write(os.path.join(OUT_GEN, 'neon_init.cpp'),
          '\n'.join(l for l in init.split('\n') if not re.search(r'\{ 0x[0-9A-F]+, \w+ \}', l) or keep_line(l)))
    reg = read(os.path.join(SRC_GEN, 'neon_register.cpp'))
    write(os.path.join(OUT_GEN, 'neon_register.cpp'),
          '\n'.join(l for l in reg.split('\n') if 'SetFunction(' not in l or keep_line(l)))
    with open(os.path.join(OUT_GEN, 'keep.txt'), 'w', newline='\n') as k:
        for n in sorted(keep, key=lambda n: addr_of[n]):
            k.write(f'{addr_of[n]:08X} {end_of[addr_of[n]]:08X} {n}\n')
    # the dropped function starts (src/trim_trace.cpp points their dispatch slots at a stop with a message), the
    # kept code ranges (merged) and the core file they make (src/neon_core.cpp)
    dropped = [a for a, n in maps if n not in keep and n in calls]
    ranges = []
    for a, e in sorted((addr_of[n], end_of[addr_of[n]]) for n in keep):
        if ranges and a <= ranges[-1][1]: ranges[-1][1] = max(ranges[-1][1], e)
        else: ranges.append([a, e])
    core, runs = neon_core.build(dash, ranges)
    core_sha = hashlib.sha256(core).hexdigest()
    write(os.path.join(OUT_GEN, 'neon_trim_data.cpp'),
          '// Written by Tools/trim.py: what the trimmed build leaves out of the dashboard, and keeps.\n'
          '#include <cstdint>\n'
          'extern "C" const uint32_t kNeonDropped[] = {\n' +
          ''.join(f'0x{a:08X},\n' for a in dropped) + '0};\n'
          '// kept code: [start, end) pairs, then 0, 0\n'
          'extern "C" const uint32_t kNeonKeep[] = {\n' +
          ''.join(f'0x{a:08X}, 0x{e:08X},\n' for a, e in ranges) + '0, 0};\n'
          f'extern "C" const char kNeonCoreSha256[] = "{core_sha}";\n'
          f'extern "C" const uint32_t kNeonCoreSize = {len(core)};\n')
    for old in ('neon_dropped.cpp',):
        if os.path.exists(os.path.join(OUT_GEN, old)): os.remove(os.path.join(OUT_GEN, old))
    print(f'neon_core.xex: {len(core)} bytes, {len(ranges)} code ranges, sha256 {core_sha}')
    srcs = ['neon_init.cpp', 'neon_register.cpp', 'neon_trim_data.cpp'] + kept_files
    write(os.path.join(OUT_GEN, 'sources.cmake'),
          '# Written by Tools/trim.py from generated/default: the functions Neon needs.\n\nset(GENERATED_SOURCES\n' +
          ''.join(f'    ${{CMAKE_CURRENT_LIST_DIR}}/{s}\n' for s in srcs) + ')\n')
    print(f'wrote {OUT_GEN}: {len(kept_files)} of {len(files)} recomp files, {len(dropped)} functions dropped')

if __name__ == '__main__':
    main()
