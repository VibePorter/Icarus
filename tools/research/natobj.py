# Like natuse.py, for the objects (objectlist.txt): cache/natobj.pkl. And what the level loads besides
import natuse,pickle,struct
from concurrent.futures import ProcessPoolExecutor
from archive import objects,unpack
from paths import CACHE,jobs
def depends(name):
    d=unpack(name); h=struct.unpack_from('<8I',d); o=32+20*h[6]; return [x.decode('latin1') for x in d[o:o+h[2]].split(b'\0') if x]
if __name__=='__main__':
    out={}; bad=0; names=sorted({*objects().values()})
    with ProcessPoolExecutor(jobs(8)) as p:
        for n,r,e in p.map(natuse.scan,names,chunksize=16):
            if r: out[n]=r
            else: bad+=1
    pickle.dump(out,open(CACHE/'natobj.pkl','wb')); S={n:r for n,r in out.items() if r['scripts']}
    print('objects',len(out),'not read',bad,'with scripts',len(S)); 
    print(sorted(((len(r['scripts']),n) for n,r in S.items()),reverse=True)[:25])
    L=depends('det_sarifhq_rail_tutorial'); U=pickle.load(open(CACHE/'natuse.pkl','rb'))['det_sarifhq_rail_tutorial']
    print({n:len({*out[n]['scripts']}-{*U['scripts']}) for n in L if n in S}, [n for n in L if n not in out])
    for n in S:
        if any(w in n for w in('player','global','jensen','master','dlc')): print(n,len(S[n]['scripts']),'not in the level',len({*S[n]['scripts']}-{*U['scripts']}))
