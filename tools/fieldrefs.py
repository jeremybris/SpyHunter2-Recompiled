"""Instructions in game code that use a register displacement. usage: fieldrefs.py <hex displacement> [w]  (w: 16 bit only)"""
import re,sys,capstone
d=open('assets/default.xbe','rb').read(); va,raw,n=0x11000,0x1000,0x287104
t=d[raw:raw+n]; md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
S=sorted({int(x,16) for x in re.findall(r'sub_([0-9A-F]{8})',open('generated/game/x86_func_mapping.cpp').read())})
v=int(sys.argv[1],16); w=len(sys.argv)>2
import bisect
S=[x for x in S if va<=x<va+n]
for i,s in enumerate(S):
    e=S[i+1] if i+1<len(S) else va+n
    b=t[s-va:e-va]
    if bytes([v]) not in b: continue
    for x in md.disasm(b,s):
        if re.search(r'\[e\w\w \+ 0x%x\]'%v,x.op_str) and (not w or 'word ptr' in x.op_str and 'dword' not in x.op_str and 'xmm' not in x.op_str): print('%X in %X: %s %s'%(x.address,s,x.mnemonic,x.op_str))
