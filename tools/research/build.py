# Builds and tests Icarus from this checkout, which must not be below "Program Files" (Ninja misses headers there).
#   build.py tests [-R regex] [target...]   all four suites at once: x64, x86, each with and without AddressSanitizer
#   build.py game [x64|x86]                 the game, both if none is named
#   build.py keep                           copies the x64 game to <builds>-<commit>-x64
import sys,subprocess,shutil,functools
from concurrent.futures import ThreadPoolExecutor
from paths import REPO,OUT,vcvars,jobs as most
if 'program files' in str(REPO).lower(): sys.exit('The checkout is below Program Files. Move it')
@functools.cache
def env(arch): # what vcvarsall.bat sets, with the compiler and the ASan library in PATH
    r=subprocess.run('cmd /s /c ""%s" %s >nul && set"'%(vcvars(),arch),capture_output=True,text=True,errors='replace')
    if r.returncode: sys.exit('vcvarsall.bat failed: '+r.stderr)
    return dict(l.split('=',1) for l in r.stdout.splitlines() if '=' in l[1:])
def vc(arch,*a):
    e=env(arch); return subprocess.run([shutil.which(a[0],path=e.get('PATH') or e['Path']),*map(str,a[1:])],env=e,capture_output=True,text=True,errors='replace')
def build(name,arch,src,jobs,targets=(),flags=()):
    d=OUT/name; log=''
    if not (d/'build.ninja').exists():
        r=vc(arch,'cmake','-C',cache(name,flags),'-S',src,'-B',d); log=r.stdout+r.stderr
        if r.returncode: return False,log
    r=vc(arch,'cmake','--build',d,'-j',jobs,*(['--target',*targets] if targets else [])); return r.returncode==0,log+r.stdout+r.stderr
def cache(name,flags):
    OUT.mkdir(parents=True,exist_ok=True); p=OUT/(name+'.cmake')
    s={'CMAKE_GENERATOR':'Ninja','CMAKE_BUILD_TYPE':'RelWithDebInfo','CMAKE_C_COMPILER':'cl','CMAKE_CXX_COMPILER':'cl',**dict(flags)}
    p.write_text(''.join('set(%s "%s" CACHE STRING "")\n'%x for x in s.items())); return p
def suite(x):
    name,arch,asan,targets,regex=x
    ok,log=build(name,arch,REPO/'tests' if asan else REPO,3 if asan else 5,targets,
        {'CMAKE_CXX_FLAGS':'/fsanitize=address /EHsc','CMAKE_C_FLAGS':'/fsanitize=address'} if asan else {'ICARUS_TESTS':'ON','ICARUS_DX11_PROBE':'ON'})
    if ok:
        r=vc(arch,'ctest','--test-dir',OUT/name,'-j','4','--output-on-failure','--no-tests=error',*(['-R',regex] if regex else [])); ok=r.returncode==0; log+=r.stdout+r.stderr
    (OUT/(name+'.log')).write_text(log,'utf-8'); return name,ok,log
def game(arch):
    ok,log=build('game-'+arch,arch,REPO,7,['dxhr']); (OUT/('game-%s.log'%arch)).write_text(log,'utf-8'); return 'game-'+arch,ok,log
def report(results):
    bad=0
    for name,ok,log in results:
        print('==',name,'ok' if ok else 'FAILED',*[l.strip() for l in log.split('\n') if 'tests passed' in l or 'No tests' in l],sep='  '); bad+=not ok
        if not ok: print('\n'.join([l[:260] for l in log.split('\n') if any(w in l for w in('error','***','line ','SUMMARY','CMake Error'))][:15]),'\n  log:',OUT/(name+'.log'))
    sys.exit(bool(bad))
a=sys.argv[1:] or ['tests']
if a[0]=='tests':
    regex=''
    if '-R' in a: i=a.index('-R'); regex=a[i+1]; del a[i:i+2]
    with ThreadPoolExecutor(most(4)) as p: report(list(p.map(suite,[('t64','x64',0,a[1:],regex),('t86','x86',0,a[1:],regex),('a64','x64',1,a[1:],regex),('a86','x86',1,a[1:],regex)])))
elif a[0]=='game':
    with ThreadPoolExecutor(2) as p: report(list(p.map(game,a[1:] or ['x64','x86'])))
elif a[0]=='keep':
    h=subprocess.run(['git','-C',str(REPO),'rev-parse','--short','HEAD'],capture_output=True,text=True).stdout.strip(); d=OUT.parent/('%s-%s-x64'%(OUT.name,h))
    shutil.copytree(OUT/'game-x64',d,ignore=shutil.ignore_patterns('CMakeFiles','*.obj','*.ninja*')); print(d/'dxhr.exe')
