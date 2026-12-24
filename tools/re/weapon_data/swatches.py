# Decode shop_swatches.zmt (PSIN): two hash maps stored as SwissTable-like groups (16 control bytes + 16 entries).
import struct,sys,json
sys.path.insert(0,'/tmp/wm2/scripts')
from dec2 import Doc2
def groups(D,btype,esz):
    for (t,o,n) in D.B:
        if t!=btype: continue
        gs=16+16*esz
        for g in range(n//gs):
            base=o+g*gs; ctrl=D.d[base:base+16]
            for k in range(16):
                yield ctrl[k], base+16+k*esz
def main(path):
    D=Doc2(path)
    out={'items':{},'b':{}}
    ctrls=set()
    for c,o in groups(D,0x101,40):
        ctrls.add(c)
        if c&0x80: continue
        key=struct.unpack_from('<I',D.d,o)[0]
        out['items']['%08X'%key]=D.struct(0xbd8ee89e,o+8)
    for c,o in groups(D,0x103,32):
        if c&0x80: continue
        key=struct.unpack_from('<I',D.d,o)[0]
        out['b']['%08X'%key]=D.struct(0x941a04bd,o+8)
    print('ctrl bytes',sorted(ctrls)[:10],len(out['items']),len(out['b']),file=sys.stderr)
    return out
if __name__=='__main__':
    json.dump(main(sys.argv[1]),open(sys.argv[2],'w'))
