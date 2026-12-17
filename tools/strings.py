#!/usr/bin/env python3
"""Dump strings with their RVAs, optionally filtered.

    tools/strings.py vendor/<build>/Turok2.exe [-g REGEX] [-o strings.tsv]
"""
import argparse
import re
import sys

from pe import PE


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('exe')
    ap.add_argument('-g', '--grep')
    ap.add_argument('-n', '--min', type=int, default=5)
    ap.add_argument('-o', '--out')
    a = ap.parse_args()
    pat = re.compile(a.grep) if a.grep else None
    out = open(a.out, 'w', encoding='utf-8') if a.out else sys.stdout
    for rva, kind, text in PE(a.exe).strings(a.min):
        if pat is None or pat.search(text):
            out.write('0x%x\t%s\t%s\n' % (rva, kind, text.replace('\t', '\\t')))


if __name__ == '__main__':
    main()
