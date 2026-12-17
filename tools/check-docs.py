#!/usr/bin/env python3
"""Check that relative Markdown links and backticked repo paths resolve.

    python tools/check-docs.py
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LINK = re.compile(r'\[[^\]]*\]\(([^)\s]+)\)')
CODE = re.compile(r'`[^`\n]*`')
PATH = re.compile(r'`((?:tools|Documentation|\.claude)/[\w./-]+)`')


def anchors(path):
    out = set()
    for line in open(path, encoding='utf-8'):
        if line.startswith('#'):
            t = line.lstrip('#').strip().lower()
            out.add(re.sub(r'[^\w\- ]', '', t).replace(' ', '-'))
    return out


def main():
    bad = 0
    for dp, dn, fn in os.walk(ROOT):
        dn[:] = [d for d in dn if d not in ('.git', 'vendor', 'build', 'out')]
        for f in fn:
            if not f.endswith('.md'):
                continue
            p = os.path.join(dp, f)
            text = open(p, encoding='utf-8').read()
            for m in LINK.finditer(CODE.sub('``', text)):
                t = m.group(1)
                if re.match(r'[a-z]+:', t):
                    continue
                file, _, frag = t.partition('#')
                q = os.path.normpath(os.path.join(dp, file)) if file else p
                if not os.path.exists(q):
                    print('%s: missing %s' % (os.path.relpath(p, ROOT), t))
                    bad += 1
                elif frag and q.endswith('.md') and frag not in anchors(q):
                    print('%s: no anchor %s' % (os.path.relpath(p, ROOT), t))
                    bad += 1
            for m in PATH.finditer(text):
                if not os.path.exists(os.path.join(ROOT, m.group(1).rstrip('/'))):
                    print('%s: missing path %s' % (os.path.relpath(p, ROOT), m.group(1)))
                    bad += 1
    print('%d problems' % bad)
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
