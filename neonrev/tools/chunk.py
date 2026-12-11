import struct,sys,os,zlib
d=open(sys.argv[1],'rb').read(); out=sys.argv[2]
n=struct.unpack_from('<I',d,0)[0]
for i in range(n):
    no,do,ps,us=struct.unpack_from('<4I',d,4+16*i)
    name=d[no:d.index(b'\0',no)].decode()
    blob=d[do:do+ps]
    kind='raw'
    if ps!=us:
        try: blob=zlib.decompress(blob); kind='zlib'
        except Exception as e: kind='?'+blob[:8].hex()
    print(f'{name:45s} {ps:8d} {us:8d} {kind} {len(blob)}')
    p=os.path.join(out,name); os.makedirs(os.path.dirname(p),exist_ok=True); open(p,'wb').write(blob)
