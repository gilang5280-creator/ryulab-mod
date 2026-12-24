# Generic PSIN (.zmt) -> JSON dumper: root = the struct in the block LRSC names (falls back to the last block).
import struct,sys,json
sys.path.insert(0,'/tmp/wm2/scripts')
from dec2 import Doc2
def dump(path):
    D=Doc2(path)
    d=D.d; o,n=D.secs.get(b'LRSC',(0,0))
    bi=len(D.B)-1
    if n>=0x2c:
        ref=struct.unpack_from('<I',d,o+0x18)[0]
        if 1<=ref<=len(D.B): bi=ref-1
    t,off,_=D.B[bi]
    return D.struct(t,off)
if __name__=='__main__':
    r=dump(sys.argv[1]); s=json.dumps(r)
    open(sys.argv[2],'w').write(s) if len(sys.argv)>2 else print(s[:int(sys.argv[3]) if len(sys.argv)>3 else 4000])
