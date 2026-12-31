"""The looping fire behind the Z Combo button. Drawn from noise, nothing of the game in it.
flame(w,h,frames) -> RGBA pictures with a margin PAD (left, top, right, bottom) around the button."""
import numpy as np
from PIL import Image,ImageDraw,ImageFilter
PAD=(16,34,16,14)
def pad(h):return PAD if h>100 else (12,14,12,10)
def _noise(rng,w,h,nx,ny):
    """Smooth noise that repeats after w pixels across and h pixels down."""
    g=rng.random((ny,nx));x=np.arange(w)*nx/w;y=np.arange(h)*ny/h
    def ax(t,n):
        i=t.astype(int);f=t-i;return i%n,(i+1)%n,f*f*f*(f*(f*6-15)+10)
    x0,x1,fx=ax(x,nx);y0,y1,fy=ax(y,ny);fy=fy[:,None]
    a=g[y0][:,x0]*(1-fx)+g[y0][:,x1]*fx;b=g[y1][:,x0]*(1-fx)+g[y1][:,x1]*fx
    return a*(1-fy)+b*fy
def _layer(rng,W,H,cells):
    out=np.zeros((H,W));amp=1;tot=0
    for nx,ny in cells:out+=amp*_noise(rng,W,H,nx,ny);tot+=amp;amp*=.55
    return out/tot
RAMP=[(0,(96,10,2)),(.28,(190,36,6)),(.48,(236,84,14)),(.68,(255,150,34)),(.84,(255,214,84)),(1,(255,250,206))]
def _colour(v):
    v=np.clip(v,0,1);p=[a for a,_ in RAMP]
    return np.stack([np.interp(v,p,[c[i] for _,c in RAMP]) for i in range(3)],-1)
def flame(w,h,frames,slant=20,seed=7):
    l,t,r,b=pad(h)
    W,H=w+l+r,h+t+b;rng=np.random.default_rng(seed);R=W   # one repeat is the width of the picture
    warp=[_layer(rng,R,H,[(4,4),(9,9)]) for _ in range(2)]
    soft=_layer(rng,R,H,[(3,5),(7,11),(15,24),(31,46)])
    veins=[_layer(rng,R,H,[(6,9),(13,19),(29,38)]) for _ in range(2)]
    lick=_layer(rng,R,H,[(8,2),(17,5),(33,8)])
    yy,xx=np.mgrid[0:H,0:W]
    S=4;m=Image.new('L',(W*S,H*S));k=slant
    pts=[(l+k,t),(l+w,t),(l+w-k,t+h),(l,t+h)]
    ImageDraw.Draw(m).polygon([(x*S,y*S) for x,y in pts],fill=255);m=m.resize((W,H),Image.LANCZOS)
    inside=np.asarray(m,float)/255
    near=np.asarray(m.filter(ImageFilter.GaussianBlur(11)),float)/255
    line=Image.new('L',(W*S,H*S));q=[(x*S,y*S) for x,y in pts];ImageDraw.Draw(line).line(q+q[:2],255,5*S,'curve');line=line.resize((W,H),Image.LANCZOS)
    edge=np.asarray(line,float)/255
    halo=np.asarray(line.filter(ImageFilter.GaussianBlur(5)),float)/255
    def at(a,dx,dy=0):return a[(yy+np.rint(dy).astype(int))%H,(xx-dx)%R] if np.ndim(dy) else a[(yy+int(dy))%H,(xx-dx)%R]
    out=[]
    for i in range(frames):
        u=i/frames;s1,s2,s3=round(R*u)%R,round(2*R*u)%R,round(H*u)%H
        a=at(warp[0],s1);dy=(a-.5)*34;dx=((at(warp[1],s2)-.5)*44).astype(int)
        def pull(n,shift,v=0):
            return n[(yy+np.rint(dy).astype(int)+v)%H,(xx+dx-shift)%R]
        body=pull(soft,s1)
        v1=1-np.abs(pull(veins[0],s2)-.5)*2;v2=1-np.abs(pull(veins[1],s1,s3)-.5)*2
        vein=np.clip((v1*.6+v2*.55-.90)/.22,0,1)**1.7
        val=(body-.24)*1.45+vein*.46+(1-yy/H)*.06
        # Text sits in the middle: keep that a little calmer.
        cx=np.exp(-(((xx-l-w/2)/(w*.42))**2+((yy-t-h/2)/(h*.24))**2));val=val-cx*.11
        rgb=_colour(val)
        # Tongues above the top edge and a glow all round that breathes.
        tongue=lick[(yy+s3)%H,(xx-s1)%R]
        up=np.clip((t+2-yy)/max(t,1),0,1)
        flare=np.clip((tongue-.24-up*.44)*4.0,0,1)*(yy<t+3)*np.clip(yy/8,0,1)*np.clip((xx-l-k*.4)/26,0,1)*np.clip((l+w+4-xx)/26,0,1)
        breathe=.78+.22*np.sin(2*np.pi*u)
        glow=np.clip(near*1.25,0,1)*.55*breathe
        frgb=_colour(.50+flare*.36-up*.25)
        alpha=np.maximum(inside,np.maximum(glow,flare*.95))
        w_=np.maximum(flare,1e-6);mix=(flare/(np.maximum(flare,glow)+1e-6))[...,None]
        outc=frgb*mix+np.array([255,110,20])*(1-mix)
        c=rgb*inside[...,None]+outc*(1-inside[...,None])
        c=c+(np.array([255,196,70])-c)*(halo*.55*breathe)[...,None]*inside[...,None]
        c=c*(1-edge[...,None])+np.array([255,238,150])*edge[...,None];alpha=np.maximum(alpha,edge)
        im=Image.fromarray(np.dstack([np.clip(c,0,255),np.clip(alpha,0,1)*255]).astype('uint8'),'RGBA')
        out.append(im.quantize(128,method=Image.Quantize.FASTOCTREE).convert('RGBA'))   # a third of the size, no visible loss
    return out
