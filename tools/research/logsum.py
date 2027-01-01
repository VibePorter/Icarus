# logsum.py LOG... : what a play test reached and lacked, grouped and counted, from saved console output. Lines of the same kind count together; ids become N
import re,sys,collections,known as K
KINDS=[ # the first that fits
 ('MISSING NATIVE FUNCTIONS (the script stopped there)',r'native function is not implemented|has no native function'),
 ('SCRIPTS THAT STOPPED',r'^Script [0-9a-f]+ .*, function -?\d+: '),
 ('ERRORS',r'\b(error|failed|malformed|could not|can\'t|cannot be loaded|is missing|assert|exception|AddressSanitizer|not registered)\b'),
 ('SKIPPED, NOT IMPLEMENTED',r'not implemented|^TODO|not converted|cannot be stored yet|has to wait|left out|does not say|no such'),
 ('EVENTS',r'')]
def unique(text):
    """the same text for the same kind of thing"""
    m=re.match(r'Uber object \w+: (.*)',text)
    if m: return 'Uber object: '+m[1].replace(', also in other objects','')
    m=re.match(r'Script \w+: \d+ members cannot be stored yet.*?the first is: (.*)',text)
    if m: return 'Script members stay zero: '+m[1]
    t=re.sub(r', also (in|on) (other|others)[\w ]*','',text)
    if re.match(r'Script \w+ [\w ]*, function',t): return re.sub(r'^Script \w+ ','Script ',t)
    t=re.sub(r'\b[\w\-&\\/]+\\([\w\-&]+\.\w+)',r'\1',t)
    return re.sub(r'\b(?=[0-9a-f]*\d)[0-9a-f]{3,}\b|\b\d+(\.\d+)?\b','N',t) if not re.search(r'function \d+ of|action|pointer at|cinematic|no such',t,re.I) else t
def report(path):
    b=open(path,'rb').read(); t=b.decode('utf-16' if b[:2] in(b'\xff\xfe',b'\xfe\xff') else 'utf-8','replace'); G=[collections.OrderedDict() for _ in KINDS]; n=0
    for i,l in enumerate(t.splitlines(),1):
        l=l.strip()
        if not l: continue
        n+=1; k=next(k for k,(_,p) in enumerate(KINDS) if re.search(p,l,re.I)); x=G[k].setdefault(unique(l),[0,i,collections.OrderedDict()]); x[0]+=1
        m=re.match(r'(?:Script|Uber object) (\w+)',l)
        if m: x[2][m[1]]=1
    print('%s: %d lines'%(path,n)); N={(d['type'],d['index']):d for L in K.natives().values() for d in L}
    for (title,_),g in zip(KINDS,G):
        if not g: continue
        print('\n%s: %d lines, %d kinds'%(title,sum(x[0] for x in g.values()),len(g)))
        u=[(q,x) for q,x in g.items() if q.startswith('Uber object: action ')]
        if len(u)>1: # one line for all
            for q,_ in u: del g[q]
            g['Uber object actions not implemented and skipped: '+' '.join(sorted({q.split()[3] for q,_ in u},key=lambda a:int(a,16)))]=[sum(x[0] for _,x in u),u[0][1][1],collections.OrderedDict((i,1) for _,x in u for i in x[2])]
        L=sorted(g.items(),key=lambda x:-x[1][0])
        if title=='EVENTS': # by what reports them
            c=collections.Counter()
            for q,x in L: c[q.split(':')[0]]+=x[0]
            print('   '+', '.join('%s %d'%y for y in c.most_common(25))); continue
        for q,x in L[:60]:
            ids=list(x[2]); print('%5d  %s   (line %d%s)'%(x[0],q,x[1],', in '+' '.join(ids[:6])+(' ...' if len(ids)>6 else '') if ids else ''))
            m=re.match(r'Script (\w+), function (\d+):',q); d=m and N.get((m[1],m[2]))
            if d: print('         retail %s %s, %s; %s'%(d['address'],d['signature'],d['what'] or 'meaning unknown','the first level calls it %s times'%d['level_calls']))
        if len(L)>60: print('   and %d kinds more'%(len(L)-60))
if __name__=='__main__':
    for p in sys.argv[1:]: report(p)
