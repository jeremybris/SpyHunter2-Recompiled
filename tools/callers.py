"""Lists the call sites of a function in the XBE's .text. usage: callers.py <xbe> <0xVA>..."""
import struct, sys
d = open(sys.argv[1], 'rb').read(); t = d[0x1000:0x1000 + 0x287104]
for a in sys.argv[2:]:
    va = int(a, 16); out = []
    for i in range(len(t) - 5):
        if t[i] in (0xE8, 0xE9) and (0x11000 + i + 5 + struct.unpack_from('<i', t, i + 1)[0]) & 0xFFFFFFFF == va: out.append('%X' % (0x11000 + i))
    print('%X: %d callers: %s' % (va, len(out), ' '.join(out[:40])))
