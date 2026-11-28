import struct
class PE:
    def __init__(s,path):
        d=s.d=open(path,'rb').read()
        pe=struct.unpack_from('<I',d,0x3C)[0]
        n=struct.unpack_from('<H',d,pe+6)[0]; osz=struct.unpack_from('<H',d,pe+20)[0]
        s.base=struct.unpack_from('<I',d,pe+0x34)[0]
        s.secs=[]
        sh=pe+24+osz
        for i in range(n):
            o=sh+i*40
            name=d[o:o+8].rstrip(b'\0').decode()
            vs,va,rs,ra=struct.unpack_from('<IIII',d,o+8)
            s.secs.append((name,s.base+va,vs,ra,rs))
        s.funcs=[]
        for name,va,vs,ra,rs in s.secs:
            if name=='.pdata':
                for i in range(0,vs,8):
                    b,w=struct.unpack_from('>II',d,ra+i)
                    if b==0: continue
                    ln=((w>>8)&0x3FFFFF)*4
                    s.funcs.append((b,ln))
        s.funcs.sort()
    def off(s,va):
        for name,sva,vs,ra,rs in s.secs:
            if sva<=va<sva+max(vs,rs): return va-sva+ra
    def u32(s,va): return struct.unpack_from('>I',s.d,s.off(va))[0]
    def func_of(s,a):
        import bisect
        i=bisect.bisect_right(s.funcs,(a,1<<40))-1
        if i>=0 and s.funcs[i][0]<=a<s.funcs[i][0]+s.funcs[i][1]: return s.funcs[i]
