import re, sys, collections
N=['CONTROL','POB','GRAPH','EXAMPLE','PSYCH','CONVOLVER','FEEDBACK','TEXCON','EDGER','MIXER','SURF1','CUBE','CAMERA','SIDEGUN','BULL','TUNNEL','ENEMY_SHAPE','BULLGLOW','SURF1_DRAW','FLOWER','SCORE','TITLE','PARTICLEY','SLITSCAN','BR','?25','BOINGY','STAR','?28','?29','REPLICATION','OBDRAW','PRIMITIVE','RENDER','SPLINES']
def load(path):
    out={}; head=None; ch=None
    for line in open(path):
        if line.startswith(('dashboard','revolution')): head=line.split(' out ')[1].strip(); continue
        m=re.match(r'chain (\d+)',line)
        if m: ch=int(m.group(1)); out[ch]=[]; continue
        m=re.match(r'\s+type (-?\d+) a (-?\d+) on (-?\d+) i (.*) f (.*)',line)
        if m:
            out[ch].append((int(m.group(1)),int(m.group(2)),int(m.group(3)),[int(x) for x in m.group(4).split()],[float(x) for x in m.group(5).split()]))
    return head,out
diffs=collections.Counter(); ex={}
for p in range(12):
    try: hd,D=load(f'C:/Lightsynth/neon/logs/state_{p}.txt'); hr,R=load(f'C:/Program Files (x86)/Steam/steamapps/common/GridRunner Revolution/neon_state_{p}.txt')
    except FileNotFoundError: continue
    if hd!=hr: print('preset',p,'out',hd,hr)
    for c in D:
        if c not in R: print('preset',p,'chain',c,'missing in Rev'); continue
        if len(D[c])!=len(R[c]): print('preset',p,'chain',c,'layer counts',len(D[c]),len(R[c]))
        for (td,ad,od,idd,fd),(tr,ar,orr,ir,fr) in zip(D[c],R[c]):
            if td!=tr: print('preset',p,'chain',c,'type',td,tr); continue
            if ad!=ar: diffs[(td,'a')]+=1
            if od!=orr: diffs[(td,'on')]+=1
            for i,(x,y) in enumerate(zip(idd,ir)):
                if x!=y: diffs[(td,f'i{i}')]+=1; ex.setdefault((td,f'i{i}'),[]).append((p,x,y))
            for i,(x,y) in enumerate(zip(fd,fr)):
                if abs(x-y)>1e-3*max(1,abs(x)): diffs[(td,f'f{i}')]+=1; ex.setdefault((td,f'f{i}'),[]).append((p,x,y))
for (t,k),n in sorted(diffs.items(), key=lambda x:(-x[1])):
    print(f'{N[t]:10} {k:4} {n:3}  e.g. (preset, dash, rev) {ex.get((t,k),[])[:4]}')
