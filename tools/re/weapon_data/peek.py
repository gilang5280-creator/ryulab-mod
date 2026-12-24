import sys; sys.path.insert(0,'/tmp/wm')
from lib import *
def nm(i):
    it=by_id.get(i)
    if not it: return '-'
    return f"{name(i) or '?'} [cls {it['h16']:08X} type {it['h12']:08X}]"
