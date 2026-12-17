#!/usr/bin/env python3
"""Find references to an address in a 32-bit image.

    python tools/xref.py vendor/<build>/bin/object.lto 0x1234 [0x...]   # RVAs
    python tools/xref.py vendor/<build>/bin/object.lto -s 'CPlayerObj'  # strings matching a regex

Absolute references (push imm32, mov reg/mem, data pointers) come from the
base relocation table, so they are exact for DLLs; images without relocations
fall back to a byte scan. call/jmp rel32 hits are a byte scan: confirm each
one in a disassembly. Prints: referencing RVA, kind, section or function, target.
"""
import argparse
import bisect
import re
import struct

from pe import PE


def scan(pe, targets):
    """Yield (at, kind, target) for references to any RVA in targets."""
    want = set(targets)
    vas = {pe.base + t: t for t in want}
    relocs = pe.relocs()
    if relocs:
        for r in sorted(relocs):
            v = pe.u32(r)
            if v in vas:
                s = pe.section_of(r)
                yield r, 'abs' if s and s.code else 'ptr', vas[v]
    else:
        for s in pe.sections:
            b = pe.section_bytes(s)
            for va, t in vas.items():
                needle = struct.pack('<I', va)
                i = b.find(needle)
                while i >= 0:
                    yield s.va + i, 'abs?' if s.code else 'ptr?', t
                    i = b.find(needle, i + 1)
    for s in pe.code_sections():
        b = pe.section_bytes(s)
        for i in range(len(b) - 5):
            c = b[i]
            if c in (0xE8, 0xE9):
                disp = struct.unpack_from('<i', b, i + 1)[0]
                tgt = s.va + i + 5 + disp
                if tgt in want:
                    yield s.va + i, 'call' if c == 0xE8 else 'jmp', tgt


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('image')
    ap.add_argument('rva', nargs='*')
    ap.add_argument('-s', '--string', help='regex over strings in data sections')
    a = ap.parse_args()
    pe = PE(a.image)
    names = {int(r, 16): r for r in a.rva}
    if a.string:
        pat = re.compile(a.string)
        for rva, _, text in pe.strings(4):
            if pat.search(text):
                names[rva] = repr(text)
    funcs = pe.functions()
    starts = [f[0] for f in funcs]
    for at, kind, tgt in scan(pe, names):
        k = bisect.bisect_right(starts, at) - 1
        if k >= 0 and at < funcs[k][1]:
            where = 'func 0x%x' % funcs[k][0]
        else:
            s = pe.section_of(at)
            where = s.name if s else '?'
        print('0x%x\t%s\t%s\t-> 0x%x %s' % (at, kind, where, tgt, names[tgt]))


if __name__ == '__main__':
    main()
