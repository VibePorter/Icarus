# The native functions of retail: which address the type `name` registers for function `index`.
# 0x844260 creates all types, with the constructors 0x5D8A00 and 0x5D89C0 (package, name). Its InitType (slot 3) calls 0x5D8AF0(index, function) for each.
import struct,re,bisect,capstone,exe_read as e
from paths import EXPORT
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32); md.detail=False
u=lambda a:struct.unpack_from('<I',e.b,e.off(a))[0]
def cstr(a): o=e.off(a); return e.b[o:e.b.index(b'\0',o)].decode('latin1')
FUNCS=[(int(l.split('\t')[0],16),int(l.split('\t')[1])) for l in open(EXPORT/'functions.tsv',encoding='utf-8') if re.match(r'[0-9a-f]+\t\d+\t',l)]
SIZE=dict(FUNCS); STARTS=sorted(SIZE)
def listing(a,n=None): i=e.off(a); return list(md.disasm(e.b[i:i+(n or SIZE.get(a,0x200))],a))
def calls(target): # all direct calls or jumps in .text
    b=e.b; t=e.off(0x401000); z=t+next(rs for vs,v,rs,rp in e.secs if rp==t or v==0x1000); r=[]; i=t
    for m in re.finditer(rb'[\xe8\xe9]',b[t:z]):
        o=t+m.start(); x=e.va(o)
        if (x+5+struct.unpack_from('<i',b,o+1)[0])&0xffffffff==target: r.append(x)
    return r
def callers():
    """target -> number of direct calls or jumps in .text"""
    import collections; b=e.b; t=e.off(0x401000); z=t+next(rs for vs,v,rs,rp in e.secs if rp==t or v==0x1000); d=e.va(t)-t
    return collections.Counter((m.start()+t+d+5+struct.unpack_from('<i',b,t+m.start()+1)[0])&0xffffffff for m in re.finditer(rb'[\xe8\xe9](?=....)',b[t:z],re.S))
def owner(a): i=bisect.bisect_right(STARTS,a)-1; return STARTS[i]
def types():
    """vtable -> (package, name, class)"""
    r={}; bad=[]
    for c in calls(0x5d8a00)+calls(0x5d89c0): # the second is that of types with objects
        if c==0x5db01a: continue # of an empty one
        for back in (12,10,13,11,14,15,16,18):
            L=listing(c-back,64); k=next((i for i,x in enumerate(L) if x.address==c),None)
            if k and L[0].mnemonic=='push' and sum(x.mnemonic=='push' for x in L[:k])==2: break
        else: bad.append(c); continue
        p=[int(x.op_str,16) for x in L[:k] if x.mnemonic=='push' and x.op_str.startswith('0x')]
        v=next((int(m[1],16) for x in L[k+1:] if x.mnemonic=='mov' and (m:=re.match(r'dword ptr \[e\w\w\], (0x\w+)$',x.op_str))),None)
        if len(p)!=2 or v is None: bad.append(c); continue
        r.setdefault(v,[]).append((cstr(p[1]),cstr(p[0])))
    return r,bad
def klass(v): d=u(u(v-4)+12); return re.sub(r'^\.\?AV|@@$','',cstr(d+8))
def table(init):
    """index -> function, and the number of calls that were not understood"""
    r={}; miss=0; p=[]; reg={}
    for x in listing(init):
        if x.mnemonic=='push': p.append(int(x.op_str,0) if re.match(r'(0x)?[0-9a-f]+$',x.op_str) else reg.get(x.op_str))
        elif x.mnemonic=='xor' and len({*x.op_str.split(', ')})==1: reg[x.op_str.split(', ')[0]]=0
        elif x.mnemonic=='mov' and (m:=re.match(r'(e\w\w), (0x[0-9a-f]+|\d+)$',x.op_str)): reg[m[1]]=int(m[2],0)
        elif x.mnemonic=='call':
            if x.op_str=='0x5d8af0':
                if len(p)>1 and None not in p[-2:]: r[p[-1]]=p[-2]
                else: miss+=1
            p=[]
    return r,miss
if __name__=='__main__':
    T,bad=types(); print('types',len(T),'constructor calls not understood',[hex(x) for x in bad]); n=miss=0; seen=set()
    for v,names in sorted(T.items()):
        i=u(v+12); t,m=table(i) if i!=0x5d8a70 else ({},0); seen.add(i); n+=len(t); miss+=m
        if len(names)>1 or m: print(hex(v),klass(v),names,hex(i),'missed',m)
    c=calls(0x5d8af0); print('functions',n,'missed',miss,'| calls in the exe',len(c),'| of an InitType that no type has',sorted({hex(owner(x)) for x in c}-{hex(x) for x in seen}))
