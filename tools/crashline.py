"""Source lines of the newest crash dump's host stack. usage: crashline.py"""
import struct,glob,os,subprocess
f=max(glob.glob('out/build/release/CrashDumps/*.dmp'),key=os.path.getmtime); d=open(f,'rb').read()
n,rva=struct.unpack_from('<II',d,8); st={}
for i in range(n):
    t,s,r=struct.unpack_from('<III',d,rva+i*12); st[t]=(s,r)
s,r=st[4]; mods=[]
for i in range(struct.unpack_from('<I',d,r)[0]):
    b,sz,_,_,nr=struct.unpack_from('<QIIII',d,r+4+i*108); l=struct.unpack_from('<I',d,nr)[0]
    mods.append((b,sz,d[nr+4:nr+4+l].decode('utf-16le')))
s,r=st[6]; tid=struct.unpack_from('<I',d,r)[0]; addr=struct.unpack_from('<Q',d,r+8+16)[0]; cs,cr=struct.unpack_from('<II',d,r+8+152)
rsp=struct.unpack_from('<Q',d,cr+0x98)[0]
A=[addr]
s,r=st[3]
for i in range(struct.unpack_from('<I',d,r)[0]):
    o=r+4+i*48; t=struct.unpack_from('<I',d,o)[0]; base,sz,sr=struct.unpack_from('<QII',d,o+24)
    if t==tid:
        for p in range(max(rsp,base),min(base+sz,rsp+0x600),8): A.append(struct.unpack_from('<Q',d,sr+p-base)[0])
print(f)
for a in A:
    for b,sz,nm in mods:
        if b<=a<b+sz and 'SpyHunter' in nm:
            o=subprocess.run(['C:/Program Files/LLVM/bin/llvm-symbolizer','--relative-address','-e',nm,hex(a-b)],capture_output=True,text=True).stdout.split('\n')
            print(hex(a-b),os.path.basename(nm),' | '.join(x.split('Xbox/')[-1].split('Xbox\\')[-1] for x in o[:6] if x))
