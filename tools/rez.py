#!/usr/bin/env python3
"""List or extract LithTech REZ v1 archives.

    python tools/rez.py list  "D:/games/Shogo - Mobile Armor Division/SHOGO.REZ" [-g REGEX]
    python tools/rez.py extract <archive> <outdir> [-g REGEX]

Layout (as read by OpenBlood2 src/engine/resources.cpp): 127-byte text header,
then u32 version (1), root dir offset, root dir size, ... Directory records:
u32 kind (1 dir, 0 file), offset, size, time; a dir adds its name; a file adds
u32 id, u32 extension (big-endian chars), u32 key count, name, description,
key ids. Extracted data is game content: keep it under vendor/ (gitignored).
"""
import argparse
import os
import re
import struct
import sys


def cstring(b, p):
    e = b.index(b'\0', p)
    return b[p:e].decode('latin1'), e + 1


def entries(path):
    """Yield (path, offset, size) for every file in the archive."""
    with open(path, 'rb') as f:
        head = f.read(168)
        if head[0:2] != b'\r\n' or head[126] != 26:
            raise ValueError('%s: not a REZ v1 archive' % path)
        version, root, root_size = struct.unpack_from('<III', head, 127)
        if version != 1:
            raise ValueError('%s: REZ version %d' % (path, version))

        def walk(off, size, prefix, depth):
            if not size or depth > 32:
                return
            f.seek(off)
            b = f.read(size)
            p = 0
            while p < len(b):
                kind, pos, n, _ = struct.unpack_from('<IIII', b, p)
                p += 16
                if kind == 1:
                    name, p = cstring(b, p)
                    yield from walk(pos, n, prefix + name + '/', depth + 1)
                else:
                    _, ext, keys = struct.unpack_from('<III', b, p)
                    p += 12
                    name, p = cstring(b, p)
                    _, p = cstring(b, p)
                    p += 4 * keys
                    e = ''.join(chr((ext >> s) & 255) for s in (24, 16, 8, 0) if (ext >> s) & 255)
                    yield prefix + name + ('.' + e if e else ''), pos, n

        yield from walk(root, root_size, '', 0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('op', choices=('list', 'extract'))
    ap.add_argument('archive')
    ap.add_argument('outdir', nargs='?')
    ap.add_argument('-g', '--grep')
    a = ap.parse_args()
    pat = re.compile(a.grep, re.I) if a.grep else None
    sel = [e for e in entries(a.archive) if pat is None or pat.search(e[0])]
    if a.op == 'list':
        for name, off, n in sel:
            print('%s\t%d\t0x%x' % (name, n, off))
        return
    if not a.outdir:
        sys.exit('extract needs an output directory')
    with open(a.archive, 'rb') as f:
        for name, off, n in sel:
            dst = os.path.join(a.outdir, *name.split('/'))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            f.seek(off)
            with open(dst, 'wb') as o:
                o.write(f.read(n))
    print('extracted %d files' % len(sel), file=sys.stderr)


if __name__ == '__main__':
    main()
