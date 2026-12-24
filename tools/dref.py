# every instruction naming a global address. usage: dref.py <va> [w] (w: writes only)
import struct,sys
from capstone import *
d=open('assets/default.xbe','rb').read()
base,=struct.unpack_from('<I',d,0x104); n,=struct.unpack_from('<I',d,0x11c); sh,=struct.unpack_from('<I',d,0x120)
S=[struct.unpack_from('<5I',d,sh-base+i*56) for i in range(n)]
md=Cs(CS_ARCH_X86,CS_MODE_32)
a=int(sys.argv[1],16); pat=struct.pack('<I',a)
for f,v,vs,r,rs in S:
    if not f&4: continue
    o=r-1
    while (o:=d.find(pat,o+1,r+rs))>=0:
        for back in range(1,8):
            i=next(md.disasm(d[o-back:o-back+15],v+o-back-r),None)
            if i and i.size>=back+4 and hex(a) in i.op_str and i.bytes[0] not in(0,):
                best=i
                if i.mnemonic in('mov','fld','fild','fst','fstp','fistp','push','cmp','fmul','fdiv','imul','lea','fcomp','fidiv','fimul','sub','add','movss'): break
        else: continue
        w=best.op_str.split(',')[0].find('[0x')>=0 and best.mnemonic in('mov','fstp','fst','fistp','movss')
        if len(sys.argv)<3 or w: print(f'{best.address:X} {best.mnemonic} {best.op_str}')
