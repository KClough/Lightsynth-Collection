"""Tiny Jaguar RISC (GPU / DSP) disassembler for reading blobs.

    python -I tools/jrisc_dis.py <file> <file offset hex> <load address hex> <count> [dsp|gpu]
"""
import sys

OPS = ["add", "addc", "addq", "addqt", "sub", "subc", "subq", "subqt", "neg", "and", "or", "xor", "not", "btst",
       "bset", "bclr", "mult", "imult", "imultn", "resmac", "imacn", "div", "abs", "sh", "shlq", "shrq", "sha",
       "sharq", "ror", "rorq", "cmp", "cmpq", "sat8", "sat16", "move", "moveq", "moveta", "movefa", "movei",
       "loadb", "loadw", "load", "loadp", "load (r14+n)", "load (r15+n)", "storeb", "storew", "store", "storep",
       "store (r14+n)", "store (r15+n)", "move pc", "jump", "jr", "mmult", "mtoi", "normi", "nop",
       "load (r14+rn)", "load (r15+rn)", "store (r14+rn)", "store (r15+rn)", "sat24", "unpack/pack"]
DSP_DIFF = {32: "subqmod", 33: "sat16s", 18: "imultn", 61: "addqmod", 62: "sat32s"}
CC = {0: "", 1: "ne", 2: "eq", 4: "cc", 5: "hi", 8: "cs", 20: "pl", 24: "mi", 31: "never"}


def main():
    path, off, addr, n = sys.argv[1], int(sys.argv[2], 16), int(sys.argv[3], 16), int(sys.argv[4])
    dsp = len(sys.argv) < 6 or sys.argv[5] == "dsp"
    d = open(path, "rb").read()
    i = 0
    while i < n:
        w = d[off] << 8 | d[off + 1]
        op, r1, r2 = w >> 10, (w >> 5) & 31, w & 31
        name = DSP_DIFF.get(op, OPS[op]) if dsp else OPS[op]
        text = f"{name} r{r1},r{r2}"
        size = 2
        if op == 38:  # movei
            v = (d[off + 4] << 24 | d[off + 5] << 16 | d[off + 2] << 8 | d[off + 3])
            text = f"movei #${v:08X},r{r2}"
            size = 6
        elif op in (2, 3, 6, 7, 24, 25, 27, 29, 31, 35, 13, 14, 15):
            text = f"{name} #{r1},r{r2}"
        elif op == 52:
            text = f"jump {CC.get(r2, r2)},(r{r1})"
        elif op == 53:
            disp = r1 - 32 if r1 & 16 else r1
            text = f"jr {CC.get(r2, r2)},${addr + 2 + disp * 2:06X}"
        elif op in (39, 40, 41, 42):
            text = f"{name} (r{r1}),r{r2}"
        elif op in (45, 46, 47, 48):
            text = f"{name} r{r2},(r{r1})"
        elif op in (43, 44):
            text = f"{name} n={r1 * 4},r{r2}"
        elif op in (49, 50):
            text = f"{name} n={r1 * 4},r{r2}"
        print(f"{addr:06X}: {d[off:off+size].hex()}  {text}")
        off += size
        addr += size
        i += 1


if __name__ == "__main__":
    main()
