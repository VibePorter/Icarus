# Where things are. Everything that comes from the game is in a private workspace outside of the repository:
#   workspace   ICARUS_RESEARCH, or the first line of workspace.txt next to this file (git ignores it)
#   game        GR, or the first line of game.txt in the workspace: the folder with BIGFILE.000
#   builds      ICARUS_BUILD, or the folder "out" of the workspace
import os,sys,pathlib
HERE=pathlib.Path(__file__).resolve().parent; REPO=HERE.parent.parent; NOTES=HERE/'notes'; STATUS=HERE/'status'
def first(p): return p.read_text('utf-8-sig').splitlines()[0].strip() if p.exists() else ''
w=os.environ.get('ICARUS_RESEARCH') or first(HERE/'workspace.txt')
if not w: sys.exit('No workspace. Set ICARUS_RESEARCH, or write a folder outside of the repository into %s'%(HERE/'workspace.txt'))
WORK=pathlib.Path(w).resolve()
if not WORK.is_dir(): sys.exit('The workspace %s does not exist'%WORK)
if WORK==REPO or REPO in WORK.parents: sys.exit('The workspace must be outside of the repository, as it holds data of the game')
GAME=(os.environ.get('GR') or first(WORK/'game.txt')).replace('\\','/').rstrip('/')
EXE=WORK/'DXHRDC.exe' if (WORK/'DXHRDC.exe').exists() else pathlib.Path(GAME)/'DXHRDC.exe'
EXPORT=WORK/'ghidra-export'; CACHE=WORK/'cache'; OUT=pathlib.Path(os.environ.get('ICARUS_BUILD') or WORK/'out')
def jobs(n): return min(n,os.cpu_count() or 1)
def vcvars():
    """vcvarsall.bat: VCVARS, or that of the newest Visual Studio"""
    import subprocess
    if os.environ.get('VCVARS'): return os.environ['VCVARS']
    f=pathlib.Path(os.environ.get('ProgramFiles(x86)',''))/'Microsoft Visual Studio/Installer/vswhere.exe'
    r=subprocess.run([str(f),'-latest','-products','*','-requires','Microsoft.VisualStudio.Component.VC.Tools.x86.x64','-property','installationPath'],capture_output=True,text=True).stdout.strip() if f.exists() else ''
    if not r: sys.exit('No C++ build tools found. Set VCVARS to the path of vcvarsall.bat')
    return r+r'\VC\Auxiliary\Build\vcvarsall.bat'
