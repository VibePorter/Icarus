# Which native functions the scripts of a unit call, and the types of their arguments: natuse.py scans all units into cache/natuse.pkl of the workspace (once, a few minutes)
import sys,struct,pickle,collections,time
from concurrent.futures import ProcessPoolExecutor
from archive import load,fix,scripts,funcs,nname,u32,units
from paths import CACHE,jobs
BASE='void bool int float string state array dynarray map unknown native script struct structref enum ntenum'.split()
def scan(name):
    """unit -> calls {(type,index): [(script id, function, word)]}, signatures {(type,index): text}, scripts {id: native type it derives from}, missing ids"""
    try: S=load(name)
    except Exception as x: return name,None,repr(x)[:80]
    R=scripts(S); byid={S[i][1]:i for i in R}; lost=set()
    def native(i): # the closest native type of a script
        for _ in range(30):
            p,F=R[i]; n=nname(p,F)
            if n: return n
            s=F.get(0x18); 
            if not s: return None
            j=byid.get(s[2]) if str(s[0]).startswith('id') else s[0]
            if j is None: lost.add(s[2]); return None
            i=j
    def ty(p,F,o):
        b=BASE[p[o]&15]; x=F.get(o+8)
        if b in('native','script') and x:
            j=byid.get(x[2]) if str(x[0]).startswith('id') else x[0]
            n=native(j) if j in R else None; return (n or '%s %x'%(b,x[2] if len(x)>2 else 0))+('' if b=='native' else ' object')
        if b in('array','dynarray') and x and x[0] in R: return b+' of '+ty(*R[x[0]],x[1])
        return b
    P={}; sig={}
    for i,(p,F) in R.items():
        n=nname(p,F)
        if not n: continue
        for k,o in funcs(p,F):
            if not p[o+4]&1: continue
            P[i,o]=n,k
            if o not in F: continue
            j,z=F[o]; P[j,z]=n,k; q,G=R[j]; a=G.get(z+12); m=u32(q,a[1]-4)&0xffffff if a else 0
            sig[n,k]=('wait ' if q[z+5] else '')+ty(q,G,z+16)+' ('+', '.join(ty(q,G,a[1]+20*t) for t in range(m))+')'
    C=collections.defaultdict(list)
    for i,(p,F) in R.items():
        W=[(k,F[o+0x18][1]) for k,o in funcs(p,F) if o+0x18 in F]
        for k,c in W:
            for z in range(u32(p,c-4)&0xffffff):
                t=F.get(c+4*z)
                if t in P: C[P[t]].append((S[i][1],k,z))
    roots=collections.Counter() # scripts that data of the unit points to
    for i,x in enumerate(S):
        if x[0]==8: continue
        for t in scriptrefs(S,i): 
            if t in byid: roots[t]+=1
    return name,dict(calls=dict(C),sig=sig,scripts={S[i][1]:native(i) for i in R},parents={S[i][1]:(R[i][1][0x18][2] if str(R[i][1][0x18][0]).startswith('id') else S[R[i][1][0x18][0]][1]) for i in R if 0x18 in R[i][1]},roots=dict(roots),lost=lost),None
def scriptrefs(S,i):
    return [t[2] for t in fix(S,i).values() if str(t[0]).startswith('id') and t[1]==8]+[S[t[0]][1] for t in fix(S,i).values() if not str(t[0]).startswith('id') and t[0]!=i and S[t[0]][0]==8]
if __name__=='__main__':
    CACHE.mkdir(exist_ok=True); t=time.time(); out={}; bad=[]; names=sys.argv[1:] or units()
    with ProcessPoolExecutor(jobs(8)) as p:
        for n,r,e in p.map(scan,names,chunksize=2):
            if r: out[n]=r
            else: bad.append((n,e))
    if not sys.argv[1:]: pickle.dump(out,open(CACHE/'natuse.pkl','wb'))
    print('units',len(out),'not read',len(bad),bad[:3],'%.0f s'%(time.time()-t))
    for n in sys.argv[1:]:
        r=out[n]; print(n,'scripts',len(r['scripts']),'roots',len(r['roots']),'lost',r['lost'],'called natives',len(r['calls'])); print(sorted(r['sig'].items())[:6]); print(sorted(((len(v),k) for k,v in r['calls'].items()),reverse=True)[:12])
