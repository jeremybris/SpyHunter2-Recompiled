"""Names the library functions an XBE's .XTLID table lists, from the ids in the SDK's signatures.
usage: xtlid.py [<xbe> [<game.toml>]]   prints id, address, the name(s) known for the id, and config/game.toml's name"""
import collections, glob, re, struct, sys
xbe = sys.argv[1] if len(sys.argv) > 1 else 'assets/default.xbe'
toml = sys.argv[2] if len(sys.argv) > 2 else 'config/game.toml'
d = open(xbe, 'rb').read(); base = struct.unpack_from('<I', d, 0x104)[0]
n, so = struct.unpack_from('<II', d, 0x11C)
for i in range(n):
    fl, va, vs, ro, rs, na = struct.unpack_from('<IIIIII', d, so - base + i * 0x38)
    if d[na - base:].split(b'\0')[0] == b'.XTLID': table = d[ro:ro + rs]
names = collections.defaultdict(lambda: collections.defaultdict(list))
for f in glob.glob('sdk/xdk/*/signatures.toml'):
    for m in re.finditer(r'^(\w+)\s*=.*?xtlid\s*=\s*(0x[0-9A-Fa-f]+|\d+)', open(f).read(), re.M):
        names[int(m.group(2), 0)][m.group(1)].append(f.replace('\\', '/').split('/')[-2])
have = {int(a, 16): k for k, a in re.findall(r'^(\w+)\s*=\s*(0x[0-9A-Fa-f]+)', open(toml).read(), re.M)}
for i in range(8, len(table) - 7, 8):
    id_, va = struct.unpack_from('<II', table, i)
    if not id_ and not va: continue
    known = ' '.join('%s(%s)' % (k, ','.join(sorted(v))) for k, v in names[id_].items())
    print('%06X %06X  %-60s %s' % (id_, va, known or '?', have.get(va, '-')))
