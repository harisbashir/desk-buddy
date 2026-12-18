import sys
from PIL import Image, ImageDraw
# Draws the DeskYolk logo and writes deskyolk.png, deskyolk-512.png and deskyolk.ico.
# Usage: python3 make_logo.py [output dir]   (deskyolk.svg mirrors these shapes by hand)
out = sys.argv[1] if len(sys.argv) > 1 else "."
S = 4
def R(*v): return [x*S for x in v]
img = Image.new("RGBA", (256*S, 256*S), (0,0,0,0))
d = ImageDraw.Draw(img)
# tile: deep navy
d.rounded_rectangle(R(8,8,248,248), radius=52*S, fill="#1F2A44")
# desk
d.rounded_rectangle(R(24,186,232,202), radius=6*S, fill="#D99A5B")
d.rounded_rectangle(R(24,198,232,212), radius=6*S, fill="#B3743A")
# foot
d.polygon([(108*S,186*S),(148*S,186*S),(156*S,172*S),(100*S,172*S)], fill="#AAB6C8")
# shell
d.rounded_rectangle(R(44,58,212,178), radius=20*S, fill="#EEF2F7")
# screen
d.rounded_rectangle(R(57,71,199,165), radius=10*S, fill="#0E1726")
# egg white: soft blob from overlapping circles
W="#FFFFFF"
for c in [(108,118,30),(140,112,26),(146,132,22),(116,138,22),(96,128,20)]:
    x,y,r=c; d.ellipse(R(x-r,y-r,x+r,y+r), fill=W)
# yolk
d.ellipse(R(102,100,142,140), fill="#FFB400")
d.ellipse(R(108,106,140,138), fill="#FFC21A")
# highlight
d.ellipse(R(111,107,121,117), fill="#FFE7A0")
img.resize((256,256), Image.LANCZOS).save(out + "/deskyolk.png")
img.resize((512,512), Image.LANCZOS).save(out + "/deskyolk-512.png")
sizes = [16,20,24,32,40,48,64,128,256]
frames = [img.resize((s,s), Image.LANCZOS) for s in sizes]
frames[-1].save(out + "/deskyolk.ico", format="ICO", sizes=[(s,s) for s in sizes], append_images=frames[:-1])
