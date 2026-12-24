"""Instructions of .text naming an address. usage: refs.py <hex address> [...]"""
import struct,sys,re,capstone
d=open('assets/default.xbe','rb').read(); md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
for a in sys.argv[1:]:
    v=struct.pack('<I',int(a,16)); print('==',a)
    for m in re.finditer(re.escape(v),d[0x1000:0x1000+0x287104]):
        o=m.start()
        for back in range(7,0,-1):
            ins=next(md.disasm(d[0x1000+o-back:0x1000+o+12],0x11000+o-back),None)
            if ins and ins.size>=back+4 and ('0x'+a.lower()) in ins.op_str: print('%X %s %s'%(ins.address,ins.mnemonic,ins.op_str)); break
