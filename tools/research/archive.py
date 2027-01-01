# The archives of the game: entries, sections and their pointers, scripts.
# archive.py UNIT [ID...] : lists the sections of a unit or object, or shows those with an id (hex)
import sys,struct,zlib,functools
from paths import GAME
u32=lambda b,o:struct.unpack_from('<I',b,o)[0]
def crc(s):
    h=0xffffffff
    for c in s.lower().encode():
        h^=c<<24
        for _ in range(8): h=((h<<1)^(0x04c11db7 if h>>31 else 0))&0xffffffff
    return h^0xffffffff
@functools.cache
def files():
    """-> platform, {hash: entries}, size of a part"""
    f=open(GAME+'/BIGFILE.000','rb'); chunk=u32(f.read(4),0); pre=f.read(64).split(b'\0')[0]; n=u32(f.read(4),0)
    H=struct.unpack('<%dI'%n,f.read(4*n)); E=[struct.unpack('<4I',f.read(16)) for _ in range(n)]
    D={}
    for h,x in zip(H,E): D.setdefault(h,[]).append(x)
    return pre,D,chunk
def words(p,F,o,n):
    r=[]
    for k in range(n):
        q=o+4*k
        if q in F:
            t=F[q]; r.append('&%x'%t[1] if not str(t[0]).startswith('id') else '%s:%d:%x'%t)
        elif q+4<=len(p):
            v=u32(p,q); f=struct.unpack_from('<f',p,q)[0]; r.append('%x'%v+('(%.3g)'%f if 1e-3<abs(f)<1e6 else ''))
    return ' '.join(r)
def entries(name):
    """contents of all entries with this full name, with their language masks"""
    pre,D,CH=files(); r=[]
    for x in D.get(crc(name),[]):
        pt,off=divmod(x[1]*2048,CH or 0x7ff00000)
        with open(GAME+'/BIGFILE.%03d'%pt,'rb') as f: f.seek(off); r.append((x[2],f.read(x[0])))
    return r
@functools.cache
def objects():
    """number -> name of all objects"""
    r={}
    for l in entries('pc-w\\objectlist.txt')[0][1].decode('latin1').splitlines():
        a=l.split(',')
        if len(a)>1 and a[0].strip().isdigit(): r[int(a[0])]=a[1].strip()
    return r
def units(): return [l.split('\\')[-1].lower() for l in entries('pc-w\\unitlist.txt')[0][1].decode('latin1').split('\r\n')[1:] if l]
def parse(d):
    """sections: (type, id, contents, fixups, resource type)"""
    n=u32(d,24); pos=32+20*n+u32(d,8)+u32(d,4); S=[]
    for i in range(n):
        size,ty,_,ver,at,ident,lang=struct.unpack_from('<IBBHIII',d,32+20*i); rs=at>>8
        pos=(pos+15)&~15; r=d[pos:pos+rs]; pos=(pos+rs+15)&~15; p=d[pos:pos+size]; pos+=size
        S.append((ty,ident,p,r,(at>>1)&127))
    return S
def fix(S,i):
    """offset -> (section, offset) of its pointers, or ('idN', type, id) for those into other files"""
    ty,ident,p,r,_=S[i]; F={}
    if len(r)<20: return F
    c=struct.unpack_from('<5I',r); q=20
    for k in range(5):
        for j in range(c[k]):
            lo=u32(r,q)
            if k==0: F[lo]=(i,u32(r,q+4)); q+=8
            elif k==1:
                b=lo|u32(r,q+4)<<32; F[((b>>14)&0xffffff)*4]=(b&0x3fff,b>>38); q+=8
            else: F[(lo&0x1ffffff)*4]=('id%d'%k,lo>>25,u32(p,(lo&0x1ffffff)*4)); q+=4
    return F
def unpack(name):
    pre,D,CH=files(); x=D[crc('pc-w\\'+name+'.drm')][0]; pt,off=divmod(x[1]*2048,CH or 0x7ff00000)
    f=open(GAME+'/BIGFILE.%03d'%pt,'rb'); f.seek(off); h=f.read(16); s=off
    c=u32(h,8); t=f.read(c*8); pos=16+c*8; out=[]
    for i in range(c):
        u,pk=struct.unpack_from('<II',t,i*8); pos=(pos+15)&~15; f.seek(s+pos); d=f.read(pk); pos+=pk
        o=zlib.decompress(d) if u&255==2 else d; out.append(o+b'\0'*(-len(o)%16))
    f.close(); return b''.join(out)
def load(name): return parse(unpack(name))
# Scripts
def cs(p,o):
    j=p.find(b'\0',o); return p[o:j].decode('latin1')
def scripts(S):
    r={}
    for i,x in enumerate(S):
        if x[0]!=8 or len(x[2])<0x50: continue
        r[i]=(x[2],fix(S,i))
    return r
def funcs(p,F):
    if 0x38 not in F: return
    a=F[0x38][1]; n=u32(p,a-4)&0xffffff
    if n>5000: return
    for k in range(n): yield k,a+0x1c*k
def nname(p,F): return cs(p,F[0x10][1]) if 0x10 in F else None
if __name__=='__main__':
    S=load(sys.argv[1]); want={int(x,16) for x in sys.argv[2:]}
    for i,x in enumerate(S):
        if not want: print(i,'type',x[0],'id %x'%x[1],'res',x[4],'size',len(x[2]))
        elif x[1] in want: print(i,'type',x[0],'res',x[4],'size',len(x[2]),'|',words(x[2],fix(S,i),0,min(len(x[2])//4,40)))
