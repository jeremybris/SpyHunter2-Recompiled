"""Vertex constants two captured draws were made with. usage: constdiff.py <frame.txt> <draw> <frame.txt> <draw>"""
import re,sys
def load(f,n):
    st={}
    for l in open(f,errors='replace'):
        m=re.match(r'^(\d{4}) draw',l)
        if m and int(m[1])>n: break
        if m: st=dict(st) 
        m=re.match(r'^     c(-?\d+) (.*)',l)
        if m: st[int(m[1])]=m[2]
    return st
a=load(sys.argv[1],int(sys.argv[2])); b=load(sys.argv[3],int(sys.argv[4]))
for k in sorted(set(a)|set(b)):
    if a.get(k)!=b.get(k) and k<0: print('c%d (index %d)'%(k,k+96),'|',a.get(k),'|',b.get(k))
