import os as _os
_HERE=_os.path.dirname(_os.path.abspath(__file__))
# yields (time, dir, ch, type, rel, open, close, bitlist) for every bunch
exec(open(_os.path.join(_HERE,"netdecode.py")).read().split("n=int(sys.argv[2])")[0].replace("import sys,re","import re"))
def bunches(path):
    for ln in open(path).read().split("\n"):
        if not ln: continue
        t,d,l,h=ln.split(); b=bytes.fromhex(h); r=BR(b); r.sint(16384)
        while r.left()>0:
            if r.bit(): r.sint(16384); continue
            ctl=r.bit(); op=cl=0
            if ctl: op=r.bit(); cl=r.bit()
            rel=r.bit(); ch=r.sint(1023); seq=r.sint(1024) if rel else None
            ty=r.sint(8) if (rel or op) else None
            nb=r.sint(4096)
            yield (float(t),d,ch,ty,rel,op,cl,seq,[r.bit() for _ in range(nb)])
import struct
class BL:
    def __init__(s,bits): s.b=bits; s.p=0
    def bit(s): v=s.b[s.p]; s.p+=1; return v
    def bits(s,n):
        v=0
        for i in range(n): v|=s.bit()<<i
        return v
    def sint(s,mx):
        v=0;m=1
        while v+m<mx and m:
            if s.bit(): v|=m
            m<<=1
        return v
    def f32(s): return struct.unpack('<f',struct.pack('<I',s.bits(32)))[0]
    def left(s): return len(s.b)-s.p
