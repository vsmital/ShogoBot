#!/usr/bin/env python3
"""Snapshot the installed Shogo build into vendor/<build>/ and run the static analyses.

    python tools/vendor.py ["D:/games/Shogo - Mobile Armor Division"]

Writes vendor/<build>/ (gitignored, game files never enter git):
  bin/        copies of the engine and game binaries
  build.json  SHA-256, PE timestamp, linker and CodeView of each binary
  rez/        the multiplayer worlds (OF_* on foot, MCA_* mech) from SHOGO.REZ
  analysis/   <module>.strings.tsv, <module>.rtti.tsv, rez-<archive>.tsv
vendor/current names the newest build. <build> is shogo-<first 8 hex of object.lto's SHA-256>;
object.lto, cshell.dll, cres.dll and sres.dll exist only inside SHOGO.REZ and are taken from there.
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys

import rez
from pe import PE

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DEFAULT = 'D:/games/Shogo - Mobile Armor Division'
BINARIES = ('server.dll', 'Client.exe', 'ShogoSrv.exe', 'Shogo.exe', 'start.exe', 'Launch.dll', 'd3d.ren', 'DE_Msg.dll')
PACKED = ('object.lto', 'cshell.dll', 'cres.dll', 'sres.dll')  # members of SHOGO.REZ
TEXTS = ('readme.txt', 'ShogoSrv.txt', 'ShogoSrv.cfg', 'autoexec.cfg', 'defaults.cfg')
ARCHIVES = ('SHOGO.REZ', 'ShogoP.rez')
DATA = re.compile(r'^WORLDS/MULTI/.*\.DAT$', re.I)


def sha(path):
    return hashlib.sha256(open(path, 'rb').read()).hexdigest()


def main():
    game = sys.argv[1] if len(sys.argv) > 1 else DEFAULT
    with open(os.path.join(game, 'SHOGO.REZ'), 'rb') as f:
        packed = {}
        for name, off, n in list(rez.entries(os.path.join(game, 'SHOGO.REZ'))):
            if name.lower() in PACKED:
                f.seek(off)
                packed[name.lower()] = f.read(n)
    build = 'shogo-' + hashlib.sha256(packed['object.lto']).hexdigest()[:8]
    out = os.path.join(ROOT, 'vendor', build)
    for d in ('bin', 'rez', 'analysis', 'text'):
        os.makedirs(os.path.join(out, d), exist_ok=True)
    info = {'source': game, 'binaries': {}}
    for b in PACKED + BINARIES:
        src = os.path.join(out, 'bin', b)
        if b in PACKED:
            with open(src, 'wb') as f:
                f.write(packed[b])
        elif os.path.exists(os.path.join(game, b)):
            shutil.copy2(os.path.join(game, b), src)
        else:
            continue
        pe = PE(os.path.join(out, 'bin', b))
        info['binaries'][b] = {'sha256': sha(src), 'size': os.path.getsize(src),
                               'timestamp': '0x%08x' % pe.timestamp, 'linker': pe.linker,
                               'codeview': pe.codeview(),
                               'exports': [n for n, _, _ in pe.exports()]}
    for t in TEXTS:
        if os.path.exists(os.path.join(game, t)):
            shutil.copy2(os.path.join(game, t), os.path.join(out, 'text'))
    for arc in ARCHIVES:
        p = os.path.join(game, arc)
        if not os.path.exists(p):
            continue
        info.setdefault('archives', {})[arc] = {'size': os.path.getsize(p)}
        ents = list(rez.entries(p))
        with open(os.path.join(out, 'analysis', 'rez-%s.tsv' % arc.lower()), 'w', encoding='utf-8') as f:
            for name, off, n in ents:
                f.write('%s\t%d\t0x%x\n' % (name, n, off))
        with open(p, 'rb') as f:
            for name, off, n in ents:
                if not DATA.search(name):
                    continue
                dst = os.path.join(out, 'rez', *name.split('/'))
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                f.seek(off)
                with open(dst, 'wb') as o:
                    o.write(f.read(n))
    json.dump(info, open(os.path.join(out, 'build.json'), 'w'), indent=2)

    py = [sys.executable]
    for b in info['binaries']:
        img = os.path.join(out, 'bin', b)
        a = os.path.join(out, 'analysis', b)
        subprocess.check_call(py + [os.path.join(HERE, 'strings.py'), img, '-o', a + '.strings.tsv'])
        subprocess.check_call(py + [os.path.join(HERE, 'rtti.py'), img, '-o', a + '.rtti.tsv'])
    with open(os.path.join(ROOT, 'vendor', 'current'), 'w') as f:
        f.write(build + '\n')
    print('vendor/%s: %d binaries' % (build, len(info['binaries'])))


if __name__ == '__main__':
    main()
