import sys;sys.path.insert(0,'.')
from capstone import *
d=open(__import__('os').path.join(__import__('os').path.dirname(__file__),'..','..','Private','Neon','dash_base.bin'),'rb').read();B=0x92000000
md=Cs(CS_ARCH_PPC,CS_MODE_32|CS_MODE_BIG_ENDIAN)
for spec in sys.argv[1:]:
    a,n=spec.split(':');a=int(a,16);n=int(n)
    print('=====',hex(a))
    for i in md.disasm(d[a-B:a-B+n*4],a):
        print(f'{i.address:08x}  {i.mnemonic:8} {i.op_str}')
