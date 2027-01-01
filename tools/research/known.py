# What is known about functions of DXHRDC.exe, for lookup.py and progress.py: the files of the workspace and notes/, read once
import re,bisect,functools,collections,pathlib,exe_read as e,classes
from paths import REPO,WORK,NOTES,STATUS
def rows(f): return [l.rstrip('\n').split('\t') for l in open(f if isinstance(f,pathlib.Path) else WORK/f,encoding='utf-8') if l.strip() and l[0]!='#']
def ints(s): return [int(x,16) for x in re.findall(r'(?<![^,])[0-9a-f]+(?![^,])',s)] # long lists end with '... 61'
@functools.cache
def functions():
    r={}
    for w in rows('ghidra-export/functions.tsv')[1:]: r[int(w[0],16)]=(int(w[1]),w[2],ints(w[3]))
    return r
@functools.cache
def starts(): return sorted(functions())
def owner(a):
    """start of the function around an address, None outside of one"""
    i=bisect.bisect_right(starts(),a)-1
    if i<0: return None
    s=starts()[i]; return s if a<s+max(functions()[s][0],1) else None
@functools.cache
def notes():
    r=collections.defaultdict(list)
    for w in rows('names.tsv'): r[int(w[0],16)].append(w[1:])
    return r
@functools.cache
def natives():
    """address -> rows of natives.tsv as dicts, for the registered function and for the one behind it"""
    R=rows('natives.tsv'); h=R[0]; r=collections.defaultdict(list)
    for w in R[1:]:
        d=dict(zip(h,w+['']*len(h)))
        for a in {d['address'],d['implementation']}-{''}: r[int(a,16)].append(d)
    return r
@functools.cache
def strings():
    r=collections.defaultdict(list)
    for w in rows('ghidra-export/strings.tsv'): r[int(w[0],16)]=(w[2] if len(w)>2 else '',ints(w[1]))
    return r
@functools.cache
def libraries(): return [(int(w[0],16),int(w[1],16),w[2]) for w in rows(NOTES/'libraries.tsv')]
def library(a): return next((n for lo,hi,n in libraries() if lo<=a<hi),None)
def name(a):
    """the best name of a function"""
    n=next((w[0] for w in notes().get(a,()) if w[0]),None) or functions().get(a,(0,''))[1]
    if n.startswith('FUN_') or not n:
        o=classes.owners().get(a)
        if o: return '%s::vf%d'%(o[0],o[2])
    return n or '?'
def body(a): i=e.off(a); return list(e.md.disasm(e.b[i:i+functions()[a][0]],a))
def code(a):
    p=WORK/'ghidra-export/code'/('%02x0000.c'%(a>>16))
    if not p.exists(): return None
    t=p.read_text(encoding='utf-8',errors='replace'); m=re.search(r'^//==== 0x0*%x\b.*?(?=^//==== 0x|\Z)'%a,t,re.M|re.S); return m and m[0].rstrip()
