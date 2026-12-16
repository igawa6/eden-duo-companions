# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
import os as _os
_R = _os.environ.get('RTDX_ROOT', '.')
_HERE = _os.path.dirname(_os.path.abspath(__file__))
import random, math, sys
from PIL import Image, ImageDraw, ImageFilter, ImageChops
OUT=sys.argv[1]
random.seed(7)
PAPER=(245,239,223)
THEMES={
 'home':  [(150,200,222),(186,216,160),(240,196,140),(230,170,190)],
 'plains':[(196,222,150),(240,220,140),(170,210,200),(230,200,160)],
 'forest':[(150,200,130),(110,170,120),(200,220,150),(170,200,170)],
 'water': [(130,185,225),(150,210,225),(120,160,210),(190,225,230)],
 'cave':  [(170,150,200),(150,160,190),(200,180,210),(140,170,180)],
 'mount': [(210,185,140),(190,170,150),(220,205,170),(170,190,170)],
 'fire':  [(240,160,120),(235,190,130),(220,140,130),(245,210,160)],
 'ice':   [(190,220,240),(210,230,245),(170,200,230),(225,235,245)],
 'sky':   [(200,180,230),(170,200,240),(240,200,220),(190,220,240)],
}
W,H=620,540
def blob(base, col, cx, cy, r, alpha):
    for layer in range(3):
        lay=Image.new('L',(W,H),0); d=ImageDraw.Draw(lay)
        pts=[]; n=40
        ph=random.random()*6.28
        for i in range(n):
            a=2*math.pi*i/n+ph; rr=r*(0.86+0.14*math.sin(3*a+ph)+0.06*math.sin(7*a))*(1-layer*0.18)
            pts.append((cx+rr*math.cos(a)+random.uniform(-8,8), cy+rr*0.78*math.sin(a)+random.uniform(-8,8)))
        d.polygon(pts, fill=255)
        soft=lay.filter(ImageFilter.GaussianBlur(8+layer*3))
        wide=lay.filter(ImageFilter.GaussianBlur(26))
        edge=ImageChops.subtract(soft, wide)            # pigment pooling at the rim
        a=ImageChops.add(soft.point(lambda v:v*alpha//255//2), edge.point(lambda v:v*alpha//255))
        c=Image.new('RGBA',(W,H),col+(0,)); c.putalpha(a)
        base.alpha_composite(c)
def paper_grain(img):
    noise=Image.effect_noise((W,H),10).convert('L')
    grain=Image.merge('RGBA',[noise,noise,noise,Image.new('L',(W,H),8)])
    img.alpha_composite(grain)
for name,cols in THEMES.items():
    img=Image.new('RGBA',(W,H),PAPER+(255,))
    spots=[(0.15,0.12,0.55),(0.88,0.3,0.5),(0.5,1.02,0.65),(0.72,0.72,0.3),(0.05,0.7,0.35),(0.45,0.35,0.25)]
    for k,(fx,fy,fr) in enumerate(spots):
        blob(img, cols[k%len(cols)], fx*W, fy*H, fr*W*0.55, 150 if k<3 else 110)
    paper_grain(img)
    img.convert('RGB').quantize(96,method=Image.MEDIANCUT,dither=Image.Dither.NONE).save(f'{OUT}/bg_{name}.png', optimize=True)
# 9-slice panels (supersampled for smooth corners)
def rounded(path, size, radius, fill, border=None, bw=0, ss=4):
    S=size*ss; im=Image.new('RGBA',(S,S),(0,0,0,0)); d=ImageDraw.Draw(im)
    if border:
        d.rounded_rectangle([0,0,S-1,S-1], radius*ss, fill=border)
        d.rounded_rectangle([bw*ss,bw*ss,S-1-bw*ss,S-1-bw*ss], (radius-bw)*ss, fill=fill)
    else:
        d.rounded_rectangle([0,0,S-1,S-1], radius*ss, fill=fill)
    im.resize((size,size),Image.LANCZOS).save(f'{OUT}/{path}', optimize=True)
NAVY=(36,56,90,240); CREAM=(255,252,243,235); TAN=(217,204,174,255)
rounded('card.png',96,22,CREAM,TAN,3)
rounded('card_sel.png',96,22,(252,231,200,245),(229,138,58,255),5)
rounded('head.png',96,26,NAVY,(245,239,223,255),4)
rounded('btn.png',96,30,(255,252,243,240),(185,168,127,255),3)
rounded('btn_navy.png',96,30,(36,50,74,255),(36,50,74,255),3)
rounded('pill_green.png',96,34,(214,232,196,255))
rounded('pill_orange.png',96,34,(252,231,200,255))
rounded('pill_gold.png',96,34,(243,181,98,255))
rounded('pill_gray.png',96,34,(230,220,196,255))
rounded('cell.png',96,18,(251,247,236,240),(224,211,181,255),2)
rounded('cell_on.png',96,18,(228,241,216,245),(150,188,128,255),2)
# exploring-bar outline: navy rim with a thin cream line inside, clear centre
def ring(path,size=96,radius=28,ss=4):
    S=size*ss; im=Image.new('RGBA',(S,S),(0,0,0,0)); d=ImageDraw.Draw(im)
    d.rounded_rectangle([0,0,S-1,S-1],radius*ss,fill=(36,50,74,255))
    d.rounded_rectangle([5*ss,5*ss,S-1-5*ss,S-1-5*ss],(radius-5)*ss,fill=(255,252,243,255))
    d.rounded_rectangle([7*ss,7*ss,S-1-7*ss,S-1-7*ss],(radius-7)*ss,fill=(0,0,0,0))
    im.resize((size,size),Image.LANCZOS).save(f'{OUT}/{path}', optimize=True)
ring('ring.png')
# circle for placeholder portraits (white; tinted per type)
S=512; im=Image.new('RGBA',(S,S),(0,0,0,0)); d=ImageDraw.Draw(im)
d.ellipse([8,8,S-8,S-8],fill=(255,255,255,255))
hl=Image.new('RGBA',(S,S),(0,0,0,0)); dh=ImageDraw.Draw(hl); dh.ellipse([90,70,300,250],fill=(255,255,255,90)); hl=hl.filter(ImageFilter.GaussianBlur(30))
ring=Image.new('RGBA',(S,S),(0,0,0,0)); dr=ImageDraw.Draw(ring); dr.ellipse([8,8,S-8,S-8],outline=(255,255,255,255),width=22)
im=im.resize((128,128),Image.LANCZOS); im.save(f'{OUT}/disc.png',optimize=True)
# checkboxes
def box(path,on):
    S=384; im=Image.new('RGBA',(S,S),(0,0,0,0)); d=ImageDraw.Draw(im)
    if on:
        d.rounded_rectangle([12,12,S-12,S-12],70,fill=(94,154,75,255))
        d.line([(95,200),(165,270),(295,120)],fill=(255,255,255,255),width=44,joint='curve')
        for p in [(95,200),(165,270),(295,120)]:
            d.ellipse([p[0]-22,p[1]-22,p[0]+22,p[1]+22],fill=(255,255,255,255))
    else:
        d.rounded_rectangle([12,12,S-12,S-12],70,fill=(255,252,243,255),outline=(36,50,74,255),width=24)
    im.resize((96,96),Image.LANCZOS).save(f'{OUT}/{path}',optimize=True)
box('box_off.png',False); box('box_on.png',True)
# chevrons
def chev(path,left):
    S=256; im=Image.new('RGBA',(S,S),(0,0,0,0)); d=ImageDraw.Draw(im)
    pts=[(170,40),(80,128),(170,216)] if left else [(86,40),(176,128),(86,216)]
    d.line(pts,fill=(255,255,255,255),width=40,joint='curve')
    for p in pts: d.ellipse([p[0]-20,p[1]-20,p[0]+20,p[1]+20],fill=(255,255,255,255))
    im.resize((64,64),Image.LANCZOS).save(f'{OUT}/{path}',optimize=True)
chev('chev_l.png',True); chev('chev_r.png',False)
# small dot (owned indicator) and star
def dot(path,fill,outline=None):
    S=256; im=Image.new('RGBA',(S,S),(0,0,0,0)); d=ImageDraw.Draw(im)
    if outline: d.ellipse([20,20,S-20,S-20],outline=outline,width=30)
    else: d.ellipse([20,20,S-20,S-20],fill=fill)
    im.resize((40,40),Image.LANCZOS).save(f'{OUT}/{path}',optimize=True)
dot('dot_on.png',(94,154,75,255)); dot('dot_off.png',None,(154,138,102,255))
print('ok')
# home screen: dialogue box (navy rim like the game's text boxes) and a soft shadow plate
rounded('dialog.png',96,28,(255,252,243,248),(36,56,90,255),5)
rounded('shadow.png',96,30,(60,50,30,40))

# Check mark badge for claimed Wonder Mail rows (green disc, white ring, white tick)
S = 8; n = 64 * S
im = Image.new('RGBA', (n, n), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
d.ellipse((4 * S, 4 * S, 60 * S, 60 * S), fill=(255, 252, 243, 255)); d.ellipse((9 * S, 9 * S, 55 * S, 55 * S), fill=(62, 122, 22, 255))
d.line([(19 * S, 33 * S), (28 * S, 42 * S), (46 * S, 23 * S)], fill=(255, 255, 255, 255), width=7 * S, joint='curve')
for p in [(19, 33), (46, 23)]:
    d.ellipse(((p[0] - 3.5) * S, (p[1] - 3.5) * S, (p[0] + 3.5) * S, (p[1] + 3.5) * S), fill=(255, 255, 255, 255))
im.resize((64, 64), Image.LANCZOS).save(f'{OUT}/chk.png', optimize=True)
