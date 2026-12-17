# Ghidra (Jython): write every function as RVA, size, full name.
# @category shogobot
args = getScriptArgs()
base = currentProgram.getImageBase()
fm = currentProgram.getFunctionManager()
out = open(args[0], 'w')
n = 0
for f in fm.getFunctions(True):
    rva = f.getEntryPoint().subtract(base)
    out.write('0x%x\t%d\t%s\n' % (rva, f.getBody().getNumAddresses(), f.getName(True)))
    n += 1
out.close()
print('exported %d functions' % n)
