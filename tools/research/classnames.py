# classnames.py : names for Ghidra from the class information in the exe, into classnames.tsv of the workspace: Class::vfN for functions in one class's table. None for library code or where the linker merged functions
import known as K,classes
T=sorted(classes.owners().items()); n=0
with open(K.WORK/'classnames.tsv','w',encoding='utf-8',newline='\n') as f:
    for a,(c,off,i) in T:
        if K.library(a) or not c or not c.replace('::','').replace('_','').isalnum() or a not in K.functions(): continue
        f.write('%x\t%s::vf%d\tclassnames.py\tslot %d (+%x) of the vtable of %s%s\n'%(a,c,i,i,4*i,c,', part at +%x'%off if off else '')); n+=1
print('named',n)
