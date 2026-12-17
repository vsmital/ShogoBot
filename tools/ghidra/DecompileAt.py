# Ghidra (Jython): decompile at RVAs, creating a transient function where Ghidra found none
# (the project is opened read-only; nothing is saved). Args: <outfile> <rva>...
# @category shogobot
from ghidra.app.decompiler import DecompInterface
from ghidra.app.cmd.function import CreateFunctionCmd
from ghidra.app.cmd.disassemble import DisassembleCommand
from ghidra.util.task import ConsoleTaskMonitor

args = getScriptArgs()
base = currentProgram.getImageBase()
addrs = [base.add(int(a, 16)) for a in args[1:]]
for addr in addrs:
    if getFunctionAt(addr) is None:
        DisassembleCommand(addr, None, True).applyTo(currentProgram, monitor)
        CreateFunctionCmd(addr).applyTo(currentProgram, monitor)
dec = DecompInterface()
dec.openProgram(currentProgram)
parts = []
for addr in addrs:
    f = getFunctionContaining(addr)
    if f is None:
        parts.append('// %s: no function\n' % addr)
        continue
    r = dec.decompileFunction(f, 180, ConsoleTaskMonitor())
    rva = f.getEntryPoint().subtract(base)
    body = r.getDecompiledFunction().getC() if r.decompileCompleted() else '// failed: %s\n' % r.getErrorMessage()
    parts.append('// ===== 0x%x %s\n%s' % (rva, f.getName(True), body))
open(args[0], 'w').write('\n'.join(parts))
print('wrote %s' % args[0])
