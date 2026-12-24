"""Lists functions in a library section of an XBE that config/game.toml does not name yet: start, size,
callers from game code, and the larger constants - the raw material for naming XDK functions by hand.
usage: libfuncs.py <xbe> <game.toml> <section> [--all]"""
import struct, sys, re, collections
import capstone
xbe, toml, sec = sys.argv[1:4]
d = open(xbe, 'rb').read()
base = struct.unpack_from('<I', d, 0x104)[0]
nsec, secoff = struct.unpack_from('<II', d, 0x11C)
secs = {}
for i in range(nsec):
    fl, va, vs, ro, rs, nameaddr = struct.unpack_from('<IIIIII', d, secoff - base + i * 0x38)
    n = d[nameaddr - base:].split(b'\0')[0].decode()
    secs[n] = (va, vs, ro, rs)
def rd(va, n):
    for s in secs.values():
        if s[0] <= va < s[0] + s[1]:
            o = va - s[0]
            return d[s[2] + o: s[2] + min(o + n, s[3])]
    return b''
named = {}
for m in re.finditer(r'^(\w+)\s*=\s*(0x[0-9A-Fa-f]+)', open(toml).read(), re.M):
    named[int(m.group(2), 16)] = m.group(1)
code = [".text", "D3D", "D3DX", "XGRPH", "DSOUND", "WMADEC", "BINK", "XPP"]
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
# call targets by scanning E8 rel32 everywhere (over-approximate, filtered by landing section)
callers = collections.defaultdict(set)
for n in code:
    if n not in secs: continue
    va, vs, ro, rs = secs[n]
    b = d[ro:ro + rs]
    for i in range(len(b) - 5):
        if b[i] in (0xE8, 0xE9):
            t = (va + i + 5 + struct.unpack_from('<i', b, i + 1)[0]) & 0xFFFFFFFF
            callers[t].add((n, va + i, b[i]))
va, vs, ro, rs = secs[sec]
starts = sorted(t for t in callers if va <= t < va + vs and any(c[2] == 0xE8 for c in callers[t]))
starts = sorted(set(starts) | {a for a in named if va <= a < va + vs})
for i, s in enumerate(starts):
    end = starts[i + 1] if i + 1 < len(starts) else va + vs
    if s in named and '--all' not in sys.argv: continue
    ks = []; ret = None; n = 0
    for ins in md.disasm(rd(s, end - s), s):
        n += 1
        if ins.mnemonic == 'ret': ret = ins.op_str or '0'
        for m in re.finditer(r'0x[0-9a-f]+', ins.op_str):
            v = int(m.group(0), 16)
            if v >= 0x100 and not (0x10000 <= v < 0x360000) and 'sp' not in ins.op_str: ks.append(v)
        if ins.mnemonic in ('int3',): break
    ext = sum(1 for c in callers[s] if c[0] == '.text')
    print('%06X %-40s len~%4X ret=%-4s text=%-3d lib=%-3d k=%s' % (s, named.get(s, ''), end - s, ret, ext,
          len(callers[s]) - ext, ' '.join('%X' % k for k in ks[:14])))
