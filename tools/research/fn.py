# fn.py START END : linear listing of a range, or fn.py ~ADDR : from the function start (after int3 or ret padding)
import sys,exe_read as e
b=e.b
def lin(a,z):
    while a<z:
        k=0
        for i in e.md.disasm(b[e.off(a):e.off(z)],a): print(' %x %s %s'%(i.address,i.mnemonic,i.op_str)); a=i.address+i.size; k=1
        if a<z: print(' ?? %x'%a); a+=1
def start(a):
    while not(b[e.off(a)-1]==0xcc and a%16==0): a-=1
    return a
def end(a):
    while not(b[e.off(a)]==0xcc and b[e.off(a)+1]==0xcc or a%16==0 and b[e.off(a)-1]==0xcc): a+=1
    return a
if __name__=='__main__':
    for s in sys.argv[1:]:
        if s[0]=='~': a=start(int(s[1:],16)); z=end(a+1); print('== %x..%x'%(a,z)); lin(a,min(z,a+0x900))
        else: p,q=s.split('-'); print('==',s); lin(int(p,16),int(q,16))
