# UDP proxy: client -> LISTEN -> SERVER, logs every datagram (direction, time, hex)
import socket, select, sys, time
listen=int(sys.argv[1]); server=("127.0.0.1", int(sys.argv[2])); out=open(sys.argv[3],"w")
dur=float(sys.argv[4]) if len(sys.argv)>4 else 120
s=socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", listen))
up=socket.socket(socket.AF_INET, socket.SOCK_DGRAM); up.bind(("127.0.0.1", 0))
client=None; t0=time.time()
while time.time()-t0<dur:
    r,_,_=select.select([s,up],[],[],0.5)
    for sock in r:
        try: data,addr=sock.recvfrom(65536)
        except ConnectionResetError: continue  # ICMP port unreachable after a client quits
        if sock is s:
            client=addr; up.sendto(data, server); d="C>S"
        else:
            if client: s.sendto(data, client)
            d="S>C"
        out.write("%.3f %s %d %s\n"%(time.time()-t0,d,len(data),data.hex())); out.flush()
