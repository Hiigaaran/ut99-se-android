# Fake master server: sends chosen secrets and logs the client's answers (validate pairs)
import socket, sys, time
port=int(sys.argv[1]); secrets=sys.argv[2].split(","); out=open(sys.argv[3],"a")
s=socket.socket(); s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1); s.bind(("127.0.0.1",port)); s.listen(8); s.settimeout(1)
i=0; end=time.time()+float(sys.argv[4])
while time.time()<end:
    try: c,a=s.accept()
    except socket.timeout: continue
    sec=secrets[i%len(secrets)]; i+=1
    c.sendall(("\\basic\\\\secure\\%s"%sec).encode()); c.settimeout(3); data=b""
    try:
        while b"\\list\\" not in data and len(data)<4096:
            d=c.recv(4096)
            if not d: break
            data+=d
    except socket.timeout: pass
    out.write("%s %s\n"%(sec,data.decode('latin1'))); out.flush()
    try: c.sendall(b"\\final\\")
    except OSError: pass
    c.close()
