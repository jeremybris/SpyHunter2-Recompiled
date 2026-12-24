import struct, sys, capstone
d = open(sys.argv[1], 'rb').read(); base = 0x10000
nsec, secoff = struct.unpack_from('<II', d, 0x11C); secs = []
for i in range(nsec):
    fl, va, vs, ro, rs, na = struct.unpack_from('<IIIIII', d, secoff - base + i * 0x38); secs.append((va, vs, ro, rs))
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
for a in sys.argv[2:]:
    va, n = (a.split(':') + ['0x60'])[:2]; va = int(va, 16); n = int(n, 16)
    for s in secs:
        if s[0] <= va < s[0] + s[1]:
            print('---- %X' % va)
            for ins in md.disasm(d[s[2] + va - s[0]: s[2] + va - s[0] + n], va):
                print('%06X %s %s' % (ins.address, ins.mnemonic, ins.op_str))
