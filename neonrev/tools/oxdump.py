import struct,sys
N=['CONTROL','POB','GRAPH','EXAMPLE','PSYCH','CONVOLVER','FEEDBACK','TEXCON','EDGER','MIXER','SURF1','CUBE','CAMERA','SIDEGUN','BULL','TUNNEL','ENEMY_SHAPE','BULLGLOW','SURF1_DRAW','FLOWER','SCORE','TITLE','PARTICLEY','SLITSCAN','BR','?25','BOINGY','STAR','?28','?29','REPLICATION','OBDRAW','PRIMITIVE','RENDER','SPLINES']
d=open(sys.argv[1],'rb').read(); want=set(int(x) for x in sys.argv[2].split(','))
cnt=struct.unpack_from('>I',d,0x48)[0]; r=0; p=0
while r<cnt-1:
    rec=d[0x50+r*0x8c:0x50+(r+1)*0x8c]; r+=1
    chains=[];cur=[]
    for b in rec[:0x40]:
        if b==0xfe: break
        if b==0xff: chains.append(cur); cur=[]
        else: cur.append(b)
    nl=sum(len(c) for c in chains)
    if p in want: print(f'== preset {p} bank {rec[0x4c]} slot {rec[0x4d]} chains',[[N[x] for x in c] for c in chains])
    for c in chains:
        for t in c:
            L=d[0x50+r*0x8c:0x50+(r+1)*0x8c]; r+=1
            if p in want:
                ty,a,b=struct.unpack_from('>Iii',L,0)
                dw=struct.unpack_from('>16i',L,12); fl=struct.unpack_from('>16f',L,76)
                print(f'  {N[ty] if ty<len(N) else ty:10} (chain {t}) a={a} b={b}')
                print('    dw',dw); print('    fl',[round(x,3) for x in fl])
    p+=1
print('presets',p,'records used',r,'of',cnt-1)
