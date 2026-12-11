import re,struct,sys,bisect
img=open(sys.argv[1],'rb').read(); B=0x400000
T0,T1=0x1000,0x1000+0xbaf46
txt=img[T0:T1]
# function starts = call targets
starts=set()
for m in re.finditer(rb'\xe8',txt):
    i=m.start()
    if i+5>len(txt): continue
    t=T0+i+5+struct.unpack_from('<i',txt,i+1)[0]
    if T0<=t<T1: starts.add(t)
starts=sorted(starts)
def func(rva):
    k=bisect.bisect_right(starts,rva)-1
    return starts[k] if k>=0 else None
def strva(s):
    out=[]
    for m in re.finditer(re.escape(s.encode()),img): out.append(m.start())
    return out
def xrefs(rva):
    v=struct.pack('<I',B+rva); r=[]
    for m in re.finditer(re.escape(v),txt): r.append(T0+m.start())
    return r
for s in sys.argv[2:]:
    for a in strva(s):
        # string start
        b=a
        while b>0 and 0x20<=img[b-1]<0x7f: b-=1
        xs=xrefs(b)
        print(f'{s!r:45} str {B+b:#x}: ' + ', '.join(f'{B+x:#x} in f{B+func(x):#x}' for x in xs))
