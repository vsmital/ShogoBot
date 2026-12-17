#!/usr/bin/env python3
"""Ghidra headless wrapper for the current vendor build (one project, one program per module).

    python tools/ghidra.py import object.lto [server.dll ...]   # analyse (long), export functions
    python tools/ghidra.py decompile object.lto 0xfda20 ... [-o file]
    python tools/ghidra.py script object.lto Name.py [args]     # a read-only script in tools/ghidra/

The import writes vendor/<build>/analysis/<module>.functions.tsv, which pe.py,
xref.py and disasm.py use for function bounds and names.
GHIDRA_INSTALL_DIR overrides the install (default: newest D:/Programs/ghidra_*),
GHIDRA_MAXMEM the heap (default 4G). Only import opens the project for writing.
"""
import glob
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SCRIPTS = os.path.join(HERE, 'ghidra')


def install():
    d = os.environ.get('GHIDRA_INSTALL_DIR')
    if d:
        return d
    found = sorted(glob.glob('D:/Programs/ghidra_*'))
    if not found:
        sys.exit('set GHIDRA_INSTALL_DIR')
    return found[-1]


def build_dir():
    b = open(os.path.join(ROOT, 'vendor', 'current')).read().strip()
    return os.path.join(ROOT, 'vendor', b)


def headless(args):
    g = install()
    mem = os.environ.get('GHIDRA_MAXMEM', '4G')
    launch = os.path.join(g, 'support', 'launch.bat')
    cmd = [launch, 'fg', 'jdk', 'Ghidra-Headless', mem, '',
           'ghidra.app.util.headless.AnalyzeHeadless'] + args
    return subprocess.call(cmd)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    op, rest = sys.argv[1], sys.argv[2:]
    b = build_dir()
    proj = os.path.join(b, 'ghidra')
    os.makedirs(proj, exist_ok=True)
    common = [proj, 'shogo']
    if op == 'import':
        rc = 0
        for mod in rest:
            out = os.path.join(b, 'analysis', mod + '.functions.tsv')
            rc |= headless(common + ['-import', os.path.join(b, 'bin', mod), '-overwrite',
                                     '-scriptPath', SCRIPTS,
                                     '-postScript', 'ExportFunctions.py', out,
                                     '-analysisTimeoutPerFile', '14400'])
        sys.exit(rc)
    mod, rest = rest[0], rest[1:]
    if op == 'decompile':
        out = None
        if '-o' in rest:
            i = rest.index('-o')
            out = rest[i + 1]
            rest = rest[:i] + rest[i + 2:]
        sys.exit(headless(common + ['-process', mod, '-noanalysis', '-readOnly',
                                    '-scriptPath', SCRIPTS, '-postScript', 'Decompile.py', out or '-'] + rest))
    if op == 'script':
        sys.exit(headless(common + ['-process', mod, '-noanalysis', '-readOnly',
                                    '-scriptPath', SCRIPTS, '-postScript'] + rest))
    sys.exit(__doc__)


if __name__ == '__main__':
    main()
