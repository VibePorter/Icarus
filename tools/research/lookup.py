# lookup.py WHAT... [-c: no decompiled code] [-o: with our source]: everything known about a function of retail.
# WHAT: an address (also in the middle of a function), a name of ours or of Ghidra, a class, a native function such as "actor 117", or a text in the exe
import re,sys,classes,known as K
hx=lambda a:'%x %s'%(a,K.name(a))
def few(L,n=14): return '; '.join(L[:n])+('; and %d more'%(len(L)-n) if len(L)>n else '')
def find(q):
    """-> addresses of functions, or None after printing something else"""
    if re.fullmatch(r'(0x)?[0-9a-fA-F]{6,8}',q):
        a=int(q,16); s=K.owner(a)
        if s: return [s]
        T=classes.tables()
        if a in T: return klass(T[a][0])
        if a in K.strings(): return text([a])
        print('%x is no function, vtable or text. Library: %s'%(a,K.library(a)))
        for w in K.notes().get(a,()): print('  ',w[1],w[2])
        return None
    m=re.fullmatch(r'(\w+) (\d+)',q)
    if m:
        r=[a for a,L in K.natives().items() for d in L if d['type']==m[1] and d['index']==m[2]]
        if r: return sorted(set(r))
    if any(t[0]==q for t in classes.tables().values()): return klass(q)
    r={a for a,L in K.notes().items() for w in L if w[0] and re.search(r'(^|::)'+re.escape(q)+'$',w[0])}|{a for a,f in K.functions().items() if f[1]==q or f[1].endswith('::'+q)}
    m=re.fullmatch(r'([\w:]+)::vf(\d+)',q)
    if m: r|={a for a,o in classes.owners().items() if o[0]==m[1] and o[2]==int(m[2])}
    if r: return sorted({K.owner(a) or a for a in r})
    s=[a for a,(t,u) in K.strings().items() if q.lower() in t.lower()]
    if s: return text(s)
    c=sorted({t[0] for t in classes.tables().values() if q.lower() in t[0].lower()})
    print('classes with this in the name: '+', '.join(c) if c else 'nothing found for '+q)
def text(L):
    for a in L[:30]: print('text %x "%s" used by %s'%(a,K.strings()[a][0][:100],few([hx(x) for x in K.strings()[a][1]],6)))
def klass(n):
    for v,(c,off,b,f) in sorted(classes.tables().items()):
        if c!=n: continue
        print('class %s, vtable %x at +%x, from %s'%(c,v,off,' < '.join(b[1:]) or 'nothing'))
        for i,a in enumerate(f): print('  %2d +%02x %x %s%s'%(i,4*i,a,'' if a in classes.owners() else '(merged by the linker) ',K.name(a)))
def show(a,code,ours):
    size,_,callers=K.functions()[a]; lib=K.library(a)
    print('\n==== %x %s, %d bytes%s'%(a,K.name(a),size,', LIBRARY: '+lib if lib else ''))
    for v,(c,off,b,f) in classes.tables().items():
        if a in f and a in classes.owners() and classes.owners()[a][0]==c: print('virtual: %s slot %d (+%x), vtable %x'%(c,f.index(a),4*f.index(a),v))
    for d in K.natives().get(a,()): print('native: %s %s, %s | %s | Icarus: %s'%(d['type'],d['index'],d['signature'],d['what'] or 'meaning unknown',d['icarus']))
    callees=[]; data=[]
    for x in K.body(a):
        m=re.fullmatch(r'0x([0-9a-f]+)',x.op_str)
        if m and x.mnemonic in('call','jmp'):
            t=int(m[1],16)
            if not a<=t<a+size and t not in callees: callees.append(t)
        elif x.mnemonic in('push','mov'):
            for t in re.findall(r'\b0x([0-9a-f]{6,8})\b',x.op_str):
                t=int(t,16)
                if t in classes.tables(): data.append('vtable of '+classes.tables()[t][0])
                elif t in K.strings(): data.append('"%s"'%K.strings()[t][0][:70])
                elif t in K.functions() and t>0x401000: data.append('address of '+hx(t))
    print('callers: '+(few([hx(x) for x in callers]) or 'none direct')); print('callees: '+(few([hx(x) for x in callees],30) or 'none'))
    if data: print('uses: '+few(list(dict.fromkeys(data)),20))
    N=[(at,w) for at in range(a,a+size) for w in K.notes().get(at,())]
    for at,w in N[:20]: print('note %x %s: %s'%(at,w[1],w[2][:220]))
    if ours:
        for at,w in N:
            p,n=w[1].rsplit(':',1)
            if w[0] and p.endswith(('.cpp','.h')):
                L=(K.REPO/p).read_text(encoding='utf-8',errors='replace').splitlines(); n=int(n)-1; z=n
                while z<len(L)-1 and not(z>n and re.match(r'\s{0,1}\}|^\t\}',L[z])) and z<n+80: z+=1
                print('---- ours, %s:%d'%(p,n+1)); print('\n'.join(L[n:z+1]))
    if code: print(K.code(a) or 'not decompiled')
if __name__=='__main__':
    A=[x for x in sys.argv[1:] if x not in('-c','-o')]
    for q in A:
        r=find(q)
        for a in (r or [])[:8]: show(a,'-c' not in sys.argv and len(r)<4,'-o' in sys.argv)
        if r and len(r)>8: print('and %d more: %s'%(len(r)-8,few([hx(x) for x in r[8:]])))
