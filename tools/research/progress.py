# progress.py : writes status/progress.tsv, every function of retail that our source or docs name, with our place and how sure it is. Numbers go to the screen.
# Levels: guess, read (in the code), compared (with retail, compare/functions.py), seen (in the running game; only what notes/seen.tsv lists: address, date, what was seen)
import re,collections,known as K
compared={int(x,16) for x in re.findall(r"name='[^']+'; address=(0x[0-9A-Fa-f]+)",(K.REPO/'tools/research/compare/functions.py').read_text(encoding='utf-8'))}
seen={int(w[0],16):w for w in K.rows(K.NOTES/'seen.tsv')} if (K.NOTES/'seen.tsv').exists() else {}
UNSURE=re.compile(r'\b(guess\w*|probably|perhaps|maybe|unsure|not confirmed|unconfirmed|seems?|presumably|unclear)\b',re.I)
by=collections.defaultdict(list)
for a,L in K.notes().items():
    o=K.owner(a)
    if o: by[o]+=[(a,*w) for w in L]
for d in {id(d):d for L in K.natives().values() for d in L}.values():
    if d['icarus'] in('yes','fixed answer','empty','skipped') and d['address']: by[int(d['address'],16)].append((int(d['address'],16),'','natives.tsv','%s %s: %s'%(d['type'],d['index'],d['icarus'])))
out=[]
for a,L in sorted(by.items()):
    src=[w for w in L if w[2].split(':')[0].endswith(('.cpp','.h'))]; own=[w for w in src if w[1]]
    what='has a counterpart' if own else 'named in our source' if src else 'native function' if any(w[2]=='natives.tsv' for w in L) else 'only in docs'
    level='seen' if a in seen else 'compared' if a in compared else 'guess' if any(UNSURE.search(w[3]) for w in L if w[2]!='natives.tsv') else 'read'
    places=list(dict.fromkeys(w[2] for w in own+src+L))
    out.append(('%x'%a,level,what,(own or L)[0][1] or K.name(a),str(K.functions()[a][0]),' '.join(places[:4]),K.library(a) or '',' '.join((own or src or L)[0][3].split())[:200]))
with open(K.STATUS/'progress.tsv','w',encoding='utf-8',newline='\n') as f:
    f.write('address\tlevel\twhat\tname\tbytes\tplaces\tlibrary\tnote\n'); [f.write('\t'.join(w)+'\n') for w in out]
c=collections.Counter((w[2],w[1]) for w in out); game=[a for a in K.functions() if not K.library(a)]
print('functions in the exe',len(K.functions()),'of the game itself, without libraries',len(game),'| in the list',len(out))
for k,n in sorted(c.items()): print('%6d  %s, %s'%(n,*k))
