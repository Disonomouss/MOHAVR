"""The game's imports by name: each one's IAT slot and the code that uses it.

    python tools/pe_imports.py work/MOHA.exe.unpacked.exe GetFocus GetForegroundWindow ...
    python tools/pe_imports.py work/MOHA.exe.unpacked.exe --dll user32      # every import from one DLL

Per import: the DLL, the IAT slot's address, and each place in .text that holds the slot's address (the two bytes before
it: FF 15 = call [slot], 8B 35 / 8B 3D / 8B 1D / A1 = the pointer loaded into a register for later calls). No PE library
needed. Addresses are for the unwrapped exe; ENGINE-NOTES 1 pins the build.
"""
import struct
import sys


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    path, names = argv[0], argv[1:]
    dll_only = None
    if names[0] == '--dll':
        dll_only = names[1].lower()
        names = []
    data = open(path, 'rb').read()
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    nsec = struct.unpack_from('<H', data, pe + 6)[0]
    optsz = struct.unpack_from('<H', data, pe + 20)[0]
    opt = pe + 24
    base = struct.unpack_from('<I', data, opt + 28)[0]
    imp_rva = struct.unpack_from('<I', data, opt + 96 + 8)[0]
    secs = []
    for i in range(nsec):
        o = opt + optsz + 40 * i
        name = data[o:o + 8].rstrip(b'\0').decode('latin1')
        vsz, va, rsz, raw = struct.unpack_from('<IIII', data, o + 8)
        secs.append((name, va, max(vsz, rsz), raw, rsz))

    def off(rva):
        for _, va, sz, raw, rsz in secs:
            if va <= rva < va + sz:
                return raw + (rva - va)
        raise ValueError('rva %x' % rva)

    def cstr(o):
        return data[o:data.index(b'\0', o)].decode('latin1')

    slots = {}
    d = off(imp_rva)
    while True:
        oft, _, _, name_rva, ft = struct.unpack_from('<IIIII', data, d)
        if not name_rva:
            break
        dll = cstr(off(name_rva))
        t = off(oft or ft)
        i = 0
        while True:
            v = struct.unpack_from('<I', data, t + 4 * i)[0]
            if not v:
                break
            if not v & 0x80000000:
                fn = cstr(off(v) + 2)
                if fn in names or (dll_only and dll.lower().startswith(dll_only)):
                    slots[fn] = (dll, base + ft + 4 * i)
            i += 1
        d += 20
    text = next(s for s in secs if s[0].startswith('.text'))
    t = data[text[3]:text[3] + text[4]]
    va0 = base + text[1]
    for fn in (names or sorted(slots)):
        if fn not in slots:
            print('%-24s not imported' % fn)
            continue
        dll, slot = slots[fn]
        pat = struct.pack('<I', slot)
        hits = []
        i = t.find(pat)
        while i >= 0:
            hits.append('%08X(%s)' % (va0 + i - 2, t[i - 2:i].hex()))
            i = t.find(pat, i + 1)
        print('%-24s %-12s slot 0x%08X  %d use(s): %s' % (fn, dll, slot, len(hits), ' '.join(hits[:16]) + (' ...' if len(hits) > 16 else '')))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
