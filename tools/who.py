"""Function (from the recompiler's list) holding each address, and its disassembly up to there.
usage: who.py <hex address> ..."""
import re,bisect,sys,glob
s=set()
for f in glob.glob('generated/game/x86_func_mapping.cpp'): s|={int(x,16) for x in re.findall(r'sub_([0-9A-F]{8})',open(f).read())}
s=sorted(s)
for a in sys.argv[1:]:
    v=int(a,16); i=bisect.bisect_right(s,v)-1; print(a,'in %X'%s[i],'next %X'%s[i+1])
