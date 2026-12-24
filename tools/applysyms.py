"""Writes analysis/syms.txt (mergesyms.py) into config/game.toml: fills or corrects names that exact bytes settle."""
import re
t=open('config/game.toml').read(); add=[]
for l in open('analysis/syms.txt'):
    p=l.split()
    if p[0]=='NONE': continue
    n,a=p[1],p[2]
    if n=='XInputGetCapabilities': continue
    m=re.search(r'^%s\s*=\s*(\S+)'%n,t,re.M)
    if not m: add.append((n,a)); continue
    if int(m[1],16)!=int(a,16):
        print(n,m[1],'->',a)
        t=t[:m.start(1)]+'0x'+a+t[m.end(1):]
print('absent from config:',add)
open('config/game.toml','w',newline='\n').write(t)
