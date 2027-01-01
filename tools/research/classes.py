# Classes of the exe from its RTTI: tables() -> {vtable: (class, offset in the object, [bases, itself first], [functions])}. classes.py NAME... prints them
import re,sys,functools,exe_read as e,struct
from paths import EXPORT
u=lambda a:struct.unpack_from('<I',e.b,e.off(a))[0]
def cstr(a): o=e.off(a); return e.b[o:e.b.index(b'\0',o)].decode('latin1')
def plain(s):
    m=re.match(r'\.\?A[VU]([\w@]+?)@@$',s); return '::'.join(reversed(m[1].split('@'))) if m else None
@functools.cache
def tables():
    r={}; code=set()
    rows=[l.rstrip('\n').split('\t') for l in open(EXPORT/'vtables.tsv',encoding='utf-8')]
    for w in rows:
        if len(w)<3: continue
        v=int(w[0],16)
        try:
            col=u(v-4); off,td,hier=u(col+4),u(col+12),u(col+16); raw=cstr(td+8); n=u(hier+8); arr=u(hier+12)
            if not raw.startswith('.?A') or n>60: continue
            b=[cstr(u(u(arr+4*i))+8) for i in range(n)]
        except Exception: continue
        name=plain(raw) or w[1]
        r[v]=(name,off,[plain(x) or x for x in b],[int(x,16) for x in w[2:]])
    return r
@functools.cache
def owners():
    """function -> (class, offset, slot), the class that all others with this function come from. Functions that the linker merged have none"""
    use={}
    for v,(n,off,b,f) in tables().items():
        for i,a in enumerate(f): use.setdefault(a,[]).append((n,off,i,b))
    r={}
    for a,L in use.items():
        for n,off,i,b in sorted(L,key=lambda x:(len(x[3]),x[1])):
            if all(n in x[3] and x[2]==i for x in L): r[a]=(n,off,i); break
    return r
if __name__=='__main__':
    T=tables(); O=owners(); print('vtables',len(T),'functions of one class',len(O))
    for q in sys.argv[1:]:
        for v,(n,off,b,f) in sorted(T.items()):
            if re.fullmatch(q,n): print('%x %s +%x : %s\n   '%(v,n,off,' < '.join(b[1:])),' '.join('%d:%x%s'%(i,a,'' if O.get(a,('',))[0]==n else '('+O[a][0]+')' if a in O else '(shared)') for i,a in enumerate(f)))
