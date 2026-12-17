#!/usr/bin/env python3
"""Disassemble 32-bit functions with capstone, annotating targets.

    python tools/disasm.py vendor/<build>/bin/object.lto 0x1234 [0x...] [-n MAX]

Bounds come from Ghidra's function export when present, else the listing runs
until the first ret after -n instructions at most. Targets are annotated with
exports, imports, strings, Ghidra names and names from
Documentation/engine/symbols.md (rows of the same module). Needs capstone.
"""
import argparse
import os
import re

import capstone

from pe import PE

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def labels(pe):
    lab = {}
    mod = os.path.basename(pe.path).lower()
    for name, _, rva in pe.exports():
        lab[rva] = 'export %s' % name
    for dll, syms in pe.imports().items():
        for name, iat in syms:
            lab[iat] = '[%s!%s]' % (dll, name)
    gf = pe.analysis_file('functions.tsv')
    if gf and os.path.exists(gf):
        for line in open(gf, encoding='utf-8'):
            f = line.rstrip('\n').split('\t')
            if not f[2].startswith('FUN_'):
                lab.setdefault(int(f[0], 16), f[2])
    rt = pe.analysis_file('rtti.tsv')
    if rt and os.path.exists(rt):
        for line in open(rt, encoding='utf-8'):
            f = line.rstrip('\n').split('\t')
            if f[0] != 'class':
                lab.setdefault(int(f[1], 16), 'vtable %s' % f[0])
    sym = os.path.join(ROOT, 'Documentation', 'engine', 'symbols.md')
    if os.path.exists(sym):
        for line in open(sym, encoding='utf-8'):
            m = re.match(r'\| `([^`]+)`[^|]*\| `([\w.]+)` \| `0x([0-9a-f]+)`', line)
            if m and m.group(2).lower() == mod:
                lab[int(m.group(3), 16)] = m.group(1)
    return lab


def describe(pe, lab, rva):
    if rva in lab:
        return lab[rva]
    s = pe.section_of(rva)
    if s and not s.code:
        t = pe.cstr(rva, 80)
        if t and len(t) >= 3 and all(32 <= ord(c) < 127 for c in t):
            return repr(t)
    return s.name if s else ''


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('image')
    ap.add_argument('rva', nargs='+')
    ap.add_argument('-n', type=int, default=400, help='max instructions per function')
    a = ap.parse_args()
    pe = PE(a.image)
    lab = labels(pe)
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64 if pe.is64 else capstone.CS_MODE_32)
    md.detail = True
    for r in a.rva:
        rva = int(r, 16)
        ext = pe.function_extent(rva)
        begin, end = ext or (rva, rva + 16 * a.n)
        print('; ===== function 0x%x-0x%x %s' % (begin, end, lab.get(begin, '')))
        code = pe.bytes(begin, end - begin)
        for i, ins in enumerate(md.disasm(code, begin)):
            if i >= a.n:
                print('; ... truncated')
                break
            tgt = None
            for op in ins.operands:
                if op.type == capstone.x86.X86_OP_MEM:
                    if pe.is64 and op.mem.base == capstone.x86.X86_REG_RIP:
                        tgt = ins.address + ins.size + op.mem.disp
                    elif not pe.is64 and op.mem.base == 0 and op.mem.disp >= pe.base:
                        tgt = op.mem.disp - pe.base
                elif op.type == capstone.x86.X86_OP_IMM:
                    if ins.group(capstone.CS_GRP_JUMP) or ins.group(capstone.CS_GRP_CALL):
                        tgt = op.imm
                    elif not pe.is64 and pe.base <= op.imm < pe.base + 0x10000000 and pe.section_of(op.imm - pe.base):
                        tgt = op.imm - pe.base
            note = ''
            if tgt is not None:
                d = describe(pe, lab, tgt)
                note = '\t; 0x%x %s' % (tgt, d) if d else '\t; 0x%x' % tgt
            print('%8x  %-7s %s%s' % (ins.address, ins.mnemonic, ins.op_str, note))
            if ext is None and ins.mnemonic in ('ret', 'retn'):
                break


if __name__ == '__main__':
    main()
