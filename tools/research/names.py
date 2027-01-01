# What the source and docs of Icarus say about addresses of DXHRDC.exe, for Ghidra: names.py writes names.tsv into the workspace
# Lines: address, name ('' if it is only a comment), where it is from, text
import re,subprocess
from paths import REPO as repo,WORK
files=subprocess.run(['git','-C',str(repo),'ls-files','*.h','*.cpp','*.md'],capture_output=True,text=True).stdout.split('\n')
ADDR=re.compile(r'\b0x([4-9A-Fa-f][0-9A-Fa-f]{5})\b'); rows=[]
SKIP={'if','for','while','switch','return','sizeof','defined','else'}
for f in files:
    if not f or f.startswith(('3rdParty/','tests/','tools/')): continue
    klass=''
    for n,l in enumerate(open(repo/f,encoding='utf-8',errors='replace'),1):
        m=re.match(r'\s*(?:template\s*<[^>]*>\s*)?(?:class|struct)\s+(\w+)[^;]*$',l)
        if m and not l[:1].isspace(): klass=m[1]
        elif re.match(r'\};',l): klass=''
        if f.endswith('.md'): code,note='',l
        else:
            i=l.find('//');
            if i<0: continue
            code,note=l[:i],l[i:]
        found=[int(a,16) for a in ADDR.findall(note)]
        found=[a for a in found if 0x401000<=a<0x1000000]
        if not found: continue
        name=''
        # only a definition or declaration whose comment begins with one address names it
        if len(found)==1 and re.match(r'//\s*(?:retail )?0x[0-9A-Fa-f]{6}\b',note):
            m=re.match(r'\s*(?:[\w:<>,*&~ \t]+?[\s*&])?((?:\w+::)*~?\w+)\s*\([^=]*\)?[^=]*$',code)
            if m and m[1] not in SKIP and ('{' in code or ';' in code or code.rstrip().endswith((')','('))) and not re.match(r'\s*(return|if|for)\b',code):
                name=m[1]
                if klass and '::' not in name and l[:1].isspace(): name=klass+'::'+name
            m=re.match(r'(?:class|struct)\s+(\w+)',code)
            if m: name=m[1]+'::vtable_or_ctor'
        for a in found: rows.append((a,name,'%s:%d'%(f,n),' '.join(l.split())[:400]))
with open(WORK/'names.tsv','w',encoding='utf-8',newline='\n') as o:
    for r in sorted(rows): o.write('%x\t%s\t%s\t%s\n'%r)
print('lines',len(rows))
