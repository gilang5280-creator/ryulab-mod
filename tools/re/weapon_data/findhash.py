# count how many of a set of u32 hashes (LE) occur in given files
import sys,struct,json
sys.path.insert(0,'/tmp/wm2/scripts')
def load_set(kind):
    from peek import items,by_id
    if kind=='fin': return {it['id'] for it in items if it['h16']==0x2740FCEB}
    if kind=='mod': return {it['id'] for it in items if it['h16']==0xC38FD3EF}
    if kind=='wep': return {it['id'] for it in items if it['h16']==0xE68A4A98}
    if kind=='ammo': return {it['id'] for it in items if it['h16']==0xA9F2C2E1}
S=load_set(sys.argv[1])
for f in sys.argv[2:]:
    d=open(f,'rb').read()
    n=len(d)//4*4
    hits={x for x in struct.unpack('<%dI'%(n//4),d[:n])} & S
    # unaligned too
    hits2=set()
    if not hits:
        for o in range(1,4):
            m=(len(d)-o)//4*4; hits2|={x for x in struct.unpack('<%dI'%(m//4),d[o:o+m])}&S
    print(f, len(hits), len(hits2))
