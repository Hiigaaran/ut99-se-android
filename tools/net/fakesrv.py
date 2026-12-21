import os as _os
_HERE=_os.path.dirname(_os.path.abspath(__file__))
# Fake UT server: answers HELLO with a chosen CHALLENGE and records the client's RESPONSE.
import socket, sys, time
exec(open(_os.path.join(_HERE,"pyclient.py")).read().split("srv=(")[0])
port=int(sys.argv[1]); chal=sys.argv[2]; dur=float(sys.argv[3])
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.bind(("127.0.0.1",port)); s.settimeout(0.2)
t0=time.time(); pid=0; sent=False
while time.time()-t0<dur:
    try: data,addr=s.recvfrom(65536)
    except (socket.timeout, ConnectionResetError): continue
    r=BR(data); p=r.sint(16384)
    txts=[]
    while r.left()>0:
        if r.bit(): r.sint(16384); continue
        ctl=r.bit(); op=cl=0
        if ctl: op=r.bit(); cl=r.bit()
        rel=r.bit(); ch=r.sint(1023); sq=r.sint(1024) if rel else None
        ty=r.sint(8) if (rel or op) else None
        nb=r.sint(4096); bits=[r.bit() for _ in range(nb)]
        if ch==0:
            bl=BL(bits)
            while bl.left()>=8:
                n=bl.bits(8)
                if n&0x40: n=(n&0x3f)|(bl.bits(8)&0x7f)<<6
                if n==0 or n*8>bl.left(): break
                txts.append(bytes(bl.bits(8) for _ in range(n))[:-1].decode('latin1'))
    w=BW(); w.sint(pid,16384); pid+=1; w.bit(1); w.sint(p,16384)
    for t in txts:
        if t.startswith("HELLO") and not sent:
            d=BW(); d.string("CHALLENGE VER=436 CHALLENGE=%s STATS=1"%chal)
            w.bit(0); w.bit(1); w.bit(0); w.bit(0); w.bit(1); w.sint(0,1023); w.sint(1,1024); w.sint(1,8); w.sint(len(d.b),4096); w.b+=d.b; sent=True
        if t.startswith("LOGIN"):
            print(chal, t.split()[1]); sys.exit(0)
    s.sendto(w.tobytes(),addr)
print(chal,"none")
