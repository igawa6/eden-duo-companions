"""Character pages (Attacks, Stats, Know-How, Skill Tree) and Items. Direct, checked field edits."""
import json, math
from pathlib import Path
from PIL import Image,ImageDraw
import battle,chrome
from field import text,msg,tex,tick
from menu import tabs,skill_badge,gate,image,GOLD,DARK,CREAM

DATA=json.loads(Path(__file__).with_name('skilltree.json').read_text())
# Fighters from the stories sold separately, by save record.
MORE=json.loads(Path(__file__).with_name('dlctrees.json').read_text())
TREES=[*enumerate(DATA['trees']),*((int(slot),tree) for slot,tree in MORE.items())]
PASS=list(DATA['passive'])
FLAGS=dict(knowPick=0,fighter=0,treePick=0,slotPick=0,**{"cmd.open":0})
PAGES={'stats':'Stats','tree':'Skill Tree','know':'Know-How'}
SUBS=[('character','Attacks'),('stats','Stats'),('know','Know-How'),('tree','Skill Tree')]
def reader(at,world,names):
    def word(s,p):return int.from_bytes(s[p:p+4].encode(),'little')
    out=[]
    save=[world,'0x170','0x1ed8','0x100']
    hud=[world,'0x170','0x38','0x0','0x30','0x2c0','0x4a0']
    at('pc.top',hud+['0x688'])
    at('pc.topVis',hud+['0x688','0xc3'],'u8')
    at('pc.field',hud)
    # ATSaveGameIndividualCharacter, with Status and Boost inline.
    # The module publishes level and HP of the current fighters (Numbers in kk_palette.inc).
    at('pc.s0.level',save+['0x3c0'],'u32')
    for i in (0,7):
        base=0x100+0x300*i
        for j in range(8):
            k=f'pc.s{i}.pass{j}'
            path=save+[hex(base+0x110+8*j)]
            at(k,path,'u32')
            at(k+'N',save+[hex(base+0x114+8*j)],'u32')
            at(k+'Block',path,'u32',shift=16,mask=8191)
            at(k+'Index',path,'u32',mask=65535)
            for off in (2,6,18):
                at(k+'W'+str(off),[names,dict(offset=0,stride=8,index_bind=k+'Block'),
                   dict(offset=off,stride=2,index_bind=k+'Index')],'u32')
            # The ordinary IDs differ in the first eight bytes. Automatic
            # transformations also need the suffix and the FName number.
            groups={}
            for idx,s in enumerate(PASS,2):
                groups.setdefault(word(s,0),[]).append((s,idx))
            e=''
            for a,pairs in groups.items():
                e+=f'{k}W2 == {a} ? ('
                for s,idx in pairs:
                    e+=f'{k}W6 == {word(s,4)}'
                    if s.startswith('P_Z20'):
                        e+=f' && {k}W18 == {word(s,16)} && {k}N == {int(s[-1])+1 if len(s)>20 else 0}'
                    e+=f' ? {idx} : '
                e+='1) : '
            out.append(dict(name=k+'Name',expr=f'{k} == 0 ? 0 : '+e+'1'))
    return out

def menu_rules(action,calc):
    # The module checks the active page, world, menu and cursor before each step.
    rules=[]
    for i,key in enumerate(('Plus','DDown','A','X','B','DUp'),1):
        gate=calc('route.'+key,f'pc.pad && kk.pulse == {i}')
        rules.append(dict(flag='cmd.open',action=action('route.'+key,kind='button',button=key,frames=6,enabled_bind=gate),every_ms=16))
    calc('route.normal','kk.holding || kk.returning || (pc.pad && kk.picking) ? @flag:cmd.open : pc.pad && (kk.opening || @flag:cmd.open % 1000 > 990) && @flag:cmd.open % 1000 > 1 ? @flag:cmd.open - 1 : 0')
    rules.append(dict(flag='cmd.open',action=action('route.done',kind='flag',flag='cmd.open',value='$route.normal'),every_ms=16))
    return rules

def common(calc):
    calc('pc.choice','@flag:fighter == 1 && fight.support0 ? 1 : (@flag:fighter == 2 && fight.support1 ? 2 : 0)')
    calc('pc.who','pc.choice == 1 ? fight.ally0Who : pc.choice == 2 ? fight.ally1Who : fight.who')
    calc('pc.slot','pc.choice == 1 ? fight.ally0Slot : pc.choice == 2 ? fight.ally1Slot : kk.lead')
    calc('pc.level','kk.lvPick')
    calc('pc.valid','pc.slot >= 0 && pc.level > 0 && pc.level <= 999')
    calc('pc.pad','fight.active == 0 && ue.world > 0 && ue.pawn > 0 && pc.field > 0')
    calc('pc.edit','@flag:slotPick > 0')

class Screen:
    def __init__(self,id,ws,asset,hit,go,action,calc):
        self.ws,self.asset,self.hit,self.go,self.action,self.calc=ws,asset,hit,go,action,calc
        self.id=id
        self.counter=0
    def cond(self,expr):
        self.counter+=1
        return self.calc('v'+self.id+str(self.counter),expr)
    def img(self,r,src,g=None,**opts):
        image(self.ws,r,src,**(gate(g) if g else {}),**opts)
    def own(self,x,y,im,g=None):
        self.img([x,y,*im.size],self.asset(im),g)
    def txt(self,x,y,w,h,label,size=32,c=CREAM,a='l',g=None):
        self.img([x,y,w,h],text(w,h,size,label,c,a,'-' if c==DARK else 's221004'),g)
    def choices(self,r,bind,srcs,g=None):
        self.img(r,srcs[0],g,bind=bind,src_names=srcs)
    def val(self,x,y,k,g=None,scale=4,**opt):
        self.ws.append(dict(type='value',rect=[x,y,1,42],align='right',bind=k,text_scale=scale,color='#FFFFF2CD',**(gate(g) if g else {}),**opt))
    def drift(self,first,**kw):
        for w in self.ws[first:]:w.update(kw)
    def pick(self,k,v):
        return self.action('pc.'+k+str(v),kind='flag',flag=k,value=v)
    def btn(self,x,y,w,h,label,dest,on=False,g=None):
        self.own(x,y,chrome.pill(w,h,on),g)
        self.txt(x+12,y,w-24,h-4,label,min(32,int(h*.4)),DARK if on else CREAM,'c',g)
        self.hit([x,y,w,h],dest,label,g)
    def title(self,y,s,g=None,col=GOLD):
        band=Image.new('RGBA',(1172,50));pen=ImageDraw.Draw(band)
        for x in (0,776):pen.rectangle((x,24,x+396,26),'#'+col)
        for x in (394,407,750,763):pen.polygon([(x,35),(x+8,15),(x+15,15),(x+7,35)],'#'+col)
        self.own(32,y-25,band,g)
        self.txt(458,y-25,320,50,s,33,col,'c',g)
    def actor(self,key,x,y,size,tx,ty,w,g=None):
        self.img([x,y,size,size],'',g,src_bind=battle.FACES[key])
        self.img([tx,ty,w,65],'',g,src_bind=battle.nick(key,w,65,43 if size>150 else 33,CREAM))
    def ring(self,x,y,size,bind,g=None,halo=None,**kw):
        self.own(x-24,y-24,chrome.disk(size,halo=halo),g)
        self.img([x,y,size,size],'',g,src_bind=bind,**kw)
    def base(self):
        if self.id=='items':self.own(0,0,chrome.ui('pick'))
        elif self.id!='tree':self.own(0,0,chrome.ui('char'))
    def subtabs(self):
        for i,(p,n) in enumerate(SUBS):
            x=446+i*195;on=p==self.id
            self.own(x,14,chrome.subtab(190,62,on))
            self.txt(x,14,190,62,n,28,'5A3A02' if on else 'FFF3D0','c')
            self.hit([x,4,190,78],self.go(p),n)
        skill_badge(self.ws,self.asset,1186,0,'kk.skillsP')
    def lettering(self,key,g=None,**kw):
        """The fighter's name like a title of the game's menu."""
        self.img([54,8,390,128],'',g,src_bind=battle.nick(key,390,128,84,'FFFFFF','l','G120803'),rotate=-6,**kw)
    def tip(self,s,g=None):
        self.own(16,884,chrome.tip(1224),g)
        self.txt(68,884,34,44,'?',27,'FFF2CF','c',g)
        self.img([116,884,1090,46],text(1090,46,26,s,'4A2A12'),g)
    def frame(self):
        """What the pages Attacks, Stats and Know-How share."""
        self.img([-72,102,620,620],'',src_bind='kk.hero')
        # The arc is in front of the shoulders only: the hair stands out over it.
        # 584: Piccolo's cape reaches the panel at 587, nobody else's picture does between there and 596 (build/backup1453/cut.py).
        self.own(380,584,chrome.ui('charfront').crop((0,584,860,722)))
        self.lettering('pc.who')
        self.subtabs()
        x,y,g=446,90,'pc.valid'
        self.own(x,y,chrome.plate(776,116))
        self.own(x+30,y+7,chrome.ribbon(262,46))
        self.img([x+50,y+7,230,46],'',g,src_bind='kk.n.lv')
        for i,role in enumerate(('Leader','Support')):
            self.txt(x+52,y+58,230,46,role,28,'FFE9C0','l',self.cond('pc.valid && pc.choice '+('== 0' if not i else '> 0')))
        for top,name,k,line,wide,cols in [(10,'HP','mhp','phLine',400,('#C7FF6B','#5AD21A')),(62,'Ki','mki','pkLine',340,('#7FEBFF','#2C9DE8'))]:
            max_='kk.pTop' if top==10 else 'kk.pKiTop';show=self.cond(max_+' > 0')
            self.txt(x+300,y+top-6,46,38,name,25,'FFE98A','l',show)
            self.own(x+346,y+top,chrome.groove(wide,26 if top==10 else 22),show)
            h=18 if top==10 else 14
            self.ws.append(dict(type='bar',rect=[x+350,y+top+4,wide-8,h],bind=k,max_bind=max_,color='#FFFFFFFF',bg='#00000000',frame=0,image=self.asset(chrome.bar(wide-8,h,cols)),**gate(show)))
            self.img([x+(326 if top==10 else 266),y+top+(24 if top==10 else 19),420,34],'',show,src_bind='kk.n.'+line)
        # The three fighters. A tap shows another one on every Character page.
        for i,key in enumerate(('fight.who','fight.ally0Who','fight.ally1Who')):
            x=26+i*140;y=734;on=self.cond(f'{key} > 0 && pc.choice == {i}');here=self.cond(key+' > 0')
            self.own(x-24,y-24,chrome.disk(118),here);self.own(x-24,y-24,chrome.disk(118,halo='#FFF02A'),on)
            self.img([x,y,118,118],'',here,src_bind=battle.FACES[key])
            self.own(x-2,y+104,chrome.tag(122,32,'#E4222B' if not i else '#1E9BD8'),here)
            self.txt(x-2,y+104,122,31,'Support' if i else 'Leader',21,'FFFFFF','c',here)
            self.hit([x-10,y-8,138,146],self.pick('fighter',i),'Show this fighter',self.cond(f'{key} > 0 && pc.choice != {i}'))
            skill_badge(self.ws,self.asset,x+82,y-6,f'kk.skills{i}',self.cond(f'{key} > 0 && kk.skills{i}'))
    def head(self,y,s,right=None,g=None):
        self.own(446,y,chrome.head(776,46),g)
        self.txt(466,y,500,44,s,29,'FFF3B8','l',g)
        if right:self.txt(446,y,752,44,right,26,'FFE9C0','r',g)
    def slot(self,r,slot,g,label):
        """Tap to choose, or drag its name onto another slot to swap the two."""
        tap=self.pick('slotPick',slot)
        drop=self.action('swap'+str(slot),kind='module',action='kk.swap.'+str(slot),argument='$payload')
        self.hit(r,tap,'Change slot '+str(slot),g)
        self.ws[-1].update(drop_action=drop,highlight_color='#FFBEFF47',frame=4)
        label.update(draggable=True,payload=slot,drag_scale=1.06)
        self.ws.append(label)
    def attacks(self):
        """The same three sections, in the same places, for the leader and the supports."""
        own=self.calc('pc.own','kk.own')
        self.head(212,'Super Attacks',None,own)
        for j,k in enumerate('XYAB'):
            x,y=446+j%2*392,264+j//2*98
            self.own(x,y,chrome.row(384,92),own)
            self.choices([x+8,y+9,74,74],'kk.iconM'+k,[f'module:kk:cn:74:2:{n}' for n in (0,1,5)],own)
            self.img([x+90,y+50,200,36],'',own,src_bind='kk.n.kM'+k)
            self.img([x+90,y+7,288,46],'',own,src_bind='kk.rwM'+k)
            label=self.ws.pop();self.slot([x,y,384,92],j+1,own,label)
        self.head(466,'Transformations',None,self.cond('kk.own && kk.formsNo == 0'))
        have=self.cond('kk.own && kk.formsM')
        for j,k in enumerate('XYAB'):
            x,y=446+j%2*391,516+j//2*88
            self.own(x,y,chrome.form(385,84),self.cond(f'kk.own && kk.formsM && kk.formM{k}'))
            self.own(x,y,chrome.form(385,84,'empty'),self.cond(f'kk.own && kk.formsM && kk.formM{k} == 0'))
            self.img([x+31,y+18,48,48],tex('Icon_Skill00:@200,0,100,100',48,48),self.cond(f'kk.own && kk.formsM && kk.formM{k}'))
            self.img([x+98,y+12,264,60],'',have,src_bind='kk.rfM'+k)
            label=self.ws.pop();self.slot([x,y,385,84],j+5,have,label)
        self.txt(456,564,756,70,'New ones come with the story and the Skill Tree.',28,'FFE9C0','c',self.cond('kk.own && kk.formsM == 0 && kk.formsNo == 0'))
        # Fighters who can only support have nothing else to choose: theirs is at the top.
        for top,g in ((698,self.cond('kk.own && kk.assists')),(212,self.cond('kk.own == 0'))):
            self.head(top,'Support Attacks',None,g)
            for j in range(2):
                x,y=446+j*392,top+52
                self.own(x,y,chrome.row(384,92),g)
                self.own(x+8,y+18,chrome.assist(74,56),g)
                self.txt(x+8,y+18,74,56,str(j+1),29,'FFFFFF','c',g)
                self.img([x+90,y+15,288,60],'',g,src_bind='kk.rwS'+str(j))
                label=self.ws.pop();self.slot([x,y,384,92],9+j,g,label)
        self.txt(456,400,756,60,'A support brings two attacks to a battle.',28,'FFE9C0','c',self.cond('kk.own == 0'))
        self.tip('Tap an attack to change it, or drag it onto another slot.')
    def picker(self,know):
        """Choose what goes into a slot: list on the left, details on the right."""
        flag='knowPick' if know else 'slotPick'
        g=self.cond('kk.quick && pc.pad && pc.top == 0') if know else 'pc.edit'
        who='pc.who' if know else 'pc.owner'
        if not know:
            pick='@flag:slotPick'
            self.calc('pc.owner','pc.who')
        self.own(0,0,chrome.ui('pick'),g)
        self.lettering(who,g)
        self.own(552,20,chrome.plate(662,104),g)
        names=[f'Know-How {i}' for i in range(9)] if know else ['']+[f'Super Attack {i+1}' for i in range(4)]+[f'Transformation {i+1}' for i in range(4)]+[f'Support Attack {i+1}' for i in range(2)]
        self.choices([586,26,590,40],self.calc('pc.'+flag,'@flag:'+flag),[text(590,40,26,n,'FFE98A','l','s190900') for n in names],g)
        self.img([586,62,610,56],'',g,src_bind='kk.passCurrent' if know else 'kk.slotNow')
        done=self.pick(flag,0)
        self.btn(690,780,520,84,'Done',done,False,g)
        self.tip('Choose one on the left, then confirm on the right.',g)
        active=g if know else self.cond('pc.edit && pc.pad && pc.top == 0 && kk.quick')
        if not know:self.txt(30,420,620,92,'This cannot be changed right now.',31,GOLD,'c',self.cond('pc.edit && ('+active+') == 0'))
        chosen=self.cond(active+' && kk.quickConfirm')
        none=self.cond(active+' && kk.quickConfirm == 0')
        def quick(i):return self.action('quick'+str(i),kind='module',action='kk.quick',argument=i)
        self.own(30,150,chrome.head(620,50),active)
        self.img([50,151,560,46],'',active,src_bind='kk.quickPage')
        for i in range(6):
            y=204+i*92;on=self.cond(f'{active} && kk.quickOn{i}')
            self.own(30,y,chrome.row(620,88),on)
            lit=chrome.row(620,88);lit.paste(chrome.fade(620,85,['#FF9A3C','#E4601A']),(0,0))
            self.own(30,y,put_frame(lit),self.cond(f'{active} && kk.quickSel == {i+1}'))
            self.img([52,y+12,470,60],'',on,src_bind='kk.quickName'+str(i))
            self.img([524,y+12,110,60],'',on,src_bind='kk.quickHint'+str(i))
            self.hit([30,y,620,88],quick(i+1 if i<4 else i+6),'Look at this one',on)
        more=self.cond(active+' && kk.quickMore')
        self.btn(30,764,302,88,'Previous',quick(5),False,more)
        self.btn(348,764,302,88,'Next',quick(6),False,more)
        self.own(690,150,chrome.panel(520,440),active)
        self.own(696,156,chrome.fade(508,60,chrome.ORANGE),active)
        self.txt(712,156,480,58,'Details',30,'471A07','l',none)
        self.txt(706,330,488,60,'Nothing chosen yet',30,'FFE9C0','c',none)
        self.img([712,156,470,60],'',chosen,src_bind='kk.quickTarget')
        self.img([714,232,480,50],'',chosen,src_bind='kk.quickCost')
        self.img([712,296,480,139],'',chosen,src_bind='kk.quickDesc')
        self.own(714,470,Image.new('RGBA',(472,2),'#FFFFFF66'),chosen)
        self.img([714,492,480,50],'',chosen,src_bind='kk.quickPrompt')
        self.btn(690,602,520,84,'Equip',quick(9),True,self.cond(active+' && kk.quickConfirm && kk.quickSel > 0'))
        self.btn(690,602,520,84,'Unequip',quick(9),True,self.cond(active+' && kk.quickConfirm && kk.quickSel == 0'))
        self.btn(690,690,520,84,'Cancel',quick(8),False,chosen)
        self.btn(690,602,520,84,'Unequip',quick(7),False,self.cond(none+' && kk.quickRemove'))
    def behind(self,start,view):
        """Hide what the picker covers, so nothing underneath takes a tap."""
        for w in self.ws[start:]:
            w['need_bind']=self.cond(w['need_bind']+' && '+view) if w.get('need_bind') else view
    def character(self):
        self.frame();self.attacks()
        self.behind(0,self.calc('pc.browse','@flag:slotPick == 0'))
        self.picker(False)
    def stats(self):
        self.frame()
        for j,(name,ic,rows) in enumerate([('Attack boosts',0,[('Melee ATK','atk'),('Ki ATK','range'),('Max Ki','kiUp')]),
                                      ('Defense boosts',5,[('Melee DEF','def'),('Ki DEF','guard'),('Max HP','hpUp')])]):
            x=446+j*394
            self.own(x,222,chrome.panel(382,336))
            self.own(x+6,228,chrome.fade(370,58,chrome.ORANGE))
            self.txt(x+24,228,340,56,name,31,'471A07')
            for i,(field,k) in enumerate(rows):
                y=294+i*86
                if i%2==0:self.own(x+6,y,Image.new('RGBA',(370,80),'#00000038'))
                self.txt(x+24,y,190,78,field,28,'FFE9C0','l','pc.valid')
                self.img([x+176,y,190,76],'','pc.valid',src_bind='kk.n.'+k)
        self.own(446,574,chrome.panel(776,236))
        self.own(452,580,chrome.fade(764,58,chrome.ORANGE))
        self.txt(470,580,600,56,'Experience',31,'471A07')
        for i,(name,k) in enumerate([('EXP','exp'),('Skills learned','learned')]):
            y=646+i*76
            self.txt(470,y,330,68,name,29,'FFE9C0','l','pc.valid')
            self.img([780,y+4,420,60],'','pc.valid',src_bind='kk.n.'+k)
        self.txt(456,380,756,80,'Stats unavailable for this fighter',33,GOLD,'c',self.cond('pc.valid == 0'))
        self.tip('Training and the Community raise these. Tap a portrait to look at another fighter.')
    def know(self):
        self.frame()
        self.head(216,'Know-How')
        for i in range(8):
            x=446+(i//4)*391;y=268+i%4*124
            need=i*10 if i>=3 else 1
            show=self.cond(f'pc.valid && pc.level >= {need}')
            self.own(x,y,chrome.row(385,116),show)
            self.own(x+12,y+28,chrome.tag(52,56,'#7A2E1A'),show)
            self.txt(x+12,y+28,52,54,str(i+1),29,'FFE98A','c',show)
            self.img([x+76,y+8,300,100],'',show,src_bind='kk.pass'+str(i))
            self.hit([x,y,385,116],self.pick('knowPick',i+1),'Change Know-How',self.cond(f'pc.valid && pc.level >= {need} && kk.passEdit && pc.pad'))
            if i>=3:
                lock=self.cond(f'pc.valid && pc.level < {need}')
                self.own(x,y,chrome.row(385,116,off=True),lock)
                self.txt(x+12,y,361,112,'Opens at Lv. '+str(need),27,'D8CABC','c',lock)
        self.txt(456,470,756,108,'Select a fighter to view Know-How',33,GOLD,'c',self.cond('pc.valid == 0'))
        ok=self.cond('pc.valid && kk.passEdit && pc.pad')
        self.tip('Tap a slot to change it.',ok);self.tip('Know-How can be changed in free roam.',self.cond(ok+' == 0'))
        self.behind(0,self.cond('kk.quick == 0'))
        self.picker(True)
    def tree(self):
        calc=self.calc
        def touch(i):
            return self.action('tree.touch'+str(i),kind='module',action='kk.tree',argument=i)
        def learn(i):
            return self.action('learn'+str(i),kind='module',action='kk.learn',argument=i)
        def equip(i):
            return self.action('equip'+str(i),kind='module',action='kk.equip',argument=i)
        calc('tree.valid','pc.valid && kk.treeActor == pc.slot && kk.pages > 0')
        calc('tree.view','tree.valid && kk.tPick < 10000 && kk.eOpen == 0 && kk.review == 0 && kk.tRoster == 0')
        calc('tree.ready','tree.view && kk.tPick > 0')
        blank=calc('tree.blank','tree.view && kk.tPick == 0')
        self.ws.append(dict(type='map',id='skillpan',rect=[0,162,1240,774],area='3000',area_bind='kk.tArea',area_label=False,
            need_bind='tree.view',bg='#FFD7A66F',pan_zoom=True,min_zoom=.28,max_zoom=4.5,view_rect_pad=0,
            view_rect_x0_bind='kk.tx0',view_rect_y0_bind='kk.ty0',view_rect_x1_bind='kk.tx1',view_rect_y1_bind='kk.ty1',
            on_map_tap=touch(1),groups={'skills':{}}))
        self.own(0,0,chrome.ui('treehead'))
        self.lettering('pc.who')
        self.subtabs()
        free=self.cond('kk.eOpen == 0 && kk.review == 0 && kk.tPick < 10000 && kk.tRoster == 0')
        self.btn(446,86,172,70,'To start',touch(2),False,'tree.view')
        self.btn(626,86,184,70,'Zoom out',touch(3),False,self.cond('tree.view && kk.tFit == 0'))
        self.btn(626,86,184,70,'Zoom in',touch(3),True,self.cond('tree.view && kk.tFit'))
        self.own(818,86,chrome.pill(264,70,False),'tree.view')
        self.img([830,86,240,66],'','tree.view',src_bind='kk.tUp')
        self.hit([818,86,264,70],touch(4),'Upgrades','tree.view')
        self.own(1090,86,chrome.pill(134,70,False),free)
        self.ring(1108,66,92,'kk.faceP',free)
        self.hit([1090,84,134,74],touch(5),'Switch fighter',free)
        none=self.cond('tree.valid == 0 && kk.tRoster == 0')
        self.txt(100,360,1040,86,'This fighter’s skill tree is in the game menu',36,GOLD,'c',none)
        self.own(0,829,Image.new('RGBA',(1240,107),'#301910'),blank)
        for x,state,title,w in [(44,3,'Learned',158),(298,5,'Equipped',175),(568,4,'Ready',135),(788,2,'Need orbs',186),(1066,1,'Locked',122)]:
            self.img([x-40,841,80,80],f'module:kk:tn:{state}:0:0',blank)
            self.txt(x+43,845,w,75,title,26,CREAM,'l',blank)
        mark=len(self.ws)
        self.own(628,162,chrome.panel(586,747),'tree.ready')
        self.img([652,177,464,74],'','tree.ready',src_bind='kk.nodeName')
        self.btn(1116,176,78,75,'X',touch(6),False,'tree.ready')
        self.img([660,251,130,67],'','tree.ready',src_bind='kk.tRank')
        self.img([796,251,382,67],'','tree.ready',src_bind='kk.tStatus')
        self.img([660,320,510,148],'','tree.ready',src_bind='kk.description')
        self.img([656,463,530,66],'','tree.ready',src_bind='kk.tHint')
        for i in range(6):
            x,y=653+i%2*268,531+i//2*55
            g=self.cond(f'tree.ready && kk.state != 3 && kk.orbs{i} > 0')
            self.img([x,y,51,51],tex('AT/Content/Art/UI/Icon_Item/Tex/Icon_Item:@%d,952,136,136'%(i*136),59,59),g)
            self.img([x+53,y,206,54],'',g,src_bind='kk.tCost'+str(i))
        ok='tree.ready && kk.learnError == 0'
        # One main button at the bottom. It says what a hold or tap will do.
        main=[655,803,534,79]
        self.btn(*main,'Hold to learn',learn(5),True,self.cond(ok+' && kk.canLearn'))
        w=self.ws[-1];w.update(on_hold=w.pop('on_tap'),hold_ms=650)
        done=self.cond(ok+' && kk.state == 3 && kk.eShow && kk.ePick')
        self.btn(*main,'Equip',equip(1),True,done)
        self.btn(*main,'Show required skill',touch(8),False,self.cond(ok+' && kk.state != 3 && kk.canLearn == 0 && kk.parents > 0'))
        self.btn(*main,'Next skill',touch(8),False,self.cond(ok+' && kk.state == 3 && kk.branch > 0 && (kk.eShow == 0 || kk.ePick == 0)'))
        # The line above it: equip state on the left, one extra step on the right.
        offer=self.cond(ok+' && kk.eShow && kk.ePick && kk.state != 3')
        self.own(655,714,chrome.pill(264,76),offer)
        self.img([664,723,246,57],'',self.cond(ok+' && kk.eShow && (kk.ePick == 0 || kk.state != 3)'),src_bind='kk.eLabel')
        self.hit([655,714,264,76],equip(1),'Equip learned attack',offer)
        self.btn(932,714,257,76,'All steps',touch(7),False,self.cond(ok+' && kk.state != 3 && kk.parents > 0'))
        self.btn(932,714,257,76,'My Z Orbs',self.go('palette'),False,self.cond(ok+' && kk.state != 3 && kk.canLearn == 0 && kk.parents == 0'))
        self.drift(mark,x_bind='mt')
        roster=calc('tree.roster','kk.tRoster > 0')
        self.own(50,193,chrome.panel(1140,676),roster)
        self.txt(96,234,1010,80,'Switch fighter',42,GOLD,'l',roster)
        for i,k in enumerate(['fight.who','fight.ally0Who','fight.ally1Who']):
            x=77+i*365
            g=self.cond(f'tree.roster && {k} > 0')
            self.own(x,378,chrome.slab(350,202),g)
            self.actor(k,x+11,409,130,x+147,458,182,g)
            self.btn(x,608,350,85,'Select',self.pick('fighter',i),False,g)
        self.btn(344,749,554,81,'Back to tree',touch(5),False,roster)
        mark=len(self.ws)
        up=calc('up.open','tree.valid && kk.tPick == 20000')
        plan=calc('up.plan','tree.valid && kk.tPick >= 10000 && kk.tPick < 20000')
        self.own(34,334,chrome.panel(1172,584),self.cond('tree.valid && kk.tPick >= 10000'))
        self.txt(77,354,714,75,'Upgrades',38,GOLD,'l',up)
        self.btn(875,350,290,78,'Back to tree',touch(6),False,up)
        self.txt(82,529,1070,120,'No upgrades available',35,CREAM,'c',self.cond(up+' && kk.upCount == 0'))
        self.img([78,194,750,90],'',up,src_bind='kk.tList')
        self.btn(865,187,320,92,'More skills',touch(14),False,self.cond('up.open && kk.tMore'))
        for j in range(4):
            k=str(j)
            y=446+109*j
            show=self.cond(up+' && kk.upCount > '+k)
            self.own(73,y,chrome.slab(1094,96),show)
            self.img([97,y+18,60,60],tex('Icon_Skill00:@100,0,100,100',60,60),show)
            self.img([180,y+6,605,83],'',show,src_bind='kk.upName'+k)
            self.img([788,y+6,349,83],'',show,src_bind='kk.upState'+k)
            self.hit([73,y,1094,96],touch(10+j),'View path',self.cond(up+' && kk.upPick'+k+' > 0'))
        self.img([81,345,730,76],'',plan,src_bind='kk.pathTitle')
        self.img([812,345,350,76],'',plan,src_bind='kk.pathStatus')
        for x,w,title in [(315,206,'Owned'),(535,317,'Cost'),(894,237,'After')]:
            self.txt(x,424,w,50,title,27,GOLD,'r',plan)
        for j in range(6):
            y=477+j*53
            show=self.cond(plan+' && kk.costRows > '+str(j))
            for x,w,key in [(86,48,'coin'),(146,210,'color'),(315,206,'have'),(535,317,'pay'),(894,237,'left')]:
                self.img([x,y,w,48 if w==48 else 54],'',show,src_bind='kk.'+key+str(j))
        self.txt(87,521,1050,99,'No Z Orbs required',31,CREAM,'c',self.cond(plan+' && kk.costRows == 0'))
        self.img([84,804,596,78],'',plan,src_bind='kk.pathNote')
        for j in range(2):
            x=76+551*j
            show=self.cond(plan+' && kk.stepsShown > '+str(j))
            self.own(x,704,chrome.slab(537,77),show)
            self.img([x+25,711,352,62],'',show,src_bind='kk.stepName'+str(j))
            self.img([x+375,711,140,62],'',show,src_bind='kk.stepLv'+str(j))
        calc('up.back','kk.tPick % 10000')
        self.btn(679,804,183,79,'Back',touch(9),False,plan)
        self.btn(873,804,291,79,'First step',touch(15),True,self.cond(plan+' && kk.pathReady == 0 && kk.pathSize > 1'))
        for j in [1,2]:
            self.btn(873,804,291,79,'Hold to learn' if j==1 else 'Hold for both',learn(4),True,self.cond(plan+' && kk.pathReady == '+str(j)))
            w=self.ws[-1]
            w.update(on_hold=w.pop('on_tap'),hold_ms=650)
        opened=calc('te.open','tree.valid && kk.eOpen && kk.tPick < 10000')
        self.own(34,334,chrome.panel(1172,584),opened)
        for i in range(6):
            x,y=55+i%3*390,158+i//3*79
            g=self.cond(f'te.open && kk.eBuy && kk.orbs{i} > 0')
            self.img([x,y,65,65],tex('AT/Content/Art/UI/Icon_Item/Tex/Icon_Item:@%d,952,136,136'%(i*136),65,65),g)
            self.img([x+70,y,312,68],'',g,src_bind='kk.tDebit'+str(i))
        self.img([79,354,726,72],'',opened,src_bind='kk.eTitle')
        self.img([820,354,340,72],'',opened,src_bind='kk.eRank')
        for j in range(4):
            x,y=65+560*(j%2),459+117*(j//2)
            g=self.cond(f'te.open && kk.eCount > {j}')
            self.own(x,y,chrome.slab(546,102),g)
            self.own(x,y,chrome.slab(546,102,'#914016','#ffdf46',73),self.cond(f'te.open && kk.eSlot == {j+1}'))
            self.txt(x+15,y,49,102,str(j+1),34,GOLD,'c',g)
            self.img([x+67,y+6,467,89],'',g,src_bind='kk.eName'+str(j))
            self.hit([x,y,546,102],equip(j+2),'Choose attack slot',g)
        self.img([105,692,1030,74],'',opened,src_bind='kk.eNote')
        self.btn(70,786,482,90,'Cancel',equip(7),False,opened)
        self.btn(577,786,585,90,'Confirm',equip(6),True,self.cond('te.open && kk.eSlot > 0 && kk.eBuy != 1'))
        self.btn(577,786,585,90,'Hold to learn & equip',equip(9),True,self.cond('te.open && kk.eSlot > 0 && kk.eBuy'))
        w=self.ws[-1];w.update(on_hold=w.pop('on_tap'),hold_ms=650)
        self.drift(mark,y_bind='mw')
    def uses(self,plain,rich,gift,cook,browse):
        """What an item is good for: a meal or part with its needs, the list of uses, who a gift helps."""
        self.img([850,234,340,44],'',self.cond(rich+' || '+gift),src_bind='bag.state')
        self.img([850,280,340,38],'',rich,src_bind='bag.span')
        self.img([850,314,340,72],'',rich,src_bind='bag.effect')
        self.own(658,396,chrome.section(548),rich)
        self.txt(680,396,270,40,'Permanent',26,'471A07','l',self.cond(rich+' && bag.dish'))
        self.txt(680,396,270,40,'What it does',26,'471A07','l',self.cond(rich+' && bag.part'))
        self.img([680,442,510,54],'',rich,src_bind='bag.boost')
        need=self.cond(rich+' && bag.needs > 0')
        self.own(658,504,chrome.section(548),need);self.txt(680,504,270,40,'You need',26,'471A07','l',need)
        for i in range(5):
            y=552+41*i;g=self.cond(rich+f' && bag.needs > {i}')
            self.own(664,y,chrome.fade(536,39,['#2a150cB0']),g)
            self.img([672,y,38,38],'',g,src_bind=f'bag.na{i}');self.img([722,y,330,38],'',g,src_bind=f'bag.nt{i}')
            self.img([1014,y,140,38],'',g,src_bind=f'bag.nc{i}')
            states=[self.asset(tick(30,on)) for on in (0,1)]
            self.img([1163,y+4,30,30],states[0],g,bind=f'bag.nk{i}',src_names=states)
        # Buttons. bag.go: 1 a place is near, 2 none here, 3 open the other list. bag.second: 1 pin, 2 unpin.
        for i,k in enumerate(('Pin recipe','Unpin')):
            self.btn(666,762,230,94,k,cook(4),False,self.cond(rich+f' && bag.second == {i+1}'))
        self.btn(666,762,230,94,'Back',cook(7),False,self.cond(rich+' && bag.back'))
        for half,g in ((True,rich),(False,self.cond(plain+' && bag.found'))):
            x,w=(906,292) if half else (666,532)
            on=self.cond(g+' && bag.go == 1');off=self.cond(g+' && bag.go == 2')
            self.own(x,762,chrome.pill(w,94,True),on);self.own(x,762,chrome.slab(w,94,'#5b4a42','#8b7466',round_=True),off)
            self.img([x+12,777,268,60] if half else [x+16,777,500,60],'',self.cond(g+' && bag.go > 0 && bag.go < 3'),src_bind='bag.goText' if half else 'bag.goWide')
            self.hit([x,762,w,94],cook(3),'Show the nearest place on the map',on)
        self.btn(666,762,532,94,'Cook more',cook(8),True,self.cond(rich+' && bag.go == 3'))
        # Where it is found, and everything it goes into.
        found=self.cond(plain+' && bag.found')
        self.txt(850,290,340,38,'Found in',25,'FFE9C0','l',found);self.img([850,326,340,44],'',found,src_bind='bag.where')
        listed=self.cond(plain+' && bag.uses > 0')
        self.own(658,396,chrome.section(548),listed)
        self.txt(680,396,270,40,'Used in',26,'471A07','l',self.cond(listed+' && bag.tab == 2'))
        self.txt(680,396,270,40,'Builds',26,'471A07','l',self.cond(listed+' && bag.tab == 3'))
        scroll=dict(id='uses',rect=[660,442,546,306],count_bind='bag.uses',row_h=102,bar='#FFFFE2A0',bar_w=8,reset_bind='bag.pick',show_bind=listed)
        def row(**extra):
            self.ws[-1].update(repeat=24,repeat_bind='bag.uses',repeat_dy=102,scroll='uses',**extra)
        self.own(664,446,chrome.row(526,96),listed);row();self.ws[-1]['scroll']=scroll
        self.img([672,456,74,74],'',listed,src_bind='bag.ua{i}');row()
        self.img([756,451,296,46],'',listed,src_bind='bag.un{i}');row()
        self.img([756,493,296,38],'',listed,src_bind='bag.ug{i}');row()
        self.img([1046,451,136,84],'',listed,src_bind='bag.us{i}');row()
        self.hit([666,447,520,94],self.action('bag.use',kind='module',action='kk.use',argument='$payload'),'See what it needs',listed);row(payload='$bag.ud{i}')
        # Gifts.
        self.img([850,284,340,44],'',gift,src_bind='bag.raise');self.img([850,330,340,40],'',gift,src_bind='bag.ranks')
        self.own(658,396,chrome.section(548),gift);self.txt(680,396,270,40,'Who gains most',26,'471A07','l',gift)
        for i in range(3):
            y=450+104*i;g=self.cond(gift+f' && bag.gives > {i}')
            self.own(664,y,chrome.row(536,98),g);self.img([676,y+5,84,84],'',g,src_bind=f'bag.ga{i}')
            self.img([780,y+6,270,46],'',g,src_bind=f'bag.gn{i}');self.img([780,y+50,270,38],'',g,src_bind=f'bag.gp{i}')
            self.img([1064,y+5,120,84],'',g,src_bind=f'bag.gg{i}')
        self.txt(676,470,520,60,'Everyone on this board is at the limit',28,'FFE9C0','c',self.cond(gift+' && bag.gives == 0'))
    def supplies(self):
        """Items: list on the left, what it does and who gets it on the right."""
        idle=self.cond('kk.healPick == 0 && kk.healError == 0')
        ready=self.cond('kk.recover && pc.pad && pc.top == 0 && @flag:cmd.open == 0')
        browse=self.cond(idle+' && bag.tab < 5')
        selected=self.cond(browse+' && bag.count > 0')
        quick=self.cond(idle+' && bag.tab == 5')
        def tab(i):
            return self.action('bag.tab'+str(i),kind='module',action='kk.tab',argument=i)
        def cook(i):
            return self.action('cook'+str(i),kind='module',action='kk.cook',argument=i)
        def heal(i):
            return self.action('recover'+str(i),kind='module',action='kk.recover',argument=i)
        for i,(k,ic) in enumerate(zip(['Recovery','Meals','Ingredients','Materials','Gifts','Shortcuts'],[33,6,1,24,37,None])):
            x=24+i*199;on=self.cond(f'bag.tab == {i}')
            self.own(x,20,chrome.subtab(196,112));self.own(x,20,chrome.subtab(196,112,True),on)
            if ic is None:self.own(x+70,26,palette_icon(58))
            else:self.img([x+68,24,62,62],battle.item_art(ic,62))
            self.txt(x+8,86,180,40,k,27,'FFF3D0','c');self.txt(x+8,86,180,40,k,27,'5A3A02','c',on)
            self.hit([x,14,196,124],tab(i),k,idle)
        # Meals: what is in the bag, or what the ingredients can make.
        choice=self.cond(browse+' && bag.cooks');listed=self.cond(browse+' && bag.cooks == 0')
        self.own(30,152,chrome.head(600,46),listed)
        self.txt(50,152,300,44,'Item',28,'FFF3B8','l',listed);self.txt(300,152,308,44,'Have',26,'FFE9C0','r',listed)
        for i,k in enumerate(('In bag','Can cook')):
            x=30+296*i;on=self.cond(f'{choice} && bag.view == {i}');off=self.cond(f'{choice} && bag.view == {1-i}')
            self.own(x,150,chrome.subtab(304,50),off);self.own(x,150,chrome.subtab(304,50,True),on)
            self.txt(x,150,304,46,k,28,'FFF3D0','c',off);self.txt(x,150,304,46,k,28,'5A3A02','c',on)
            self.hit([x+6,143,292,60],cook(i+1),k,off)
        scroll=dict(id='bag',rect=[26,204,610,668],count_bind='bag.count',row_h=95,bar='#FFFFE2A0',bar_w=8,reset_bind='bag.tab',show_bind=browse)
        choose=self.action('bag.select',kind='module',action='kk.bag',argument='$payload')
        def row(**extra):
            self.ws[-1].update(repeat=100,repeat_bind='bag.count',repeat_dy=95,scroll='bag',**extra)
        self.own(30,206,chrome.row(590,89),browse)
        row();self.ws[-1]['scroll']=scroll
        self.own(30,206,chrome.row(590,89,off=True),'bag.off{i}')
        row()
        self.own(30,206,chrome.row(590,89,True),'bag.on{i}')
        row()
        self.img([44,213,72,72],'',browse,src_bind='bag.art{i}')
        row()
        self.img([130,214,384,70],'',browse,src_bind='bag.row{i}')
        row()
        self.img([510,214,100,70],'',self.cond(browse+' && bag.view == 0'),src_bind='bag.num{i}')
        row()
        self.img([480,214,130,70],'',self.cond(browse+' && bag.view'),src_bind='bag.num{i}')
        row()
        self.hit([32,207,584,87],choose,'Inspect item',browse)
        row(payload='$bag.id{i}')
        self.txt(30,390,600,100,'No items in this category',33,CREAM,'c',self.cond(browse+' && bag.count == 0'))
        self.own(652,152,chrome.panel(560,718),selected)
        self.own(658,158,chrome.fade(548,56,chrome.ORANGE),selected)
        self.img([676,158,520,56],'',selected,src_bind='bag.name')
        self.own(676,232,chrome.tile(150,150,cols=('#8a7469','#6d5a50')),selected)
        self.own(684,240,chrome.box(134,132,10,['#7d695e','#5f4e45']),selected)
        self.img([688,243,126,126],'',selected,src_bind='bag.large')
        cure=self.cond(selected+' && bag.heal');plain=self.cond(selected+' && bag.heal == 0 && bag.dish == 0 && bag.part == 0 && bag.gift == 0')
        rich=self.cond(selected+' && (bag.dish || bag.part)');gift=self.cond(selected+' && bag.gift')
        self.txt(850,234,330,40,'Restores',27,'FFE9C0','l',cure)
        self.img([850,274,330,56],'',cure,src_bind='bag.give')
        self.img([850,328,330,50],'',cure,src_bind='bag.have')
        self.img([850,240,330,50],'',plain,src_bind='bag.have')
        self.img([677,410,510,148],'',self.cond(plain+' && bag.uses == 0'),src_bind='bag.desc')
        self.uses(plain,rich,gift,cook,browse)
        # Who gets it: the same fighter as on the Characters pages.
        self.own(658,398,chrome.section(548),cure);self.txt(680,398,260,40,'Who gets it',26,'471A07','l',cure)
        for i,key in enumerate(('fight.who','fight.ally0Who','fight.ally1Who')):
            x=690+i*172;y=440;here=self.cond(cure+f' && {key} > 0');on=self.cond(cure+f' && {key} > 0 && pc.choice == {i}')
            self.own(x-24,y-24,chrome.disk(118),here);self.own(x-24,y-24,chrome.disk(118,halo='#FFF02A'),on)
            self.img([x,y,118,118],'',here,src_bind=battle.FACES[key])
            self.img([x-24,y+126,166,36],'',here,src_bind=battle.nick(key,166,36,25,'FFF9EA','c'))
            bar=self.cond(cure+f' && {key} > 0 && kk.whoTop{i} > 0')
            self.own(x-12,y+166,chrome.groove(142,22),bar)
            self.ws.append(dict(type='bar',rect=[x-8,y+170,134,14],bind='kk.whoHp'+str(i),max_bind='kk.whoTop'+str(i),color='#FFFFFFFF',bg='#00000000',frame=0,image=self.asset(chrome.bar(134,14)),**gate(bar)))
            self.hit([x-22,y-8,162,204],self.pick('fighter',i),'Heal this fighter',self.cond(cure+f' && {key} > 0 && pc.choice != {i}'))
        calm=self.cond(cure+' && kk.healNotice == 0')
        self.img([672,646,520,44],'',self.cond(cure+' && kk.healthLive'),src_bind='kk.healthLine')
        self.img([672,690,520,50],'',self.cond(calm+' && kk.recover'),src_bind='kk.healPreview')
        self.txt(672,690,520,50,'HP is full',30,'CFFF8E','c',self.cond(calm+' && kk.fullHp'))
        self.img([672,690,520,50],'',self.cond(cure+' && kk.healNotice > 0'),src_bind='kk.healed')
        self.txt(672,690,520,50,'Not possible right now',29,GOLD,'c',self.cond(calm+' && kk.healthLive == 0'))
        self.btn(666,762,230,94,'Shortcut',tab(5),False,cure)
        off=self.cond(cure+' && ('+ready+' == 0 || kk.healNotice > 0)')
        self.own(906,762,chrome.slab(292,94,'#5b4a42','#8b7466',round_=True),off);self.txt(906,762,292,90,'Use one',34,'C9B8AA','c',off)
        for i in range(1,7):
            self.btn(906,762,292,94,'Use one',heal(i),True,self.cond(f'{selected} && {ready} && bag.heal == {i} && kk.healNotice == 0'))
        self.tip('Choose who gets it, then tap Use one.',cure)
        self.btn(666,762,532,94,'Set as battle shortcut',tab(5),False,self.cond(plain+' && bag.tab == 0'))
        self.tip('Tap an item to read about it.',self.cond(browse+' && bag.heal == 0 && bag.dish == 0 && bag.part == 0 && bag.uses == 0 && bag.gift == 0'))
        self.tip('Eat it from the main menu, under Items. The whole team gets the boost.',self.cond(rich+' && bag.dish && bag.view == 0'))
        self.tip('Go cook shows the nearest place that makes it on your map.',self.cond(rich+' && bag.dish && bag.view'))
        self.tip('Vehicle parts are built at an R&D spot.',self.cond(rich+' && bag.part'))
        self.tip('Tap an entry to see everything it needs.',self.cond(plain+' && bag.uses > 0'))
        self.tip('Give it to them on the Community page of the main menu.',gift)
        self.txt(48,450,1090,107,'Reload without saving',32,'FFAA81','c','kk.healError')
        def assign(i):
            return self.action('assign'+str(i),kind='module',action='kk.assign',argument=i)
        well=self.cond(quick+' && bag.error == 0');drop=self.cond(well+' && bag.drop')
        editing=self.cond(well+' && bag.allowed');free=self.cond(well+' && bag.busy == 0')
        self.own(30,158,chrome.plate(1180,96),quick)
        self.txt(70,172,1100,66,'Pick an item under Recovery first',34,GOLD,'c',self.cond(free+' && bag.allowed == 0 && bag.drop == 0'))
        self.txt(70,172,1100,66,'Not possible right now',34,GOLD,'c',self.cond(well+' && bag.busy'))
        self.txt(70,172,1100,66,'Tap the shortcut to remove',34,GOLD,'c',self.cond(drop+' && bag.busy == 0'))
        self.txt(70,172,500,66,'Choose a slot for',34,CREAM,'r',editing)
        self.img([596,170,498,70],'',editing,src_bind='bag.candidate')
        self.txt(70,172,1100,66,'Reload without saving',33,'FFAA81','c',self.cond(quick+' && bag.error'))
        for i,face in enumerate('AXYB'):
            order=[2,0,1,3][i]
            x,y=30+order%2*600,280+order//2*190
            slot='kk.item'+str(i);full=self.cond(quick+' && '+slot+' > 0')
            self.own(x,y,chrome.hexagon(580,170,['#5E2110','#3A140A']),quick)
            self.own(x,y,chrome.hexagon(580,170,['#C65F18','#8E3A0C'],'#FFF02A',6),self.cond(f'{quick} && bag.mine{i}'))
            self.txt(x+60,y,470,165,'Empty',33,'D6B397','c',self.cond(quick+' && '+slot+' == 0'))
            self.img([x+58,y+28,114,114],'',quick,src_bind='kk.ib'+str(i))
            self.img([x+184,y+23,359,69],'',quick,src_bind='kk.im'+str(i))
            self.img([x+350,y+91,180,60],'',full,src_bind='kk.n.q'+str(i))
            self.own(x+8,y-6,letter(58),quick);self.txt(x+8,y-6,58,58,face,31,'FFF9EA','c',quick)
            self.hit([x+9,y+2,562,164],assign(i+1),'Slot '+face,self.cond(f'{well} && bag.change{i}'))
        self.btn(30,690,580,96,'Back to Recovery',tab(0),False,quick)
        self.btn(630,690,580,96,'Remove a shortcut',assign(20),False,self.cond(well+' && bag.canDrop && bag.drop == 0'))
        self.btn(630,690,580,96,'Done',assign(20),True,drop)
        self.tip('Use them in a fight: tap one there, or hold Up and press its button.',quick)
    def render(self):
        self.base()
        {'items':self.supplies,'character':self.character,'stats':self.stats,'tree':self.tree,'know':self.know}[self.id]()
        tabs(self.ws,self.asset,self.hit,self.go,1 if self.id=='items' else 2)

def letter(n):
    """The plate behind a button letter."""
    q=4;im=Image.new('RGBA',(n*q,n*q));d=ImageDraw.Draw(im)
    for k,col in ((0,'#1d0a04'),(3,'#F28A3E'),(6,'#5a1c0c')):d.ellipse([k*q,k*q,(n-k)*q-1,(n-k)*q-1],col)
    return im.resize((n,n),Image.LANCZOS)

def palette_icon(n):
    """Four buttons in a cross: the shortcuts of a battle."""
    q=4;im=Image.new('RGBA',(n*q,n*q));d=ImageDraw.Draw(im);r=n*.17
    for x,y,c in [(.5,.2,'#4aa3ff'),(.2,.5,'#6fd23a'),(.8,.5,'#ff5a4a'),(.5,.8,'#ffcf2e')]:
        for k,col in ((r+2.5,'#2b1206'),(r,'#fff3d0'),(r-2.5,c)):d.ellipse([(x*n-k)*q,(y*n-k)*q,(x*n+k)*q,(y*n+k)*q],col)
    return im.resize((n,n),Image.LANCZOS)

def put_frame(im):
    ImageDraw.Draw(im).rectangle((0,0,im.width-1,im.height-4),outline='#FFF23E',width=6);return im


def tree_layout():
    from pathlib import Path
    points=[];links=[]
    for actor,(items,lines) in TREES:
        groups=list(dict.fromkeys((x//5,y//5) for i,x,y,*_ in sorted(items)))
        for i,x,y,*_ in sorted(items):
            pick=groups.index((x//5,y//5))*100+(y%5)*5+x%5+1
            points.append((actor,pick,x,y,i))
        links.extend((actor,x,y) for x,y in lines)
    def rows(name,data):
        return 'constexpr '+name+'[]={\n'+''.join('{'+','.join(map(str,row))+'},\n' for row in data)+'};\n'
    (Path(__file__).resolve().parents[1]/'native/kk/kk_tree_layout.inc').write_text(
        '// Generated from skilltree.json by party.tree_layout.\n'+rows('Point points',points)+rows('Link links',links),encoding='ascii')
    return max(len(t[0]) for _,t in TREES)

def tree_areas(atlas):
    count=tree_layout()
    for actor,(items,_) in TREES:
        key=str(3000+actor)
        atlas['zone_area'][key]=key
        atlas['areas'][key]=dict(min=[0,0],max=[2400,2400],image='module:kk:tbg:'+str(actor),clamp_view=True,
            dynamic_markers=[dict(group='skills',count=len(items),x='tn{i}x',y='tn{i}y',icon_src_bind='tn{i}s',size=112,size_world=93)])
