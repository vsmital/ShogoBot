# Ghidra (Jython): decompile functions by RVA. Args: <outfile or -> <rva>...
# @category shogobot
from ghidra.app.decompiler import DecompInterface
from ghidra.util.task import ConsoleTaskMonitor

args = getScriptArgs()
base = currentProgram.getImageBase()
dec = DecompInterface()
dec.openProgram(currentProgram)
parts = []
for a in args[1:]:
    addr = base.add(int(a, 16))
    f = getFunctionContaining(addr)
    if f is None:
        parts.append('// 0x%s: no function\n' % a)
        continue
    r = dec.decompileFunction(f, 120, ConsoleTaskMonitor())
    rva = f.getEntryPoint().subtract(base)
    body = r.getDecompiledFunction().getC() if r.decompileCompleted() else '// failed: %s\n' % r.getErrorMessage()
    parts.append('// ===== 0x%x %s\n%s' % (rva, f.getName(True), body))
text = '\n'.join(parts)
if args[0] == '-':
    print('@@BEGIN@@\n' + text + '\n@@END@@')
else:
    open(args[0], 'w').write(text)
    print('wrote %s' % args[0])
