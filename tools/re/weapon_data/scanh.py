# find files containing given u32 hashes (aligned)
import sys,struct,os
H=[int(x,16) for x in sys.argv[2].split(',')]
for dp,dn,fn in os.walk(sys.argv[1]):
    for f in fn:
        p=os.path.join(dp,f); d=open(p,'rb').read(); n=len(d)//4
        if not n: continue
        u=set(struct.unpack('<%dI'%n,d[:n*4]))
        h=[('%08X'%x) for x in H if x in u]
        if h: print(p,len(d),h)
