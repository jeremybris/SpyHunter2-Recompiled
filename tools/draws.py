"""Named vertex constants of chosen draws of an XBE_CAPTURE_ALL frame. usage: draws.py <frame.txt> <count,count> <first> <last>"""
import re,sys
f,cs,a,b=sys.argv[1],sys.argv[2].split(','),int(sys.argv[3]),int(sys.argv[4])
s=open(f,errors='replace').read()
for m in re.finditer(r'(?:^|\n)(\d{4}) draw[^\n]*? count (%s) [^\n]*((?:\n     [^\n]*)*)'%'|'.join(cs),s):
    c=dict(re.findall(r'\n     c(-?\d+) ([^\n]*)',m[3])); print(m[1],m[2],re.search('blend.*?zen',m[0])[0],re.findall('passed',''))
    for k in range(a,b): print('   c[%d]'%(k+96),c.get(str(k),'0'))
