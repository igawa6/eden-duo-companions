"""The page after a won fight (native/kk/kk_recap.inc fills it). Alone: one large bar and a list. With supports: a bar
for each fighter and the rewards as tiles. Closes by itself, the ring on the button counts down."""
from PIL import Image,ImageDraw
import battle,chrome,field,menu

FX='o1d0b04'
def medal(R,glow=False):
    """Frame and ground of a portrait: cream ring, orange disc of radius R."""
    from PIL import ImageFilter
    k=3;Q=R+44;im=Image.new('RGBA',(2*Q,2*Q))
    if glow:
        ImageDraw.Draw(im).ellipse((14,14,2*Q-15,2*Q-15),fill=(255,240,90,235));im=im.filter(ImageFilter.GaussianBlur(9))
    top=Image.new('RGBA',(2*Q*k,)*2);d=ImageDraw.Draw(top)
    for r,c in((R+18,'#1d0a04'),(R+14,'#FFF1CC'),(R+3,'#1d0a04')):d.ellipse(((Q-r)*k,(Q-r)*k,(Q+r)*k,(Q+r)*k),fill=c)
    im.alpha_composite(top.resize((2*Q,2*Q),Image.LANCZOS))
    disc=chrome.fade(2*R,2*R,['#FFB020','#E8541A']);m=Image.new('L',(2*R*k,)*2);ImageDraw.Draw(m).ellipse((0,0,2*R*k-1,2*R*k-1),fill=255)
    disc.putalpha(m.resize((2*R,2*R),Image.LANCZOS));im.alpha_composite(disc,(Q-R,Q-R));return im
def clock(R,part):
    k=3;Q=R+5;im=Image.new('RGBA',(2*Q*k,)*2);d=ImageDraw.Draw(im);e=lambda r:((Q-r)*k,(Q-r)*k,(Q+r)*k,(Q+r)*k)
    d.ellipse(e(R+4),fill='#1d0a04');d.ellipse(e(R),fill='#5b3a22');d.pieslice(e(R),-90,-90+360*part,fill='#FFE12A') if part else None
    d.ellipse(e(R-10),fill='#2a0f07');return im.resize((2*Q,2*Q),Image.LANCZOS)
def tile(z):
    im=chrome.box(z,z,18,['#1d0f07']);chrome.put(im,chrome.box(z,z,16,['#F0D9A4'],2,2,z-2,z-2));return chrome.put(im,chrome.box(z,z,13,['#5a3018','#2a1208'],6,6,z-6,z-6))

def install(widgets,asset,action,hit,calc):
    def art(r,src,**kw):menu.image(widgets,[round(v) for v in r],src,**kw)
    def at(r,cx,cy):return [round(cx-r[0]),round(cy-r[1])]      # grow from one common point
    def bar(x,y,w,h,k,gate):
        art([x,y,w,h],asset(chrome.groove(w,h)),need_bind=gate)
        for bind,cols in((f'kk.vb{k}',('#FFF58A','#FFC21A')),(f'kk.vo{k}',('#C7FF6B','#5AD21A'))):
            widgets.append(dict(type='bar',rect=[x+4,y+4,w-8,h-8],bind=bind,max_const=1000,color='#FFFFFFFF',bg='#00000000',frame=0,image=asset(chrome.bar(w-8,h-8,cols)),need_bind=gate))
    def portrait(k,x,y,R,gate):
        q=R+44;z=round(2*R/.86);r=[x-q,y-q,2*q,2*q]
        art(r,asset(medal(R)),need_bind=calc(gate+'.m'+str(k),f'{gate} && kk.vUp{k} == 0'),scale_bind='va')
        art(r,asset(medal(R,True)),need_bind=calc(gate+'.g'+str(k),f'{gate} && kk.vUp{k}'),scale_bind='va')
        f=[x-z/2,y-.56*z,z,z];art(f,'',src_bind=f'kk.vf{k}',need_bind=gate,scale_bind='va',pivot=at(f,x,y))
    def ground(r,im,gate,**kw):art(r,asset(im),need_bind=gate,**kw)
    WHO=['fight.who','fight.ally0Who','fight.ally1Who']
    art([0,0,1240,1080],asset(chrome.ui('victory')))
    for word,gate in(('Victory!',calc('win.word','kk.vUp == 0')),('Level up!',calc('win.up','kk.vUp'))):
        art([300,14,640,190],field.text(640,190,136 if word=='Victory!' else 116,word,'FFFFFF','c','G120803'),rotate=-2,scale_bind='vb',need_bind=gate)
    solo,duo,trio=(calc('win.team'+str(i),f'kk.vTeam == {i}') for i in range(3))
    # Alone
    portrait(0,620,312,104,solo)
    ground([180,430,880,196],chrome.plate(880,196),solo)
    art([232,444,360,60],'',src_bind=battle.nick('fight.who',360,60,46,'FFF9EA','l',FX),need_bind=solo)
    art([778,451,230,50],'',src_bind='kk.vl0',need_bind=solo)
    rose=calc('win.rose','win.team0 && kk.vUp0')
    art([552,451,230,50],'',src_bind='kk.vWas',need_bind=rose)
    arrow=Image.new('RGBA',(104,120));ImageDraw.Draw(arrow).polygon([(12,12),(92,60),(12,108)],fill='#FFF9EA');art([800,464,26,30],asset(arrow.resize((26,30),Image.LANCZOS)),need_bind=rose)
    bar(232,509,776,46,0,calc('win.bar0','win.team0 && kk.vBar0'))
    art([232,562,380,60],'',src_bind='kk.ve0',need_bind=solo);art([608,571,400,44],'',src_bind='kk.vNext',need_bind=solo)
    any_=calc('win.list','win.team0 && kk.vRows')
    for n,h in((1,146),(2,216),(3,286)):   # as high as its rows
        ground([200,638,840,h],chrome.panel(840,h),calc('win.p'+str(n),f'win.team0 && kk.vRows > {2*n-2} && kk.vRows <= {2*n}'),scale_bind='vc',pivot=[420,73])
    art([206,644,828,54],asset(chrome.fade(828,54,chrome.ORANGE)),need_bind=any_,scale_bind='vc',pivot=[414,67])
    art([470,644,300,52],field.text(300,52,36,'Rewards','471A07','c'),need_bind=any_,scale_bind='vc',pivot=[150,67])
    for i in range(6):
        g=calc('win.l'+str(i),f'win.team0 && kk.vRows > {i}');x,y=214+i%2*412,704+i//2*70;c=(x+200,y+32)
        for r,src in(([x,y,400,64],dict(src=asset(chrome.fade(400,64,['#00000055','#00000055'])))),([x+14,y+4,56,56],dict(src='',src_bind=f'kk.wi{i}')),
                     ([x+80,y+10,206,44],dict(src='',src_bind=f'kk.wn{i}')),([x+274,y+9,116,46],dict(src='',src_bind=f'kk.wq{i}'))):
            art(r,src.pop('src'),need_bind=g,scale_bind=f'kk.vs{i}',pivot=at(r,*c),**src)
    # With one or two supports
    def small(k,x,gate):
        portrait(k,x,350,84,gate);ground([x-165,477,330,186],chrome.plate(330,186),gate)
        art([x-131,496,146,44],'',src_bind=battle.nick(WHO[k],146,44,30,'FFF9EA','l',FX),need_bind=gate)
        art([x-19,499,150,40],'',src_bind=f'kk.vl{k}',need_bind=gate)
        bar(x-131,553,262,30,k,calc(f'{gate}.b{k}',f'{gate} && kk.vBar{k}'))
        art([x-131,596,262,40],'',src_bind=f'kk.ve{k}',need_bind=gate)
    def large(x,gate):
        portrait(0,x,340,124,gate);ground([x-215,477,430,216],chrome.plate(430,216),gate)
        art([x-175,493,190,56],'',src_bind=battle.nick('fight.who',190,56,42,'FFF9EA','l',FX),need_bind=gate)
        art([x-55,499,230,50],'',src_bind='kk.vl0',need_bind=gate)
        bar(x-175,559,350,42,0,calc(gate+'.b0',gate+' && kk.vBar0'))
        art([x-190,612,380,60],'',src_bind='kk.ve0',need_bind=gate)
    small(1,245,trio);small(2,995,trio);large(620,trio);large(425,duo);small(1,845,duo)
    for i in range(6):
        g=calc('win.t'+str(i),f'kk.vTeam && kk.vRows > {i}');x,y,z=69+i*186,724,172;c=(x+86,y+86)
        for r,src in(([x,y,z,z],dict(src=asset(tile(z)))),([x+40,y+10,92,92],dict(src='',src_bind=f'kk.wi{i}')),
                     ([x+6,y+97,160,46],dict(src='',src_bind=f'kk.wp{i}')),([x+8,y+133,156,34],dict(src='',src_bind=f'kk.wt{i}'))):
            art(r,src.pop('src'),need_bind=g,scale_bind=f'kk.vs{i}',pivot=at(r,*c),x_bind='kk.vx',**src)
    art([360,940,520,108],asset(chrome.pill(520,108,True)),y_bind='vd')
    art([360,940,440,102],field.text(440,102,42,'Continue','321708','c'),y_bind='vd')
    rings=[asset(clock(34,i/24)) for i in range(25)]
    art([765,952,78,78],rings[0],bind='kk.vRing',src_names=rings,y_bind='vd')
    digits=[field.text(78,60,34,str(max(1,i)),'FFF9EA','c') for i in range(7)]
    art([765,959,78,60],digits[0],bind='kk.vSec',src_names=digits,y_bind='vd')
    hit([0,0,1240,1080],action('dismissVictory',kind='module',action='kk.dismiss'),'Continue')
