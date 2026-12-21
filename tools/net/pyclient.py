import os as _os
_HERE=_os.path.dirname(_os.path.abspath(__file__))
import socket, sys, time, struct
exec(open(_os.path.join(_HERE,"netbits.py")).read())
class BW:
    def __init__(s): s.b=[]
    def bit(s,v): s.b.append(1 if v else 0)
    def bits(s,v,n):
        for i in range(n): s.bit((v>>i)&1)
    def sint(s,v,mx):
        w=0;m=1
        while w+m<mx and m:
            b=(v&m)!=0; s.bit(b)
            if b: w|=m
            m<<=1
    def string(s,t):
        t=t.encode()+b"\0"; s.cidx(len(t))
        for c in t: s.bits(c,8)
    def cidx(s,v):
        s.bits((0x40 if v>=0x40 else 0)|(v&0x3f),8); v>>=6
        while v: s.bits((0x80 if v>=0x80 else 0)|(v&0x7f),8); v>>=7
    def tobytes(s):
        b=s.b+[1]
        while len(b)%8: b.append(0)
        return bytes(sum(b[i+j]<<j for j in range(8)) for i in range(0,len(b),8))
def uresp(c):
    M=0xffffffff; v=((((c<<16)^(c>>16))&M)^((c*0xED)&M)^0x93fe92ce)
    return v-(1<<32) if v&0x80000000 else v
srv=("127.0.0.1",int(sys.argv[1])); dur=float(sys.argv[2]); resp=sys.argv[3] if len(sys.argv)>3 else None
out=open(sys.argv[4] if len(sys.argv)>4 else "pyclient.log","w")
sock=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); sock.settimeout(0.05)
pid=0; seq=0; pending_acks=[]
def send(bunches):
    global pid
    w=BW(); w.sint(pid,16384)
    for a in pending_acks: w.bit(1); w.sint(a,16384)
    pending_acks.clear()
    for (ctl,op,ch,rel,sq,ty,data) in bunches:
        w.bit(0); w.bit(ctl)
        if ctl: w.bit(op); w.bit(0)
        w.bit(rel); w.sint(ch,1023)
        if rel: w.sint(sq,1024)
        if rel or op: w.sint(ty,8)
        w.sint(len(data.b),4096); w.b+=data.b
    sock.sendto(w.tobytes(),srv); pid+=1
def ctrl(*msgs, op=0):
    global seq
    seq+=1; d=BW()
    for m in msgs: d.string(m)
    send([(1,op,0,1,seq,1,d)]); out.write("SEND %s\n"%(msgs,))
ctrl("HELLO REVISION=0 MINVER=400 VER=436", op=1)
t0=time.time(); last=t0
while time.time()-t0<dur:
    try: data,_=sock.recvfrom(65536)
    except socket.timeout:
        if pending_acks or time.time()-last>0.5: send([]); last=time.time()
        continue
    r=BR(data); p=r.sint(16384); pending_acks.append(p)
    while r.left()>0:
        if r.bit(): r.sint(16384); continue
        ctl=r.bit(); op=cl=0
        if ctl: op=r.bit(); cl=r.bit()
        rel=r.bit(); ch=r.sint(1023); sq=r.sint(1024) if rel else None
        ty=r.sint(8) if (rel or op) else None
        nb=r.sint(4096); bits=[r.bit() for _ in range(nb)]
        out.write("%.3f ch%d ty%s rel%d seq%s op%d cl%d n%d %s\n"%(time.time()-t0,ch,ty,rel,sq,op,cl,nb,''.join(map(str,bits)))); out.flush()
        if ch==0:
            bl=BL(bits)
            while bl.left()>=8:
                n=bl.bits(8)
                if n&0x40: n=(n&0x3f)|(bl.bits(8)&0x7f)<<6
                if n==0 or n*8>bl.left(): break
                txt=bytes(bl.bits(8) for _ in range(n))[:-1].decode('latin1'); out.write("  CTRL %s\n"%txt[:200])
                if txt.startswith("CHALLENGE"):
                    ch_=txt.split("CHALLENGE=")[1].split()[0]
                    ctrl("NETSPEED 2600","LOGIN RESPONSE=%s URL=:7777/Index.unr?Name=Probe?Class=Botpack.TMale2?team=255?skin=SoldierSkins.blkt?Face=SoldierSkins.Othello?Checksum=NoChecksum"%(resp if resp else uresp(int(ch_))))
                if txt.startswith("WELCOME"): ctrl("JOIN")
    send([]); last=time.time()
