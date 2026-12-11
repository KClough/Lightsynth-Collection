import sys,capstone,re
img=open(sys.argv[1],'rb').read(); B=0x400000
a=int(sys.argv[2],16)-B; n=int(sys.argv[3],16) if len(sys.argv)>3 else 0x200
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32); md.skipdata=True
def s_at(v):
    r=v-B
    if 0<=r<len(img)-4:
        m=re.match(rb'[\x20-\x7e]{4,80}',img[r:r+80])
        if m: return m.group().decode()
for i in md.disasm(img[a:a+n],B+a):
    extra=''
    for m in re.finditer(r'0x([0-9a-f]{6,8})',i.op_str):
        s=s_at(int(m.group(1),16))
        if s: extra+=f'  ; "{s}"'
    print(f'{i.address:08x} {i.mnemonic:6} {i.op_str}{extra}')
