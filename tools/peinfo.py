#!/usr/bin/env python3
"""Identity, sections, exports and imports of a PE image.

    python tools/peinfo.py vendor/<build>/bin/object.lto [--imports]
"""
import argparse
import collections
import hashlib
import math
import time

from pe import PE


def entropy(b):
    if not b:
        return 0.0
    c = collections.Counter(b)
    return -sum(v / len(b) * math.log2(v / len(b)) for v in c.values())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('image')
    ap.add_argument('--imports', action='store_true')
    a = ap.parse_args()
    pe = PE(a.image)
    print('sha256    ', hashlib.sha256(pe.data).hexdigest())
    print('format     %s, machine 0x%x, linker %s' % ('PE32+' if pe.is64 else 'PE32', pe.machine, pe.linker))
    print('timestamp  0x%08x (%s UTC)' % (pe.timestamp, time.strftime('%Y-%m-%d %H:%M', time.gmtime(pe.timestamp))))
    print('base       0x%x' % pe.base)
    s = pe.section_of(pe.entry)
    print('entry      0x%x (%s)' % (pe.entry, s.name if s else '?'))
    print('codeview  ', pe.codeview())
    print('relocs     %d' % len(pe.relocs()))
    print('functions  %d' % len(pe.functions()))
    for s in pe.sections:
        print('  %-9s va 0x%07x vsize 0x%07x %s entropy %.2f'
              % (s.name, s.va, s.vsize, 'code' if s.code else 'data', entropy(pe.section_bytes(s)[:4 << 20])))
    for name, ordinal, rva in pe.exports():
        print('export     %-28s #%d 0x%x' % (name, ordinal, rva))
    for dll, syms in pe.imports().items():
        print('import     %s (%d)' % (dll, len(syms)))
        if a.imports:
            for name, iat in syms:
                print('             0x%x %s' % (iat, name))


if __name__ == '__main__':
    main()
