# Writes natives.tsv (all native functions of retail) and natnames.tsv (their names for Ghidra) into the workspace, and status/natives_todo.tsv (what the first level calls and Icarus lacks).
# The meanings in notes/natives_notes.tsv were written by hand.
# Needs natuse.pkl and natobj.pkl, from natuse.py and natobj.py.
import re,os,pickle,glob,collections
import natmap as M
from paths import REPO,WORK,NOTES,STATUS,CACHE
from natobj import depends
def ours(repo):
    """(type, index) -> (function, comment, file:line)"""
    r={}; num=re.compile(r'\s*(?:type\.)?InitFunction\((\d+), &?(.+?)\);(.*)'); ent=re.compile(r'\{"(\w+)", (\d+), (.+?)\}[,)](.*)')
    for f in glob.glob(repo+'/cdcScript/*.cpp')+glob.glob(repo+'/game/script/**/*.cpp',recursive=True)+glob.glob(repo+'/eventually_generated/game/script/**/*.cpp',recursive=True):
        names=[]; block=None; rel=os.path.relpath(f,repo).replace('\\','/')
        for n,l in enumerate(open(f,encoding='utf-8',errors='replace'),1):
            if re.match(r'\s*//',l): continue
            if m:=re.search(r'NativeScriptType\("[^"]+", "(\w+)"\)',l): names=[m[1]]
            elif 'NtSticky_ScriptType(const char' in l: names=['stickybool','stickyint','stickyfloat']
            elif m:=re.match(r'void Init(Instance|ActorPlayer|ActorNpc|Actor)Methods\(',l): names=[m[1].lower()]
            elif m:=re.match(r'const Entry (core|game)Functions\[\]',l): block=m[1]+'base'
            elif l.startswith('};'): block=None
            if m:=num.match(l):
                for t in names: r[t,int(m[1])]=(m[2],m[3].strip(' /\n'),'%s:%d'%(rel,n))
            for m in ent.finditer(l): r[m[1],int(m[2])]=(m[3],m[4].strip(' /\n'),'%s:%d'%(rel,n))
            if block:
                for m in re.finditer(r'\{(\d+), ([^{}]+)\}',l): r[block,int(m[1])]=(m[2],l.split('//')[1].strip() if '//' in l else '','%s:%d'%(rel,n))
    return r
COMMON={0x4c10e0} # counts references of a result
def body(a):
    """the function that a small wrapper calls after converting arguments, and whether it is empty"""
    L=M.listing(a,min(M.SIZE.get(a,0x80),0x80)); end=next((i for i,x in enumerate(L) if x.mnemonic=='ret' or x.mnemonic=='jmp' or x.mnemonic=='int3'),len(L)-1); L=L[:end+1]
    c=[int(x.op_str,16) for x in L if x.mnemonic in('call','jmp') and x.op_str.startswith('0x')]; c=[x for x in c if x not in COMMON]
    if L and L[0].mnemonic=='ret': return a,'empty'
    if len(c)==1 and len(L)<=24 and not any(x.mnemonic=='call' and not x.op_str.startswith('0x') for x in L):
        q=M.listing(c[0],8); return c[0],'empty' if q and q[0].mnemonic=='ret' else ''
    return a,''
def status(f): return 'skipped' if f.startswith('skipped<') else 'empty' if f=='nothing' else 'fixed answer' if f.startswith('constant<') or f=='no' else 'yes'
def level(U,O,names):
    """(type, index) -> calls, scripts; each script once"""
    C=collections.defaultdict(set)
    for r in names:
        for k,v in r['calls'].items(): C[k].update(v)
    return C
if __name__=='__main__':
    repo=str(REPO); T,bad=M.types(); assert not bad
    I=ours(repo); U=pickle.load(open(CACHE/'natuse.pkl','rb')); O=pickle.load(open(CACHE/'natobj.pkl','rb')); LV='det_sarifhq_rail_tutorial'
    here=level(U,O,[U[LV]]+[O[n] for n in depends(LV) if n in O])
    near=level(U,O,[O[n] for n in O if n.startswith('global') and 'dlc' not in n or n in('human_player','jensen_trenchcoat_notaugmented')])
    every=level(U,O,[*U.values(),*O.values()]); sig={}
    for r in [*O.values(),*U.values()]: sig.update(r['sig'])
    notes=collections.defaultdict(list)
    for l in open(WORK/'names.tsv',encoding='utf-8'):
        f=l.rstrip('\n').split('\t'); notes[int(f[0],16)].append((f[1],f[2],f[3]))
    hand={(f[0],int(f[1])):f[2] for f in (l.rstrip('\n').split('\t') for l in open(NOTES/'natives_notes.tsv',encoding='utf-8'))}
    rows=[]; users=collections.defaultdict(list); known=set()
    for v,nn in T.items():
        for pkg,name in nn:
            init=M.u(v+12); t,_=M.table(init) if init!=0x5d8a70 else ({},0)
            for i,a in sorted(t.items()):
                known.add((name,i)); real,what=body(a); o=I.get((name,i)); note=notes.get(a,[])+(notes.get(real,[]) if real!=a else [])
                st=status(o[0]) if o else 'no'; m=''
                text=' '.join(filter(None,[re.match(r'skipped<"(.*)">',o[0])[1] if o and st=='skipped' else o[0] if o else '',o[1] if o else '']))
                if (name,i) in hand: text=(text+' ' if text else '')+hand[name,i]
                sure='address read; '+('empty in retail (read)' if what else 'meaning read' if o and st!='skipped' and (note or re.search('0x[0-9A-F]{6}',o[1])) else 'meaning as in Icarus, its source is not noted there' if o and st!='skipped' else 'meaning read, in part' if (name,i) in hand else 'meaning partly known' if o or note else 'meaning unknown')
                rows.append([name,i,'%06x'%a,'%06x'%real if real!=a else '',st,sure,text,sig.get((name,i),''),len(here.get((name,i),())),len({c[0] for c in here.get((name,i),())}),len(near.get((name,i),())),len(every.get((name,i),())),M.klass(v),pkg,(o[2] if o else note[0][1] if note else '')])
                users[a].append((name,i,o[0] if o and st!='skipped' else '')); 
                if real!=a: users[real].append((name,i,o[0] if o and st!='skipped' else ''))
    direct={int(r[2],16) for r in rows}; rows.sort(key=lambda r:(r[0],r[1])); H='type index address implementation icarus sure what signature level_calls level_scripts global_calls all_calls class package source'.split()
    def write(p,R):
        with open(p,'w',encoding='utf-8',newline='\n') as f:
            for r in [H]+R: f.write('\t'.join(map(str,r)).replace('\n',' ')+'\n')
    write(WORK/'natives.tsv',rows); todo=sorted((r for r in rows if r[4]=='no' and r[8] and 'empty' not in r[5]),key=lambda r:(-r[8],-r[9],r[0],r[1])); write(STATUS/'natives_todo.tsv',todo)
    with open(WORK/'natnames.tsv','w',encoding='utf-8',newline='\n') as f:
        calls=M.callers(); wraps={int(r[2],16) for r in rows if r[3]}
        for a,L in sorted(users.items()):
            n,i,o=L[0]; o=re.sub(r'\W+','_',o).strip('_'); own=a in direct
            name='script_%s::native%02d%s'%(n,i,'_'+o if o else '') if len(L)==1 else 'script_shared::native_%06x'%a
            if a in wraps: name+='_call' # converts the arguments for the function without this ending
            if not own and (len(L)>1 or calls[a]>1): name='' # also called by others
            f.write('%06x\t%s\tnatives.tsv\t%s of scripts: %s\n'%(a,name,'native function' if own else 'called by the native function',', '.join('%s %d %s'%(x[0],x[1],sig.get(x[:2],'')) for x in L[:12])))
    c=collections.Counter(r[4] for r in rows); print('functions',len(rows),'types',len(T),dict(c),'addresses',len({r[2] for r in rows}))
    print('ours without a counterpart in retail',sorted(set(I)-known)); print('called but not registered in retail',sorted(k for k in every if k not in known)[:10])
    used=[r for r in rows if r[8]]; print('called in the level',len(used),dict(collections.Counter(r[4] for r in used)),'calls',{s:sum(r[8] for r in used if r[4]==s) for s in c},'to do',len(todo),'types not registered',len({r[0] for r in todo}-{k[0] for k in I}))
    for r in todo[:45]: print(r[8],r[9],r[0],r[1],r[2],r[7],'|',r[6])
