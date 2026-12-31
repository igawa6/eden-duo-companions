"""Original surfaces only: plates, bars, buttons and frames in the style of the game's menus, drawn
here. Artwork, labels and fonts come from the player's own game at runtime (the module)."""
from functools import lru_cache
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter
SS=3
ORANGE=['#F37A35','#E4581F'];HEAD=['#7A2E1A','#5E2110'];ROW=['#C65F18','#AE4E10'];LIT=['#FFF23E','#FFE51E']
BODY=['#4E3A31','#6B574B'];GOLDEN=['#FFF27A','#FFE224','#F6B91A'];DARKB=['#7A3014','#4B1B0B'];GREY=['#6B5A50','#473A33']

def rgb(c):
    c=c.lstrip('#');v=[int(c[i:i+2],16) for i in range(0,len(c),2)]
    return tuple(v+[255]*(4-len(v)))
def fade(w,h,cols,across=False):
    """A gradient of evenly spaced colours, downward or across."""
    cols=[rgb(c) for c in cols];n=w if across else h;line=Image.new('RGBA',(n,1) if across else (1,n))
    for i in range(n):
        t=i/max(1,n-1)*(len(cols)-1);k=min(int(t),len(cols)-2) if len(cols)>1 else 0;t-=k
        a=cols[k];b=cols[min(k+1,len(cols)-1)]
        line.putpixel((i,0) if across else (0,i),tuple(round(x+(y-x)*t) for x,y in zip(a,b)))
    return line.resize((w,h))
def shape(w,h,draw,cols,across=False):
    """draw(pen,s) paints the outline in white, s times as large; the gradient fills it."""
    m=Image.new('L',(w*SS,h*SS));draw(ImageDraw.Draw(m),SS)
    m=m.resize((w,h),Image.LANCZOS);im=fade(w,h,cols,across);r,g,b,a=im.split()
    from PIL import ImageChops
    im.putalpha(ImageChops.multiply(a,m));return im
def poly(w,h,pts,cols,across=False):
    return shape(w,h,lambda d,s:d.polygon([(x*s,y*s) for x,y in pts],255),cols,across)
def box(w,h,r,cols,x=0,y=0,b=None,c=None):
    return shape(w,h,lambda d,s:d.rounded_rectangle((x*s,y*s,(b or w)*s-1,(c or h)*s-1),r*s,255),cols)
def put(im,top):im.alpha_composite(top);return im
def slant(w,h,k,n=0):return [(k+n*.6,n),(w-n*1.4,n),(w-k-n*.6,h-n),(n*1.4,h-n)]
def hexpts(w,h,k,n=0):return [(k+n*.7,n),(w-k-n*.7,n),(w-n*1.6,h/2),(w-k-n*.7,h-n),(k+n*.7,h-n),(n*1.6,h/2)]
def low(cols):return cols

@lru_cache(None)
def _slab(w,h,fill,edge,badge,round_):
    fills=GOLDEN if fill.lower() in ('#ffdf46','#ffda62','#ffda42') else ROW if fill.lower()=='#643019' else [fill,shade(fill,.72)]
    if round_:return hexagon(w,h,fills,edge)
    im=poly(w,h,slant(w,h,16),[edge]);put(im,poly(w,h,slant(w,h,16,3),fills))
    put(im,poly(w,h,[(20,4),(w-6,4),(w-6,6),(19,6)],['#FFFFFF55']))
    if badge:put(im,poly(w,h,[(22,5),(badge,5),(badge-17,h-6),(5,h-6)],['#ed6113']))
    return im
def shade(c,k):
    r,g,b,_=rgb(c);return '#%02x%02x%02x'%tuple(round(v*k) for v in (r,g,b))
def slab(w,h,fill='#7A3014',edge='#F28A3E',badge=0,round_=False):
    if fill=='#492418':fill='#7A3014'
    return _slab(w,h,fill,edge,badge,round_).copy()
@lru_cache(None)
def _hexagon(w,h,fills,edge,t):
    k=min(26,h*.28)
    im=poly(w,h,[(x,y*(h-4)/h+4) for x,y in hexpts(w,h,k)],['#1d0a0499'])
    H=h-3;put(im,poly(w,h,hexpts(w,H,k),[edge]))
    inner=Image.new('RGBA',(w,h));inner.paste(poly(w,H,hexpts(w,H,k,t),list(fills)),(0,0));put(im,inner)
    return put(im,poly(w,h,[(k+6,t+1),(w-k-6,t+1),(w-k-8,t+3),(k+8,t+3)],['#FFFFFF77']))
def hexagon(w,h,fills,edge='#F28A3E',t=4):return _hexagon(w,h,tuple(fills),edge,t).copy()
def pill(w,h,on=False):
    return hexagon(w,h,GOLDEN,'#FFFBD0') if on else hexagon(w,h,DARKB)
@lru_cache(None)
def _panel(w,h):
    im=Image.new('RGBA',(w,h),rgb('#7d2c0b'));im.paste(Image.new('RGBA',(w-4,h-4),rgb('#EE6A2C')),(2,2))
    im.paste(fade(w-12,h-12,BODY),(6,6));return im
def panel(w,h):return _panel(w,h).copy()
def plate(w,h):return hexagon(w,h,['#55382C','#6A5145'],'#EE6A2C')
def head(w,h):
    im=Image.new('RGBA',(w,h));im.paste(fade(w,h-3,HEAD),(0,0));im.paste(Image.new('RGBA',(w,3),rgb('#1d0a0466')),(0,h-3));return im
def row(w,h,on=False,off=False):
    im=Image.new('RGBA',(w,h),rgb('#1d0a0477'));im.paste(fade(w,h-3,LIT if on else GREY if off else ROW),(0,0))
    im.paste(Image.new('RGBA',(w,2),rgb('#FFFFFFAA' if on else '#FFB45E88')),(0,0));return im
def ribbon(w,h,cols=ORANGE):return poly(w,h,[(0,0),(w,0),(w-h*.55,h),(h*.22,h)],cols)
def section(w):
    im=poly(w,42,[(300,20),(w,20),(w,24),(300,24)],['#F2A24A','#F2A24A00'],True);return put(im,poly(w,42,[(0,0),(300,0),(276,42),(10,42)],['#F57F38','#DF5118']))
def attack(w,h,off=False):
    im=poly(w,h,[(20,0),(w,0),(w-22,h),(20,h)],['#4a1d06'])
    put(im,poly(w,h,[(20,0),(w,0),(w-20,h-4),(20,h-4)],GREY if off else ['#D26A1C','#A2450C']))
    return put(im,poly(w,h,[(20,0),(w,0),(w-1,3),(20,3)],['#8a7567' if off else '#FFB45E']))
def form(w,h,state='on'):
    c={'on':['#FFF58A','#FFE12A','#F5B318'],'active':['#C9F6FF','#53CDF2','#1D8FC0'],'off':GREY,'empty':['#3E1A0E','#2A100A']}[state]
    im=poly(w,h,slant(w,h,18),['#1d0a0499' if state!='active' else '#EFFFFF']);t=3
    put(im,poly(w,h,slant(w,h,18,t),c))
    if state in('on','active'):put(im,poly(w,h,[(22,5),(w-8,5),(w-14,h*.36),(16,h*.36)],['#FFFFFF66','#FFFFFF22']))
    if state=='empty':put(im,frame(w,h,'#7a4a2c',2))
    n=h-14 if h<130 else 116;s=Image.new('RGBA',(w,h));y=(h-n)//2
    s.paste(box(n,n,12,['#F7E3AE']),(20,y));q=box(n,n,10,['#120A05'],3,3,n-3,n-3);s.alpha_composite(q,(20,y))
    return put(im,s) if state!='empty' else im
def tilebox(h):n=h-14 if h<130 else 116;return 20,(h-n)//2,n
def frame(w,h,c,t=5):
    m=Image.new('RGBA',(w*SS,h*SS));p=[(x*SS,y*SS) for x,y in slant(w,h,18,3)];ImageDraw.Draw(m).line(p+[p[0],p[1]],rgb(c),t*SS,'curve');return m.resize((w,h),Image.LANCZOS)
def assist(w,h,off=False):
    k=16;im=poly(w,h,[(k,0),(w,0),(w-k,h),(0,h)],['#7d96ad' if off else '#BFEFFF'])
    return put(im,poly(w,h,[(k+3,3),(w-4,3),(w-k-3,h-3),(4,h-3)],['#3b5068','#22344a'] if off else ['#2f8fd0','#175a94']))
def tile(w,h,edge='#F0D9A4',cols=('#1b0f08','#120A05')):
    im=box(w,h,18,['#1d0f07']);put(im,box(w,h,16,[edge],2,2,w-2,h-3));put(im,box(w,h,13,list(cols),6,6,w-6,h-7))
    put(im,box(w,h,11,['#8a5630','#3a1c0c'],12,12,12+min(104,h-26),h-13));return im
def bar(w,h,cols=('#C7FF6B','#5AD21A')):
    """Fill of a gauge, light on its upper third."""
    im=fade(w,h,list(cols));im.alpha_composite(Image.new('RGBA',(w,max(2,h*3//10)),rgb('#FFFFFF66')),(0,0));return im
def groove(w,h):
    im=Image.new('RGBA',(w,h),rgb('#1a0c06'));im.paste(Image.new('RGBA',(w-2,h-2),rgb('#F1DFA6')),(1,1));im.paste(Image.new('RGBA',(w-8,h-8),rgb('#1d120c')),(4,4));return im
def disk(s,cols=('#FFB020','#E8541A'),halo=None):
    """Portrait ring for a face drawn by the module at the same spot (key kk:p): centre 56 % down, radius 43 %."""
    m=24;S=s+2*m;q=2;im=Image.new('RGBA',(S*q,S*q));d=ImageDraw.Draw(im);cx,cy,r=S/2,m+s*.56,s*.43
    def c(rad,col,to=im):ImageDraw.Draw(to).ellipse([(cx-rad)*q,(cy-rad)*q,(cx+rad)*q,(cy+rad)*q],rgb(col))
    if halo:
        c(r+15,halo);im=im.filter(ImageFilter.GaussianBlur(5*q))
    e=max(5,s*.045);c(r+e+4,'#3a170a',im);c(r+e,'#FFF0C0',im)
    f=Image.new('L',(S*q,S*q));ImageDraw.Draw(f).ellipse([(cx-r)*q,(cy-r)*q,(cx+r)*q,(cy+r)*q],255);im.paste(fade(S*q,S*q,list(cols)),(0,0),f)
    return im.resize((S,S),Image.LANCZOS)
def clock(s,k):
    """Recharge ring of a support, k of 16 parts done."""
    m=24;S=s+2*m;q=3;im=Image.new('RGBA',(S*q,S*q));d=ImageDraw.Draw(im);cx,cy,r=S/2,m+s*.56,s*.43+4
    b=[(cx-r-4)*q,(cy-r-4)*q,(cx+r+4)*q,(cy+r+4)*q];d.ellipse(b,outline='#33201a',width=9*q);d.arc(b,-90,-89+k*22.4,'#71eeff',9*q);return im.resize((S,S),Image.LANCZOS)
def tag(w,h,c):
    k=6;return put(poly(w,h,[(k,0),(w,0),(w-k,h),(0,h)],['#fff3cf']),poly(w,h,[(k+2,2),(w-3,2),(w-k-2,h-2),(3,h-2)],[c,shade(c,.8)]))
def subtab(w,h,on=False):
    k=11;im=poly(w,h,[(k,0),(w,0),(w-k,h),(0,h)],['#FFFBD6' if on else '#EE6A2C']);return put(im,poly(w,h,[(k+3,3),(w-4,3),(w-k-3,h-3),(4,h-3)],['#FFF66B','#FFDF1E'] if on else ['#7A2E1A','#4d1a0c']))
def tip(w,h=46):
    im=Image.new('RGBA',(w,h));put(im,poly(w,h,[(40,0),(w,0),(w,h),(18,h)],['#FFF2CF']));put(im,poly(w,h,[(22,0),(34,0),(12,h),(0,h)],['#2a160a']))
    return put(im,shape(w,h,lambda d,s:d.ellipse((50*s,6*s,84*s,40*s),255),['#3A1E0C']))
def ui(name):return Image.open(Path(__file__).with_name('ui')/(name+'.png'))
