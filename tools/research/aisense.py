# aisense.py OBJECT... : sight, hearing and combat data of people: the block at +6F0 of their tune data (63A480) and the combat data it points to (63A4B0)
import sys,struct
from archive import load,fix,u32
g=lambda p,o:struct.unpack_from('<f',p,o)[0]
def val(p,G,o): return G[o] if o in G else round(g(p,o),3) if 1e-3<abs(g(p,o))<1e7 else '%x'%u32(p,o)
def tune(O):
    for i,s in enumerate(O):
        p=s[2]; q=-1
        while (q:=p.find(b'\x0b\xb0',q+1))>=0:
            o=q-4
            if o>=0 and o%4==0 and u32(p,o)>>16==0x53 and len(p)>o+0x3a0: yield i,o
if __name__=='__main__':
    for n in sys.argv[1:]:
        O=load(n); ids={s[1]:i for i,s in enumerate(O) if s[0]==7}
        for i,o in tune(O):
            p=O[i][2]; G=fix(O,i); b=o+0x6f0; print('##',n,'sec',i,hex(O[i][1]),hex(o),'len',hex(len(p)))
            print('  sense',' '.join('%x:%s'%(4*z,val(p,G,b+4*z)) for z in range(40) if b+4*z+4<=len(p)))
            t=G.get(b)
            if t:
                j=ids.get(t[2]) if str(t[0]).startswith('id') else t[0]
                if j is None: print('  combat data in another file',t); continue
                q=O[j][2]; H=fix(O,j); print('  combat',t,hex(len(q)-t[1]),' '.join('%x:%s'%(4*z,val(q,H,t[1]+4*z)) for z in range(200) if t[1]+4*z+4<=len(q) and val(q,H,t[1]+4*z)!='0'))
