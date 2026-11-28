import sys;sys.path.insert(0,'.')
import pe as P, struct, collections, pickle
p=P.PE('work/dash.exe'); B=0x92000000; d=p.d
calls=collections.defaultdict(set); callers=collections.defaultdict(set)
for f,l in p.funcs:
    for a in range(f,f+l,4):
        w=struct.unpack_from('>I',d,a-B)[0]
        if w>>26==18:
            off=w&0x03FFFFFC
            if off&0x02000000: off-=0x04000000
            t=(a+off) if not (w&2) else off
            tf=p.func_of(t)
            if tf and tf[0]!=f:
                calls[f].add(tf[0]); callers[tf[0]].add(f)
            elif not tf:
                calls[f].add(t); callers[t].add(f)
pickle.dump((dict(calls),dict(callers)),open('cg.pkl','wb'))
