import struct,sys,collections
N=['CONTROL','POB','GRAPH','EXAMPLE','PSYCH','CONVOLVER','FEEDBACK','TEXCON','EDGER','MIXER','SURF1','CUBE','CAMERA','SIDEGUN','BULL','TUNNEL','ENEMY_SHAPE','BULLGLOW','SURF1_DRAW','FLOWER','SCORE','TITLE','PARTICLEY','SLITSCAN','BR','?25','BOINGY','STAR','?28','?29','REPLICATION','OBDRAW','PRIMITIVE','RENDER','SPLINES']
GAME={'SURF1','SIDEGUN','BULL','ENEMY_SHAPE','BULLGLOW','SURF1_DRAW','SCORE','TITLE','OBDRAW','REPLICATION'}
d=open(sys.argv[1],'rb').read()
p=0; i=0; tot=collections.Counter(); pure=0
rows=[]
while p+0x60<len(d):
    size,f50=struct.unpack_from('>II',d,p+0x40)
    if f50!=0x50 or size<0x60: print('stop at',hex(p),hex(size),hex(f50)); break
    name=d[p:p+0x40].split(b'\0')[0].decode('latin1')
    q=p+0x4c; chains=[]; cur=[]
    while d[q]!=0xfe:
        if d[q]==0xff:
            if cur: chains.append(cur); cur=[]
        else: cur.append(N[d[q]] if d[q]<len(N) else hex(d[q]))
        q+=1
    used=set(x for c in chains for x in c); tot.update(used)
    game=used&GAME
    if not game: pure+=1
    rows.append((i,hex(p),size,name,' | '.join('>'.join(c) for c in chains),sorted(game)))
    p+=size; i+=1
for r in rows[:int(sys.argv[2]) if len(sys.argv)>2 else 999]: print(*r)
print('presets',i,'end',hex(p),'of',hex(len(d)),'without game modules',pure)
print(tot.most_common())
