import struct, sys
S=sys.argv[1]
D=open('C:/Lightsynth/Private/Neon/dash_base.bin','rb').read(); R=open(S+'/grrev_image.bin','rb').read()
N=['CONTROL','POB','GRAPH','EXAMPLE','PSYCH','CONVOLVER','FEEDBACK','TEXCON','EDGER','MIXER','SURF1','CUBE','CAMERA','SIDEGUN','BULL','TUNNEL','ENEMY_SHAPE','BULLGLOW','SURF1_DRAW','FLOWER','SCORE','TITLE','PARTICLEY','SLITSCAN','BR','?25','BOINGY','STAR','?28','?29','REPLICATION','OBDRAW','PRIMITIVE','RENDER','SPLINES']
def dp(ty): return struct.unpack_from('>I',D,0x473120+4*ty)[0]-0x92000000
def rp(ty): return struct.unpack_from('<I',R,0x13be30+4*ty)[0]-0x400000
def dash(ty):
    b=dp(ty); n=struct.unpack_from('>i',D,b+104)[0]; out=[]
    for i in range(min(n,16)):
        o=b+108+60*i; m=struct.unpack_from('>i',D,o)[0]
        for j in range(min(m,4)):
            e=o+8+56*j; kind=struct.unpack_from('>i',D,e-4)[0]; cnt=struct.unpack_from('>i',D,e)[0]
            words=struct.unpack_from('>16H',D,e+4); off=struct.unpack_from('>H',D,e+36)[0]
            out.append((i,kind,cnt,[f'{w:04x}' for w in words[:max(1,cnt)]],off, D[e+36:e+52].hex()))
    return n,out
def rev(ty):
    b=rp(ty); n=struct.unpack_from('<i',R,b+0x90)[0]; out=[]
    for i in range(min(n,16)):
        o=b+0x94+0xa0*i; m=struct.unpack_from('<i',R,o)[0]
        for j in range(min(m,4)):
            e=o+0x64+0x8c*j; kind=struct.unpack_from('<i',R,e-0x48)[0]; cnt=struct.unpack_from('<i',R,e)[0]
            words=struct.unpack_from('<16H',R,e+4); off=R[e+0x24]
            out.append((i,kind,cnt,[f'{w:04x}' for w in words[:max(1,cnt)]],off, R[e+0x24:e+0x34].hex()))
    return n,out
for ty in [int(x) for x in sys.argv[2].split(',')]:
    print('==',N[ty]); a=dash(ty); b=rev(ty)
    print(' dash',a[0]); [print('   ',x) for x in a[1]]
    print(' rev ',b[0]); [print('   ',x) for x in b[1]]
if len(sys.argv)>3:
    for ty in (0,1,2,4,6,7,8,9,11,12,15,19,22,23,26,27,30,31,32):
        a=dash(ty); b=rev(ty)
        da={x[0]:x for x in a[1]}; rb={x[0]:x for x in b[1]}
        diffs=[]
        if a[0]!=b[0]: diffs.append(f'outer count {a[0]} vs {b[0]}')
        for i in sorted(set(da)|set(rb)):
            x=da.get(i); y=rb.get(i)
            if not x or not y: diffs.append(f'route {i}: only in {"dash" if x else "rev"}'); continue
            if x[1:5]!=y[1:5]: diffs.append(f'route {i}: dash kind {x[1]} n {x[2]} {x[3]} -> {x[4]} | rev kind {y[1]} n {y[2]} {y[3]} -> {y[4]}')
        print(f'{N[ty]:10}', 'same' if not diffs else ''); [print('   ',d) for d in diffs]
