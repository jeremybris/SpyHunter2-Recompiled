"""Guest memory of the last capture. usage: gmem.py <hex address> [dwords] [-s]  (-s: as text)"""
import struct,glob,sys
d=sorted(glob.glob('out/build/release/capture/*/'))[-1]
b=open(d+'memory.bin','rb').read()
R=[tuple(int(x,16) for x in l.split()) for l in open(d+'memory.txt').read().splitlines()[1:] if l.strip()]
def rd(a,n):
    for s,k,o in R:
        if s<=a<s+k: return b[o+a-s:o+a-s+min(n,s+k-a)]
    return bytes(n)
def u(a): return struct.unpack('<I',rd(a,4).ljust(4,b'\0'))[0]
def st(a,n=64): return rd(a,n).split(b'\0')[0].decode('latin1')
if __name__=='__main__':
    a=int(sys.argv[1],16); n=int(sys.argv[2]) if len(sys.argv)>2 and sys.argv[2]!='-s' else 16
    if '-s' in sys.argv: print(repr(rd(a,n*4)))
    else:
        for i in range(0,n,4): print('%08X '%(a+i*4),' '.join('%08X'%u(a+i*4+j*4) for j in range(4)), ' '.join('%.4g'%struct.unpack('<f',rd(a+i*4+j*4,4).ljust(4,b'\0'))[0] for j in range(4)))
