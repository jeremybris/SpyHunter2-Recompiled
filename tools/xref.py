"""Finds a string in the XBE and the code that refers to it. usage: xref.py <xbe> <text | 0xVA>"""
import struct, sys
d = open(sys.argv[1], 'rb').read(); base = 0x10000
nsec, secoff = struct.unpack_from('<II', d, 0x11C); secs = []
for i in range(nsec):
    fl, va, vs, ro, rs, na = struct.unpack_from('<IIIIII', d, secoff - base + i * 0x38)
    secs.append((d[na - base:].split(b'\0')[0].decode(), va, vs, ro, rs))
def va_of(off):
    for n, va, vs, ro, rs in secs:
        if ro <= off < ro + rs: return va + off - ro
vas = []
if sys.argv[2].startswith('0x'): vas = [int(sys.argv[2], 16)]
else:
    key = sys.argv[2].encode(); o = d.find(key)
    while o >= 0:
        s = o
        while d[s - 1] >= 0x20: s -= 1
        vas.append(va_of(s)); print('string at %X: %r' % (va_of(s), d[s:d.find(b'\0', s)][:90])); o = d.find(key, o + 1)
for v in vas:
    pat = struct.pack('<I', v); o = d.find(pat)
    while o >= 0:
        a = va_of(o)
        if a: print('  ref to %X at %X: %s' % (v, a, d[o - 3:o + 4].hex()))
        o = d.find(pat, o + 1)
