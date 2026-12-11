r"""generated\lite: the recompiled functions native Neon reaches from its own main (Tools\reach.py), for neon_lite -
native Neon on our own runtime (src\lite_runtime.cpp) instead of the ReXGlue SDK's rexruntime.dll (NATIVE.md, step 2).

From generated\default (the codegen) and generated\trimmed (Tools\trim.py: the core file neon_core.xex this build
loads - every function kept here must be in it):
  - the reached functions' code (same files, the rest left out), neon_funcs*.h / neon_init.h as they are;
  - neon_init.cpp: the dispatch mappings of the reached functions and the hooked ones (their hooks define them);
  - neon_pch.h: the codegen's header with the SDK's runtime swapped for ours (src\lite\lite_rt.h): includes, the
    indirect-call fallback, the time base, the global lock, MMIO;
  - neon_trim_data.cpp from generated\trimmed (neon_core.xex's ranges and hash: src\neon_core.cpp);
  - lite_imports.txt: the kernel / XAM functions the code can call (src\lite_runtime.cpp must define each).

  python -I Tools/lite.py [trace file]...   (default: Tools\reach\*.txt)
"""
import os, re, shutil, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import reach as reach_mod

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC_GEN = os.path.join(ROOT, 'generated', 'default')
TRIM_GEN = os.path.join(ROOT, 'generated', 'trimmed')
OUT_GEN = os.path.join(ROOT, 'generated', 'lite')

PCH_SWAPS = [
    # the SDK's runtime headers -> ours
    (re.compile(r'#include <rex/ppc\.h>\n#include <rex/image_info\.h>\n#include <rex/logging\.h>\n'
                r'#include <rex/chrono/clock\.h>\n#include <rex/perf/counter\.h>\n#include <rex/thread/mutex\.h>\n'
                r'#include <rex/system/mmio_handler\.h>\n'), '#include <lite_rt.h>\n'),
    ('rex::runtime::MMIOHandler::global_handler()->CheckStore', '::neon_lite::MmioStore'),
    ('rex::runtime::MMIOHandler::global_handler()->CheckLoad', '::neon_lite::MmioLoad'),
    ('rex::runtime::ResolveIndirectFunction', '::neon_lite::ResolveIndirect'),
    ('rex::chrono::Clock::QueryGuestTickCount()', '::neon_lite::TimeBase()'),
    ('rex::thread::global_critical_region::AcquireDirect()',
     'std::unique_lock<std::recursive_mutex>(::neon_lite::GlobalMutex())'),
    ('rex::thread::global_critical_region::mutex()', '::neon_lite::GlobalMutex()'),
]

def read(p):
    with open(p, encoding='utf-8') as f: return f.read()

def write(p, s):
    with open(p, 'w', encoding='utf-8', newline='\n') as f: f.write(s)

def main():
    traces = sys.argv[1:] or reach_mod.default_traces()
    r = reach_mod.reach(traces)
    keep = r.keep
    # every kept function must be in the trimmed build's core file (its code bytes are what neon_core.xex keeps)
    trimmed = {line.split()[2] for line in open(os.path.join(TRIM_GEN, 'keep.txt'))}
    with_body = {n for n in keep if n in r.calls}
    missing = sorted(with_body - trimmed)
    if missing:
        sys.exit(f'not in generated\\trimmed (run Tools\\trim.py with a trace that has them): {missing[:10]}')
    thunks = sorted(n for n in keep if n not in r.calls)   # (import thunks: no code here; ours or none)

    os.makedirs(OUT_GEN, exist_ok=True)
    for f in os.listdir(OUT_GEN):
        if re.fullmatch(r'neon_recomp\.\d+\.cpp', f): os.remove(os.path.join(OUT_GEN, f))
    for f in os.listdir(SRC_GEN):
        if re.fullmatch(r'neon_funcs.*\.h|neon_init\.h', f):
            shutil.copyfile(os.path.join(SRC_GEN, f), os.path.join(OUT_GEN, f))
    shutil.copyfile(os.path.join(TRIM_GEN, 'neon_trim_data.cpp'), os.path.join(OUT_GEN, 'neon_trim_data.cpp'))

    pch = read(os.path.join(SRC_GEN, 'neon_pch.h'))
    for old, new in PCH_SWAPS:
        if isinstance(old, str):
            if old not in pch: sys.exit(f'neon_pch.h: "{old}" not found (a new SDK?)')
            pch = pch.replace(old, new)
        else:
            pch, n = old.subn(new, pch)
            if n != 1: sys.exit('neon_pch.h: the SDK include block not found (a new SDK?)')
    for left in ('rex::runtime', 'rex::chrono', 'rex::thread', 'rex::perf'):
        if left in pch: sys.exit(f'neon_pch.h: still uses {left}')
    write(os.path.join(OUT_GEN, 'neon_pch.h'), '// neon_lite: Tools\\lite.py made this from generated\\default\\neon_pch.h '
          '(the SDK runtime swapped for src\\lite\\lite_rt.h).\n' + pch)

    # code: the kept functions' bodies, in the codegen's files (same split as trim.py)
    kept_files = []
    for f in sorted(os.listdir(SRC_GEN)):
        if not re.fullmatch(r'neon_recomp\.\d+\.cpp', f): continue
        text = read(os.path.join(SRC_GEN, f))
        out, any_kept = [], False
        for part in re.split(r'(?m)^(?=DEFINE_REX_FUNC\()', text):
            m = re.match(r'DEFINE_REX_FUNC\((\w+)\) \{\n', part)
            if not m:
                out.append(part); continue
            end = part.find('\n}\n')
            body, rest = part[:end + 3], part[end + 3:]
            if m.group(1) in keep:
                out.append(body); any_kept = True
            if rest.strip(): out.append(rest)
        if any_kept:
            write(os.path.join(OUT_GEN, f), ''.join(out)); kept_files.append(f)

    # dispatch mappings: kept functions with code + the hooked ones (thunks: none - a call to one stops Neon)
    mapped = with_body | r.hooked
    init = read(os.path.join(SRC_GEN, 'neon_init.cpp'))
    def keep_line(line):
        m = re.search(r'\{ 0x[0-9A-F]+, (\w+) \}', line)
        return not m or m.group(1) in mapped
    write(os.path.join(OUT_GEN, 'neon_init.cpp'), '\n'.join(l for l in init.split('\n') if keep_line(l)))

    write(os.path.join(OUT_GEN, 'lite_imports.txt'), ''.join(f'{n}\n' for n in r.used_imports))
    srcs = ['neon_init.cpp', 'neon_trim_data.cpp'] + kept_files
    write(os.path.join(OUT_GEN, 'sources.cmake'),
          '# Written by Tools/lite.py: the functions native Neon reaches, for neon_lite.\n\nset(LITE_SOURCES\n' +
          ''.join(f'    ${{CMAKE_CURRENT_LIST_DIR}}/{s}\n' for s in srcs) + ')\n')
    print(f'lite: {len(with_body)} functions ({len(kept_files)} files), {len(r.hooked)} hooked, '
          f'{len(thunks)} import thunks left out {thunks}, imports called: {r.used_imports}')

if __name__ == '__main__':
    main()
