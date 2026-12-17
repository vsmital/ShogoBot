"""Minimal PE32/PE32+ reader (stdlib only), shared by the analysis tools.

Shogo's binaries are 32-bit (MSVC 5): no .pdata, so function bounds come from
Ghidra's export (vendor/<build>/analysis/<module>.functions.tsv) when present.
"""
import os
import re
import struct


class Section:
    def __init__(self, name, va, vsize, raw, rsize, flags):
        self.name, self.va, self.vsize, self.raw, self.rsize, self.flags = name, va, vsize, raw, rsize, flags

    def __contains__(self, rva):
        return self.va <= rva < self.va + max(self.vsize, self.rsize)

    @property
    def code(self):
        return bool(self.flags & 0x20000000)


class PE:
    def __init__(self, path):
        self.path = path
        with open(path, 'rb') as f:
            self.data = f.read()
        d = self.data
        pe = struct.unpack_from('<I', d, 0x3C)[0]
        if d[pe:pe + 4] != b'PE\0\0':
            raise ValueError('not a PE file')
        self.machine, nsec = struct.unpack_from('<HH', d, pe + 4)
        self.timestamp, = struct.unpack_from('<I', d, pe + 8)
        optsz, = struct.unpack_from('<H', d, pe + 20)
        opt = pe + 24
        magic, = struct.unpack_from('<H', d, opt)
        self.is64 = magic == 0x20B
        if magic not in (0x10B, 0x20B):
            raise ValueError('unknown optional header magic 0x%x' % magic)
        self.ptr = 8 if self.is64 else 4
        self.linker = '%d.%02d' % (d[opt + 2], d[opt + 3])
        self.entry, = struct.unpack_from('<I', d, opt + 16)
        if self.is64:
            self.base, = struct.unpack_from('<Q', d, opt + 24)
            dd = opt + 108
        else:
            self.base, = struct.unpack_from('<I', d, opt + 28)
            dd = opt + 92
        ndirs, = struct.unpack_from('<I', d, dd)
        self.dirs = [struct.unpack_from('<II', d, dd + 4 + 8 * i) for i in range(ndirs)]
        self.sections = []
        for i in range(nsec):
            o = opt + optsz + 40 * i
            name = d[o:o + 8].rstrip(b'\0').decode('latin1')
            vsize, va, rsize, raw = struct.unpack_from('<IIII', d, o + 8)
            flags, = struct.unpack_from('<I', d, o + 36)
            self.sections.append(Section(name, va, vsize, raw, rsize, flags))

    # --- addressing -------------------------------------------------------
    def section(self, name):
        return next(s for s in self.sections if s.name == name)

    def code_sections(self):
        return [s for s in self.sections if s.code]

    def section_of(self, rva):
        return next((s for s in self.sections if rva in s), None)

    def off(self, rva):
        s = self.section_of(rva)
        if s is None or rva - s.va >= s.rsize:
            return None
        return s.raw + rva - s.va

    def rva_of_va(self, va):
        return va - self.base

    def bytes(self, rva, n):
        o = self.off(rva)
        return None if o is None else self.data[o:o + n]

    def u32(self, rva):
        b = self.bytes(rva, 4)
        return None if b is None or len(b) < 4 else struct.unpack('<I', b)[0]

    def u64(self, rva):
        b = self.bytes(rva, 8)
        return None if b is None or len(b) < 8 else struct.unpack('<Q', b)[0]

    def uptr(self, rva):
        return self.u64(rva) if self.is64 else self.u32(rva)

    def cstr(self, rva, limit=512):
        b = self.bytes(rva, limit)
        return None if b is None else b.split(b'\0', 1)[0].decode('latin1')

    def section_bytes(self, s):
        return self.data[s.raw:s.raw + s.rsize]

    # --- directories ------------------------------------------------------
    def exports(self):
        """[(name or None, ordinal, rva)]"""
        rva, size = self.dirs[0]
        if not rva:
            return []
        b = self.bytes(rva, 40)
        _, _, _, _, _, obase, nfunc, nnames, afunc, anames, aords = struct.unpack('<IIHHIIIIIII', b)
        names = {}
        for i in range(nnames):
            names[struct.unpack('<H', self.bytes(aords + 2 * i, 2))[0]] = self.cstr(self.u32(anames + 4 * i))
        out = []
        for i in range(nfunc):
            f = self.u32(afunc + 4 * i)
            if f:
                out.append((names.get(i), obase + i, f))
        return out

    def imports(self):
        """{dll: [(name, iat_rva)]}"""
        rva, _ = self.dirs[1]
        out = {}
        while rva:
            desc = self.bytes(rva, 20)
            olt, _, _, name, iat = struct.unpack('<IIIII', desc)
            if not name:
                break
            dll = self.cstr(name)
            thunk = olt or iat
            entries = []
            i = 0
            top = 1 << (self.ptr * 8 - 1)
            while True:
                v = self.uptr(thunk + self.ptr * i)
                if not v:
                    break
                sym = '#%d' % (v & 0xFFFF) if v & top else self.cstr((v & 0x7FFFFFFF) + 2)
                entries.append((sym, iat + self.ptr * i))
                i += 1
            out[dll] = entries
            rva += 20
        return out

    def relocs(self):
        """Set of RVAs holding an absolute address (base relocations)."""
        rva, size = self.dirs[5] if len(self.dirs) > 5 else (0, 0)
        out = set()
        end = rva + size
        while rva and rva < end:
            page, bsize = struct.unpack('<II', self.bytes(rva, 8))
            if bsize < 8:
                break
            blk = self.bytes(rva + 8, bsize - 8)
            for i in range(0, len(blk), 2):
                e, = struct.unpack_from('<H', blk, i)
                if e >> 12 in (3, 10):
                    out.add(page + (e & 0xFFF))
            rva += bsize
        return out

    def codeview(self):
        """(pdb path, guid/signature hex, age) from the debug directory, or None."""
        if len(self.dirs) <= 6 or not self.dirs[6][0]:
            return None
        rva, size = self.dirs[6]
        for i in range(size // 28):
            ent = self.bytes(rva + 28 * i, 28)
            if ent is None:
                return None
            typ, _, rawrva, rawptr = struct.unpack_from('<IIII', ent, 12)
            if typ != 2:
                continue
            b = self.data[rawptr:rawptr + 24]
            if b[:4] == b'RSDS':
                return self.data[rawptr + 24:rawptr + 280].split(b'\0')[0].decode('latin1'), b[4:20].hex(), \
                    struct.unpack('<I', b[20:24])[0]
            if b[:4] == b'NB10':
                sig, age = struct.unpack('<II', b[8:16])
                return self.data[rawptr + 16:rawptr + 272].split(b'\0')[0].decode('latin1'), '%08x' % sig, age
        return None

    # --- functions --------------------------------------------------------
    def functions(self):
        """[(begin, end)] RVAs: .pdata on x64, Ghidra's export on x86 (empty if not imported yet)."""
        if self.is64:
            rva, size = self.dirs[3]
            return [struct.unpack('<II', self.bytes(rva + 12 * i, 8)) for i in range(size // 12)]
        tsv = self.analysis_file('functions.tsv')
        out = []
        if tsv and os.path.exists(tsv):
            for line in open(tsv, encoding='utf-8'):
                f = line.rstrip('\n').split('\t')
                out.append((int(f[0], 16), int(f[0], 16) + int(f[1])))
        return sorted(out)

    def function_extent(self, rva):
        for b, e in self.functions():
            if b <= rva < e:
                return b, e
        return None

    def analysis_file(self, suffix):
        """vendor/<build>/analysis/<module>.<suffix> for a binary inside vendor/<build>/bin/."""
        d = os.path.dirname(os.path.abspath(self.path))
        if os.path.basename(d) != 'bin':
            return None
        return os.path.join(os.path.dirname(d), 'analysis', '%s.%s' % (os.path.basename(self.path), suffix))

    # --- strings ----------------------------------------------------------
    def strings(self, minlen=5, sections=None):
        """Yield (rva, kind, text) for ASCII and UTF-16LE strings in data sections."""
        for s in self.sections:
            if sections is not None and s.name not in sections:
                continue
            if sections is None and (s.code or s.name in ('.reloc', '.rsrc')):
                continue
            blob = self.section_bytes(s)
            for m in re.finditer(rb'[\x20-\x7e\t]{%d,}' % minlen, blob):
                yield s.va + m.start(), 'a', m.group().decode('latin1')
            for m in re.finditer(rb'(?:[\x20-\x7e]\x00){%d,}' % minlen, blob):
                yield s.va + m.start(), 'w', m.group().decode('utf-16le')
