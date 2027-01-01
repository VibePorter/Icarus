# ghidra.py import | export | open : Ghidra with our names, notes and fields. The project, the exe and the exported code stay in the workspace.
#   import  once: reads DXHRDC.exe of the workspace into a new project and analyzes it
#   export  applies names and fields again and writes ghidra-export. Close the window before
# GHIDRA_HOME and JAVA_HOME say where they are, or else the folders ghidra_* and jdk* of the workspace
import os,sys,subprocess,pathlib
from paths import WORK,NOTES,HERE,EXPORT,jobs
def home(variable,pattern):
    p=next(iter(sorted(WORK.glob(pattern),reverse=True)),None) or os.environ.get(variable)
    return pathlib.Path(p) if p else sys.exit('Set %s, or put %s into the workspace'%(variable,pattern))
def main(what):
    g=home('GHIDRA_HOME','ghidra_*_PUBLIC'); j=home('JAVA_HOME','jdk*'); e=dict(os.environ,JAVA_HOME=str(j)); e['PATH']=str(j/'bin')+os.pathsep+e['PATH']; e.setdefault('GHIDRA_HEADLESS_MAXMEM','10G')
    if what=='open': return subprocess.call([str(g/'ghidraRun.bat')],env=e)
    project=WORK/'ghidra-project'; project.mkdir(exist_ok=True); n=str(jobs(10))
    names=[str(WORK/f) for f in('names.tsv','natnames.tsv','classnames.tsv') if (WORK/f).exists()] # the last two need an export first
    a=[str(g/'support/analyzeHeadless.bat'),str(project),'DXHR']
    a+=['-import',str(WORK/'DXHRDC.exe'),'-max-cpu',n] if what=='import' else ['-process','DXHRDC.exe','-noanalysis']
    a+=['-scriptPath',str(HERE/'ghidra')]
    if names: a+=['-postScript','ApplyNames.java',*names]
    a+=['-postScript','ApplyLayouts.java',str(NOTES/'layouts.tsv')]
    if what=='export': a+=['-postScript','ExportC.java',str(EXPORT),n]
    return subprocess.call(a+['-log',str(WORK/(what+'.log'))],env=e)
if __name__=='__main__':
    if len(sys.argv)!=2 or sys.argv[1] not in('import','export','open'): sys.exit('ghidra.py import | export | open')
    sys.exit(main(sys.argv[1]))
