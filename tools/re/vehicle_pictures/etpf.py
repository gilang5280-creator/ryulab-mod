import struct,mmh3,collections,sys
F=sys.argv[1]
f=open(F,'rb'); hd=f.read(0x18)
n,vlo,vhi,etpf=struct.unpack_from('<IIII',hd,4); etpf<<=8
f.seek(0x18); tbl=f.read(8*n)
ent=[struct.unpack_from('<II',tbl,8*i) for i in range(n)]
chunks=[]
for i in range(n-1):
    a,b=ent[i]; a2,b2=ent[i+1]
    off=(a&0x3FFFFFF)<<8; end=(a2&0x3FFFFFF)<<8
    v=((a>>30)|((b&0xFFFFF)<<2))<<12; v2=((a2>>30)|((b2&0xFFFFF)<<2))<<12
    chunks.append((v,v2-v,off,end-off,(a>>24)&0x3C))
f.seek(etpf); h=f.read(16); assert h[:4]==b'ETPF'; t=struct.unpack_from('<I',h,8)[0]
desc=f.read(16*t); hs=f.read(8*t)
tex={}
for i in range(t):
    d0,d1,d2,d3=struct.unpack_from('<IIII',desc,16*i); hh=struct.unpack_from('<Q',hs,8*i)[0]
    tex[hh]=dict(w=(d0&0x3FFF)+1,h=((d0>>14)&0x3FFF)+1,mips=(d0>>28)+1,dxgi=(d1&0x3FF)>>3,tile=(d1>>24)&0xF,v=(d2&0x1FFFFF)<<12)
print('chunks',n,'textures',t,'etpf at',hex(etpf))
H=lambda s: mmh3.hash64(s.lower(),signed=False)[0]
import bisect
vs=[c[0] for c in chunks]
names=[l.split()[1] for l in open('/tmp/vp/veh_map.txt')]
st=collections.Counter(); tot=0; ex=[]
for nm in names:
    x=tex[H(nm)]; i=bisect.bisect_right(vs,x['v'])-1; c=chunks[i]
    st[(x['w'],x['h'],x['mips'],x['dxgi'],x['tile'],c[4])]+=1; tot+=c[3]
    if len(ex)<4: ex.append((nm,x,hex(c[2]),c[3],c[1],hex(c[4])))
print(st); print('avg stored chunk bytes',tot//len(names))
for e in ex: print(e)
