# Compares functions of Icarus with those of the retail exe on the same inputs. See ../README.md.
#   compare.py [name...] [-n cases] [--seed n] [--no-proof]
import sys,struct,random,time,subprocess,pathlib,shutil,functools,json,argparse
from concurrent.futures import ThreadPoolExecutor,ProcessPoolExecutor
import retail,functions as D
from functions import f,w
from paths import REPO,OUT as BUILDS,vcvars,jobs as most # retail.py has made the folder above known
HERE=pathlib.Path(__file__).resolve().parent; OUT=BUILDS/'compare'
@functools.cache
def env(arch):
    p=OUT/('env-%s.json'%arch)
    if not p.exists(): # takes seconds, so it is kept. Delete it after an update of Visual Studio
        r=subprocess.run('cmd /s /c ""%s" %s >nul && set"'%(vcvars(),arch),capture_output=True,text=True,errors='replace')
        if r.returncode: sys.exit('vcvarsall.bat failed: '+r.stderr)
        p.write_text(json.dumps(dict(l.split('=',1) for l in r.stdout.splitlines() if '=' in l[1:])))
    return json.loads(p.read_text())
def build(name,arch,first=None): # `first`: a folder whose files are used instead of those of the checkout
    d=OUT/name; d.mkdir(parents=True,exist_ok=True); e=env(arch); path=e.get('PATH') or e['Path']
    inc=[*([first] if first else []),REPO,REPO/'eventually_generated',REPO/'3rdParty',*(REPO/x for x in('cdcCollide','cdcAnim','cdcSound','game/AI','game/Actor','game/Weapon','game'))]
    def run(*a):
        r=subprocess.run([shutil.which(a[0],path=path),*map(str,a[1:])],env=e,cwd=d,capture_output=True,text=True,errors='replace')
        if r.returncode: raise SystemExit('The build of our side failed:\n'+'\n'.join(l for l in (r.stdout+r.stderr).splitlines() if 'error' in l)[:3000])
    with ThreadPoolExecutor(8) as p:
        list(p.map(lambda k:run('cl','/nologo','/c','/std:c++20','/O2','/EHsc','/MT','/DNOMINMAX','/DPART=%d'%k,*('/I%s'%i for i in inc),'/Fopart%d.obj'%k,HERE/'ours.cpp'),range(12)))
    run('link','/nologo','/OUT:ours.exe','/FORCE:UNRESOLVED','/INCREMENTAL:NO',*('part%d.obj'%k for k in range(12)))
    return d/'ours.exe'
class Ours:
    def __init__(s,exe): s.p=subprocess.Popen([str(exe)],stdin=subprocess.PIPE,stdout=subprocess.PIPE)
    def run(s,index,cases,n):
        if not cases: return []
        k=len(cases[0]); flat=[x for c in cases for x in c]
        s.p.stdin.write(struct.pack('<4I',index,len(cases),k,n)+struct.pack('<%dI'%len(flat),*flat)); s.p.stdin.flush()
        size=4*n*len(cases); b=s.p.stdout.read(size)
        if len(b)!=size: raise SystemExit('Our side ended with code %#x'%(s.p.wait()&0xFFFFFFFF))
        r=struct.unpack('<%dI'%(n*len(cases)),b); return [list(r[i:i+n]) for i in range(0,len(r),n)]
    def close(s): s.p.stdin.close(); s.p.wait()

class Pair: # one function, both sides
    def __init__(s,d,ours,control=0x27F): s.d,s.ours=d,ours; s.same=d.same if control&0x300 else d.same24; s.m=retail.Machine(d.runs,d.globals,d.stubs,control)
    def theirs(s,c,fill=0xCC): s.m.begin(fill); return s.d.retail(s.m,c)
    def mine(s,cases): return s.ours.run(s.d.ours,cases,len(s.d.results))
    def borderline(s,c,o): # Does retail give our result too, if the input changes in its last digits?
        r=random.Random(1); seen=[]
        for _ in range(60):
            n=[x if k!='f' or x&0x7FFFFFFF==0 or x>>23&255==255 else (x+r.randint(-3,3))&0xFFFFFFFF for x,k in zip(c,s.d.kinds)]
            try: a=s.theirs(n)
            except retail.Stop: continue
            if s.same(a,o,n): return True
            seen.append(a)
        seen=[a for a in seen if a[0]==o[0]] # or something in between?
        return len(seen)>1 and all(k!='f' or min(f(a[i]) for a in seen)-1e-5<=f(x)<=max(f(a[i]) for a in seen)+1e-5 for i,(x,k) in enumerate(zip(o,s.d.result_kinds)))
    def verdict(s,c,a,o): # '' same, None different, or why it is accepted
        if s.same(a,o,c): return ''
        why=s.d.accept(c,a,o)
        return why or ('at the limit of rounding' if s.d.borderline and s.borderline(c,o) else None)
    def differs(s,c):
        try: a=s.theirs(c)
        except retail.Stop: return False
        return s.verdict(c,a,s.mine([c])[0]) is None
    def shrink(s,c): # makes one word after the other simpler for as long as the difference stays
        simple=lambda x,k:[0,1,10,x>>1] if k=='i' else [w(v) for v in (0.,1.,-1.)]+([w(float(round(f(x),n))) for n in (0,1,2,3)] if x>>23&255!=255 and abs(f(x))<1e9 else [])
        rank=lambda x,k:(x,) if k=='i' else (0,) if x==0 else (1,) if f(x) in(1.,-1.) else (2,len('%.9g'%f(x)))
        for _ in range(6):
            before=list(c)
            for i,k in enumerate(s.d.kinds):
                if i in s.d.fixed: continue
                for x in simple(c[i],k):
                    n=c[:i]+[x]+c[i+1:]
                    if rank(x,k)<rank(c[i],k) and s.differs(n): c=n; break
            if c==before: break
        return c
    def show(s,c):
        t=lambda x,k:'%.9g'%f(x) if k=='f' else str(x if x<1<<31 else x-(1<<32)); d=s.d
        a,o=s.theirs(c),s.mine([c])[0]
        print('    smallest input found: '+', '.join('%s %s'%(l,t(x,k)) for l,x,k in zip(d.labels,c,d.kinds)))
        print('    words: '+' '.join('%x'%x for x in c))
        for n,r in(('retail',a),('ours',o)): print('    %-7s '%n+', '.join('%s %s'%(l,t(x,k)) for l,x,k in zip(d.results,r,d.result_kinds)))

def cases(d,n,seed): r=random.Random('%s %d'%(d.name,seed)); return [d.case(r) for _ in range(n)]
def compare(p,cs,title,quiet=False): # number of differences
    t=time.time(); ours=p.mine(cs); bad=[]; why={}; same=0
    for i,(c,o) in enumerate(zip(cs,ours)):
        try:
            a=p.theirs(c)
            if i<300 and p.theirs(c,0x55)!=a: raise retail.Stop('the result depends on memory that nothing has written')
        except retail.Stop as e:
            if isinstance(e,retail.Hang) and (v:=p.d.hangs(c)): why[v]=why.get(v,0)+1; continue
            print('%-48s STOPPED: %s'%(title,e)); print('    words: '+' '.join('%x'%x for x in c)); return -1
        v=p.verdict(c,a,o)
        if v is None: bad.append(c)
        elif v: why[v]=why.get(v,0)+1
        else: same+=1
    if quiet: return len(bad)
    print('%-48s %s  %d same%s%s  (%.0f s)'%(title,'DIFFERS' if bad else 'ok',same,''.join(', %d %s'%(n,x) for x,n in why.items()),', %d DIFFERENT'%len(bad) if bad else '',time.time()-t),flush=True)
    if bad: # an ordinary input says more than an extreme one
        ordinary=[c for c in bad if not any(k=='f' and x and D.special(x) for x,k in zip(c,p.d.kinds))]; print('    %d of them with ordinary inputs'%len(ordinary))
        p.show(p.shrink((ordinary or bad)[0]))
    return len(bad)
def emulator(exe): # the emulator against the real processor, with a few instructions of our own. Results go to the address in argument 3
    ours=Ours(exe); r=random.Random(5); load,end='dd4424048b4c240c','dd19c3'
    codes={'sqrt':load+'d9fa'+end,'1/x':load+'d9e8def1'+end,'x*pi':load+'d9ebdec9'+end,'x+pi':load+'d9ebdec1'+end,'to float':load+'d919c3','to int64':load+'df39c3','sqrtsd':'f20f104424048b4c240cf20f51c0f20f1101c3','cvttsd2si':'f20f2c4424048b4c240c8901c3','cvtsd2ss':'f20f5a4424048b4c240cf30f1101c3'}
    bad=0; total=0
    for control in (0x27F,0x07F,0x37F,0xE7F): # 53, 24 and 64 bits, and cutting off as casts do
        m=retail.Machine(()); m.control=control
        for k,(what,code) in enumerate(codes.items()):
            at=retail.THUNK+0x800+64*k; code=bytes.fromhex(code).ljust(64,b'\x90'); m.write(at,code); cs=[]; got=[]
            for x in [0.,-0.,1.,1e300,1e-300,float('inf'),float('nan'),.5,-2.5]+[r.choice((1,1,-1))*10**r.uniform(-12,18) for _ in range(40)]:
                d=D.words(struct.pack('<d',x)); cs.append([control,64,*D.words(code),*d]); m.begin(0); out=m.new('result',8,{0:bytes(8)})
                m.call(at,[*d,out]); got.append(D.words(m.read(out,8)))
            for c,a,b in zip(cs,got,ours.run(4,cs,2)):
                total+=1; nan=lambda z:what not in('to int64','cvttsd2si') and (struct.unpack('<d',D.raw(z))[0]!=struct.unpack('<d',D.raw(z))[0] or z[1]==0 and z[0]&0x7FFFFFFF>0x7F800000)
                if a!=b and not(nan(a) and nan(b)): bad+=1; print('    %s with control word %#x of %r: %s, the processor says %s'%(what,control,struct.unpack('<d',D.raw(c[18:]))[0],a,b)) if bad<6 else None
    ours.close(); print('%-48s %s  %d results'%('the emulator against this processor','ok' if not bad else '%d DIFFER'%bad,total),flush=True); return bad
def one(name,arch,n,seed,control):
    import io,contextlib
    d=next(x for x in D.ALL if x.name==name); text=io.StringIO(); bad=0
    with contextlib.redirect_stdout(text):
        cs=cases(d,n,seed)
        o=Ours(OUT/arch/'ours.exe')
        bad+=compare(Pair(d,o,control),cs if control==0x27F else cs[:n//4],'%s, ours %s, x87 %s bits'%(d.name.split('::')[-1],arch,{0x27F:53,0x07F:24}[control]))!=0
        o.close()
    return bad,text.getvalue()
def proof(name,n,seed): # a copy of our source with a mistake. The checkout stays as it is
    d=next(x for x in D.ALL if x.name==name); text=(REPO/d.source).read_bytes().decode('latin1'); old,new=d.breaks
    if text.count(old)!=1: return 1,'%s: the line to break is not there once: %s\n'%(name,old)
    to=OUT/('broken-%d'%d.ours); p=to/'source'/d.source; p.parent.mkdir(parents=True,exist_ok=True); p.write_bytes(text.replace(old,new).encode('latin1'))
    o=Ours(build(to.name,'x64',to/'source')); found=compare(Pair(d,o),cases(d,n//20,seed),'',True); o.close()
    return found<=0,'%-48s %s\n'%(name.split('::')[-1]+', broken on purpose','noticed, %d of %d different'%(found,n//20) if found>0 else 'NOT NOTICED')
def main():
    a=argparse.ArgumentParser(); a.add_argument('names',nargs='*'); a.add_argument('-n',type=int,default=100000); a.add_argument('--seed',type=int,default=1); a.add_argument('--no-proof',action='store_true'); a=a.parse_args()
    t=time.time(); names=[d.name for d in D.ALL if not a.names or any(x.lower() in d.name.lower() for x in a.names)]
    if not names: sys.exit('No function is called that')
    OUT.mkdir(parents=True,exist_ok=True)
    with ThreadPoolExecutor(2) as p: list(p.map(env,('x64','x86'))); list(p.map(lambda x:build(x,x),('x64','x86')))
    bad=emulator(OUT/'x86'/'ours.exe')!=0
    with ProcessPoolExecutor(most(10)) as p:
        jobs=[p.submit(one,x,arch,a.n,a.seed,control) for x in names for arch in('x64','x86') for control in (0x27F,0x07F)]+([] if a.no_proof else [p.submit(proof,x,a.n,a.seed) for x in names])
        for j in jobs: b,text=j.result(); bad+=b; print(text,end='',flush=True)
    print('%s in %.0f s'%('All the same' if not bad else 'NOT all the same',time.time()-t)); sys.exit(bool(bad))
if __name__=='__main__': main()
