"""Combines the configs xbe_symbols writes with each XDK's signature set: for every name, which address each set
gives and whether by bytes (B) or by constants (c). usage: mergesyms.py <folder of <xdk>.toml/.log>"""
import re, sys, glob, os, collections
votes = collections.defaultdict(lambda: collections.defaultdict(list)); names = {}
for f in sorted(glob.glob(os.path.join(sys.argv[1], '*.toml'))):
    v = os.path.basename(f)[:-5]; log = open(f[:-5] + '.log', errors='replace').read()
    guess = set(re.findall(r'^\s+(\w+) found by constants', log, re.M))
    for m in re.finditer(r'^(\w+)\s*=\s*(0x[0-9A-Fa-f]+|0)\b', open(f).read(), re.M):
        if m[1] in ('title', 'entry', 'xdk', 'partitions'): continue
        names.setdefault(m[1], 0)
        a = int(m[2], 16)
        if a: votes[m[1]][a].append(v + ('c' if m[1] in guess else 'B'))
none = []
for n in sorted(names):
    if not votes[n]: none.append(n); continue
    r = sorted(votes[n].items(), key=lambda kv: (-sum(x[-1] == 'B' for x in kv[1]), -len(kv[1])))
    nb = sum(x[-1] == 'B' for x in r[0][1])
    tag = 'BYTES ' if nb and (len(r) == 1 or not any(x[-1] == 'B' for x in r[1][1])) else 'CHECK '
    print(tag, n, ' | '.join('%X %s' % (a, ' '.join(x[2:] if 0 else x for x in w[-4:]) + (' +%d' % (len(w) - 4) if len(w) > 4 else '')) for a, w in r[:3]))
print('NONE', len(none), ' '.join(none))
