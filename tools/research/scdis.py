# scdis.py UNIT ID [FUNCTION] : the byte code of a script (id in hex), of all its functions or of one
import re,sys
from archive import load,scripts,funcs,u32
from paths import REPO
names=[n for n in re.findall(r'"([^"]+)"',(REPO/'cdcScript/ByteCodeNames.cpp').read_text('utf-8')) if '.h' not in n]
def W(q,o,c): P,G=R[q]; return [G[o+4*z] if o+4*z in G else hex(u32(P,o+4*z)) for z in range(c) if o+4*z+4<=len(P)]
def code(i,o):
    p,F=R[i]; c=F[o+0x18][1]; m=u32(p,c-4); w=W(i,c,m); print('== fn',i,hex(o),m)
    k=0
    while k<m:
        x=w[k]
        if isinstance(x,tuple): print(k,x); k+=1; continue
        v=int(x,16); op=v>>24; a=v&0xffffff
        print(k,names[op] if op<len(names) else op,hex(a) if a else '',w[k+1] if k+1<m and isinstance(w[k+1],tuple) else ''); k+=1
if __name__=='__main__':
    S=load(sys.argv[1]); R=scripts(S)
    for i in R:
        if S[i][1]!=int(sys.argv[2],16): continue
        for k,o in funcs(*R[i]):
            if o+0x18 in R[i][1] and (len(sys.argv)<4 or k==int(sys.argv[3])): print('function',k); code(i,o)
