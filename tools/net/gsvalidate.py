# GameSpy "validate" answer: RC4-like keyed mix of the secret, then base64 (standard alphabet)
import sys, base64
def validate(secret, key):
    s=list(range(256)); a=0
    for i in range(256):
        a=(a+s[i]+key[i%len(key)])&255; s[a],s[i]=s[i],s[a]
    a=b=0; out=[]
    for c in secret:
        a=(a+c+1)&255; x=s[a]; b=(b+x)&255; y=s[b]
        s[b]=x; s[a]=y
        out.append(c ^ s[(x+y)&255])
    return base64.b64encode(bytes(out)).decode()
if __name__=="__main__":
  ok=0; n=0
  for line in open(sys.argv[1] if len(sys.argv)>1 else "pairs.txt"):
      sec,rest=line.split(" ",1); want=rest.split("\\validate\\")[1].split("\\")[0]
      got=validate(sec.encode(), b"Z5Nfb0"); n+=1; ok+= got==want
      print(sec, want, got, got==want)
  print(ok,"/",n)
