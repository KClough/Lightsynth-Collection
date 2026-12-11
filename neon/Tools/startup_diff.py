r"""What the dashboard's start-up writes into the image before Neon's main runs, and whether Neon's code refers to it
(NATIVE.md, step 2: starting Neon without the start-up).

  python -I Tools/startup_diff.py <dash_base.bin> <image_at_main.bin (NEON_DUMP_IMAGE)> [reach keep list]

Prints the changed ranges (merged when < 16 bytes apart) and, for each, the reached functions whose code builds an
address inside it (lis + addi / ori / a load or store with a 16-bit offset) - the code that could read it.
"""
import os, re, sys, struct

IMAGE_BASE = 0x92000000

def main():
    base = open(sys.argv[1], 'rb').read()
    live = open(sys.argv[2], 'rb').read()
    n = min(len(base), len(live))
    ranges = []
    i = 0
    while i < n:
        if base[i] != live[i]:
            j = i
            while j < n and (base[j] != live[j] or any(base[k] != live[k] for k in range(j, min(j + 16, n)))):
                j += 1
            ranges.append((IMAGE_BASE + i, IMAGE_BASE + j))
            i = j
        else:
            i += 1
    total = sum(e - a for a, e in ranges)
    print(f'{len(ranges)} changed ranges, {total} bytes')

    # code that builds an address: lis rX, hi then (addi / ori / lwz / stw / lfs ... with rX as the base) within 8
    funcs = []
    if len(sys.argv) > 3:
        for line in open(sys.argv[3]):
            p = line.split()
            if len(p) == 3: funcs.append((int(p[0], 16), int(p[1], 16), p[2]))
    def u32(a): return struct.unpack_from('>I', base, a - IMAGE_BASE)[0]
    refs = {}   # address -> set of function names
    for a, e, name in funcs:
        for p in range(a, e, 4):
            w = u32(p)
            if w >> 26 != 15 or (w >> 16) & 31: continue   # lis rX, hi
            r = (w >> 21) & 31; hi = (w & 0xFFFF) << 16
            for k in range(1, 9):
                if p + 4 * k >= e: break
                w2 = u32(p + 4 * k)
                op = w2 >> 26
                if (w2 >> 16) & 31 != r: continue
                lo = w2 & 0xFFFF
                if op in (14, 32, 34, 36, 38, 40, 42, 44, 48, 50, 52, 54, 58, 62) and lo & 0x8000: lo -= 0x10000
                if op in (14, 24, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51,
                          52, 53, 54, 55, 58, 62):
                    refs.setdefault((hi + lo) & 0xFFFFFFFF, set()).add(name)
    for a, e in ranges:
        who = set()
        for t, names in refs.items():
            if a - 0x40 <= t < e: who |= names   # (a struct's base a little before the change counts too)
        sample = live[a - IMAGE_BASE:min(e, a + 16) - IMAGE_BASE].hex()
        print(f'  {a:08X}-{e:08X} ({e - a:6} bytes) {sample:<32} refs: {", ".join(sorted(who)[:6])}'
              f'{" ..." if len(who) > 6 else ""}')

if __name__ == '__main__':
    main()
