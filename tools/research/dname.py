# dname.py HASH : name of an archive entry, from words of the exe, object list and global files
import re,sys
from archive import objects,units,load
from paths import EXE
T=[]
for i in range(256):
    h=i<<24
    for _ in range(8): h=((h<<1)^(0x04c11db7 if h>>31 else 0))&0xffffffff
    T.append(h)
def fc(s,h=0xffffffff):
    for c in s: h=((h<<8)&0xffffffff)^T[(h>>24)^c]
    return h
if __name__=='__main__':
    want=int(sys.argv[1],16)^0xffffffff; W={*objects().values(),*units()}
    data=EXE.read_bytes()
    for n in ('globaldatabase','globalloading','player','tutorialsoldier_white_b','det_sarifhq_rail_tutorial'):
        for s in load(n):
            if s[0] in (7,8): data+=b'\0'+s[2]
    for m in re.finditer(rb'[A-Za-z_][\w\-]{2,40}',data): W.add(m.group().decode().lower())
    print(len(W),'words'); base=fc(b'pc-w\\')
    for w in W:
        h=fc(w.encode(),base)
        if fc(b'.drm',h)==want: print('NAME',w)
        for suf in ('_global','_data','data','s','_database','database','list'):
            if fc(suf.encode()+b'.drm',h)==want: print('NAME',w+suf)
