import os as _os
_HERE=_os.path.dirname(_os.path.abspath(__file__))
import struct, os
UT=_os.environ.get("UT_DIR", r"C:/Program Files (x86)/Steam/steamapps/common/Unreal Tournament")
def cidx(b,p):
    x=b[p]; p+=1; neg=x&0x80; v=x&0x3f
    if x&0x40:
        sh=6
        while True:
            x=b[p]; p+=1; v|=(x&0x7f)<<sh; sh+=7
            if not x&0x80: break
    return (-v if neg else v),p
class Pkg:
    def __init__(s,path):
        b=open(path,'rb').read(); s.b=b
        tag,ver,lic,flags,nc,no,ec,eo,ic,io=struct.unpack_from('<IHHIIIIIII',b,0)
        s.ver=ver; s.names=[]; p=no
        for i in range(nc):
            if ver>=64:
                l,p=cidx(b,p); s.names.append(b[p:p+l-1].decode('latin1')); p+=l
            else:
                e=b.index(b'\0',p); s.names.append(b[p:e].decode('latin1')); p=e+1
            p+=4
        s.imports=[]; p=io
        for i in range(ic):
            cp,p=cidx(b,p); cn,p=cidx(b,p); pk=struct.unpack_from('<i',b,p)[0]; p+=4; on,p=cidx(b,p)
            s.imports.append((s.names[cn],s.names[on],pk))
        s.exports=[]; p=eo
        for i in range(ec):
            cl,p=cidx(b,p); sup,p=cidx(b,p); grp=struct.unpack_from('<i',b,p)[0]; p+=4; on,p=cidx(b,p); fl=struct.unpack_from('<I',b,p)[0]; p+=4
            sz,p=cidx(b,p)
            off=0
            if sz>0: off,p=cidx(b,p)
            s.exports.append(dict(cls=cl,name=s.names[on],grp=grp,flags=fl,size=sz,off=off))
    def clsname(s,ref):
        if ref==0: return "Class"
        if ref<0: return s.imports[-ref-1][1]
        return s.exports[ref-1]['name']
def find(fname):
    for d in ("System","Maps","Textures","Sounds","Music"):
        p=os.path.join(UT,d,fname)
        if os.path.exists(p): return p
        for f in os.listdir(os.path.join(UT,d)):
            if f.lower()==fname.lower(): return os.path.join(UT,d,f)
    return None
def gens(P):
    if P.ver<68: return []
    b=P.b; p=36+16
    gc=struct.unpack_from('<i',b,p)[0]; p+=4
    return [struct.unpack_from('<ii',b,p+8*i) for i in range(gc)]
def build_map(log):
    import re
    uses=re.findall(r"CTRL USES GUID=(\S+) PKG=(\S+) FLAGS=(\d+) SIZE=(\d+) GEN=(\d+) FNAME=(\S+)",open(log).read())
    m=[]; base=0
    for g,pk,fl,sz,gen,fn in uses:
        P=Pkg(find(fn)); G=gens(P); cnt=G[int(gen)-1][0] if P.ver>=68 and len(G)>=int(gen) else len(P.exports)
        m.append((pk,P,base,cnt)); base+=cnt
    return m,base
def lookup(m,idx):
    for pk,P,base,cnt in m:
        if base<=idx<base+cnt:
            e=P.exports[idx-base]; return "%s.%s(%s)"%(pk,e['name'],P.clsname(e['cls']))
    return "?%d"%idx
