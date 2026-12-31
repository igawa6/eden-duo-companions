"""Touch feedback. Runs over the finished pages: no page needs to know about it.

Every tap or hold area becomes a pan_zoom widget with an id. The host (runtime 25) then answers
@view_touch_down:<id> while a finger is on it, with layers and gates already resolved. The module
(kk_press.inc) turns that into these values; it publishes them only while something moves:
  qs<n>  scale x1000 of everything drawn inside the area (missing = 1x)
  qf<n>  0 to 1000: light sweep of an area without a surface of its own, or the fill of a hold
  qx qy  where the finger landed, qg 1 to 6 and qz: frame and scale of the ring drawn there
  qr<n>  1 to 5: ring frames after a finished hold      qd<n>  1: its green result is up
Older hosts never answer, so nothing moves and every button works as before.
"""
from PIL import Image,ImageDraw,ImageFilter
from pathlib import Path
import chrome

HEADER=Path(__file__).resolve().parents[1]/'native/kk/kk_press_gen.inc'
RINGS=5

def inside(p,h,t=6):
    return p[0]>=h[0]-t and p[1]>=h[1]-t and p[0]+p[2]<=h[0]+h[2]+t and p[1]+p[3]<=h[1]+h[3]+t

def half(im):  # soft light needs no more, and it keeps the package small
    return im.resize((im.width//2,im.height//2),Image.LANCZOS)

def light():
    im=Image.new('RGBA',(160,160));ImageDraw.Draw(im).rounded_rectangle((8,8,151,151),52,(255,236,170,84))
    return im.resize((40,40),Image.LANCZOS)

def glow(w,h,slab):
    im=Image.new('RGBA',(w*2,h*2));d=ImageDraw.Draw(im);c=(255,236,170,84)
    if slab:d.polygon([(34,0),(w*2-1,0),(w*2-35,h*2-1),(0,h*2-1)],c)
    else:d.rounded_rectangle((0,0,w*2-1,h*2-1),h-1,c)
    return im.resize((w,h),Image.LANCZOS)

def pulse(i):
    # A ring of ki around the finger; the module scales it up while it fades.
    a=[235,215,180,130,80,35][i];im=Image.new('RGBA',(300,300));d=ImageDraw.Draw(im)
    d.ellipse((40,40,259,259),(255,214,66,a//3),(255,226,110,a),[30,26,21,16,11,7][i])
    d.ellipse((62,62,237,237),None,(255,255,236,a),[9,8,6,5,4,3][i])
    return im.filter(ImageFilter.GaussianBlur(7))

def tab(w,h):
    im=Image.new('RGBA',(w*2,h*2));ImageDraw.Draw(im).polygon([(18,30),(w*2-4,30),(w*2-24,270),(4,270)],(255,236,170,84))
    return im.resize((w,h),Image.LANCZOS)

def surface(w,h,slab,fill,edge=None,inset=0):
    im=chrome.slab(w-2*inset,h-2*inset,fill,edge or fill,round_=not slab)
    out=Image.new('RGBA',(w,h));out.paste(im,(inset,inset));return out

def ring(w,h,slab,i):
    m=44;im=Image.new('RGBA',(w+2*m,h+2*m));d=ImageDraw.Draw(im)
    grow=8+i*8;a=[255,225,170,110,55][i];wide=[12,10,8,6,4][i]
    box=(m-grow,m-grow,m+w+grow-1,m+h+grow-1)
    d.rounded_rectangle(box,18+grow if slab else (h+2*grow)//2,None,(255,214,66,a),wide)
    im=im.filter(ImageFilter.GaussianBlur(1.2))
    if i==0:im.alpha_composite(surface(w,h,slab,'#fff7d2'),(m,m))
    return im

def install(pages,asset,text):
    ids={};table=[]
    flash=asset(light())
    for page in pages:
        ws=page['widgets'];out=[];mine=[]
        hits=[w for w in ws if w['type']=='rect' and (w.get('on_tap') or w.get('on_hold')) and 'scroll' not in w and 'repeat' not in w]
        def number(w):
            k=(tuple(w['rect']),'on_hold' in w)
            return ids.setdefault(k,len(ids)+1)
        # What a finger moves: the drawing inside the smallest area around it.
        art=[w for w in ws if w['type']=='image' and not (w.get('on_tap') or w.get('draggable') or 'scroll' in w or 'repeat' in w or 'scale_bind' in w)]
        based=set()
        for w in art:
            x,y,a,b=w['rect']
            around=[h for h in hits if inside(w['rect'],h['rect']) and (h['rect'][2]*h['rect'][3]<420000 or page['id']=='victory' and y>800 and b in (60,78,102,108))]
            if not around:continue
            h=min(around,key=lambda h:h['rect'][2]*h['rect'][3]);r=h['rect']
            # A hold fills up instead; the same spot may carry a tap button under another gate.
            same=[q for q in around if q['rect']==r and 'on_hold' not in q]
            if not same or page['id']=='fight':continue
            n=number(same[0]);w['scale_bind']=f'qs{n}'
            cx,cy=r[0]+r[2]/2,r[1]+r[3]/2
            if page['id']=='victory':cx,cy=620,990
            px,py=round(cx-x),round(cy-y)
            if abs(px-a/2)>1 or abs(py-b/2)>1:w['pivot']=[px,py]
            if a*b>=.8*r[2]*r[3] or page['id']=='victory':based.add(n)
        done={}
        for w in ws:
            if w not in hits:out.append(w);continue
            n=number(w);r=w['rect'];hold='on_hold' in w
            act=w.get('on_hold') or w['on_tap'];tree=page['id']=='tree'
            # What confirms it: 1 purchase, 2 nothing (saves), 3 purchase and equip, 4 equip.
            kind=(3 if act=='equip9' else 1 if tree else 2) if hold else 4 if tree and act=='equip6' else 0
            mine.append((n,r[2],r[3],w.get('hold_ms',0) if hold else 0,kind))
            w.update(id=f'b{n}',pan_zoom=True)
            if hold:
                # The fill goes between the surface and its label.
                at=max(i for i,o in enumerate(out) if o['type']=='image' and o['rect']==r)
                slab=page['id']=='community'
                gold=not slab
                pic=surface(r[2],r[3],slab,'#ff8a1f' if gold else '#d9601a',inset=4)
                extra={k:w[k] for k in ('hide_bind','keep_min','keep_max','x_bind','y_bind') if k in w}
                out.insert(at+1,dict(type='bar',rect=r,bind=f'qf{n}',max_const=1000,color='#FFFF8A1F',bg='#00000000',frame=0,image=asset(pic),**extra))
                done[n]=(r,slab,['','Learned!','Saved!','Learned & equipped!'][kind])
            elif kind==4:done[n]=(r,False,'Equipped!')
            elif n not in based:
                w.update(type='bar',bind=f'qf{n}',max_const=1000,bg='#00000000')
                if r[2]*r[3]>420000:w['color']='#00000000'   # a whole map: only the ring at the finger
                elif r[1]==936 and r[3]==144:w['image']=asset(tab(r[2],r[3]))
                elif page['id']=='fight':w['image']=asset(glow(r[2],r[3],True))
                elif r[3]<=94:w['image']=asset(glow(r[2],r[3],False))
                else:w.update(image=flash,fill='slice',slice=[14]*4)
            out.append(w)
        for n,(r,slab,word) in done.items():
            if 'quipped' in word:r=[655,803,534,79]   # that window has closed: on the main button of the panel behind it
            x,y,a,b=r;m=44
            frames=[asset(half(ring(a,b,slab,i))) for i in range(RINGS)]
            good=dict(scale_bind=f'qs{n}',need_bind=f'qd{n}')
            out.append(dict(type='image',rect=r,src=asset(surface(a,b,slab,'#2f8f3a','#c9ff8c')),color='#FFFFFFFF',**good))
            out.append(dict(type='image',rect=[x+10,y,a-20,b],src=text(a-20,b,34,word,'F6FFE2','c'),color='#FFFFFFFF',**good))
            out.append(dict(type='image',rect=[x-m,y-m,a+2*m,b+2*m],src=frames[0],src_names=[frames[0]]+frames,bind=f'qr{n}',color='#FFFFFFFF',need_bind=f'qr{n}'))
        rings=[asset(half(pulse(i))) for i in range(6)]
        out.append(dict(type='image',rect=[-150,-150,300,300],x_bind='qx',y_bind='qy',scale_bind='qz',src=rings[0],src_names=[rings[0]]+rings,bind='qg',color='#FFFFFFFF',need_bind='qg'))
        ws[:]=out
        table.append((page['id'],sorted(set(mine))))
    src='// Written by companion/press.py (gen.py --press): touch areas per page {id, width, height, hold ms, kind of result}.\n'
    src+='struct PressArea { short id,w,h,hold,kind; };\nstruct PressPage { const char* id;const PressArea* area;int count; };\n'
    for pid,a in table:src+=f'constexpr PressArea press_{pid}[]={{'+','.join('{%d,%d,%d,%d,%d}'%t for t in a)+'};\n'
    src+='constexpr PressPage pressPages[]={'+','.join(f'{{"{p}",press_{p},{len(a)}}}' for p,a in table)+'};\n'
    src+=f'constexpr int pressIds={len(ids)+1};\n'
    return src
