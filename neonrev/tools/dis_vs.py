# A minimal shader-model-3 disassembler: enough to see how a vertex shader uses its constants.
import struct, sys
d = open(sys.argv[1], 'rb').read()
t = struct.unpack('<%dI' % (len(d) // 4), d)
OPS = {1: 'mov', 2: 'add', 3: 'sub', 4: 'mad', 5: 'mul', 6: 'rcp', 7: 'rsq', 8: 'dp3', 9: 'dp4', 10: 'min', 11: 'max',
       12: 'slt', 13: 'sge', 14: 'exp', 15: 'log', 18: 'lrp', 19: 'frc', 20: 'm4x4', 21: 'm4x3', 22: 'm3x4', 23: 'm3x3',
       24: 'm3x2', 31: 'dcl', 81: 'def', 66: 'texld', 35: 'abs', 36: 'nrm', 37: 'sincos', 30: 'pow'}
REG = {0: 'r', 1: 'v', 2: 'c', 3: 'a', 4: 'oPos?', 5: 'oD', 6: 'o', 7: 'i', 8: 'oC', 9: 'oDepth', 10: 's', 14: 'b'}
def reg(tok, dst):
    ty = ((tok >> 28) & 7) | ((tok >> 8) & 0x18)
    n = tok & 0x7ff
    name = REG.get(ty, 't%d' % ty) + str(n)
    if dst:
        m = (tok >> 16) & 0xf
        if m != 0xf: name += '.' + ''.join('xyzw'[i] for i in range(4) if m >> i & 1)
    else:
        sw = (tok >> 16) & 0xff
        if sw != 0xe4: name += '.' + ''.join('xyzw'[(sw >> (2 * i)) & 3] for i in range(4))
        if (tok >> 24) & 0xf == 1: name = '-' + name
    return name
print('version %08x' % t[0])
i = 1
while i < len(t):
    tok = t[i]
    op = tok & 0xffff
    if op == 0xfffe:   # comment
        i += 1 + ((tok >> 16) & 0x7fff); continue
    if tok == 0x0000ffff: print('end'); break
    n = (tok >> 24) & 0xf
    args = t[i + 1:i + 1 + n]
    name = OPS.get(op, 'op%d' % op)
    if op == 31:
        print('dcl usage %d.%d' % (args[0] & 0x1f, (args[0] >> 16) & 0xf), reg(args[1], True))
    elif op == 81:
        print('def', reg(args[0], True), struct.unpack('<4f', struct.pack('<4I', *args[1:5])))
    else:
        print(name, reg(args[0], True) if args else '', ', '.join(reg(a, False) for a in args[1:]))
    i += 1 + n
