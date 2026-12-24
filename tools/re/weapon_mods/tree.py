from lib import *
rows=[]
for l in open('/tmp/tree_idx.txt'):
    p=l.split()
    if len(p)>=4: rows.append((int(p[0]),int(p[1]),int(p[2],16),int(p[3],16)))
# build parent links
stack=[];par={}
for i,(idx,d,h,s) in enumerate(rows):
    while stack and rows[stack[-1]][1]>=d: stack.pop()
    par[i]=stack[-1] if stack else None
    stack.append(i)
kids=collections.defaultdict(list)
for i,p in par.items():
    if p is not None: kids[p].append(i)
def sub(i):
    out=[]
    for k in kids[i]:
        out.append(k); out+=sub(k)
    return out
