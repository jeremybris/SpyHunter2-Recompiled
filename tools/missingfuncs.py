"""Pointers to code, in the data sections and as push/mov immediates in the code, that the recompiler has no function for.
usage: missingfuncs.py   (after a build; prints address, where it is referred from, and its first instructions)"""
import struct,re,glob,capstone,bisect,sys
d=open('assets/default.xbe','rb').read(); base=0x10000
n,so=struct.unpack_from('<II',d,0x11C); S={}
for i in range(n):
    fl,va,vs,ro,rs,na=struct.unpack_from('<IIIIII',d,so-base+i*0x38); S[d[na-base:].split(b'\0')[0].decode()]=(va,vs,ro,rs)
funcs=set()
for f in glob.glob('generated/game/x86_func_mapping.cpp'): funcs|={int(x,16) for x in re.findall(r'sub_([0-9A-F]{8})',open(f).read())}
F=sorted(funcs); md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
code=[S[k] for k in ('.text','XMV','D3D','XGRPH','DSOUND','XPP')]
def off(v):
    for va,vs,ro,rs in code:
        if va<=v<va+rs: return ro+v-va
cand={}
def add(v,frm):
    o=off(v)
    if o and v not in funcs: cand.setdefault(v,[]).append(frm)
for k in ('.rdata','.data'):
    va,vs,ro,rs=S[k]
    for i in range(0,rs-3,4): add(struct.unpack_from('<I',d,ro+i)[0],'%s:%X'%(k,va+i))
md.skipdata=True
for i,f in enumerate(F):  # each known function's own instructions
    o=off(f)
    if not o: continue
    end=F[i+1] if i+1<len(F) else f+0x400
    for (ad,sz,mn,op) in md.disasm_lite(d[o:o+min(end-f,0x4000)],f):
        if mn in('push','mov') and '0x' in op:
            m=re.search(r'(?:^|, )0x([0-9a-f]+)$',op)
            if m: add(int(m.group(1),16),'code:%X'%ad)
for v in sorted(cand):
    o=off(v); prev=d[o-1]
    # a function starts after a return, a jump or padding, never inside another instruction stream
    fromcode=any(x.startswith('code') for x in cand[v])
    if not fromcode and not(prev in(0xC3,0xCC,0x90) or d[o-3]==0xC2 or d[o-5]==0xE9 or d[o-2]==0xEB): continue
    ins=list(md.disasm(d[o:o+24],v))[:4]
    if len(ins)<2 or ins[0].mnemonic in('int3','.byte','nop'): continue
    print('%X  %s  | %s'%(v,','.join(cand[v][:3]),' ; '.join(x.mnemonic+' '+x.op_str for x in ins)))
