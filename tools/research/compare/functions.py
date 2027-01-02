# One description per function: address, arguments, memory, input ranges and allowed difference. See README.md.
# A case is a list of 32-bit words, which both sides get. `kinds` says what each is: f float, i number. Results are words too.
import math,struct
from retail import Stub,Stop,Hang,STACK
def w(f): # float -> word
    try: return struct.unpack('<I',struct.pack('<f',f))[0]
    except OverflowError: return 0x7F800000 if f>0 else 0xFF800000
def f(x): return struct.unpack('<f',struct.pack('<I',x))[0]
def words(b): return list(struct.unpack('<%dI'%(len(b)//4),b))
def raw(x): return struct.pack('<%dI'%len(x),*x)
EDGES=[w(x) for x in (0.,1.,-1.,.5,-.5,2.,1e-7,-1e-7,1e-5,1e-3,100.,1e6,1e18,-1e18,1e30,3.4028235e38,-3.4028235e38,1.17549435e-38)]+[0x80000000,1,0x7F800000,0xFF800000,0x7FC00000] # the last: -0, smallest, inf, -inf, NaN
def special(x): return x>>23&255 in(0,255) or abs(f(x))>1e15
def close(a,b,relative,absolute=0.):
    a,b=f(a),f(b)
    return a==b or a!=a and b!=b or abs(a-b)<=max(absolute,relative*max(abs(a),abs(b)))
def edges(r,case,at,share=.15): # puts edge cases into some of the words
    if r.random()<share:
        for i in r.sample(at,min(len(at),r.choice((1,1,1,2,3)))): case[i]=r.choice(EDGES)
    return case

class Function:
    @classmethod
    def same24(s,a,b,c): return s.same(a,b,c) # the same with the x87 in 24-bit mode
    globals={}; stubs={}; borderline=False; accept=staticmethod(lambda case,retail,ours:None); hangs=staticmethod(lambda case:None); fixed=() # both give a reason why something is no mistake

ROOT=(0xa34590,0xa400a8,0xa345ad,0xa40035,(0xa400be,0x37)) # sqrt of the C runtime
ROOT_GLOBALS={0x1f03abc:bytes(4)} # __fastflag, which only __set_... functions change. 0 in the file

class LineHitsTriangle(Function):
    """int __cdecl(float* fraction, Vector* normal, const Vector* from, const Vector* delta, const Vector (*triangle)[3])"""
    name='lineHitsTriangle'; address=0x48F920; ours=0; source='cdcCollide/Collide.cpp'
    runs=(0x48f920,0x472450,0x4cf140)+ROOT; globals=ROOT_GLOBALS
    kinds='f'*21; labels=['fraction']+[a+'.'+b for a in('from','delta','v0','v1','v2') for b in 'xyzw']
    results=('hit','fraction','normal.x','normal.y','normal.z','normal.w'); result_kinds='ifffff'
    allowed='normal 1e-4, fraction 1e-5 and 1e-6 |from-v0| |v1-v0| |v2-v0| / d, as the sums lose digits. A hit or none only where a change of the input in its last digits changes retail too'
    borderline=True # asks retail again with slightly different inputs before it reports a difference
    @staticmethod
    def accept(c,a,b): return 'w of the normal is NaN in retail and 0 in ours' if a[0]==b[0]==1 and f(a[5])!=f(a[5]) and LineHitsTriangle.same(a[:5],b[:5],c) else None
    breaks=('const float u = dot(ac, e), w = -dot(ab, e);','const float u = dot(ac, e), w = dot(ab, e);')
    @staticmethod
    def case(r):
        size=10**r.uniform(-1,4); at=[r.uniform(-1,1)*10**r.uniform(0,4) for _ in range(3)]
        v=[[a+r.gauss(0,size) for a in at] for _ in range(3)]
        b=[r.random() for _ in range(3)] if r.random()<.7 else [r.uniform(-.5,1) for _ in range(3)]
        if r.random()<.1: b[r.randrange(3)]=0. # on an edge
        s=sum(b) or 1.; p=[sum(b[k]*v[k][i] for k in range(3))/s for i in range(3)]
        d=[r.gauss(0,1)*size*3 for _ in range(3)]; t=r.uniform(-.2,1.2)
        start=[p[i]-d[i]*t for i in range(3)]
        out=[r.choice((1.,1.,r.random()))]
        for x in (start,d,*v): out+=x+[r.choice((0.,1.,5.))]
        return edges(r,[w(x) for x in out],range(21))
    @staticmethod
    def retail(m,c):
        vec=lambda i,n=1:{0:raw(c[i:i+4*n])}
        fraction=m.new('fraction',4,{0:raw(c[:1])}); normal=m.new('normal',16)
        hit=m.call(LineHitsTriangle.address,[fraction,normal,m.new('from',16,vec(1)),m.new('delta',16,vec(5)),m.new('triangle',48,vec(9,3))])
        return [hit]+words(m.read(fraction,4))+(words(m.read(normal,16)) if hit else [0]*4)
    @staticmethod
    def lost(c): # the part of the fraction that can be lost by rounding
        x=[f(i) for i in c]; v=lambda i,j=None:[x[i+k]-(x[j+k] if j else 0) for k in range(3)]; ap,ab,ac,d=v(1,9),v(13,9),v(17,9),v(5)
        n=[ab[1]*ac[2]-ab[2]*ac[1],ab[2]*ac[0]-ab[0]*ac[2],ab[0]*ac[1]-ab[1]*ac[0]]; d=-sum(p*q for p,q in zip(d,n)); size=1e-6*math.hypot(*ap)*math.hypot(*ab)*math.hypot(*ac)
        return size/d if d>0 and size<1e30 else 0.
    @staticmethod
    def same(a,b,c): return a[0]==b[0] and (not a[0] or (close(a[1],b[1],1e-5,1e-6) or close(a[1],b[1],0,1e-5+LineHitsTriangle.lost(c))) and all(close(x,y,0,1e-4) for x,y in zip(a[2:],b[2:])))

class Logarithm(Function):
    """Vector* __cdecl(Vector* result, const Quat* q), with q as x y z w. The caller (0x4665A0) passes the rotation with
    all signs turned around, and so does FaceActor_GetPose. That is not compared here, only a synthetic test covers it"""
    name='logarithm'; address=0x466480; ours=1; source='cdcAnim/FaceFx.cpp'
    runs=(0x466480,0x465f20,0xa34330,0xa3f890,0xa3f8ae,0xa34c10,0xa411d0,0xa411ee); globals={0x1f158e4:b'\1\0\0\0'} # acos and sin. The C runtime sets this if there is SSE2
    kinds='ffff'; labels=('x','y','z','w'); results=('x','y','z','w'); result_kinds='ffff'
    allowed='of the length of the result 1e-5, and 5e-7 / sine, which is one or two in the last digit of the angle'
    def error(m,a): # what ___libm_error_support does, apart from errno: acos keeps its result, sin of something infinite has none
        if a[3] in(0x3a,0x3f0): return 0
        if a[3]==0x3f2: m.write(a[2],struct.pack('<d',math.nan)); return 0
        raise Stop('error %#x of the C runtime'%a[3])
    def slow(m,a): # the sine of the x87, which the one with SSE2 goes to for what is no number. The emulator cannot do others exactly
        x=struct.unpack('<d',raw(a))[0]
        if x==x: raise Stop('the sine of %r with the x87'%x)
        return x
    stubs={0xa421e7:Stub(4,0,error),0xa34c5f:Stub(2,0,slow,True)}
    breaks=('const float scale = 2.f * angle / sine;','const float scale = angle / sine;')
    @staticmethod
    def case(r):
        a=r.choice((r.uniform(0,math.pi),10**r.uniform(-6,0),math.pi-10**r.uniform(-6,0),.0075+r.uniform(-1,1)*1e-3))
        n=[r.gauss(0,1) for _ in range(3)]; l=math.sqrt(sum(x*x for x in n)) or 1.
        return edges(r,[w(x/l*math.sin(a)) for x in n]+[w(math.cos(a))],range(4),.1)
    @staticmethod
    def retail(m,c):
        out=m.new('result',16)
        if m.call(Logarithm.address,[out,m.new('q',16,{0:raw(c)})])!=out: raise Stop('does not return its first argument')
        return words(m.read(out,16))
    @staticmethod
    def same(a,b,c):
        size=max([abs(f(x)) for x in a[:3] if f(x)==f(x)] or [0]); part=1e-5+5e-7/max(.0075,math.sqrt(max(0.,1-f(c[3])**2))) if abs(f(c[3]))<=1 else 1e-5; return all(close(x,y,part,0 if math.isinf(size) else part*size) for x,y in zip(a,b))

class Vary(Function):
    """float __cdecl(float value, float variation). The generator is the real one of retail, with the state of the case"""
    name='vary'; address=0x5F00E0; ours=2; source='cdcSound/SoundPlexAssignment.cpp'
    runs=(0x5f00e0,0x6010d0,0x6011e0)
    kinds='ffi'; labels=('value','variation','random number'); results=('value',); result_kinds='f';
    allowed='3e-7 of both inputs together'
    breaks=('std::max(0.f, value + spread(','std::max(0.f, value + .9f * spread(')
    random=0x20000000 # where the object is put, as it is made first
    globals={0x19f2660:struct.pack('<I',random)}
    @staticmethod
    def case(r):
        c=[w(r.choice((r.random(),r.uniform(-2,2),1.,10**r.uniform(-4,4)))),w(r.choice((0.,r.random(),r.uniform(-2,2),10**r.uniform(-4,4)))),r.choice((0,0x7FFFFFFF,r.getrandbits(31),r.getrandbits(31),r.getrandbits(31)))]
        return edges(r,c,(0,1))
    @staticmethod
    def retail(m,c):
        before=(c[2]-0x3C6EF35F)*pow(0x19660D,-1,1<<32)&0xFFFFFFFF # the state that gives this number
        generator=0x20000000+0x10+0x30+0x10
        at=m.new('random numbers',16,{12:struct.pack('<I',0)}); generator=m.new('generator 3',12,{0:struct.pack('<3I',0xaa1dd4,0,before)})
        m.write(at+12,struct.pack('<I',generator))
        if at!=Vary.random: raise Stop('the object is elsewhere')
        out=m.call(Vary.address,c[:2],real=True)
        if words(m.read(generator+4,8))!=([0,before] if f(c[1])==0 else [1,c[2]]): raise Stop('the generator did not give the number of the case')
        return [w(out)]
    @staticmethod
    def same(a,b,c): return close(a[0],b[0],0,3e-7*(abs(f(c[0]))+abs(f(c[1]))))
    @staticmethod
    def accept(c,a,b): return 'NaN in retail but not in ours, from infinite or NaN input' if f(a[0])!=f(a[0]) and any(x>>23&255==255 for x in c[:2]) else None

class FindSwitch(Function):
    """int __thiscall(float lead, float elapsed, const Point* points, unsigned count), 16 bytes of arguments. The only caller (0x7711F0)
    passes a lead of 0. this+8 is the channel, this+C the sample, whose +4 is the sound. The time is what it passes to setDelay"""
    name='SoundPlexStitching::FindSwitch'; address=0x5F8A90; ours=3; source='cdcSound/SoundPlexStitching.cpp'
    runs=(0x5f8a90,0x5ef380,0x5ef390,0xa34960); RATE=48000; AHEAD=0x40
    globals={0x1f158f0:b'\1\0\0\0',0x19e7798:struct.pack('<I',RATE),0x19e779c:struct.pack('<I',0x5E5),0x19e77c4:struct.pack('<I',AHEAD)}
    kinds='iiiiif'+'i'+'ff'*9; labels=['now high','now','start high','start','length','elapsed','points']+[a+str(i) for i in range(9) for a in('time','window')]
    results=('point','at high','at'); result_kinds='iii'; fixed=(0,2,6)
    allowed='none, or 2 ticks of 1/48000 s with the x87 in 24-bit mode. Our length is what retail computes from the samples, and ours is limited to times below an hour'
    breaks=('if (at >= now)','if (at > now + 100)')
    DSP_BUFFER,BUFFERS=1024,4; CHANNEL,SOUND=0xC4A,0x50D
    @staticmethod
    def hangs(c): return 'retail never returns, as all points have the same time' if c[6] and len({int(f(x)*48000+.5) for x in c[7:7+2*c[6]:2]})==1 else None
    def check(ok,why):
        if not ok: raise Stop('called with other arguments: '+why)
    def defaults(m,a): FindSwitch.check(a[0]==0x50D and a[2:]==(0,0,0),str(a)); m.write(a[1],struct.pack('<f',48000.)); return 0
    def length(m,a): FindSwitch.check(a[0]==0x50D and a[2]==2,str(a)); m.write(a[1],struct.pack('<I',m.case[4])); return 0
    def delay(m,a): FindSwitch.check(a[:2]==(0xC4A,1),str(a)); m.write(a[2],struct.pack('<I',m.case[2])); m.write(a[3],struct.pack('<I',m.case[3])); return 0
    def clock(m,a):
        FindSwitch.check(a[0]==0x5E5,str(a)); t=((m.case[0]<<32|m.case[1])-4*1024-0x40)&(1<<64)-1
        m.write(a[1],struct.pack('<I',t>>32)); m.write(a[2],struct.pack('<I',t&0xFFFFFFFF)); return 0
    def buffers(m,a): FindSwitch.check(a[0]==0x5E5,str(a)); m.write(a[1],struct.pack('<I',1024)); m.write(a[2],struct.pack('<I',4)); return 0
    def end(m,a): FindSwitch.check(a[:2]==(0xC4A,2),str(a)); m.ends.append([a[2],a[3]]); return 0
    stubs={'?getDefaults@Sound@':Stub(5,20,defaults),'?getLength@Sound@':Stub(3,12,length),'?getDelay@Channel@':Stub(4,16,delay),
        '?setDelay@Channel@':Stub(4,16,end),'?getDSPClock@System@':Stub(3,12,clock),'?getDSPBufferSize@System@':Stub(3,12,buffers)}
    @staticmethod
    def case(r):
        start=r.choice((0,1000,r.getrandbits(20),r.getrandbits(31),(1<<32)-r.randrange(1,200000),r.getrandbits(34)))
        length=r.choice((46080,r.randrange(2000,200000))); elapsed=r.choice((0.,r.uniform(0,2),r.uniform(0,60)))
        now=max(0,start+int(elapsed*48000)+r.choice((0,2048,r.randrange(-3000,8000),r.randrange(0,300000))))
        if r.random()<.5: s=r.choice((.035,.04,.045,.05,.055,.06)); points=[(s+2*s*i,s) for i in range(9)][:r.choice((9,9,9,r.randint(1,9)))] # as in the game
        else:
            n=r.randint(0,9); t=sorted(r.uniform(0,length/48000) for _ in range(n)); points=[(x,r.choice((0.,.06,r.uniform(0,.3)))) for x in t]
        flat=[w(x) for p in points for x in p]
        return [now>>32,now&0xFFFFFFFF,start>>32,start&0xFFFFFFFF,length,w(elapsed),len(points)]+flat+[0]*(18-len(flat))
    @staticmethod
    def retail(m,c):
        m.case,m.ends=c,[]; n=c[6]
        sample=m.new('sample',8,{4:struct.pack('<I',0x50D)})
        this=m.new('voice',16,{8:struct.pack('<2I',0xC4A,sample)})
        points=m.new('points',8*n,{0:raw(c[7:7+2*n])} if n else {})
        r=m.call(FindSwitch.address,[0,c[5],points,n],this=this,pops=16)
        if len(m.ends)!=1: raise Stop('%d calls of setDelay'%len(m.ends))
        return [r]+m.ends[0]
    @staticmethod
    def same(a,b,c): return a==b
    @staticmethod
    def same24(a,b,c): return a[0]==b[0] and abs((a[1]<<32|a[2])-(b[1]<<32|b[2]))<=2

class StepNoiseRadius(Function):
    """float __cdecl(const uint8_t* curve, int points, float x). The caller (0x781E50) gives speed / (+78) and multiplies the result
    with (+228). It returns 0 before that if the speed is not above 0. Both are done here in Python, as read in its code"""
    name='StepNoise::Radius'; address=0x461820; ours=5; source='game/AI/Awareness.cpp'
    runs=(0x461820,0xa34960); globals={0x1f158f0:b'\1\0\0\0'}
    kinds='i'*8+'fff'; labels=['curve%d'%i for i in range(0,32,4)]+['speed','full speed','radius']; results=('radius',); result_kinds='f'
    allowed='1e-5 of the radius'
    breaks=('std::min(i + 1, points - 1)','std::min(i + 2, points - 1)')
    @staticmethod
    def case(r):
        curve=bytes(r.getrandbits(8) for _ in range(32)) if r.random()<.5 else bytes(sorted(r.getrandbits(8) for _ in range(32)))
        full=r.choice((1500.,r.uniform(1,5000))); now=r.choice((full,full*r.randint(0,31)/31,r.uniform(0,1.3)*full,r.uniform(-100,100)))
        return words(curve)+edges(r,[w(now),w(full),w(r.choice((3792.,r.uniform(0,20000))))],(0,))
    @staticmethod
    def retail(m,c):
        now,full,radius=map(f,c[8:])
        if not now>0: return [0]
        x=w(now/full); return [w(f(w(m.call(0x461820,[m.new('curve',32,{0:raw(c[:8])}),32,x],real=True)))*radius)]
    @staticmethod
    def same(a,b,c): return close(a[0],b[0],0,1e-5*abs(f(c[10])))

class ReactionSeconds(Function):
    """float __stdcall(const Curve*, float squared distance), with the number of points at +10 and the points at +14. The caller (0x64B590) squares"""
    name='ReactionCurve::Seconds'; address=0x64A970; ours=6; source='game/AI/Awareness.cpp'
    runs=(0x64a970,); borderline=True
    kinds='fi'+'ff'*6; labels=['distance','points']+[a+str(i) for i in range(6) for a in('metres','seconds')]; results=('seconds',); result_kinds='f'; fixed=(1,)
    allowed='1e-4 of the longest time. More only where a change of the input in its last digits changes retail too'
    breaks=('constexpr float metre = 316.05f;','constexpr float metre = 316.4f;')
    @staticmethod
    def case(r):
        n=r.randint(0,6); at=sorted(r.choice((float(r.randint(0,60)),r.uniform(0,60))) for _ in range(n))
        if n>1 and r.random()<.2: at[1]=at[0]
        d=r.choice((r.uniform(0,70)*316.05,(r.choice(at) if at else 1.)*316.05,10**r.uniform(-3,6)))
        p=[w(v) for x in at for v in (x,r.choice((0.,r.uniform(0,5))))]
        return edges(r,[w(d),n]+p+[0]*(12-len(p)),(0,))
    @staticmethod
    def retail(m,c):
        n=c[1]; points=m.new('points',8*n,{0:raw(c[2:2+2*n])} if n else {}); curve=m.new('curve',24,{16:struct.pack('<2I',n,points)})
        d=f(c[0]); return [w(m.call(0x64a970,[curve,w(d*d)],pops=8,real=True))]
    @staticmethod
    def same(a,b,c): return close(a[0],b[0],0,1e-4*max([0]+[f(x) for x in c[3:2+2*c[1]:2]]))

class SightContains(Function):
    """Two functions: 0x648CC0 builds six planes, void __thiscall(const Matrix*), and 0x648420 tests, bool __thiscall(const Vector*).
    The caller (0x649140) halves the widths, which is done here in Python"""
    name='SightShape::Contains'; address=0x648CC0; ours=7; source='game/AI/Awareness.cpp'
    runs=(0x648cc0,0x6484a0,0x648420,0x4cf140)+ROOT; globals={**ROOT_GLOBALS,0x1c7bfc8:struct.pack('<I',1)}; borderline=True
    kinds='f'*26; labels=['range','near width','near up','near down','far width','far up','far down']+['m%d%d'%(i,j) for i in range(4) for j in range(4)]+['x','y','z']
    results=('inside',); result_kinds='i'; fixed=range(23)
    allowed='none, except where a change of the input in its last digits changes retail too'
    @staticmethod
    def accept(c,a,b): # retail makes the planes from corners with 24 bits, so a small side with a long neighbour turns a little
        x=[f(i) for i in c]; s=x[:7]; m=[x[7+4*i:11+4*i] for i in range(4)]; q=[sum(m[i][j]*(x[23+j]-m[3][j]) for j in range(3)) for i in range(3)]; t=-q[1]/s[0]; mix=lambda p,q:p+(q-p)*t
        over=max(-t*s[0],(t-1)*s[0],abs(q[0])-mix(s[1],s[4])/2,q[2]-mix(s[2],s[5]),-q[2]-mix(s[3],s[6])) # 0 on a side, in units
        long=max(s); short=min(s[0],s[1],s[4],s[2]+s[3],s[5]+s[6]); rounding=2**-23*(max(map(abs,m[3][:3]))+2*long)*(1+long/short)
        return 'nearer to a side than retail can round' if abs(over)<=rounding else None
    breaks=('along[2] >= -at(nearDown, farDown)','along[2] >= -at(nearUp, farUp)')
    @staticmethod
    def case(r):
        if r.random()<.5: s=r.choice(([6321.113,1580.278,316.056,316.056,12642.226,632.111,6321.113],[7901.391,1580.278,316.056,316.056,25284.451,50568.902,50568.902])) # as in the game
        else: s=[10**r.uniform(2.5,4.5)]; s+=[s[0]*10**r.uniform(-1.6,.9) for _ in range(6)] # the game has 0.03 to 6.4 times the range
        q=[r.gauss(0,1) for _ in range(4)] if r.random()<.8 else [0.,0.,r.gauss(0,1),r.gauss(0,1)]; l=math.sqrt(sum(x*x for x in q)) or 1.; x,y,z,o=(v/l for v in q)
        m=[[1-2*(y*y+z*z),2*(x*y+z*o),2*(x*z-y*o)],[2*(x*y-z*o),1-2*(x*x+z*z),2*(y*z+x*o)],[2*(x*z+y*o),2*(y*z-x*o),1-2*(x*x+y*y)]]; at=[r.uniform(-3e4,3e4) for _ in range(3)]
        t=r.choice((r.uniform(-.1,1.1),r.uniform(0,1),r.uniform(0,.1))); k=max(0.,t); mix=lambda a,b:a+(b-a)*k
        side=r.choice((r.uniform(-1.3,1.3),r.choice((-1,1))*r.uniform(.99,1.01)))*mix(s[1],s[4])/2; u=r.choice((r.uniform(-1.3,1.3),r.choice((-1,1))*r.uniform(.99,1.01))); up=u*(mix(s[2],s[5]) if u>0 else mix(s[3],s[6]))
        p=[at[i]+m[0][i]*side-m[1][i]*t*s[0]+m[2][i]*up for i in range(3)]
        return [w(v) for v in s+m[0]+[0.]+m[1]+[0.]+m[2]+[0.]+at+[1.]+p]
    @staticmethod
    def retail(m,c):
        half=lambda x:w(f(x)*.5)
        shape=m.new('shape',0x200,{0x1e0:raw([half(c[1]),c[2],c[3],half(c[4]),c[5],c[6],c[0],0])})
        m.call(0x648cc0,[m.new('eye',64,{0:raw(c[7:23])})],this=shape,pops=4)
        return [m.call(0x648420,[m.new('point',16,{0:raw(c[23:26]+[0])})],this=shape,pops=4)&255]
    @staticmethod
    def same(a,b,c): return a==b

class SpreadOf(Function):
    """float __cdecl(const float (*rings)[7], float spread, bool player). Ours is the offset in the picture, before retail multiplies it with
    the tangent of half the field of view and makes an angle of it. So the two functions for that are replaced. With `player` false it also
    divides by a number of the difficulty, which is 1 here. The random numbers are those of the case"""
    name='Weapon::SpreadOf'; address=0x761AA0; ours=8; source='game/Weapon/Weapon.cpp'
    runs=((0x761aa0,0x1e2),0x6010d0,0x46e4e0,0x6ba7e0,0x4ed3d0,0x46c720); borderline=True
    globals={x:bytes(4) for x in (0x19f2660,0x1c7a5d4,0x1cadf38,0x1cadf3c)}
    kinds='f'*10; labels=['ring%d'%i for i in range(7)]+['spread','random ring','random within']; results=('offset',); result_kinds='f'; fixed=(8,9)
    allowed='1e-6 of the spread. Another ring only where a change of the input in its last digits changes retail too'
    breaks=('total < pick;','total < pick * .9f;')
    def number(m,a): x=m.numbers.pop(0); return min(0x7FFFFFFF,max(0,round(f(x)*(1<<31))))
    def tangent(m,a): return 1.
    def angle(m,a): return f(a[0])
    stubs={0x6011e0:Stub(0,0,number),0x47bf30:Stub(1,0,tangent,True),0x47bf50:Stub(1,0,angle,True)}
    @staticmethod
    def case(r):
        rings=r.choice(([r.uniform(0,100) for _ in range(7)],[float(r.choice((0,0,1,5,10,50))) for _ in range(7)],[r.choice((0.,r.random())) for _ in range(7)]))
        return [w(x) for x in rings+[r.choice((0.,r.uniform(0,.2),r.uniform(0,2)))]]+[w(r.choice((0,(1<<24)-1,r.getrandbits(24),r.getrandbits(24),r.getrandbits(24)))/(1<<24)) for _ in range(2)]
    @staticmethod
    def retail(m,c):
        one=struct.pack('<f',1.); m.numbers=list(c[8:])
        level=m.new('difficulty',4,{0:struct.pack('<I',2)}); data=m.new('global data',0x45c,{0x438:one}); camera=m.new('camera',0xc94,{0xc90:one})
        generator=m.new('generator 1',4,{0:struct.pack('<I',0xaa1dd4)}); numbers=m.new('random numbers',16,{4:struct.pack('<I',generator)})
        for at,x in((0x19f2660,numbers),(0x1c7a5d4,level),(0x1cadf38,data),(0x1cadf3c,camera)): m.write(at,struct.pack('<I',x))
        out=m.call(0x761aa0,[m.new('rings',28,{0:raw(c[:7])}),c[7],0],real=True)
        if m.numbers: raise Stop('took %d random numbers'%(2-len(m.numbers)))
        return [w(out)]
    @staticmethod
    def same(a,b,c): return close(a[0],b[0],0,1e-6*abs(f(c[7])))

def route(m,matrix,mode,nodes): # a set of waypoints, nodes as parts of 0x50 bytes
    at=m.new('nodes',0x50*max(1,len(nodes)),{i*0x50+k:v for i,n in enumerate(nodes) for k,v in n.items()})
    return m.new('set',0x60,{0:raw(matrix),0x50:struct.pack('<3I',len(nodes),at,mode)})
def pose(r): # a turned and moved matrix, as words
    a=r.choice((0.,r.uniform(-math.pi,math.pi))); s,c=math.sin(a),math.cos(a)
    return [w(x) for x in (c,s,0,0,-s,c,0,0,0,0,1,0,r.uniform(-3e4,3e4),r.uniform(-3e4,3e4),r.uniform(-3e3,3e3),1)]

class PatrolNext(Function):
    """uint __thiscall(const WaypointSet*, int node, char* direction, bool* blocked). Whether a person can get to a place (0x67F240) is
    replaced. The place of each node is its number"""
    name='PATROL_Next'; address=0x78D3F0; ours=9; source='game/Actor/Patrol.cpp'
    runs=(0x78d3f0,0x714e20,0x4c7d70)
    kinds='i'*6; labels=['mode','nodes','node','direction','blocked','in reach']; results=('next','direction','blocked'); result_kinds='iii'
    allowed='none'
    breaks=('next = next < 0 ? 1 : count - 2;','next = next < 0 ? 1 : count - 1;')
    def reach(m,a): return m.reach>>round(f(m.u32(a[0])))&1
    stubs={0x67f240:Stub(1,4,reach)}
    @staticmethod
    def case(r):
        n=r.choice((0,1,2,2,3,r.randint(2,12))); return [r.randint(0,2),n,r.choice((0xFFFFFFFF,0,r.randint(0,max(0,n-1)),r.randint(0,max(0,n-1)))),r.choice((1,255)),r.choice((0,0,1)),r.choice((0,0xFFF,0xFFF,r.getrandbits(12),r.getrandbits(12)&r.getrandbits(12)))]
    @staticmethod
    def retail(m,c):
        m.reach=c[5]; one=w(1.); unit=[one,0,0,0,0,one,0,0,0,0,one,0,0,0,0,one]
        places=route(m,unit,c[0],[{0x30:struct.pack('<4f',i,0,0,1)} for i in range(c[1])])
        mesh=m.new('mesh',0x54,{0x50:struct.pack('<I',1)}); person=m.new('person',0x8c,{0x88:struct.pack('<I',mesh)})
        way=m.new('direction',1,{0:bytes([c[3]])}); blocked=m.new('blocked',1,{0:bytes([c[4]])})
        out=m.call(0x78d3f0,[places,c[2],way,blocked],this=person,pops=16)
        return [out,m.read(way,1)[0],m.read(blocked,1)[0]]
    @staticmethod
    def same(a,b,c): return a==b

class PatrolNearest(Function):
    """int __cdecl(const Vector* from, const WaypointSet*, float* squared distance, const int* kind to leave out). The caller (0x792240) gives 8"""
    name='PATROL_Nearest'; address=0x714F60; ours=10; source='game/Actor/Patrol.cpp'
    runs=(0x714f60,0x4c7d70); borderline=True
    kinds='f'*19+'i'+'ifff'*6; labels=['m%d%d'%(i,j) for i in range(4) for j in range(4)]+['x','y','z','nodes']+[a+str(i) for i in range(6) for a in('kind','x','y','z')]
    results=('node',); result_kinds='i'; fixed=(19,20,24,28,32,36,40)
    allowed='none, except where a change of the input in its last digits changes retail too'
    breaks=('kind == WaypointNode::Unknown8','kind == WaypointNode::Here')
    @staticmethod
    def case(r):
        m=pose(r); n=r.randint(0,6); p=[[r.choice((0,1,2,3,4,5,6,7,8,8)),*(w(r.uniform(-5e3,5e3)) for _ in range(3))] for _ in range(6)]
        return m+[w(f(m[12+i])+r.uniform(-5e3,5e3)) for i in range(3)]+[n]+sum(p,[])
    @staticmethod
    def retail(m,c):
        nodes=[{0x30:raw(c[21+4*i:24+4*i]+[w(1.)]),0x41:bytes([c[20+4*i]])} for i in range(c[19])]
        return [m.call(0x714f60,[m.new('from',16,{0:raw(c[16:19]+[0])}),route(m,c[:16],0,nodes),m.new('distance',4),m.new('kind',4,{0:struct.pack('<I',8)})])]
    @staticmethod
    def same(a,b,c): return a==b

class PatrolFacing(Function):
    """Vector* __cdecl(Vector* out, const WaypointSet*, int node)"""
    name='PATROL_Facing'; address=0x714E70; ours=11; source='game/Actor/Patrol.cpp'
    runs=(0x714e70,0x4c7d70)
    kinds='f'*19; labels=['m%d%d'%(i,j) for i in range(4) for j in range(4)]+['x','y','z']; results=('x','y','z'); result_kinds='fff'
    allowed='1e-6 of the axis'
    breaks=('set.nodes[node].axes[1], 0.f','set.nodes[node].axes[1], 1.f')
    @staticmethod
    def case(r): return pose(r)+[w(r.gauss(0,1)) for _ in range(3)]
    @staticmethod
    def retail(m,c):
        out=m.new('out',16); m.call(0x714e70,[out,route(m,c[:16],0,[{},{0x10:raw(c[16:19]+[0])}]),1]); return words(m.read(out,12))
    @staticmethod
    def same(a,b,c): return all(close(x,y,0,1e-6*sum(abs(f(v)) for v in c[16:19])) for x,y in zip(a,b))

class EnergyUpdate(Function):
    """void __thiscall(float seconds). The values of the augmentations and the record of the difficulty are replaced. Also runs 0x65EAF0, 0x65EBB0 and 0x65E9B0"""
    name='EnergySystem::Update'; address=0x65EC50; ours=12; source='game/Actor/EnergySystem.cpp'
    runs=(0x65ec50,0x65ebb0,0x65eaf0,0x65e9b0,0x787680); globals={0xa8aed8:None,0xa89688:None,0x1c7a5d4:bytes(4)}; borderline=True
    kinds='fffffifi'; labels=['energy','since use','seconds','delay','points per cell','cells','rate','hardest']; results=('energy','since use'); result_kinds='ff'; fixed=(7,)
    allowed='1e-5 of the energy, and 1e-6 of the time. Otherwise only where a change of the input in its last digits changes retail too'
    breaks=('values.hardest ? 0.f : 1.f','values.hardest ? 1.f : 0.f')
    def value(m,a): return f(m.case[{0:3,1:4,3:6}[a[0]]])
    stubs={0x65c300:Stub(1,4,value,True),0x65c2c0:Stub(1,4,lambda m,a:m.case[5]),0x6ba7e0:Stub(0,0,lambda m,a:m.record)}
    @staticmethod
    def case(r):
        points=r.choice((50.,50.,r.uniform(1,200))); cells=r.randint(1,6); delay=r.choice((5.,0.,r.uniform(0,20)))
        energy=r.choice((r.uniform(0,points*cells),points*r.randint(0,cells),points*r.randint(0,cells)+r.choice((-1,1))*10**r.uniform(-5,0)))
        return [w(max(0.,energy)),w(r.choice((0.,delay,r.uniform(0,2*delay+1)))),w(r.choice((1/30,1/60,r.uniform(1e-4,30)))),w(delay),w(points),cells,w(r.choice((0.,3.,r.uniform(0,50)))),r.randint(0,1)]
    @staticmethod
    def retail(m,c):
        m.case=c; m.record=m.new('difficulty',0x20,{0x14:raw([w(1.),w(1.)])})
        m.write(0x1c7a5d4,struct.pack('<I',m.new('settings',4,{0:struct.pack('<I',3 if c[7] else 1)})))
        it=m.new('energy',0xc,{0:struct.pack('<I',m.new('player',4)),4:raw(c[:2])})
        m.call(0x65ec50,[c[2]],this=it,pops=4); return words(m.read(it+4,8))
    @staticmethod
    def same(a,b,c): return close(a[0],b[0],1e-5,1e-5) and close(a[1],b[1],1e-6)

def light_case(r,key): # time, loops, blend, speed, seconds and up to 6 keys in the order of their times
    n=r.randint(1,6); seconds=r.choice((1.,2.,5.,r.uniform(.05,20))); speed=r.choice((1.,1.,2.,r.uniform(.1,4)))
    at=sorted(r.choice((r.random(),r.randint(0,4)/4)) for _ in range(n)); at[0]=r.choice((0.,0.,at[0]))
    time=r.choice((r.uniform(0,1.2),r.uniform(0,30),r.choice(at)))*seconds/speed*1000
    keys=[x for t in at for x in [w(t)]+key(r)]
    return [w(time),r.randint(0,1),r.choice((0,0,1,2,3)),w(speed),w(seconds),n]+keys+[0]*(6*(1+len(key(r)))-len(keys))
def light_run(m,c,address,words_of_key,animation,playback,size): # the object holds the results, then the animation and the playback
    n=c[5]; keys=m.new('keys',4*words_of_key*n,{0:raw(c[6:6+words_of_key*n])})
    data=m.new('animation',12,{0:raw([c[4],n,keys])}); how=m.new('playback',0x14,{8:raw([c[3]])})
    out=m.new('values',0x20,{animation:raw([data,how])}); m.call(address,[c[0],out,c[2],c[1]],this=m.new('cursor',8,{0:bytes(8)}),pops=16)
    return words(m.read(out,size))
FMOD=((0xa39370,0x33),); FMOD_GLOBALS={0xa3937a:b'\xEB\x08',0x1f03ac0:bytes(4)} # straight to fprem, past what looks for numbers that are none

class LightColor(Function):
    """void __thiscall(float time, Values*, int blend, bool loops), with the cursor as this. Values has the color, the size at +10, the animation at +14 and the playback at +18"""
    name='LIGHT_Color'; address=0x6ECDD0; ours=13; source='game/LightAnimation.cpp'
    runs=(0x6ecdd0,0x718210,0x71fa10,0x6eb980,0x9a2b10)+FMOD; globals=FMOD_GLOBALS; borderline=True
    kinds='fiiffi'+'ffif'*6; labels=['time','loops','blend','speed','seconds','keys']+[a+str(i) for i in range(6) for a in('at','scale','color','brightness')]
    results=('r','g','b','a','scale'); result_kinds='fffff'; fixed=(5,)
    allowed='1e-5 of the largest value. Otherwise only where a change of the input in its last digits changes retail too'
    breaks=('return one(key - 1);','return one(key);')
    @staticmethod
    def case(r): return light_case(r,lambda r:[w(r.choice((1.,1.,0.,r.uniform(0,3)))),r.getrandbits(32),w(r.choice((1.,r.uniform(0,4))))])
    @staticmethod
    def retail(m,c): return light_run(m,c,0x6ecdd0,4,0x14,0x18,20)
    @staticmethod
    def same(a,b,c): return all(close(x,y,1e-5,1e-5*max(f(c[i]) for k in range(c[5]) for i in(7+4*k,9+4*k))) for x,y in zip(a,b))

class LightRotation(Function):
    """void __thiscall(float time, Values*, int blend, bool loops), like the one for colors. Values has the quaternion, the animation at +10 and the playback at +14"""
    name='LIGHT_Rotation'; address=0x6ED7B0; ours=14; source='game/LightAnimation.cpp'
    runs=(0x6ed7b0,(0x71d660,0x129),0x479240,(0xa3836c,0x50),0x4cf1b0,(0x4cfe20,0x81),0x4ce860,0x6ecfd0,0x4cf750,0x4cf000,0x4cf140,0xa344a0,0xa404e0,0xa404fe,0x9a2b10)+FMOD+ROOT+Logarithm.runs[1:]; globals={**FMOD_GLOBALS,**ROOT_GLOBALS,**Logarithm.globals}; stubs=Logarithm.stubs; borderline=True
    kinds='fiiffi'+'fffff'*6; labels=['time','loops','blend','speed','seconds','keys']+[a+str(i) for i in range(6) for a in('at','degrees','x','y','z')]
    results=('x','y','z','w'); result_kinds='ffff'; fixed=(5,)
    allowed='1e-5, and all four signs turned around, which is the same rotation. Otherwise only where a change of the input in its last digits changes retail too'
    breaks=('* 3.14f)','* 3.1416f)')
    @staticmethod
    def case(r): return light_case(r,lambda r:[w(r.choice((0.,90.,180.,r.uniform(-360,360)))),*map(w,r.choice(((1.,0.,0.),(0.,0.,1.),(0.,0.,0.),*[tuple(r.gauss(0,1) for _ in range(3))]*3)))])
    @staticmethod
    def retail(m,c): return light_run(m,c,0x6ed7b0,5,0x10,0x14,16)
    @staticmethod
    def same(a,b,c): return any(all(close(x,y^sign,0,1e-5) for x,y in zip(a,b)) for sign in(0,1<<31))

class SoundDistance(Function):
    """float __cdecl(float distance, float radius, const uint8_t* curve, uint8_t points). The nearest distance is at +8 of what +30 of the sound info points to.
    Retail divides by radius - nearest. Ours takes the end of the curve if that is not above 0, which is not compared"""
    name='SoundDistances::At'; address=0x5E6950; ours=15; source='cdcSound/SoundRooms.cpp'
    runs=(0x5e6950,0x461820,0xa34960); globals={0x1f158f0:b'\1\0\0\0',0x19e77f0:bytes(4)}
    kinds='i'*4+'fff'; labels=['curve%d'%i for i in range(0,16,4)]+['distance','radius','nearest']; results=('volume',); result_kinds='f'
    allowed='1e-5'
    breaks=('std::min(i + 1, 15u)','std::min(i + 2, 15u)')
    @staticmethod
    def case(r):
        nearest=r.choice((158.028,0.,r.uniform(0,500))); radius=nearest+r.choice((3002.528,r.uniform(1,10000)))
        now=r.choice((nearest+(radius-nearest)*r.randint(0,15)/15,r.uniform(0,1.3)*radius,r.uniform(0,nearest)))
        return words(bytes(r.getrandbits(8) for _ in range(16)))+edges(r,[w(now),w(radius),w(nearest)],(0,))
    @staticmethod
    def retail(m,c):
        m.write(0x19e77f0,struct.pack('<I',m.new('info',0x34,{0x30:struct.pack('<I',m.new('distances',12,{8:raw(c[6:7])}))})))
        return [w(m.call(0x5e6950,[c[4],c[5],m.new('curve',16,{0:raw(c[:4])}),16],real=True))]
    @staticmethod
    def same(a,b,c): return close(a[0],b[0],0,1e-5)

class HighlightStrength(Function):
    """float __thiscall(Drawable*, bool fromAnyAngle). The instance at +8 has an object at +64 with the volume at +F0, whose middle counts. Camera: direction at +50 of the matrix at +30, place at +60.
    Where the C runtime gives no angle ours takes the nearest one. Equal limits divide by 0 and are not compared"""
    name='HIGHLIGHT_Strength'; address=0x7161B0; ours=16; source='cdcObjects/Highlight.cpp'
    runs=(0x7161b0,0x617d50,0x479240,0xa38388,(0xa3836c,0x50),0x4cf140,0xa34330,0xa3f890,0xa3f8ae,0xa411d0,0xa411ee)+ROOT; globals={**ROOT_GLOBALS,0x1f158e4:b'\1\0\0\0',0x1c4c5b0:bytes(0x80)}; borderline=True
    def middle(m,a): m.write(a[0],raw(m.case[6:9]+[w(1.)])); return a[0] # that of the volume, which depends on its kind
    stubs={0x81eb60:Stub(1,0,lambda m,a:m.record),0x5bbf30:Stub(1,4,middle),0xa421e7:Logarithm.stubs[0xa421e7]}
    kinds='fffffffff'+'ffff'+'i'; labels=['camera x','camera y','camera z','direction x','direction y','direction z','x','y','z','near','far','near angle','far angle','any angle']; results=('strength',); result_kinds='f'
    allowed='2e-4'
    breaks=('strength * fade(','fade(')
    @staticmethod
    def case(r):
        d=[r.gauss(0,1) for _ in range(3)]; n=sum(x*x for x in d)**.5 or 1; d=[x/n for x in d]
        camera=[r.uniform(-5e3,5e3) for _ in range(3)]; near,far,a,b=r.choice(((1000.,5000.,5.,25.),(r.uniform(0,2e3),r.uniform(2100,9e3),r.uniform(0,40),r.uniform(41,170))))
        way=r.uniform(0,far*1.3); off=r.choice((0,.05,.2,.5,2)); at=[camera[i]+d[i]*way+r.gauss(0,1)*way*off for i in range(3)]
        return [w(x) for x in camera+d+at+[near,far,a,b]]+[int(r.random()<.2)]
    @staticmethod
    def retail(m,c):
        m.case=c; m.record=m.new('settings',0x88,{0x70:raw(c[9:13])})
        m.write(0x1c4c600,raw(c[3:6]+[0])+raw(c[:3]+[w(1.)]))
        volume=m.new('object',0x150)
        drawable=m.new('drawable',0xC,{8:struct.pack('<I',m.new('instance',0x68,{0x64:struct.pack('<I',volume)}))})
        return [w(m.call(0x7161b0,[drawable,c[13]],pops=8,real=True))]
    @staticmethod
    def same(a,b,c): return close(a[0],b[0],0,2e-4)
    @staticmethod
    def accept(c,a,b): return 'NaN in retail where rounding takes the cosine above 1, ours takes an angle of 0 or 180 degrees' if f(a[0])!=f(a[0]) and f(b[0])==f(b[0]) else None

class CoverRate(Function):
    """bool __thiscall(const Markup*, const Vector* feet, const Vector* eyes, const Vector* ahead, float, float reach, float* score, float* distance,
    int* segment, float*, const Matrix*) of the object that searches, which knows the spot found last at +120 and its age at +130. Also runs
    0x675590, 0x675D40 and 0x678090. The values of GlobalPlayerInfo are those of the game"""
    name='COVER_Rate'; address=0x6785F0; ours=17; source='game/Actor/Cover.cpp'; borderline=True
    runs=(0x6785f0,0x675d40,0x675590,0x626050,0x678090,0x7044f0,0x6740b0,0x4cf0d0,0x4b4710,0x4d14e0,0x4d1300,0x4d1020,0x4cde00,0x4b5ac0,0x46c7d0,0x4945e0,0x4ce7d0,0x4cf1b0,0x45d5f0,0x4cda50,0xa38388,0xa3836c,0xa344a0,0xa404e0,0xa404fe,0xa34c10,0xa411d0,0xa411ee,0x479240,0x4cfbc0,0x4c7d70,0xa35310,0xa427c0,0xa427de)+ROOT
    globals={**ROOT_GLOBALS,0x1f158e4:b'\1\0\0\0',0x1c7c9c0:bytes(0x50),0x1cadf3c:bytes(4)}
    def turn(m,a): # the yaw of a direction and its pitch, which ask the x87 for the arctangent
        x,y=(p-q for p,q in zip(*(struct.unpack('<2f',m.u.mem_read(i,8)) for i in a[:2]))); return f(w((math.atan2(y,x)-math.pi/2)%(2*math.pi)))
    def level(m,a):
        if f(m.u32(a[0]+8))!=f(m.u32(a[1]+8)): raise Stop('a direction that is not level')
        return 0.
    stubs={0x4d0e60:Stub(2,0,turn,True),0x4d0ee0:Stub(2,0,level,True)}
    TUNING={0x688:94.817,0x68c:107.465,0x6b0:50.,0x6b4:474.084,0x6b8:145.,0x6bc:.3,0x6c0:158.028,0x6c8:126.422,0x85c:126.422,0x860:126.422,0x864:3.16056}
    kinds='i'+'f'*9+'if'+'f'*18; labels=['points','feet x','feet y','feet z','eyes x','eyes y','eyes z','look x','look y','look z','last','age']+[a+str(i) for i in range(6) for a in 'xyz']
    results=('segment','score','distance'); result_kinds='iff'; fixed=(0,)
    allowed='score 1e-4, distance 0.01. Otherwise only where a change of the input in its last digits changes retail too'
    breaks=('score *= away / far;','score *= far / away;')
    @staticmethod
    def case(r):
        n=r.randint(2,6); p=[[r.uniform(-900,900),r.uniform(-900,900),r.choice((0.,0.,r.uniform(-150,150)))]]; a=r.uniform(-math.pi,math.pi)
        for _ in range(5):
            l=r.choice((r.uniform(50,300),r.uniform(300,1500))); p.append([p[-1][0]+l*math.cos(a),p[-1][1]+l*math.sin(a),p[-1][2]+r.choice((0.,0.,r.uniform(-60,60)))]); a+=r.choice((0.,math.pi/2,-math.pi/2,r.uniform(-2,2)))
        k=r.randrange(n-1); t=r.uniform(-.1,1.1); q=[p[k][i]+(p[k+1][i]-p[k][i])*t for i in range(3)]; d=[p[k+1][i]-p[k][i] for i in range(2)]; l=math.hypot(*d); off=r.uniform(-100,600)
        normal=(d[1]/l,-d[0]/l); feet=[q[0]+normal[0]*off,q[1]+normal[1]*off,q[2]+r.choice((0.,r.uniform(-130,130)))]
        yaw=math.atan2(-normal[1],-normal[0])+r.choice((r.gauss(0,.6),r.uniform(-math.pi,math.pi)))
        eyes=[feet[0]+r.uniform(-20,20),feet[1]+r.uniform(-20,20),feet[2]+591.]
        return [n]+[w(x) for x in feet+eyes+[math.cos(yaw),math.sin(yaw),r.uniform(-1,1)]]+[r.choice((0xFFFFFFFF,r.randrange(n-1))),w(r.uniform(0,.6))]+[w(x) for v in p for x in v]
    @staticmethod
    def retail(m,c):
        x=[f(i) for i in c]; vec=lambda label,v:m.new(label,16,{0:struct.pack('<4f',*v,0.)})
        points=m.new('points',16*7,{0:struct.pack('<I',c[0]),**{16+16*i:raw(c[12+3*i:15+3*i]+[0]) for i in range(c[0])}})
        data=m.new('data',0x34,{0x30:struct.pack('<I',points)}); line=m.new('line',0x20,{0x10:struct.pack('<I',data)})
        m.write(0x1cadf3c,struct.pack('<I',m.new('player info',0x870,{k:struct.pack('<f',v) for k,v in CoverRate.TUNING.items()})))
        search=m.new('search',0x134,{0x120:struct.pack('<Ii',0 if c[10]>>31 else line,-1 if c[10]>>31 else c[10]),0x130:raw(c[11:12])})
        out=[m.new(a,4) for a in('score','distance','segment','found')]
        ahead=[x[4]+x[7]*1e4,x[5]+x[8]*1e4,x[6]+x[9]*1e4]
        found=m.call(0x6785f0,[line,vec('feet',x[1:4]),vec('eyes',x[4:7]),vec('ahead',ahead),w(-1.),w(474.084),*out,0],this=search,pops=0x2c)&255
        return [m.u32(out[2]),m.u32(out[0]),m.u32(out[1])] if found else [0xFFFFFFFF,0,0]
    @staticmethod
    def same(a,b,c): return a[0]==b[0] and (a[0]>>31==1 or close(a[1],b[1],0,1e-4) and close(a[2],b[2],1e-5,1e-2))

class CoverPointPlace(Function):
    """Three __cdecl functions of (const CoverPoint*, const Vector* threat): whether it faces the threat, whether one can shoot from it, and
    bool(..., Vector* place) where the weapon is then. The axes of the point are made up, but perpendicular as those of the levels are"""
    name='COVERPOINT'; address=0x6E9A60; ours=18; source='game/AI/CoverChoice.cpp'; borderline=True
    runs=(0x6e95c0,0x6e9970,0x6e9700,0x6e9a60,0x4cf140,0x4cf1b0,0x479240,0x4c7d70)+ROOT
    globals=ROOT_GLOBALS
    kinds='i'+'f'*7; labels=['flags','yaw','x','y','z','threat x','threat y','threat z']
    results=('faces','can shoot','has a place','place x','place y','place z'); result_kinds='iiifff'; fixed=(0,)
    allowed='place 0.02. Otherwise only where a change of the input in its last digits changes retail too'
    breaks=('standing = 410.865f','standing = 400.f')
    @staticmethod
    def case(r):
        yaw=r.uniform(-math.pi,math.pi); a=yaw+r.choice((r.gauss(0,.9),r.uniform(-math.pi,math.pi))); l=r.choice((r.uniform(100,1500),r.uniform(1000,15000)))
        p=[r.uniform(-20000,20000),r.uniform(-20000,20000),r.uniform(-2000,2000)]
        return [r.randrange(64)]+[w(x) for x in (yaw,*p,p[0]+l*math.cos(a),p[1]+l*math.sin(a),p[2]+r.choice((0.,r.uniform(-900,900))))]
    @staticmethod
    def retail(m,c):
        yaw=f(c[1]); x,y=math.cos(yaw),math.sin(yaw)
        point=m.new('point',0x70,{0x10:struct.pack('<16f',y,-x,0,0,x,y,0,0,0,0,1,0,f(c[2]),f(c[3]),f(c[4]),1),0x50:raw(c[:1]),0x58:bytes(4)})
        threat=m.new('threat',16,{0:raw(c[5:8]+[0])}); place=m.new('place',16)
        faces=m.call(0x6e95c0,[point,threat])&255; can=m.call(0x6e9970,[point,threat])&255; has=m.call(0x6e9a60,[point,threat,place])&255
        return [faces,can,has]+([m.u32(place+4*i) for i in range(3)] if has else [0,0,0])
    @staticmethod
    def same(a,b,c): return a[:3]==b[:3] and all(close(x,y,0,2e-2) for x,y in zip(a[3:],b[3:]))

class RagdollAngles(Function):
    """float __fastcall(const Joint*) three times, for hinges and both angles of joints with two axes, and void __thiscall(Joint*, int) for cones, which
    leaves the cosine at +E0 and the angle at +F0. The bodies have their orientation at +90. The arctangent of the C runtime is that of Python"""
    name='RagdollAngles'; address=0x5076F0; ours=19; source='cdcAnim/RagdollJoint.h'
    runs=(0x4fe1f0,0x4fe660,0x4fe7a0,0x5076f0,0x4cecb0,0x4ce860)
    X,Y=STACK+0x100,STACK+0x108
    globals={0xa3444a:b'\xDD\x1D'+struct.pack('<I',X)+b'\xDD\x1D'+struct.pack('<I',Y)} # takes x and y off the x87, then the stub
    stubs={0xa34456:Stub(0,0,lambda m,a:math.atan2(*(struct.unpack('<d',m.u.mem_read(i,8))[0] for i in (RagdollAngles.Y,RagdollAngles.X))),True)}
    kinds='f'*26; labels=['parent '+a for a in 'xyzw']+['child '+a for a in 'xyzw']+[a+b+c for a in('parent','child') for b in(' 1 ',' 2 ',' 3 ') for c in 'xyz']
    results=('hinge','first','second','cosine','twist'); result_kinds='fffff'
    allowed='1e-5, for angles around the circle and divided by the length of what they are the angle of'
    breaks=('std::atan2(-RagdollDot(p[0], c[1]), RagdollDot(p[0], c[0]))','std::atan2(RagdollDot(p[0], c[1]), RagdollDot(p[0], c[0]))')
    @staticmethod
    def turn(r):
        q=[r.gauss(0,1) for _ in range(4)]; l=math.sqrt(sum(x*x for x in q)); return [x/l for x in q]
    @staticmethod
    def frame(q):
        x,y,z,s=q; return [1-2*(y*y+z*z),2*(x*y+z*s),2*(x*z-y*s), 2*(x*y-z*s),1-2*(x*x+z*z),2*(y*z+x*s), 2*(x*z+y*s),2*(y*z-x*s),1-2*(x*x+y*y)]
    @staticmethod
    def case(r):
        t=RagdollAngles.turn; return [w(x) for x in t(r)+t(r)+RagdollAngles.frame(t(r))+RagdollAngles.frame(t(r))]
    @staticmethod
    def retail(m,c):
        one=w(0.); axes=b''.join(raw(c[8+3*i:11+3*i]+[one]) for i in range(6)); body=lambda label,q:m.new(label,0xA0,{0x90:raw(q)})
        joint=m.new('joint',0x180,{0x20:axes,0xd8:struct.pack('<f',-2.),0xe8:struct.pack('<2f',-9.,9.),0x15c:struct.pack('<2I',body('parent',c[:4]),body('child',c[4:8]))})
        out=[w(m.call(a,[],this=joint,real=True)) for a in(0x4fe1f0,0x4fe660,0x4fe7a0)]; m.call(0x5076f0,[0],this=joint,pops=4) # the argument is not used
        return out+words(m.read(joint+0xe0,4))+words(m.read(joint+0xf0,4))
    @staticmethod
    def same(a,b,c):
        x=[f(i) for i in c]
        def rotate(q,v): u=q[:3]; k=lambda a,b:[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]]; t=[2*i for i in k(u,v)]; n=k(u,t); return [v[i]+q[3]*t[i]+n[i] for i in range(3)]
        p=[rotate(x[:4],x[8+3*i:11+3*i]) for i in range(3)]; d=[rotate(x[4:8],x[17+3*i:20+3*i]) for i in range(3)]; dot=lambda a,b:sum(i*j for i,j in zip(a,b))
        sizes=[math.hypot(dot(*i),dot(*j)) for i,j in (((p[1],d[0]),(p[0],d[0])),((p[0],d[2]),(p[2],d[2])),((p[1],d[0]),(p[1],d[1])),((p[0],d[1]),(p[0],d[0])))]
        near=lambda i,l:abs(math.remainder(f(a[i])-f(b[i]),2*math.pi))*l<=1e-5
        return all(near(i,l) for i,l in zip((0,1,2,4),sizes)) and close(a[3],b[3],0,1e-5)

class RagdollMass(Function):
    """void __thiscall of a box (float mass, const float sizes[3]) and of a capsule (float mass, float radius, float length). Write the mass and
    the inertia as a 4x4 matrix at +20"""
    name='RagdollShapeInertia'; address=0x50A570; ours=20; source='cdcAnim/RagdollImpulse.h'
    runs=(0x50a440,0x50a570,0x45d5f0); globals={0xe637d0:struct.pack('<16f',*(float(i%5==0) for i in range(16)))}
    kinds='i'+'f'*4; labels=['box','mass','length','radius','second radius']; results=('x','y','z'); result_kinds='fff'; fixed=(0,)
    allowed='1e-5 of the value'
    breaks=('const float offset = length*.5f + .375f*radius;','const float offset = length*.5f;')
    @staticmethod
    def case(r): return [r.randrange(2)]+[w(10**r.uniform(-2,3)) for _ in range(4)]
    @staticmethod
    def retail(m,c):
        mass=m.new('mass properties',0x60)
        if c[0]: m.call(0x50a440,[c[1],m.new('sizes',16,{0:struct.pack('<3f',f(c[2]),2*f(c[3]),2*f(c[4]))})],this=mass,pops=8)
        else: m.call(0x50a570,[c[1],c[3],c[2]],this=mass,pops=12)
        return [words(m.read(mass+a,4))[0] for a in(0x20,0x34,0x48)]
    @staticmethod
    def same(a,b,c): return all(close(x,y,1e-5) for x,y in zip(a,b))

class RagdollInverse(Function):
    """EAX points to a 4x4 tensor. Retail reads the lower triangle, updates
    the upper-left 3x3 in place, and returns success in AL."""
    name='RagdollInverseInertia'; address=0x4F8730; ours=21; source='cdcAnim/RagdollImpulse.h'
    runs=(0x4f8730,)
    kinds='ffffff'; labels=('xx','yy','zz','yx','zx','zy')
    results=('success','xx','xy','xz','yx','yy','yz','zx','zy','zz'); result_kinds='i'+'f'*9
    allowed='2e-6 of the largest inverse diagonal, allowing for cancellation near zero; nonfinite inputs are rejected by our boundary'
    breaks=('const float y = e*f - d*c;', 'const float y = e*f + d*c;')

    @staticmethod
    def case(r):
        scale=10**r.uniform(-4,4)
        values=[scale*r.uniform(1,3) for _ in range(3)] + [scale*r.uniform(-.35,.35) for _ in range(3)]
        if r.random()<.1:
            index=r.randrange(3)
            values[index]=r.choice([0.,-scale,float('inf'),float('nan')])
            values[3:]=[0.,0.,0.]
        return [w(value) for value in values]

    @staticmethod
    def retail(m,c):
        a,b,d,x,y,z=c
        matrix=m.new('inertia tensor',64,{0:raw([a,x,y,0,x,b,z,0,y,z,d,0,0,0,0,0])})
        ok=m.call(0x4f8730,[],this=matrix,eax=matrix)&255
        return [ok]+[m.u32(matrix+row*16+column*4) for row in range(3) for column in range(3)]

    @staticmethod
    def same(a,b,c):
        if a[0]!=b[0]:
            return False
        if not a[0]:
            return a==b
        tolerance=2e-6*max(abs(f(a[i])) for i in (1,5,9))
        return all(close(x,y,2e-6,tolerance) for x,y in zip(a[1:],b[1:]))

    @staticmethod
    def accept(c,a,b):
        if not b[0] and any(not math.isfinite(f(value)) for value in c):
            return 'nonfinite tensor rejected by the portable boundary'


ALL=(LineHitsTriangle,Logarithm,Vary,FindSwitch,StepNoiseRadius,ReactionSeconds,SightContains,SpreadOf,PatrolNext,PatrolNearest,PatrolFacing,EnergyUpdate,LightColor,LightRotation,SoundDistance,HighlightStrength,CoverRate,CoverPointPlace,RagdollAngles,RagdollMass,RagdollInverse)
