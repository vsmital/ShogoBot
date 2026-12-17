#!/usr/bin/env python3
"""List MSVC RTTI classes of a 32-bit image with their vtables and base classes.

    python tools/rtti.py vendor/<build>/bin/object.lto [-o rtti.tsv]

x86 RTTI uses absolute pointers: COL = {sig 0, offset, cdOffset, TypeDescriptor*,
ClassHierarchy*}; vtable[-1] holds the COL. Images built without /GR have none.
Columns: class, vtable RVA, COL offset, vfunc count, bases.
"""
import argparse
import struct
import sys

from pe import PE


def demangle(name):
    body = name[4:].rstrip('@')
    parts = [p for p in body.split('@') if p]
    return '::'.join(reversed(parts)) if parts and '?' not in body else name


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('image')
    ap.add_argument('-o', '--out')
    a = ap.parse_args()
    pe = PE(a.image)
    if pe.is64:
        sys.exit('x64 image: use turok2bot tools/rtti.py')
    base = pe.base
    code = pe.code_sections()

    def in_code(va):
        return any(s.va <= va - base < s.va + s.vsize for s in code)

    tds = {}
    for s in pe.sections:
        if s.code:
            continue
        b = pe.section_bytes(s)
        i = b.find(b'.?A')
        while i >= 0:
            rva = s.va + i - 8
            name = pe.cstr(rva + 8)
            if name and len(name) > 3 and name[3] in 'VU':
                tds[rva] = name
            i = b.find(b'.?A', i + 4)

    def bases(chd_va):
        chd = chd_va - base
        n = pe.u32(chd + 8)
        arr = pe.u32(chd + 12)
        out = []
        if n is None or arr is None:
            return out
        for i in range(min(n, 64)):
            bcd = pe.u32(arr - base + 4 * i)
            td = pe.u32(bcd - base) if bcd else None
            out.append(demangle(tds.get(td - base if td else -1, '?')))
        return out

    rows = []
    for s in pe.sections:
        if s.code:
            continue
        blob = pe.section_bytes(s)
        for i in range(0, len(blob) - 20, 4):
            sig, off, cdoff, td, chd = struct.unpack_from('<IIIII', blob, i)
            if sig != 0 or td - base not in tds or not chd:
                continue
            col_va = base + s.va + i
            needle = struct.pack('<I', col_va)
            for t in pe.sections:
                if t.code:
                    continue
                tb = pe.section_bytes(t)
                j = tb.find(needle)
                while j >= 0:
                    vt = t.va + j + 4
                    n = 0
                    while True:
                        v = pe.u32(vt + 4 * n)
                        if v is None or not in_code(v):
                            break
                        n += 1
                    if n:
                        rows.append((demangle(tds[td - base]), vt, off, n, bases(chd)))
                    j = tb.find(needle, j + 4)

    rows.sort()
    out = open(a.out, 'w', encoding='utf-8') if a.out else sys.stdout
    out.write('class\tvtable\tcol_offset\tvfuncs\tbases\n')
    for name, vt, off, n, b in rows:
        out.write('%s\t0x%x\t%d\t%d\t%s\n' % (name, vt, off, n, ' < '.join(b[1:])))
    print('%d type descriptors, %d vtables' % (len(tds), len(rows)), file=sys.stderr)


if __name__ == '__main__':
    main()
