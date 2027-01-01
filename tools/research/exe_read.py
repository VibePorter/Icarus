# The retail exe by address (B is its base). exe_read.py 0xADDRESS | CLASS... : disassembly, or the vtables of a class
import struct,sys,capstone
from paths import EXE
b=EXE.read_bytes(); pe=struct.unpack_from('<I',b,0x3c)[0]; n=struct.unpack_from('<H',b,pe+6)[0]; o=struct.unpack_from('<H',b,pe+20)[0]
secs=[struct.unpack_from('<4I',b,pe+24+o+i*40+8) for i in range(n)]; B=0x400000
def off(va):
    for vs,v,rs,rp in secs:
        if v<=va-B<v+rs: return va-B-v+rp
def va(f):
    for vs,v,rs,rp in secs:
        if rp<=f<rp+rs: return f-rp+v+B
def refs(x):
    p=struct.pack('<I',x); i=b.find(p); r=[]
    while i>=0: r.append(i); i=b.find(p,i+1)
    return r
def vt(name):
    f=b.find(b'.?AV'+name.encode()+b'@')
    if f<0: return []
    out=[]
    for c in refs(va(f)-8):
        col=c-12
        if struct.unpack_from('<I',b,col)[0]!=0 or va(col) is None: continue
        for r in refs(va(col)): out.append(va(r)+4)
    return out
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
def dis(a,lim=400):
    far=a;
    for i in md.disasm(b[off(a):off(a)+lim*8],a):
        print(' %x %s %s'%(i.address,i.mnemonic,i.op_str)); lim-=1
        if i.mnemonic[0]=='j' and i.op_str.startswith('0x'):
            t=int(i.op_str,16)
            if a<t<a+lim*8: far=max(far,t)
        if (i.mnemonic.startswith('ret') or i.mnemonic=='jmp') and i.address>=far or not lim: break
if __name__=='__main__':
    for name in sys.argv[1:]:
        if name.startswith('0x'): print(name); dis(int(name,16)); continue
        for v in vt(name):
            m=struct.unpack_from('<6I',b,off(v)); print('==',name,hex(v),[hex(x) for x in m])
