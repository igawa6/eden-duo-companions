"""Generate the Eden Duo package and the desktop preview from one manifest."""
from pathlib import Path
from hashlib import sha256
import json
import battle, menu, party, startup, victory
import live, field, press
import points_native
import os
import subprocess
import sys
import shutil,tempfile
import zipfile

from art import (W,H,INK,CREAM,GOLD,PAPER,FADE,MINT,DARK,RUST,ORANGE,CREW,COLORS,
                 FIELD,BATTLE,mountains,ImageDraw,canvas,txt,box,pill,medal,icon,shell,background)

ROOT=Path(__file__).resolve().parents[1]
TITLE='010051C0134F8000'
VERSION='1.53.1'
RUNTIME=17
OUT=ROOT/'out'
BUILDER=Path(os.environ.get('EDEN_COMPANIONS',ROOT.parent/'eden-duo-companions'))/'tools/build_dualscreen_package.py'
REGIONS=['East Ravine','West Area','Southeast Islands','Central Plains','Gizard Wasteland','North Mountains']
SLOTS=[f'{p}   /   {c}' for p in ['A','B','C'] for c in ['Saiyan 02','Whis 01']]
flags={'slot':0}
derived={}
actions={}
pages=[]
assets={}
labels={}
SCOPES=range(len(SLOTS))


def calc(name,expr):
    if name in derived:
        assert derived[name]==expr, name
    derived[name]=expr
    return name


def scoped(name,default=0,mode='slot'):
    # A profile has two independent chapter stores. The story logs are explicitly
    # bound to the relevant episode even when opened from the other chapter.
    indexes=list(SCOPES) if mode=='slot' else list(range(1 if mode=='dlc' else 0,6,2))
    for i in indexes:
        flags.setdefault(f's{i}.{name}',default)
    selector='@flag:slot' if mode=='slot' else 'profile'
    expr=''.join(f'{selector} == {j} ? @flag:s{i}.{name} : ' for j,i in enumerate(indexes[:-1]))
    calc(name,expr+f'@flag:s{indexes[-1]}.{name}')
    return name


calc('profile','floor(@flag:slot / 2)')
calc('chapter','@flag:slot % 2')
for key in ['region','focus','hero','fish','fin','drink','bean','medals','drinkM','combo',
            'attempts','form','planSlot','passive','skillGoal','boardPick','gohan','piccolo']:
    scoped(key)
for i in range(7):
    scoped(f'ball{i}')
for key in ['errands','team','raditz']:
    scoped(key,mode='story')
for key in ['sessions','water','recipient','target']:
    scoped(key,3 if key=='target' else 0,mode='dlc')


def asset(im):
    digest=sha256(str(im.size).encode()+im.tobytes()).hexdigest()
    key=digest[:9]+'.png'
    if key in assets and (assets[key].size!=im.size or assets[key].tobytes()!=im.tobytes()):
        key=digest[:18]+'.png'
    if key not in assets:
        assets[key]=im
    return 'file:img/'+key


def action(key,**args):
    if key in actions:
        assert args==actions[key],key
    actions[key]=args
    return key


def go(dest):
    return action('go.'+dest,kind='page',page=dest,transition='fade',duration_ms=120)


def hit(r,key,label,gate=None,val=1):
    w=dict(type='rect',rect=r,color='#00000000',frame=0,on_tap=key)
    if gate:
        w.update(hide_bind=gate,keep_min=val,keep_max=val)
    widgets.append(w)
    w['_label']=label
    labels.setdefault(key,label)


def change(r,name,value,label,mode='slot'):
    if isinstance(value,str):
        ref=calc('set'+str(len(derived)),value) if not value.startswith('$') else value[1:]
        value='$'+ref
    for i in SCOPES:
        dst=i if mode=='slot' else i//2*2+int(mode=='dlc')
        flag=f's{dst}.{name}'
        assert flag in flags
        key=action('edit.'+flag+'.'+str(value),kind='flag',flag=flag,value=value)
        hit(r,key,label,'@flag:slot',i)


def dynamic(r,bind,options):
    assert all(im.size==tuple(r[2:]) for im in options)
    srcs=[asset(im) for im in options]
    widgets.append(dict(type='image',rect=r,src=srcs[0],src_names=srcs,bind=bind,color='#FFFFFFFF'))


def caption(r,bind,options,size=33,color=GOLD,kind=0,align='m'):
    def draw(label):
        im=canvas(*r[2:])
        txt(im,{'m':r[2]//2,'l':6,'r':r[2]-6}[align],r[3]//2-2,label,size,color,align,kind,r[2]-14)
        return im
    dynamic(r,bind,[draw(s) for s in options])


def button(r,label,dest,active=False):
    pill(bg,*r,label,active)
    hit(r,go(dest),label)


def choice(r,name,index,label,mode='slot',selected=None,size=30):
    def draw(on):
        im=canvas(*r[2:])
        pill(im,0,0,*r[2:],label,on,size)
        return im
    dynamic(r,calc(f'is_{name}_{index}',f'{selected or name} == {index}'),[draw(False),draw(True)])
    change(r,name,index,label,mode)


def stepper(x,y,name,maximum=99,minimum=0,mode='slot',width=340):
    for dx,symbol,op in [(0,'−','-'),(width-88,'+','+')]:
        r=[x+dx,y,88,85]
        pill(bg,*r,symbol,False,48)
        change(r,name,f'clamp({name} {op} 1, {minimum}, {maximum})',name+' '+symbol,mode)
    caption([x+88,y,width-176,85],name,range(maximum+1),43,GOLD,1)


def start(pid,title,tab,sections=(),style='amber'):
    global bg,widgets
    bg=shell(title,tab,style)
    widgets=[]
    pages.append(dict(id=pid,title=title,widgets=widgets))
    r=[930,15,290,78]
    button(r,'Area map','live')
    txt(bg,40,179,'MANUAL   /   YOUR NOTES',
        27,INK if style=='paper' else CREAM,kind=2,edge=0 if style=='paper' else 2)
    if sections:
        width=min(250,777//len(sections))
        for i,(label,dest) in enumerate(sections):
            button([1208-width*(len(sections)-i),138,width-9,80],label,dest,pid==dest)
    menu.tabs(widgets,asset,hit,go,[0,3,2,2,1,4][tab])


def end():
    widgets.insert(0,dict(type='image',rect=[0,0,W,923],src=asset(bg.crop((0,0,W,923))),color='#FFFFFFFF'))


STORY=[('Main','main'),('Sub','sub'),('DLC','dlc')]
ITEMS=[('Bag','bag'),('Meals','meals')]
PARTY=[('Party','party'),('Change','swap')]
SKILL=[('Training','training'),('Moves','moves'),('Know-How','know')]
BOARD=[('Board','board'),('Emblems','emblems')]

# Low two bits store completion. The higher bits hold a single optional detour.
calc('giant','errands % 2')
calc('nam','floor(errands / 2) % 2')
calc('pin','floor(errands / 4)')
calc('detour','chapter == 1 ? 0 : pin')
calc('remaining','2 - giant - nam')
calc('collected',' + '.join('ball'+str(i) for i in range(7)))
calc('missing','(fish == 0) + (fin == 0)')
calc('left','max(0, target - sessions)')


def map_pages():
    # The Area Map (field.py). The manual area plan, regions and radar pages were removed.
    global widgets, atlas
    widgets=[]
    pages.append(dict(id='live',title='Area Map',widgets=widgets))
    atlas=field.install(widgets,asset,action,hit,go,calc)
    menu.tabs(widgets,asset,hit,go,0)
    # The tab of the page already open closes whatever covers the map.
    hit([0,936,186,144],action('mapHome',kind='module',action='kk.home'),'Map',calc('mapCovered','kk.at > 0 || kk.keyOpen || kk.card > 0'))
    party.tree_areas(atlas)
    party.common(calc)
    for i,pid in enumerate(menu.IDS[1:],1):
        widgets=[]
        pages.append(dict(id=pid,title=menu.TABS[i],widgets=widgets))
        if i<3:
            party.Screen(pid,widgets,asset,hit,go,action,calc).render()
        else:
            menu.build(i,widgets,asset,hit,go,action,calc)
    widgets=[]
    pages.append(dict(id='materials',title='Other items',widgets=widgets))
    menu.build(1,widgets,asset,hit,go,action,calc)
    for pid,title in party.PAGES.items():
        widgets=[]
        pages.append(dict(id=pid,title=title,widgets=widgets))
        party.Screen(pid,widgets,asset,hit,go,action,calc).render()
    widgets=[]
    pages.append(dict(id='palette',title='Skills',widgets=widgets))
    menu.palette(widgets,asset,hit,go)


def stories():
    start('main','Story log',1,STORY,'paper')
    box(bg,40,240,1160,210)
    txt(bg,89,281,'SAIYAN SAGA    /    EPISODE 02',27,GOLD,kind=2)
    txt(bg,86,348,'Follow Raditz!',53,CREAM,kind=2)
    txt(bg,89,406,'Catch up to Raditz and rescue Gohan.',31,FADE,kind=3)
    for i,(key,label) in enumerate([('team','Team up with Piccolo'),('raditz','Find Raditz in the East Ravine Area')]):
        y=476+122*i
        box(bg,40,y,1160,108,INK)
        txt(bg,87,y+52,label,35,CREAM)
        caption([875,y+7,277,95],key,['Mark done','Done'],32,MINT)
        change([40,y,1160,108],key,'1 - '+key,label,'story')
    box(bg,40,747,1160,150,RUST)
    txt(bg,86,790,'Before the showdown',36,CREAM,kind=2)
    caption([81,815,729,63],'remaining',['Both detours checked off','1 detour left on your list','2 detours left on your list'],30,PAPER,3,'l')
    button([838,777,311,89],'Review   ›','sub',True)
    end()
    start('sub','Story log',1,STORY,'paper')
    txt(bg,56,268,'EAST RAVINE    /    SAIYAN SAGA 02',31,INK,kind=2)
    for i,(key,title,task,reward) in enumerate([('giant','Gentle Giant','Clear out the rampaging robots.','Eighter'),
                                             ('nam','Nam the Peddler','Help Nam trade his goods.','Nam')]):
        y=314+240*i
        box(bg,40,y,1160,220)
        medal(bg,139,y+108,62,'!', '#286b92')
        txt(bg,233,y+47,title,43,CREAM,kind=2)
        txt(bg,234,y+111,task,31,FADE,kind=3)
        txt(bg,234,y+168,f'86 EXP   /   1 D Medal   /   {reward} emblem',26,GOLD)
        r=[856,y+17,293,89]
        def tile(label):
            im=canvas(293,89)
            pill(im,0,0,293,89,label,label=='Pinned')
            return im
        dynamic(r,calc('badge'+key,f'{key} ? 2 : pin == {i+1}'),[tile(t) for t in ['Pin','Pinned','Done']])
        change(r,'errands',f'{key} ? errands : errands % 4 + (pin == {i+1} ? 0 : {4*(i+1)})','Pin '+title,'story')
        caption([860,y+120,289,78],key,['Mark done','Undo'],29,MINT)
        # The mutually exclusive pin is stored alongside the two completion bits.
        # Finishing the pinned errand clears it permanently, even after an undo.
        change([856,y+114,293,93],'errands',
               f'errands + (1 - 2 * {key}) * {i+1} - (pin == {i+1} ? {4*(i+1)} : 0)',
               'Complete '+title,'story')
    txt(bg,63,845,'Window ends at Rumble with Raditz.',31,INK)
    button([853,799,315,93],'Area map   ›','live')
    end()
    start('dlc','Special training',1,STORY)
    box(bg,40,241,1160,178)
    txt(bg,88,286,'A NEW POWER AWAKENS    /    PART 1',28,GOLD,kind=2)
    txt(bg,86,363,'Train with Whis',52,CREAM,kind=2)
    caption([782,277,366,99],'left',['Goal reached']+[f'{i} to go' for i in range(1,21)],36,MINT)
    for i,(key,label) in enumerate([('sessions','Sessions complete'),('target','Personal goal'),('water','Sacred Water in bag')]):
        y=436+i*116
        box(bg,40,y,1160,105,INK)
        txt(bg,90,y+50,label,34)
        stepper(780,y+10,key,20 if key=='target' else 99,int(key=='target'),'dlc',365)
    txt(bg,57,844,'Planned recipient',32,CREAM,edge=2)
    for i,s in enumerate(['Goku','Vegeta']):
        choice([536+i*318,804,307,86],'recipient',i,s,'dlc')
    end()


def inventory():
    start('bag','Inventory',4,ITEMS)
    for i,(key,label) in enumerate([('drink','Vitadrink'),('bean','Senzu Bean'),('fish','Lean Giant Fish'),
                                    ('fin','Giant Fish Fin Muscle'),('medals','D Medal')]):
        y=240+i*111
        box(bg,40,y,1160,101,INK if i%2 else DARK)
        txt(bg,91,y+48,label,34)
        if key in ('fish','fin'):
            txt(bg,720,y+48,'Recipe  ›',26,GOLD,'r')
            hit([51,y,692,101],go('meals'),'Recipe')
        stepper(794,y+8,key,99,width=350)
    box(bg,40,802,1160,100,RUST)
    txt(bg,88,850,'Boiled Fish',37,CREAM,kind=2)
    caption([387,806,399,88],'missing',['Ready to cook','1 ingredient short','2 ingredients short'],30,GOLD)
    button([844,810,306,84],'Recipe   ›','meals',True)
    end()
    start('meals','Cooking',4,ITEMS,'paper')
    box(bg,40,241,1160,221)
    medal(bg,156,352,76,'BF','#b0321a')
    txt(bg,286,302,'Boiled Fish',53,CREAM,kind=2)
    txt(bg,288,370,'Meal effect     +15% Ki DEF',31,GOLD)
    txt(bg,288,419,'Permanent     +50 HP  /  +1 Ki DEF',29,FADE)
    for i,(key,label) in enumerate([('fish','Lean Giant Fish'),('fin','Giant Fish Fin Muscle')]):
        y=484+i*130
        box(bg,40,y,1160,116,INK)
        txt(bg,84,y+56,label,33)
        caption([545,y+11,204,92],calc('has'+key,key+' > 0'),['Need 1','1 / 1'],31,MINT)
        stepper(795,y+14,key,99,width=350)
    box(bg,40,755,1160,144)
    caption([79,768,721,62],'missing',['Ready to cook in Kakarot','Missing one ingredient','Missing both ingredients'],35,GOLD,2,'l')
    txt(bg,86,858,'Amounts match your manual bag.',28,CREAM,kind=3)
    button([833,783,321,90],'Area map   ›','live',True)
    end()


def roster():
    for i,name in enumerate(CREW):
        r=[42+i*194,239,185,172]
        def badge(on):
            im=canvas(185,172)
            box(im,1,1,182,169,'#893b1c' if on else INK,GOLD if on else RUST,9,4)
            medal(im,92,64,50,['GK','V','GH','P','K','T'][i],COLORS[i],on)
            txt(im,92,138,name,28,GOLD if on else CREAM,'m')
            return im
        dynamic(r,calc(f'hero{i}',f'hero == {i}'),[badge(False),badge(True)])
        change(r,'hero',i,name)


def characters():
    start('party','Characters',2,PARTY)
    roster()
    for i,(role,k) in enumerate([('LEADER',0),('SUPPORT 1',2),('SUPPORT 2',3)]):
        x=40+i*390
        box(bg,x,442,378,294)
        txt(bg,x+189,484,role,29,GOLD,'m',2)
        medal(bg,x+189,592,69,['GK','V','GH','P','K','T'][k],COLORS[k])
        txt(bg,x+189,688,CREW[k],36,CREAM,'m',2)
    box(bg,40,764,1160,137,INK)
    txt(bg,88,798,'SAMPLE PARTY   /   INSPECTING',23,FADE)
    caption([81,825,383,62],'hero',CREW,37,GOLD,2,'l')
    button([552,789,241,86],'Skills   ›','training')
    button([805,789,350,86],'Try a swap   ›','swap',True)
    end()
    start('swap','Characters',2,PARTY)
    roster()
    for i,s in enumerate(['Piccolo','Draft']):
        x=44+i*585
        box(bg,x,444,563,260)
        txt(bg,x+282,502,['SUPPORT 2   /   EXAMPLE','SUPPORT 2   /   PREVIEW'][i],29,FADE,'m',2)
        if i:
            caption([x+30,543,500,120],'hero',CREW,55,GOLD,2)
        else:
            txt(bg,x+282,601,s,55,CREAM,'m',2)
    box(bg,40,745,1160,150,INK)
    caption([69,774,722,96],calc('eligible','hero == 0 || hero == 2 || hero == 3'),
            ['Preview only. Check eligibility in game.','Already in the example party.'],31,CREAM,0,'l')
    button([818,776,331,89],'Back to party','party',True)
    end()
    for pid in ['training','moves','know']:
        start(pid,'Skills',3,SKILL,'paper')
        roster()
        box(bg,40,435,1160,460)
        caption([77,453,470,80],'hero',CREW,44,GOLD,2,'l')
        if pid=='training':
            txt(bg,1143,491,'D MEDAL GOAL',28,FADE,'r',2)
            for i,(key,label) in enumerate([('medals','In your bag'),('skillGoal','Training cost')]):
                txt(bg,85,596+i*105,label,34)
                stepper(792,551+i*105,key,width=350)
            caption([76,776,665,90],calc('shortfall','skillGoal == 0 ? 100 : max(0, skillGoal - medals)'),
                    ['Enough D Medals']+[f'Collect {i} more' for i in range(1,100)]+['Set the cost shown in game'],34,MINT,0,'l')
            button([791,777,350,86],'Area map   ›','live',True)
        elif pid=='moves':
            txt(bg,1142,491,'SLOT TO REVIEW',28,FADE,'r',2)
            for i in range(4):
                choice([90+i%2*543,551+i//2*109,516,96],'planSlot',i,'Attack slot   0'+str(i+1))
            txt(bg,84,823,'Review your equipped moves in Kakarot.',31,CREAM)
        else:
            txt(bg,1142,491,'PASSIVE TO REVIEW',28,FADE,'r',2)
            for i,name in enumerate(['Battle Instincts','Heavy Blow','Unbridled Power']):
                choice([78+i*363,572,350,104],'passive',i,name,size=29)
            caption([81,718,1067,99],'passive',['Compare the effect before equipping.',
                'Check the target’s stun gauge during combat.','Review the HP cost during battle.'],35,CREAM)
        end()


def community():
    # Socket numbers follow the Z from top left to bottom right. Zero = unplaced.
    sockets=[(234,396),(595,396),(962,396),(598,548),(234,700),(595,700),(962,700)]
    links=[(1,2),(2,3),(3,4),(4,5),(5,6),(6,7)]
    start('board','Community',5,BOARD,'paper')
    txt(bg,61,284,'Z Warrior',42,INK,kind=2)
    choice([393,238,353,84],'boardPick',0,'Place Gohan')
    choice([763,238,400,84],'boardPick',1,'Place Piccolo')
    d=ImageDraw.Draw(bg)
    for a,b in links:
        d.line([sockets[a-1],sockets[b-1]],INK,21)
        d.line([sockets[a-1],sockets[b-1]],'#d8802b',13)
    calc('father','gohan == 3 || gohan == 5')
    calc('mentor','gohan > 0 && piccolo > 0 && abs(gohan - piccolo) == 1')
    for j,(a,b) in enumerate(links):
        x1,y1=sockets[a-1]
        x2,y2=sockets[b-1]
        x,y=min(x1,x2)-9,min(y1,y2)-9
        w,h=abs(x2-x1)+19,abs(y2-y1)+19
        glow=canvas(w,h)
        ImageDraw.Draw(glow).line([(x1-x,y1-y),(x2-x,y2-y)],'#fff340',11)
        if 4 in (a,b):
            cond=f'gohan == {b if a==4 else a}'
        else:
            cond=f'(gohan == {a} && piccolo == {b}) || (gohan == {b} && piccolo == {a})'
        dynamic([x,y,w,h],calc('link'+str(j),cond),[canvas(w,h),glow])
    for i,(x,y) in enumerate(sockets,1):
        r=[x-73,y-72,146,144]
        def token(k):
            im=canvas(146,144)
            medal(im,73,63,54,['+','GH','P','GK'][k],['#ad753d',COLORS[2],COLORS[3],COLORS[0]][k],k!=0)
            if k:
                txt(im,73,124,['','Gohan','Piccolo','Goku'][k],24,CREAM,'m',0,135,2)
            return im
        if i==4:
            dynamic(r,'chapter',[token(3),token(3)])
            continue
        dynamic(r,calc('socket'+str(i),f'gohan == {i} ? 1 : piccolo == {i} ? 2 : 0'),
                [token(k) for k in range(3)])
        for pick,(name,other) in enumerate([('gohan','piccolo'),('piccolo','gohan')]):
            result=calc(f'{name}to{i}',f'{other} == {i} ? {name} : {name} == {i} ? 0 : {i}')
            for slot in SCOPES:
                flag=f's{slot}.{name}'
                hit(r,action(f'place.{flag}.{i}',kind='flag',flag=flag,value='$'+result),
                    f'Place {name} at {i}',calc('selection','2 * @flag:slot + boardPick'),slot*2+pick)
    box(bg,38,779,1164,127)
    caption([68,786,751,60],calc('bonus','father + 2 * mentor'),
            ['Tap a free socket to place an emblem','Goku + Gohan    /    +2 each',
             'Gohan + Piccolo    /    +2 each','Goku +2    /    Gohan +4    /    Piccolo +2'],31,GOLD,2,'l')
    txt(bg,75,866,'Tap its socket again to remove it. Goku stays fixed.',25,CREAM,kind=3)
    button([853,799,309,86],'Compare   ›','emblems',True)
    end()
    start('emblems','Community',5,BOARD,'paper')
    box(bg,40,240,1160,136)
    medal(bg,133,308,54,'GH',COLORS[2])
    txt(bg,228,305,'Gohan',46,CREAM,kind=2)
    txt(bg,1141,305,'BASE PROFICIENCY CAPS',29,FADE,'r',2)
    for i,(name,v) in enumerate(zip(['Z Warrior','Cooking','Training','Development','Gods','Adult','Adventure'],
                                   [25,10,25,12,25,8,15])):
        x,y=69+577*(i//4),425+i%4*90
        txt(bg,x,y,name,31,INK)
        txt(bg,x+490,y,v,31,INK,'r')
        box(bg,x,y+26,493,17,INK,INK,4,0)
        box(bg,x+3,y+29,round(487*v/25),11,'#d74d18',INK,3,0)
    box(bg,40,796,1160,105)
    txt(bg,88,846,'Link with Goku or Piccolo for +2 each.',31,GOLD)
    button([843,807,307,83],'Back to board','board')
    end()


def shorten():
    # About a thousand picture references: two characters instead of nine keep the manifest small.
    digits='0123456789abcdefghijklmnopqrstuvwxyz'
    names={k:digits[i//36]+digits[i%36]+'.png' for i,k in enumerate(sorted(assets))}
    assert len(names)<=36*36
    def walk(o):
        if isinstance(o,dict):return {k:walk(v) for k,v in o.items()}
        if isinstance(o,list):return [walk(v) for v in o]
        return 'file:img/'+names[o[9:]] if isinstance(o,str) and o.startswith('file:img/') else o
    global atlas
    for page in pages:page['widgets'][:]=[walk(w) for w in page['widgets']]
    atlas=walk(atlas)
    moved={names[k]:im for k,im in assets.items()}
    assets.clear();assets.update(moved)


def build():
    map_pages()
    global widgets
    widgets=[]
    pages.append(dict(id='fight',title='Battle',widgets=widgets))
    controls=battle.install(widgets,asset,action,hit,calc)
    controls['enforce']+=party.menu_rules(action,calc)+field.map_rules(action,calc)
    # Gestures are sampled after the native module. Relay only a changed
    # portrait and quarter-resolution canvas position for the next frame.
    calc('cm.hand','@drag && kk.board >= 0 && @drag_payload > 0 && @drag_payload < 360 ? @drag_payload * 262144 + floor(max(0,min(1239,@drag_x)) / 4) * 512 + floor(max(0,min(1079,@drag_y)) / 4) : 0')
    reset=action('tree.reset',kind='view_reset',view='skillpan',enabled_bind='kk.tReset')
    controls['enforce'].append(dict(flag='cmd.wake',action=reset,every_ms=16))
    sync=action('cm.sync',kind='flag',flag='cm.cursor',value='$cm.hand',enabled_bind=calc('cm.moved','cm.hand > 0 ? 1 : @flag:cm.cursor > 0'))
    controls['enforce'].append(dict(flag='cmd.wake',action=sync,every_ms=32))
    # The host logs every refused rule. One slow poll while idle wakes the per-tick rules above.
    need=calc('wake.need','cm.moved || kk.tWake || route.drag')
    wake=action('wake',kind='flag',flag='cmd.wake',value=1,enabled_bind=need)
    controls['enforce'].append(dict(flag='cmd.wake',value=False,action=wake,every_ms=64))
    rest=action('wake.end',kind='flag',flag='cmd.wake',value=0,enabled_bind=calc('wake.idle',need+' == 0'))
    controls['enforce'].append(dict(flag='cmd.wake',action=rest,every_ms=16))
    widgets=[]
    pages.append(dict(id='victory',title='Victory',widgets=widgets))
    victory.install(widgets,asset,action,hit,calc)
    for i,dest in enumerate(menu.IDS+['victory'],1):
        controls['page_binds'].append(dict(point='kk.nav',equals=i,when_equal=dict(page=dest)))
    table=press.install(pages,asset,field.text)
    names=press.HEADER.with_name('kk_nicks_gen.inc')
    if '--press' in sys.argv:
        press.HEADER.write_text(table,encoding='utf8',newline='\n');names.write_text(battle.nick_table(),encoding='utf8',newline='\n');print('wrote',press.HEADER.name,names.name);return
    assert press.HEADER.read_text(encoding='utf8')==table and names.read_text(encoding='utf8')==battle.nick_table(),'run gen.py --press, then build the module again'
    startup.install(pages,asset,calc)
    if (ROOT/'build/gallery.on').exists():  # test builds only: pictures of the game, drawn over the title screen
        for page in pages:
            for line in (ROOT/'build/gallery.txt').read_text().splitlines():
                x,y,w_,h_,src=line.split(' ',4)
                if src.startswith('#'):
                    from PIL import Image as I
                    page['widgets'].append(dict(type='image',rect=[int(x),int(y),int(w_),int(h_)],src=asset(I.new('RGB',(8,8),src)),color='#FFFFFFFF'))
                else:page['widgets'].append(dict(type='image',rect=[int(x),int(y),int(w_),int(h_)],src='module:'+src,color='#FFFFFFFF'))
    shorten()
    # Reset behind the curtain on loss of the player, never on battle entry.
    controls['page_binds'].insert(0,dict(point='game.stay',equals=0,when_equal=dict(page='live')))
    # Peanuts Native rt_scan_root scans just 4095 bytes for title_id.
    m=dict(title_id=TITLE,format=1,min_runtime=RUNTIME,name='Kakarot Thor Companion',**controls,preload=field.PRELOAD,map=atlas,
           canvas_w=W,canvas_h=H,background='#FF29150F',nav=False,
           haptics=dict(enabled=True,respect_system=True,tap='click',hold='light',refused='off'),
           flags=dict(flags,detail=0,communityView=0,questView=0,questPick=0,bonusPick=0,**{'cmd.zoom':0,'cmd.world':0,'cm.cursor':0,'cmd.wake':0},**party.FLAGS,**battle.transient()),persist_flags=list(flags),actions=actions,
           derived=[dict(name=k,expr=v) for k,v in derived.items()],pages=pages)
    # Since 0.9.8 the module reads the data points (points_native.py, kk_points.inc) and the data
    # file ships none; its derived values go to the end of the manifest's list.
    # Peanuts Native 0.2.2.1 leaves a package out of its list when it has more than 64 enforce
    # rules, without an error (Thor install tests 1.2.x-1.5.0, 2026-12-15).
    assert len(m['enforce'])<=64, len(m['enforce'])
    preview_m=dict(m,derived=list(m['derived']))
    # Preview labels and long repeated file names consume the Thor manifest budget.
    m['pages']=[dict(page,widgets=[{k:v for k,v in w.items() if k!='_label'} for w in page['widgets']]) for page in pages]
    # Compact repeated load guards on-device. Preview retains descriptive names.
    m['derived'].append(dict(name='g',expr='game.loaded'))
    for page in m['pages']:
        for w in page['widgets']:
            if w.get('need_bind')=='game.loaded':w['need_bind']='g'
    shipped,moved,npoints,_=points_native.ship(live.data())
    assert not {d['name'] for d in moved}&{d['name'] for d in m['derived']}
    m['derived']=m['derived']+moved
    # Keep identifiers and arithmetic intact, including the minus operator.
    import re
    # An '@' name may itself hold ':' (mod_expr.h), so a ternary's ':' after one keeps its space:
    # '@flag:a:0' would name a flag 'a:0' that never exists (1.22.0 to 1.26.0).
    def tight(e):
        e=re.sub(r' *(==|!=|>=|<=|&&|\|\||[?><]) *',r'\1',e)
        return re.sub(r'(@[\w.:]+)? +: *',lambda a:a[1]+' :' if a[1] else ':',e)
    at=re.compile(r'@[\w.:]+')
    for d in m['derived']:
        if 'expr' in d:assert at.findall(tight(d['expr']))==at.findall(d['expr']),d
    m['derived']=[dict(d,expr=tight(d['expr'])) if 'expr' in d else d for d in m['derived']]
    # Shorten private, generated widget conditions in the shipping manifest.
    private={d['name']:'z'+str(i) for i,d in enumerate(m['derived']) if re.fullmatch(r'v[a-z]+[0-9]+',d['name']) or d['name'].startswith('loaded.')}
    assert not set(private.values()).intersection(d['name'] for d in m['derived'])
    def rename(v):
        return re.sub(r'(?<![.\w])v[a-z]+[0-9]+(?![.\w])',lambda a:private.get(a[0],a[0]),v)
    for d in m['derived']:
        d['name']=private.get(d['name'],d['name'])
        if 'expr' in d:d['expr']=rename(d['expr'])
    for page in m['pages']:
        for w in page['widgets']:
            for k in ['need_bind','hide_bind','bind']:
                if w.get(k) in private:w[k]=private[w[k]]
            if isinstance(w.get('scroll'),dict):  # a list scrolls only while its own gate is on
                w['scroll']={k:private.get(v,v) if isinstance(v,str) else v for k,v in w['scroll'].items()}
            if w.get('src')=='' and w.get('src_bind'):w.pop('src')
    left=set(re.findall(r'(?<![.\w@:/])v[a-z]+[0-9]+(?![.\w])',json.dumps(m)))&set(private)
    assert not left,('renamed, but still used by the old name',sorted(left)[:5])
    OUT.mkdir(exist_ok=True)
    (ROOT/'build').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=os.environ.get('KK_TMP') or ROOT/'build') as tmp:
        pkg=Path(tmp)/'Kakarot'
        ds=pkg/'dualscreen'
        (ds/'img').mkdir(parents=True)
        for key,im in assets.items():
            im.save(ds/'img'/key)
        reader='dualscreen/'+live.BUILD+'.json'
        (pkg/reader).write_text(json.dumps(shipped,separators=(',',':')),encoding='utf8')
        (ds/'manifest.json').write_text(json.dumps(m,indent=1,ensure_ascii=False),encoding='utf8')
        # The Thor's native module (native/kk/build-android.sh): draws the Area Map from the game files.
        module=ROOT/'native/kk/out/010051C0134F8000.so'
        extra=['--module',f'android-arm64-v8a={module}','--build-id',live.BUILD_ID]
        # Desktop Eden Duo on Linux (native/kk/build-linux.sh).
        linux=ROOT/'native/kk/out/linux/010051C0134F8000.so'
        if linux.exists():extra+=['--module',f'linux-x86_64={linux}']
        subprocess.run([sys.executable,str(BUILDER),'--package',str(pkg),'--output',tmp,
                        '--version',VERSION,'--min-runtime',str(RUNTIME),*extra],check=True)
        # Eden's Android installer derives the add-on folder from this exact naming scheme.
        archive=OUT/f'{TITLE}-Kakarot-{VERSION}.dsmod.zip'
        staged=Path(tmp)/archive.name
        with zipfile.ZipFile(Path(tmp)/(TITLE+'.dsmod.zip')) as source, zipfile.ZipFile(staged,'w') as target:
            for entry in sorted(source.infolist(),key=lambda f:(not f.filename.endswith('.json'), f.filename!='package.json',f.filename)):
                data=source.read(entry)
                if entry.filename.endswith('.json'):
                    data=json.dumps(json.loads(data),ensure_ascii=False,separators=(',',':')).encode('utf8')
                target.writestr(entry,data,compresslevel=9)
        with zipfile.ZipFile(staged) as check:
            head=check.read('dualscreen/manifest.json')[:4095]
            assert head.startswith(('{"title_id":"'+TITLE+'"').encode('ascii')), 'Peanuts title header missing'
        shutil.copyfile(staged,archive)
    print('Thor release:',archive)
    with zipfile.ZipFile(archive) as z:
        mods={'dualscreen/modules/android-arm64-v8a/010051C0134F8000.so'} if module.exists() else set()
        if linux.exists():mods.add('dualscreen/modules/linux-x86_64/010051C0134F8000.so')
        assert set(z.namelist())=={'package.json','dualscreen/manifest.json',reader}|{'dualscreen/img/'+k for k in assets}|mods
        assert json.loads(z.read(reader))==shipped
        assert z.testzip() is None
        packed=json.loads(z.read('dualscreen/manifest.json'))
        packed.pop('module',None)
        assert packed==m
    print(len(pages),'screens,',len(assets),'assets,',len(actions),'actions,',archive.stat().st_size,'bytes')
    from preview import export
    export(preview_m,archive,OUT,labels)


if __name__=='__main__':
    build()
