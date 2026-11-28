import struct,os,sys
d=open(sys.argv[1],'rb').read()
p=0x14
cnt=struct.unpack('>H',d[p:p+2])[0];p+=2
ents=[]
for i in range(cnt):
    size,off=struct.unpack('>II',d[p:p+8]);p+=8
    n=d[p];p+=1
    name=d[p:p+n*2].decode('utf-16be');p+=n*2
    ents.append((name,off,size))
base=p
out=sys.argv[2];os.makedirs(out,exist_ok=True)
for name,off,size in ents:
    print(f'{name:30} off={off:#x} size={size}', d[base+off:base+off+4])
    open(os.path.join(out,name.replace('/','_').replace(chr(92),'_')),'wb').write(d[base+off:base+off+size])
