"""Original fallback artwork for the 1240 x 1080 lower display."""
from functools import lru_cache
from math import cos, sin, pi
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

W, H = 1240, 1080
GOLD, CREAM, INK = '#ffca29', '#fff3d3', '#29150f'
RUST, PAPER, MINT, FADE = '#80351b', '#ffe1a0', '#bbef79', '#f7c58b'
ORANGE, DARK = '#ff8223', '#482016'
FONTS = Path('C:/Windows/Fonts')
FIELD = ['Map', 'Stories', 'Characters', 'Skills', 'Items', 'Community']
BATTLE = ['HUD', 'Attacks', 'Support', 'Transform', 'Items', 'Stats']
CREW = ['Goku', 'Vegeta', 'Gohan', 'Piccolo', 'Krillin', 'Trunks']
COLORS = ['#db5526','#285087','#784493','#428454','#c05c1e','#6960a9']


@lru_cache(None)
def font(size, kind):
    name = ['segoeuib.ttf', 'impact.ttf', 'seguibli.ttf', 'seguisb.ttf'][kind]
    if not (FONTS / name).exists():  # local test builds off Windows only; releases are built on Windows
        return ImageFont.truetype('DejaVuSans-Bold.ttf', size)
    return ImageFont.truetype(str(FONTS / name), size)


def canvas(w, h, color=None):
    return Image.new('RGBA', (w, h), color)


def txt(im, x, y, s, size=34, color=CREAM, align='l', kind=0, width=1150, edge=0):
    d = ImageDraw.Draw(im)
    s = str(s)
    while d.textlength(s, font=font(size, kind)) > width and size > 14:
        size -= 1
    d.text((x,y), s, font=font(size, kind), anchor=align+'m', fill=color,
           stroke_width=edge, stroke_fill=INK)


def box(im, x,y,w,h, fill=DARK, line='#d77b30', cut=13, border=3):
    d = ImageDraw.Draw(im)
    p = [(x+cut,y),(x+w-1,y),(x+w-cut-1,y+h-1),(x,y+h-1)]
    d.polygon(p,fill)
    if border:
        d.line(p+[p[0]],line,border,joint='curve')


def pill(im,x,y,w,h,label,active=False,sz=31):
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((x,y,x+w-1,y+h-1), h//2, GOLD if active else INK,
                        '#fff0a1' if active else '#dc8743',3)
    txt(im,x+w//2,y+h//2-2,label,sz,INK if active else CREAM,'m',0,w-28)


def star(d,x,y,r,fill):
    pts = [(x+cos(pi*i/5-pi/2)*r*(.44 if i%2 else 1),
            y+sin(pi*i/5-pi/2)*r*(.44 if i%2 else 1)) for i in range(10)]
    d.polygon(pts, fill)


def medal(im,x,y,r,letter=None,fill=ORANGE,active=False):
    d=ImageDraw.Draw(im)
    for rad,c in [(r,INK),(r-4,GOLD if active else PAPER),(r-8,INK),(r-11,fill)]:
        d.ellipse((x-rad,y-rad,x+rad,y+rad),c)
    if letter is None:
        star(d,x,y,r*.60,'#ae2b14')
        d.arc((x-r+14,y-r+14,x+r-14,y+r-14),210,295,CREAM,3)
    else:
        txt(im,x,y-1,letter,int(r*.86),CREAM,'m',2,int(r*1.42),2)
    if active:
        for a,b in [(1,0),(-1,0),(0,1),(0,-1)]:
            d.line((x+a*(r-6),y+b*(r-6),x+a*(r+9),y+b*(r+9)),GOLD,5)


def icon(im,name,x,y,c):
    d=ImageDraw.Draw(im)
    def line(*p):
        d.line([(x+a,y+b) for a,b in p],c,5,joint='curve')
    def ring(a,b,r):
        d.ellipse((x+a-r,y+b-r,x+a+r,y+b+r),outline=c,width=4)
    if name in ('Map','HUD'):
        ring(0,0,23)
        for a,b in [(0,1),(0,-1),(-1,0),(1,0)]:
            line((a*15,b*15),(a*29,b*29))
        d.polygon([(x-7,y+8),(x+8,y-11),(x+4,y+9)],c)
    elif name=='Stories':
        line((-21,-21),(17,-21),(17,19),(-21,19),(-21,-21))
        line((-12,-21),(-12,18));line((-4,-9),(9,-9));line((-4,1),(9,1))
    elif name in ('Characters','Support'):
        ring(0,-12,10);line((-19,18),(-15,7),(0,2),(15,7),(19,18),(-19,18))
    elif name in ('Skills','Attacks','Transform'):
        d.polygon([(x+2,y-25),(x-21,y+5),(x-3,y+5),(x-11,y+25),
                   (x+22,y-8),(x+5,y-8),(x+15,y-25)],c)
    elif name=='Items':
        line((-9,-21),(9,-21),(9,-12),(17,-4),(17,20),(-17,20),(-17,-4),(-9,-12),(-9,-21))
        line((-8,6),(8,6));line((0,-2),(0,14))
    elif name=='Stats':
        for i in range(3):
            d.rectangle((x-22+i*17,y-i*10,x-12+i*17,y+20),c)
    else:
        for a,b in [(0,-17),(-18,14),(18,14)]:
            ring(a,b,9)
        line((-4,-8),(-13,6));line((4,-8),(13,6));line((-9,14),(9,14))


@lru_cache(None)
def background(style):
    colors={'amber':('#dc581d','#e86a20'),'paper':('#ffd98b','#ffe4a5'),
            'green':('#123f38','#174b42'),'battle':('#ad371a','#bf431c')}
    base,ray=colors[style]
    im=canvas(W,H,base)
    d=ImageDraw.Draw(im)
    for i in range(46):
        a=i*2*pi/46
        d.polygon([(530,465)]+[(530+1300*cos(b),465+1300*sin(b)) for b in (a,a+.065)],ray)
    for i in range(0,1240,16):
        for j in range(0,1080,16):
            if (i+j)%32==0 and (i+j<490 or i+j>1710):
                d.ellipse((i,j,i+3,j+3),base)
    for x,y in [(-22,112),(1076,887)]:
        for dx,dy,r in [(0,0,43),(61,-10,57),(131,15,27),(191,13,15)]:
            d.ellipse((x+dx-r,y+dy-r,x+dx+r,y+dy+r),PAPER)
        d.rectangle((x-22,y+12,x+210,y+33),PAPER)
    return im


def shell(title,tab,style='amber',battle=False):
    im=background(style).copy()
    d=ImageDraw.Draw(im)
    d.polygon([(0,0),(1240,0),(1240,108),(570,106),(24,137),(173,112),(0,119)],INK)
    d.polygon([(0,129),(533,104),(84,137),(182,123),(0,142)],INK)
    medal(im,65,61,45,active=True)
    txt(im,129,52,title.upper(),64,ORANGE,kind=2,width=610,edge=2)
    d.rectangle((0,923,W,H),INK)
    d.rectangle((0,923,W,929),GOLD)
    for i,label in enumerate(BATTLE if battle else FIELD):
        x=8+i*204
        active=i==tab
        box(im,x,938,202,134,'#853014' if active else '#402013',
            GOLD if active else '#64321a',9,4 if active else 2)
        if active:
            d.polygon([(x+48,938),(x+154,938),(x+101,950)],GOLD)
        icon(im,label,x+101,985,GOLD if active else FADE)
        txt(im,x+101,1035,label,31,GOLD if active else CREAM,'m',2,183,1)
    return im


def mountains():
    """Original schematic for Area03. Centre at world zero, 70 px per km."""
    im=canvas(600,600,'#0d2a29')
    d=ImageDraw.Draw(im)
    for i in range(20,600,70):
        d.line((i,0,i,600),'#1b403b',2)
        d.line((0,i,600,i),'#1b403b',2)
    # Rounded layers of foothills around two valleys. These indicate general
    # geography only. They are not collision boundaries or navigable paths.
    rim=[(79,345),(101,278),(146,192),(215,112),(303,60),(380,63),
         (453,109),(464,210),(420,281),(516,364),(473,523),(385,553),
         (251,528),(177,539),(116,464)]
    d.polygon(rim,'#235644')
    d.line(rim+[rim[0]],'#508263',4,joint='curve')
    for x,y,r in [(210,390,120),(320,434,109),(376,343,92),(194,266,82),
                  (289,219,110),(357,156,83),(426,419,57)]:
        d.ellipse((x-r,y-r,x+r,y+r),'#346747')
        d.ellipse((x-r+13,y-r+13,x+r-13,y+r-13),'#41784d')
    # City approach, main valley and watercourse, simplified to their major bends.
    roads=[[(337,80),(327,123),(354,171),(322,220),(326,294),(401,331),(451,404)],
           [(351,167),(274,204),(197,274),(106,321)],
           [(165,298),(199,353),(275,387),(293,491),(344,492),(355,465),(440,415)]]
    for path in roads:
        d.line(path,'#706445',10,joint='curve')
        d.line(path,'#e1bd77',5,joint='curve')
    water=[(70,363),(148,338),(216,389),(263,399),(287,451),(295,502),
           (340,505),(405,480),(448,413),(489,359)]
    for color,width in [('#0d393e',17),('#3495ae',11),('#78d5d8',4)]:
        d.line(water,color,width,joint='curve')
    for x,y in [(204,188),(236,169),(382,275),(413,255),(254,303),
                (283,319),(158,440),(194,462),(467,484)]:
        d.polygon([(x-21,y+14),(x,y-19),(x+23,y+14)],'#193d35')
        d.polygon([(x-11,y),(x,y-19),(x+13,y+1),(x,y-5)],'#95bd85')
    for x,y,h in [(330,170,20),(345,170,34),(361,170,25),(375,170,15)]:
        d.rectangle((x-6,y-h,x+6,y),PAPER,INK,2)
        d.line((x-3,y-h+7,x+3,y-h+7),RUST,3)
    txt(im,353,111,'Orange City',26,CREAM,'m',edge=3)
    txt(im,300,29,'SOUTHEAST MOUNTAINS',32,MINT,'m',2,560,2)
    d.line((26,559,26,570,96,570,96,559),CREAM,3)
    txt(im,109,563,'1 km',23,CREAM)
    txt(im,576,563,'Area sketch',23,FADE,'r')
    d.rectangle((0,0,599,599),outline='#609584',width=3)
    return im
