# strings of the xbe matching a pattern, with the code that refers to them. usage: strs.py <regex>
import re,struct,sys
d=open('assets/default.xbe','rb').read()
base,=struct.unpack_from('<I',d,0x104); n,=struct.unpack_from('<I',d,0x11c); sh,=struct.unpack_from('<I',d,0x120)
S=[struct.unpack_from('<5I',d,sh-base+i*56) for i in range(n)]
def va(o):
    for f,v,vs,r,rs in S:
        if r<=o<r+rs: return v+o-r
for m in re.finditer(rb'[\x20-\x7e]{3,}',d):
    if not re.search(sys.argv[1].encode(),m[0],re.I): continue
    v=va(m.start())
    if v is None: continue
    refs=[hex(va(x.start()) or 0) for x in re.finditer(re.escape(struct.pack('<I',v)),d)]
    print(hex(v),m[0][:70].decode(),refs[:8])
