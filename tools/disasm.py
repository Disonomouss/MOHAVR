"""Disassemble a window of the unwrapped exe around an address (capstone): python tools/disasm.py <exe> <va hex> [bytes before] [bytes after]"""
import struct
import sys

import capstone

path, va = sys.argv[1], int(sys.argv[2], 16)
before = int(sys.argv[3]) if len(sys.argv) > 3 else 48
after = int(sys.argv[4]) if len(sys.argv) > 4 else 96
data = open(path, 'rb').read()
pe = struct.unpack_from('<I', data, 0x3C)[0]
nsec = struct.unpack_from('<H', data, pe + 6)[0]
optsz = struct.unpack_from('<H', data, pe + 20)[0]
opt = pe + 24
base = struct.unpack_from('<I', data, opt + 28)[0]
for i in range(nsec):
    o = opt + optsz + 40 * i
    vsz, rva, rsz, raw = struct.unpack_from('<IIII', data, o + 8)
    if rva <= va - base < rva + max(vsz, rsz):
        break
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
# Find a start that decodes onto `va`: try offsets before it.
best = None
for back in range(before, before + 16):
    start = va - back
    code = data[raw + (start - base - rva): raw + (va + after - base - rva)]
    ins = list(md.disasm(code, start))
    if any(i.address == va for i in ins):
        best = ins
        break
for i in best or []:
    print('%s%08X  %-8s %s' % ('>' if i.address == va else ' ', i.address, i.mnemonic, i.op_str))
