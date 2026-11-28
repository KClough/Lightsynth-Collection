"""kml.py - Trip-A-Tron's KML (Jeff Minter, 1988) as text: disassemble a .KML bank, list the commands and system
variables. The names come from TRIP.PRG in a RAM dump of a running Trip-A-Tron (tripatron.exe --dump=N:<file>).

  python tools/kml.py <ram.bin> names                  the commands (with argument counts) and system variables
  python tools/kml.py <ram.bin> dis <bank.KML|ram>     every program in a .KML file (or the bank in the dump)

The bank (a .KML file is its image, 8916 bytes; in RAM at $3C4DC):
  +$0000  programs: words, each program ended by $FFFF. A statement = the command's number (its place in the name
          table) and its arguments, one word each: 14-bit signed constant ($0000-$3FFF), $4000|n letter variable
          (A = 0), $8000|n system variable (GA..GZ = 24..49), $C000|byte binary constant.
  +$1F40  129 longs: where each program starts, then the end of the last (in the file: offsets from the bank;
          in RAM: addresses). Empty programs are a lone $FFFF.
  +$2156  the keys' events: a word per ST scancode (the event number, 0-based; >= 128 = none).
"""
import struct
import sys

BASE = 0x3C4DC
COMMANDS = 0x3EE74          # TRIP.PRG text $2ED74: "NAME <argc>" $FF ...
SYSVAR_NAMES = 0x3F3C3      # text $2F2C3: names, $FF-separated
POINTERS, KEYS = 0x1F40, 0x2156


def names(ram):
    cmds, a = [], COMMANDS
    while 'A' <= chr(ram[a]) <= 'Z' and len(cmds) < 200:
        s = bytearray()
        while ram[a] != 0xFF:
            s.append(ram[a])
            a += 1
        a += 1
        argc = s[-1]
        cmds.append((s[:-1].decode('latin-1').strip(), argc))
    sysvars, a = [], SYSVAR_NAMES
    while len(sysvars) < 64 and 'A' <= chr(ram[a]) <= 'Z':
        s = bytearray()
        while ram[a] != 0xFF:
            s.append(ram[a])
            a += 1
        a += 1
        sysvars.append(s.decode('latin-1').strip())
    return cmds, sysvars


def arg_text(w, sysvars):
    kind = w & 0xC000
    if kind == 0x4000:
        return chr(ord('A') + (w & 0x3FFF))
    if kind == 0x8000:
        n = w & 0x3FFF
        return sysvars[n] if n < len(sysvars) else 'SYS%d' % n
    if kind == 0xC000:
        return ']' + format(w & 0xFF, '08b')
    v = w & 0x3FFF
    return str(v - 0x4000 if v & 0x2000 else v)


def programs(bank, in_ram):
    ptr = []
    for i in range(128):
        p = struct.unpack('>I', bank[POINTERS + 4 * i:POINTERS + 4 * i + 4])[0]
        ptr.append(p - BASE if in_ram else p)
    out = []
    for p in ptr:
        words = []
        while p + 1 < POINTERS:
            w = struct.unpack('>H', bank[p:p + 2])[0]
            if w == 0xFFFF:
                break
            words.append(w)
            p += 2
        out.append(words)
    return out


def dis(words, cmds, sysvars):
    out, i, depth = [], 0, 0
    while i < len(words):
        c = words[i]
        if c >= len(cmds):
            out.append('?%04X' % c)
            i += 1
            continue
        name, argc = cmds[c]
        args = [arg_text(w, sysvars) for w in words[i + 1:i + 1 + argc]]
        if name in ('UEQUAL', 'UNEQUAL', 'UGREATER_THAN', 'ULESS_THAN', 'FOREVER', 'ENDIF', 'ELSE'):
            depth = max(0, depth - 1)
        out.append('  ' * depth + name + (' ' + ', '.join(args) if args else ''))
        if name == 'LOOP' or name.startswith('IF') or name == 'ELSE':
            depth += 1
        i += 1 + argc
    return out


def main():
    ram = open(sys.argv[1], 'rb').read()
    cmds, sysvars = names(ram)
    if sys.argv[2] == 'names':
        for i, (n, a) in enumerate(cmds):
            print('%3d %-16s %d' % (i, n, a))
        for i, n in enumerate(sysvars):
            print('sys %2d %s' % (i, n))
        return
    src = sys.argv[3]
    bank = ram[BASE:BASE + 8916] if src == 'ram' else open(src, 'rb').read()
    progs = programs(bank, src == 'ram')
    keys = [struct.unpack('>H', bank[KEYS + 2 * k:KEYS + 2 * k + 2])[0] for k in range(128)]
    by_event = {}
    for code, ev in enumerate(keys):
        if ev < 128:
            by_event.setdefault(ev, []).append('$%02X' % code)
    for ev, words in enumerate(progs):
        if not words:
            continue
        print('#%d  (keys %s)' % (ev + 1, ' '.join(by_event.get(ev, [])) or '-'))
        for line in dis(words, cmds, sysvars):
            print('    ' + line)


if __name__ == '__main__':
    main()
