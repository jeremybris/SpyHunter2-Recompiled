"""Joins captured frames into one contact sheet. usage: sheet.py <out.png> <frame.png>..."""
import sys
from PIL import Image
ims = [Image.open(p).convert('RGB').resize((640, 480)) for p in sys.argv[2:]]
cols = min(3, len(ims)); rows = (len(ims) + cols - 1) // cols
s = Image.new('RGB', (640 * cols, 480 * rows))
for k, im in enumerate(ims): s.paste(im, (640 * (k % cols), 480 * (k // cols)))
s.save(sys.argv[1])
