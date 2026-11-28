"""Reads a running program's libretro core state (read-only): the module's base in the process + symbol offsets.

    python -I tools/peek_core.py <process id> <dll name> <out prefix> sym=offset:size [...]

Offsets are relative to the DLL's ImageBase (from nm / objdump -p). Writes <out prefix>_<sym>.bin per symbol.
"""
import ctypes
import ctypes.wintypes as wt
import sys

PROCESS_QUERY_INFORMATION = 0x0400
PROCESS_VM_READ = 0x0010
k32 = ctypes.WinDLL("kernel32", use_last_error=True)
psapi = ctypes.WinDLL("psapi", use_last_error=True)


def main():
    pid, dll, out = int(sys.argv[1]), sys.argv[2].lower(), sys.argv[3]
    h = k32.OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, False, pid)
    if not h:
        raise SystemExit("OpenProcess failed %d" % ctypes.get_last_error())
    mods = (wt.HMODULE * 1024)()
    need = wt.DWORD()
    psapi.EnumProcessModulesEx(h, ctypes.byref(mods), ctypes.sizeof(mods), ctypes.byref(need), 3)
    base = None
    for m in mods[: need.value // ctypes.sizeof(wt.HMODULE)]:
        name = ctypes.create_unicode_buffer(260)
        psapi.GetModuleBaseNameW(h, wt.HMODULE(m), name, 260)
        if name.value.lower() == dll:
            base = m
    if base is None:
        raise SystemExit("module not found")
    print("base %#x" % base)
    for spec in sys.argv[4:]:
        sym, rest = spec.split("=")
        off, size = rest.split(":")
        addr = base + int(off, 16)
        buf = ctypes.create_string_buffer(int(size, 0))
        got = ctypes.c_size_t()
        ok = k32.ReadProcessMemory(h, ctypes.c_void_p(addr), buf, len(buf), ctypes.byref(got))
        open("%s_%s.bin" % (out, sym), "wb").write(buf.raw[: got.value])
        print(sym, "ok" if ok else "failed", got.value)


if __name__ == "__main__":
    main()
