"""Contact sheets of tools/levels.sh runs. usage: sweep_sheet.py <out.png> <level> [level ...]"""
import sys,os
from PIL import Image,ImageDraw
N=sys.argv[2:]; o=Image.new('RGB',(1500,250*((len(N)+1)//2)))
for i,n in enumerate(N):
    p=f'analysis/{n}.png'; x,y=(i%2)*750,(i//2)*250
    if not os.path.exists(p): print('missing',n); continue
    o.paste(Image.open(p).convert('RGB').resize((750,250)),(x,y)); ImageDraw.Draw(o).text((x+4,y+4),n,fill=(255,255,0))
o.save(sys.argv[1])
