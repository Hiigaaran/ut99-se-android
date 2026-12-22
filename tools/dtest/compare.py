# Compares two DTest logs (lines "DTEST case=N ...") case by case: did the shot do damage
# (projectiles) or hit the target (traces) in both engines?
# Usage: python compare.py original.txt surreal.txt
import re,sys
from collections import Counter
def load(p):
    d={}
    for l in open(p):
        m=re.match(r"DTEST case=(\d+) (.*)",l.strip())
        if m:
            v=m.group(2); v=re.sub(r" projAlive=\S+","",v); v=re.sub(r" actor=\S+","",v)
            v=v.replace("hit=True","hit=1").replace("hit=False","hit=0")
            d[int(m.group(1))]=v
    return d
pc=load(sys.argv[1]); se=load(sys.argv[2])
def key(v):
    m=re.search(r"dmg=(-?\d+)",v)
    if m: return int(m.group(1))>0
    return "hit=1" in v
diff=[c for c in sorted(pc) if key(pc[c])!=key(se.get(c,""))]
print(len(diff),"differ (damage yes/no) of",len(pc))
print(Counter(pc[c].split()[0] for c in diff))
for c in diff: print(c,"PC:",pc[c]," | SE:",se.get(c))
