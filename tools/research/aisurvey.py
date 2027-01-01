# aisurvey.py LEVEL... : people of a level: object, faction, flags, sight and weapon data, as the exe reads them (63A460 intro 0x409, 63A480 object +6F0)
import sys,collections
from archive import load,fix,u32
def people(n):
    S=load(n); ids={};
    for i,s in enumerate(S): ids.setdefault((s[0],s[1]),i); ids.setdefault(s[1],i)
    out=[]
    for i,s in enumerate(S):
        d=s[2]; F=None
        for o in range(0,len(d)-0x64,4):
            if u32(d,o)==0x409:
                F=F or fix(S,i)
                out.append((i,o,d,F))
    return S,ids,out
if __name__=='__main__':
    for n in sys.argv[1:]:
        S,ids,P=people(n); print('##',n,'records 0x409:',len(P),'sections',len(S))
        c=collections.Counter()
        for i,o,d,F in P: c[(i,tuple('%x'%u32(d,o+4*k) if o+4*k not in F else 'ptr' for k in range(1,25)))]+=1
        for (i,w),k in list(c.items())[:25]: print(k,i,' '.join(w))
