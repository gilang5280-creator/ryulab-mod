# dec.py (Kerosene tools/re) extended: follows ty-7 pointers (to the struct of the target block's type)
import struct,sys,json
sys.path.insert(0,'/tmp/wm2/scripts')
import dec
class Doc2(dec.Doc):
    def val(s,m,o,mems,depth):
        if m[2]==7:
            ref=struct.unpack_from('<Q',s.d,o)[0]
            p=s.at(ref)
            if p is None: return None
            bt=s.B[(ref&0xFFF)-1][0]
            if bt in s.S and depth<40: return s.struct(bt,p,depth+1)
            return ref
        return dec.Doc.val(s,m,o,mems,depth)
if __name__=='__main__':
    D=Doc2(sys.argv[1]); r=D.root(int(sys.argv[2],16)); json.dump(r,open(sys.argv[3],'w'))
