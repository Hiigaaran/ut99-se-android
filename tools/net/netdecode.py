import sys,re
class BR:
    def __init__(s,b):
        s.b=b; last=b[-1]; hb=last.bit_length()-1
        s.n=(len(b)-1)*8+hb; s.p=0
    def bit(s):
        v=(s.b[s.p>>3]>>(s.p&7))&1; s.p+=1; return v
    def bits(s,n):
        v=0
        for i in range(n): v|=s.bit()<<i
        return v
    def sint(s,mx):
        v=0; m=1
        while v+m<mx and m:
            if s.bit(): v|=m
            m<<=1
        return v
    def left(s): return s.n-s.p
def parse(b):
    r=BR(b); out=[]; pid=r.sint(16384); out.append(f"pid={pid}")
    while r.left()>0:
        if r.bit():
            out.append(f"ACK{r.sint(16384)}"); continue
        ctl=r.bit(); op=cl=0
        if ctl: op=r.bit(); cl=r.bit()
        rel=r.bit(); ch=r.sint(1023); seq=r.sint(1024) if rel else None
        ty=r.sint(8) if (rel or op) else None
        nb=r.sint(512*8)
        if nb>r.left(): out.append(f"BAD nb={nb} left={r.left()}"); break
        st=r.p; data=bytes(r.bits(8) for _ in range(nb//8)); r.bits(nb%8)
        txt=re.findall(rb'[\x20-\x7e]{4,}',data)
        out.append(f"[ch{ch}{' T'+str(ty) if ty is not None else ''}{' R'+str(seq) if rel else ''}{' O' if op else ''}{' C' if cl else ''} {nb}b {(' '.join(x.decode() for x in txt))[:80]}]")
    return " ".join(out)
n=int(sys.argv[2]); a=int(sys.argv[3]) if len(sys.argv)>3 else 0
for ln in open(sys.argv[1]).read().split("\n")[a:a+n]:
    if not ln: continue
    t,d,l,h=ln.split(); print(t,d,l,parse(bytes.fromhex(h)))
