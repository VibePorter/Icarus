# findsec.py ID[,ID] TYPE : archive entries, also those without a known name, that contain a section with this id (hex) and type. Reads only headers
import sys,struct,zlib
from concurrent.futures import ProcessPoolExecutor
from archive import files,crc,u32,objects,units
from paths import GAME,jobs
def heads(f,s):
    f.seek(s); h=f.read(16)
    if h[:4]!=b'CDRM': return []
    c=u32(h,8); t=f.read(c*8); pos=16+c*8; o=b''; need=32
    for i in range(c):
        u,pk=struct.unpack_from('<II',t,i*8); pos=(pos+15)&~15; f.seek(s+pos); d=f.read(pk); pos+=pk
        o+=zlib.decompress(d) if u&255==2 else d; o+=b'\0'*(-len(o)%16)
        if len(o)>=32: need=32+20*u32(o,24)
        if len(o)>=need: break
    return [struct.unpack_from('<IBBHIII',o,32+20*i) for i in range(u32(o,24))] if need<=len(o) else []
def scan(a):
    part,ids,t=a; fs={}; out=[]
    for h,x,CH in part:
        pt,off=divmod(x[1]*2048,CH)
        if pt not in fs: fs[pt]=open(GAME+'/BIGFILE.%03d'%pt,'rb')
        try: S=heads(fs[pt],off)
        except Exception: continue
        for j,s in enumerate(S):
            if s[5] in ids and s[1]==t: out.append((h,hex(x[2]),j,hex(s[5]),s[0]))
    return out
if __name__=='__main__':
    ids={int(x,16) for x in sys.argv[1].split(',')}; t=int(sys.argv[2]); pre,D,CH=files()
    names={crc('pc-w\\'+n+'.drm'):n for n in {*objects().values(),*units()}}
    L=sorted([(h,x,CH or 0x7ff00000) for h,v in D.items() for x in v],key=lambda a:a[1][1]); k=len(L)//64+1
    with ProcessPoolExecutor(jobs(8)) as p:
        for r in p.map(scan,[(L[i:i+k],ids,t) for i in range(0,len(L),k)]):
            for q in r: print(names.get(q[0],hex(q[0])),*q[1:],flush=True)
