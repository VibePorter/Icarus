# Runs single functions of the retail DXHRDC.exe in an emulator (Unicorn). Nothing of the game really runs.
# Only code that a description names is there, the rest of .text is int3. Stops with Stop, and never makes up a value, for:
# a call to anything else, unmapped memory, a global or a field of an object that the description does not give, a stack that
# is not cleaned up, x87 values left behind, and instructions that differ between processors.
import sys,struct,pathlib,bisect
import unicorn as U, unicorn.x86_const as X
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parent.parent))
import exe_read as E
from paths import EXPORT
STACK,HEAP,TEB,THUNK,IMPORT=0x10000000,0x20000000,0x30000000,0x31000000,0x40000000 # IMPORT is never mapped
SIZE=0x100000; OK=THUNK+0xF00; OK_FLOAT=THUNK+0xF80; ST0=THUNK+0xFF0; CALLS=100000
INEXACT=('rcp','rsqrt','fsin','fcos','fptan','fpatan','fyl2x','f2xm1','rdtsc','cpuid') # approximate, or up to the processor
class Stop(Exception): pass
class Hang(Stop): pass

FUNCS=sorted((int(a,16),int(s),n) for a,s,n in (l.split('\t')[:3] for l in (EXPORT/'functions.tsv').read_text('utf-8').splitlines()[1:]))
def name(a):
    i=bisect.bisect_right(FUNCS,(a,1<<30))-1
    return '%#x'%a+(' (%s%+d)'%(FUNCS[i][2],a-FUNCS[i][0]) if i>=0 and a<FUNCS[i][0]+FUNCS[i][1] else '')
def imports():
    b=E.b; d=E.off(struct.unpack_from('<I',b,E.pe+24+96+8)[0]+E.B); text=lambda a:b[E.off(a):b.index(b'\0',E.off(a))].decode()
    while True:
        names,_,_,dll,slots=struct.unpack_from('<5I',b,d); d+=20
        if not dll: return
        k=0
        while v:=struct.unpack_from('<I',b,E.off((names or slots)+E.B)+4*k)[0]:
            yield slots+E.B+4*k, text(dll+E.B)+' '+('#%d'%(v&0xFFFF) if v>>31 else text(v+E.B+2)); k+=1
IMPORTS=list(imports()); SLOTS={a for a,_ in IMPORTS}

class Stub:
    """Stands for a function. `pops` are the bytes of arguments it takes off the stack, 0 for cdecl. do(machine, args) returns
    eax, or the value of st0 if `real`."""
    def __init__(s,args,pops,do,real=False): s.args,s.pops,s.do,s.real=args,pops,do,real

class Machine:
    """runs: addresses of functions that may run, from functions.tsv. globals: address -> bytes, or None for what the file has.
    stubs: address, or part of an imported name -> Stub."""
    def __init__(s,runs,globals={},stubs={},control=0x27F):
        u=s.u=U.Uc(U.UC_ARCH_X86,U.UC_MODE_32); s.control=control; s.error=None; s.fill=0xCC; s.allowed=[]; s.objects=[]
        for at in (STACK,HEAP): u.mem_map(at,SIZE,U.UC_PROT_READ|U.UC_PROT_WRITE)
        u.mem_map(TEB,0x1000,U.UC_PROT_READ|U.UC_PROT_WRITE); u.mem_map(THUNK,0x2000)
        o=E.pe+24+E.o
        for i,(size,at,raw,pos) in enumerate(E.secs):
            code=struct.unpack_from('<I',E.b,o+i*40+36)[0]; a=E.B+at; n=max(size,raw)+0xFFF&~0xFFF
            x,w=code>>29&1,code>>31; u.mem_map(a,n,U.UC_PROT_READ|(U.UC_PROT_EXEC if x else 0)|(U.UC_PROT_WRITE if w else 0))
            if i==0: u.mem_write(a,b'\xCC'*n) # the other parts with code belong to the copy protection
            elif not x: u.mem_write(a,E.b[pos:pos+min(raw,size)])
            if i==0 or x: u.hook_add(U.UC_HOOK_MEM_READ,s.code_read,None,a,a+n-1)
            elif w: u.hook_add(U.UC_HOOK_MEM_READ|U.UC_HOOK_MEM_WRITE,s.global_used,None,a,a+n-1)
        for f in runs:
            f,size=f if isinstance(f,tuple) else (f,next((n for a,n,_ in FUNCS if a==f),None)) # or (address, size) for other code
            if not size: raise Stop('%#x is no function in functions.tsv'%f)
            body=E.b[E.off(f):E.off(f)+size]; u.mem_write(f,body)
            for i in E.md.disasm(body,f):
                if i.mnemonic.startswith(INEXACT): raise Stop('%s uses %s, which the emulator cannot do exactly'%(name(f),i.mnemonic))
        for a,size,_ in FUNCS: # jmp [import], which ends at a stub or as an unknown call
            if size==6 and E.b[E.off(a):E.off(a)+2]==b'\xFF\x25' and struct.unpack_from('<I',E.b,E.off(a)+2)[0] in SLOTS: u.mem_write(a,E.b[E.off(a):E.off(a)+6])
        for a,data in globals.items():
            if data is None: s.allowed.append((a,a+8))
            else: u.mem_write(a,data); s.allowed.append((a,a+len(data)))
        for i,(slot,_) in enumerate(IMPORTS): u.mem_write(slot,struct.pack('<I',IMPORT+16*i))
        at=THUNK; s.thunks={}
        for key,stub in stubs.items():
            code=b'\x90'+(b'\xDD\x05'+struct.pack('<I',ST0) if stub.real else b'')+b'\xC2'+struct.pack('<H',stub.pops)
            u.mem_write(at,code); s.thunks[at]=(key,stub); u.hook_add(U.UC_HOOK_CODE,s.stubbed,None,at,at)
            if isinstance(key,int): u.mem_write(key,b'\xE9'+struct.pack('<i',at-key-5)) # jmp
            else:
                hits=[a for a,n in IMPORTS if key in n]
                if len(hits)!=1: raise Stop('%d imports are named like %s'%(len(hits),key))
                u.mem_write(hits[0],struct.pack('<I',at))
            at+=32
        u.mem_write(OK_FLOAT,b'\xDB\x3D'+struct.pack('<I',ST0)+b'\xE9'+struct.pack('<i',OK-OK_FLOAT-11)) # fstp tbyte, jmp
        u.mem_write(OK,b'\xF4'); u.mem_write(TEB,struct.pack('<7I',0xFFFFFFFF,STACK+SIZE,STACK,0,0,0,TEB))
        seg=lambda base,access:struct.pack('<Q',0xFFFF|(base&0xFFFFFF)<<16|access<<40|0xF<<48|0xC<<52|base>>24<<56) # flat segments, and fs for the thread block
        u.mem_write(THUNK+0x1000,bytes(8)+seg(0,0x9B)+seg(0,0x93)+seg(TEB,0x93)); u.reg_write(X.UC_X86_REG_GDTR,(0,THUNK+0x1000,31,0)); u.reg_write(X.UC_X86_REG_CS,8)
        for r in (X.UC_X86_REG_SS,X.UC_X86_REG_DS,X.UC_X86_REG_ES): u.reg_write(r,16)
        u.reg_write(X.UC_X86_REG_FS,24)
        u.hook_add(U.UC_HOOK_INTR,s.interrupt); u.hook_add(U.UC_HOOK_MEM_INVALID,s.invalid); u.hook_add(U.UC_HOOK_INSN_INVALID,lambda u,_:s.stop('invalid instruction'))
        u.hook_add(U.UC_HOOK_MEM_READ|U.UC_HOOK_MEM_WRITE,s.object_used,None,HEAP,HEAP+SIZE-1)
    def stop(s,why,at=None):
        if not s.error: s.error='%s, at %s'%(why,name(s.u.reg_read(X.UC_X86_REG_EIP) if at is None else at))
        s.u.emu_stop(); return False
    def caller(s): return ', called from %s'%name(s.u32(s.u.reg_read(X.UC_X86_REG_ESP)))
    def interrupt(s,u,number,_):
        at=u.reg_read(X.UC_X86_REG_EIP)-(number==3); s.stop('reached code that the description does not name%s'%s.caller() if number==3 else 'exception %d'%number,at)
    def invalid(s,u,kind,a,size,value,_):
        i=(a-IMPORT)//16
        return s.stop('unknown call to %s%s'%(IMPORTS[i][1],s.caller()) if 0<=i<len(IMPORTS) else 'unmapped memory %#x'%a)
    def code_read(s,u,kind,a,size,value,_): s.stop('reads code at %#x as data'%a)
    def global_used(s,u,kind,a,size,value,_):
        if not any(x<=a and a+size<=y for x,y in s.allowed): s.stop('%s the global %#x, which the description does not give'%('writes' if kind==U.UC_MEM_WRITE else 'reads',a))
    def object_used(s,u,kind,a,size,value,_):
        for at,known,label in s.objects:
            if at<=a and a+size<=at+len(known):
                if kind==U.UC_MEM_WRITE: known[a-at:a-at+size]=b'\1'*size
                elif not all(known[a-at:a-at+size]): s.stop('reads %s+%#x, which the description does not give'%(label,a-at))
                return
        s.stop('memory outside of all objects, %#x'%a)
    def stubbed(s,u,at,size,_):
        key,stub=s.thunks[at]; sp=u.reg_read(X.UC_X86_REG_ESP)
        try: r=stub.do(s,struct.unpack('<%dI'%stub.args,u.mem_read(sp+4,4*stub.args)))
        except Stop as e: s.stop('%s: %s'%(key,e)); return
        if stub.real: u.mem_write(ST0,struct.pack('<d',r))
        else: u.reg_write(X.UC_X86_REG_EAX,r&0xFFFFFFFF)
    # Memory of a run. Parts of an object without a value are an error when they are read
    def new(s,label,size,parts={}):
        at=s.top; known=bytearray(size); s.u.mem_write(at,bytes([s.fill])*size)
        for o,data in parts.items(): s.u.mem_write(at+o,data); known[o:o+len(data)]=b'\1'*len(data)
        s.objects.append((at,known,label)); s.top=at+size+0x3F&~0xF; return at
    def u32(s,a): return struct.unpack('<I',s.u.mem_read(a,4))[0]
    def read(s,a,n): # of an object, what is known
        for at,known,label in s.objects:
            if at<=a and a+n<=at+len(known) and all(known[a-at:a-at+n]): return bytes(s.u.mem_read(a,n))
        raise Stop('the result at %#x was not written'%a)
    def write(s,a,data): s.u.mem_write(a,data)
    def begin(s,fill=0xCC): s.objects=[]; s.top=HEAP; s.error=None; s.fill=fill
    def call(s,f,args,this=None,pops=0,real=False,eax=None):
        u=s.u; sp=STACK+SIZE-0x1000; u.mem_write(sp-0x800,bytes([s.fill])*0x800)
        u.mem_write(sp,struct.pack('<%dI'%(1+len(args)),OK_FLOAT if real else OK,*args))
        junk=s.fill*0x01010101
        for r in (X.UC_X86_REG_EAX,X.UC_X86_REG_EBX,X.UC_X86_REG_EDX,X.UC_X86_REG_ESI,X.UC_X86_REG_EDI,X.UC_X86_REG_EBP): u.reg_write(r,junk)
        if eax is not None: u.reg_write(X.UC_X86_REG_EAX,eax)
        u.reg_write(X.UC_X86_REG_ECX,junk if this is None else this); u.reg_write(X.UC_X86_REG_ESP,sp); u.reg_write(X.UC_X86_REG_EFLAGS,2)
        u.reg_write(X.UC_X86_REG_FPSW,0); u.reg_write(X.UC_X86_REG_FPTAG,0xFFFF); u.reg_write(X.UC_X86_REG_FPCW,s.control); u.reg_write(X.UC_X86_REG_MXCSR,0x1F80)
        try: u.emu_start(f,OK,0,CALLS)
        except U.UcError as e: s.error=s.error or '%s, at %s'%(e,name(u.reg_read(X.UC_X86_REG_EIP)))
        if s.error: raise Stop(s.error)
        if u.reg_read(X.UC_X86_REG_EIP)!=OK: raise Hang('did not return after %d instructions'%CALLS)
        if u.reg_read(X.UC_X86_REG_ESP)!=sp+4+pops: raise Stop('took %d bytes off the stack, not %d'%(u.reg_read(X.UC_X86_REG_ESP)-sp-4,pops))
        if u.reg_read(X.UC_X86_REG_FPSW)>>11&7: raise Stop('left values on the x87 stack, or returned none')
        if u.reg_read(X.UC_X86_REG_FPCW)!=s.control: raise Stop('changed the x87 control word')
        if not real: return u.reg_read(X.UC_X86_REG_EAX)
        return extended(u.mem_read(ST0,10))
def extended(b): # 80 bits to a float of Python
    m,e=struct.unpack('<QH',b); sign=-1. if e>>15 else 1.; e&=0x7FFF
    if e==0x7FFF: return sign*float('inf') if m<<1&(1<<64)-1==0 else float('nan')
    try: return sign*__import__('math').ldexp(m,e-16383-63)
    except OverflowError: return sign*float('inf')
