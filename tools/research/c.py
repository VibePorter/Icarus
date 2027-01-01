# c.py ADDR... : only the decompiled code of functions, short: names of ours and of classes put in, no declarations. See lookup.py for everything else
import re,sys,known as K
for q in sys.argv[1:]:
    a=K.owner(int(q,16)) or int(q,16); t=K.code(a) or 'not decompiled'
    t=re.sub(r'/\*.*?\*/','',t,flags=re.S); t=re.sub(r'FUN_00([0-9a-f]{6})',lambda m:(lambda n: 'FUN_'+m[1] if n.startswith('FUN_') or n=='?' else n.split('::',1)[-1]+'@'+m[1] if 0 else n+'@'+m[1])(K.name(int(m[1],16))),t)
    L=t.split('\n')[1:]; L=[re.sub(r'^( +)',lambda m:' '*(len(m[1])//2),l) for l in L if l.strip() and not re.match(r'  (undefined\d?|int|uint|char|byte|bool|float|float10|double|code|void|short|ushort|ulonglong|longlong|undefined8|size_t|HANDLE|DWORD|wchar_t) [\w\* \[\]]+;$',l)]
    print('== %x %s (%d)'%(a,K.name(a),K.functions().get(a,(0,))[0])); print('\n'.join(L))
