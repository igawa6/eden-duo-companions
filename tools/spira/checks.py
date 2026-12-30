"""Check the touch map and the archive without game data or a running host."""
from hashlib import sha256
from pathlib import Path
import json
import re
import struct
import sys
import zipfile

def check_manifest(panel, groups):
    assert panel['title_id'] == '0100BC300CB48000'
    assert panel['min_runtime'] == 25
    assert panel['module']['abi'] == 1 and panel['requires_module']
    assert panel['module']['build_ids'] == ['1CE9F39DDB8A1A93D95309C346E66D9D00000000000000000000000000000000']
    assert panel['canvas_w'] == 1240 and panel['canvas_h'] == 1080
    persisted = panel['persist_flags']
    flags = [k for k in persisted if not k.startswith(('spira.atlas.','spira.goal.')) and k!='spira.reduce_motion']
    memory = {f'spira.atlas.{t}.{w}' for t in (1,2) for w in range(10)}
    memory.update({'spira.goal.1','spira.goal.2'})
    assert len(persisted)==len(set(persisted))==251+len(memory)
    assert set(persisted)==set(flags)|memory|{'spira.reduce_motion'}
    assert panel['enforce_gate']=={'point': 'spira.flush', 'max': 1}
    scheduled = {rule['action'] for rule in panel['enforce']}
    assert scheduled=={'save.'+k for k in memory}|{'remember.focus'}
    assert panel['actions']['remember.focus']=={'kind':'set_value','flag':'spira.pad','value':'$spira.focus'}
    for key in memory:
        assert panel['actions']['save.'+key]=={'kind':'set_value','flag':key,'value':'$'+key}
    assert len(set(flags)) == len(flags) == 250
    assert set(persisted)|{'spira.pad'} == set(panel['flags'])
    assert not any(panel['flags'].values())
    assert all(re.fullmatch(r'spira\.[12]\.[0-7]\.[0-5][0-9]', k) for k in flags)
    assert len(panel['pages']) == 1
    prefetch, image, *widgets = panel['pages'][0]['widgets']
    assert prefetch=={'type':'image','rect':[0,0,1,1],'src_hold':False,
                      'src_bind':'spira.next','need_bind':'spira.prefetch'}
    assert image['rect']==[0,0,1240,1080]
    assert image['src_bind'] == 'spira.frame' and image['src_hold']
    for w in widgets:
        x,y,width,height = w['rect']
        assert 0 <= x < x+width <= 1240 and 0 <= y < y+height <= 1080
        if w['on_tap'].startswith('browse.'):
            # Focus indicators sit on top of the full-size launch target.
            assert w['need_bind']=='spira.launcher' and y>=1052 and width>=160
            assert height==2*panel['nav']['frame']
        else:
            assert min(width,height) >= 72, w
        action = panel['actions'][w['on_tap']]
        assert action['kind'] in ('flag','module','view_zoom_step','view_reset')
        assert w['on_tap'] not in scheduled
        if action['kind'].startswith('view_'):
            assert action['view']=='spira-chart' and w['need_bind']=='spira.local'
    assert {w['on_tap'] for w in widgets} | scheduled == set(panel['actions'])

    def at(x,y,status):
        def match(w):
            left,top,width,height=w['rect']
            return (left<=x<left+width and top<=y<top+height and
                    ('need_bind' not in w or status.get(w['need_bind'])) and
                    ('hide_bind' not in w or
                     w['keep_min']<=status.get(w['hide_bind'],0)<=w['keep_max']))
        hits=[panel['actions'][w['on_tap']] for w in widgets if match(w)]
        if len(hits)==2 and hits[0].get('action')=='launch':
            return hits[-1]  # underlines above the shared gesture target
        assert len(hits)<=1, (x,y,hits)
        return hits[0] if hits else {}

    # A corner-only overlap is enough for one input to match two buttons.
    # Intersect the complete active rectangles for each independent menu.
    def disjoint(*bindings, **values):
        state={'spira.'+key:1 for key in bindings}
        if 'launcher' not in bindings:
            state['spira.navigation']=1
        state.update({'spira.'+key:value for key,value in values.items()})
        active=[]
        for widget in widgets:
            if widget.get('id')=='spira-launch':continue
            if 'need_bind' in widget and not state.get(widget['need_bind']): continue
            if 'hide_bind' in widget and not (
                widget['keep_min']<=state.get(widget['hide_bind'],0)<=widget['keep_max']): continue
            x,y,w,h=widget['rect']
            for other in active:
                a,b,r,t=other['rect']
                assert x+w<=a or a+r<=x or y+h<=b or b+t<=y, (widget,other)
            active.append(widget)

    disjoint('loadout','outfit','paged')
    disjoint('loadout','fight','paged','older','newer')
    disjoint('map','picture','step','service','floor','here','memory','local')
    assert at(992,881,{'spira.service':1})==dict(kind='module',action='chart',argument=9)
    for direction,x,bind in ((1,600,'older'),(-1,910,'newer')):
        assert at(x,294,{'spira.'+bind:1})==dict(kind='module',action='recall',argument=direction)
    disjoint('loadout','paged',gearrows=6)
    disjoint('map','picture','step','open','floor','here','memory','local')
    disjoint('confirm')
    disjoint('history','earlier','later')
    disjoint('overview','switch_game')
    assert at(912,201,{'spira.overview':1})==dict(kind='module',action='fiends',argument=0)
    for page in (1,2,3,4):
        disjoint('switch_game',fiends=page)
        status={'spira.fiends':page}
        def collection(x,y,n):
            assert at(x,y,status)==dict(kind='module',action='fiends',argument=n)
        collection(108,201,1)
        if page<=2:
            for x,y,n in ((1075,201,2),(164,889,5),(493,889,6),(887,889,7)):
                collection(x,y,n)
        else:
            collection(444,201,3)
            collection(735,201,4)
        if page==1:
            for i in range(13):
                collection(250+582*(i//7),296+84*(i%7),10+i)
            assert at(859,799,status)=={}
        else:
            assert at(246,296,status)=={}
            if page==2:
                collection(342,201,8)
                collection(899,201,9)
            if page==3:
                assert at(1084,201,status)=={}
            if page==4:
                collection(1084,201,2)
    for count in range(1,5):
        disjoint('paged',members=count)
    disjoint('profile','paged',members=4)
    disjoint('profile','paged','modes',members=4)
    for i in range(3):
        hit=at(395+188*i,202,{'spira.profile':1})
        assert hit==dict(kind='module',action='profile',argument=i)
        assert not at(395+188*i,202,{'spira.members':4})
    for x,direction in ((163,-1),(1050,1)):
        assert at(x,890,{'spira.modes':1})==dict(kind='module',action='modes',argument=direction)
        assert not at(x,890,{'spira.profile':1})
    disjoint('hub','guidehome','switch_game')
    disjoint('overview','switch_game')
    disjoint('guide','back','paged','switch_game')
    disjoint('hub','guidehome')
    disjoint('hub','guidehome','sequel')
    for n,(x,y) in enumerate(((610,201),(600,340),(900,530),(1130,730),(190,300),(290,445),(140,610),(315,730))):
        for game in (0,1):
            assert at(x,y,{'spira.hub':1,'spira.sequel':game})==dict(kind='module',action='hub',argument=n)
    disjoint('waiting')
    disjoint('launcher')
    disjoint('overview')
    disjoint('guide','paged','back',*('note.'+str(i) for i in range(6)),
             **{'row.'+str(i):10000+i for i in range(6)})

    launcher={'spira.launcher':1}
    order=panel['pages'][0]['nav_order']
    assert len(set(order))==len(order)==len(widgets)-1 and 'spira-launch' not in order
    assert panel['nav']['enabled'] and panel['nav']['toggle']=='Minus+ZR'
    assert order[:2]==[w['id'] for w in widgets[1:3]]==['launch-x','launch-x2']
    by_id={w['id']:w for w in widgets}
    assert [by_id[k]['on_tap'] for k in order[2:8]]==['tab.'+str(i) for i in (5,0,1,2,3,4)]
    assert [k for k in order if by_id[k].get('need_bind')=='spira.launcher']==order[:2]
    launch_hit=dict(kind='module',action='launch',argument='$payload')
    assert all(at(x,y,launcher)==launch_hit for x,y in ((0,0),(1100,61),(790,125),(420,1020),(627,950),(1239,1079)))
    assert at(680,200,{'spira.history':1})['argument']==3
    for row in range(3):
        assert at(1140,329+152*row,{'spira.history':1})['argument']==4+row
    navigation={'spira.navigation':1}
    for game in range(2):
        assert at(180+600*game,994,launcher)==launch_hit
        l,t,w,h=by_id[order[game]]['rect']
        assert (l+w<=530-86 if game==0 else l>=710+86-1052//6)
        assert at(l+w//2,t+h//2,launcher)==dict(kind='module',action='browse',argument=game)
        assert not at(620,554+178*game,navigation)
        assert at(961+164*game,78,launcher)==launch_hit
        # Unused header pixels must not consume a tap after either launch.
        for x in (879+164*game,961+164*game,1042+164*game):
            assert not at(x,78,navigation)
            assert at(x,78,{**navigation,'spira.switch_game':1})==dict(
                kind='module',action='game',argument=game)
    for i,tab in enumerate((5,0,1,2,3,4)):
        x=1240*i//6+100
        assert at(x,1020,launcher)['action'] in ('launch','browse')
        hit=at(x,1020,navigation)
        assert (hit['action'],hit['argument'])==('tab',tab)
    assert at(680,887,{'spira.history':1}) == {}
    assert at(240,890,{'spira.earlier':1})['argument']==-1
    assert at(1050,890,{'spira.later':1})['argument']==0
    for i in range(8):
        assert at(201,300+86*i,{'spira.overview':1})==dict(kind='module',action='group',argument=i)
    for i in range(3):
        hit=at(171+262*i,201,{'spira.loadout':1,'spira.paged':1})
        assert hit==dict(kind='module',action='loadout',argument=i)
    for i in range(2):
        assert at(187+240*i,294,{'spira.fight':1})['argument']==i
        assert at(201+586*i,801,{'spira.waiting':1})['action']=='shortcut'
    for nr in range(7):
        for i in range(6):
            hit=at(90,305+89*i,{'spira.gearrows':nr})
            assert hit==(dict(kind='module',action='gear_row',argument=i) if i<nr else {})
    outfit=next(w for w in widgets if w.get('on_tap')=='outfit')
    assert outfit['payload']=='$tap' and outfit['rect']==[43,253,1154,546]
    for x in (43,170,640,1196):
        for y in (253,512,798):
            assert at(x,y,{'spira.outfit':1,'spira.loadout':1,'spira.paged':1})==dict(
                kind='module',action='outfit',argument='$payload')
    assert not at(640,799,{'spira.outfit':1})
    chart=next(w for w in widgets if w.get('id')=='spira-chart')
    assert chart['type']=='image' and chart['src_bind']==image['src_bind']
    assert chart['src_hold'] and chart['need_bind']=='spira.picture'
    assert chart['pan_zoom'] and chart['min_zoom']==1 and chart['max_zoom']==4
    assert chart['pan_bounds']==[0,0,1,1] and chart['payload']=='$tap'
    assert chart['rect']==[44,258,1152,564]
    assert chart['view_reset_bind']=='spira.reset'
    # Image widgets read src_rect as float[4] and truncate pixel dimensions.
    def f32(v):
        return struct.unpack('f',struct.pack('f',v))[0]
    u,v,r,b=map(f32,chart['src_rect'])
    assert [int(f32(u*1240)),int(f32(v*1080)),
            int(f32(f32(r-u)*1240)),int(f32(f32(b-v)*1080))]==chart['rect']
    status={'spira.'+k:1 for k in ('map','picture','local','here','memory','step','open')}
    assert at(600,600,status)==dict(kind='module',action='pin',argument='$payload')
    status['spira.floor']=1
    for i,x in ((0,116),(1,264),(8,410),(2,548),(3,714)):
        assert at(x,198,status)==dict(kind='module',action='chart',argument=i)
    for n,x in enumerate((90,1151)):
        assert at(x,903,status)['argument']==4+n
        assert at(422+n*401,660,{'spira.confirm':1})['argument']==6+n
    assert at(918,876,status)['argument']==1
    assert at(879,193,status)['factor']==2/3 and at(1138,193,status)['factor']==1.5
    assert at(1000,199,status)['kind']=='view_reset'
    assert at(620,620,{})=={} and at(879,193,{'spira.map':1})=={}
    used=set()
    for game,sizes in enumerate(groups,1):
        for g,size in enumerate(sizes):
            for page in range((size+5)//6):
                status={'spira.guide':1,'spira.paged':int(size>6),'spira.back':1}
                assert at(81,205,status)==dict(kind="module",action="group",argument=-1)
                assert at(558,200,status)['argument']==0
                assert at(658,201,status)==dict(kind='module',action='goal',argument=0)
                assert at(782,201,status)==dict(kind='module',action='goal',argument=1)
                assert at(603,885,status)['argument']==1
                for row in range(6):
                    y=305+row*89
                    i=page*6+row
                    k=f'spira.row.{row}'
                    status[f'spira.note.{row}']=int(i<size)
                    # A game-owned row never toggles a manual bit.
                    assert at(104,y,status)=={}
                    if i>=size:
                        assert at(290,y,status)=={}
                        continue
                    assert at(290,y,status)['argument']==row
                    status[k]=game*10000+g*100+i
                    hit=at(104,y,status)
                    assert hit['kind']=='flag' and hit['flag']==f'spira.{game}.{g}.{i:02d}'
                    used.add(hit['flag'])
    assert used==set(flags)
    print('Six tabs, chart gestures, visits, capture controls and 250 journal bindings passed')

def check_archive(path):
    source = Path(__file__).resolve().parents[2] / 'packages/Spira/dualscreen'
    with zipfile.ZipFile(path) as z:
        assert z.testzip() is None
        meta = json.loads(z.read('package.json'))
        doc = json.loads(z.read('dualscreen/manifest.json'))
        assert doc['module'] == meta['module']
        assert doc['title_id'] == meta['title_id'] == '0100BC300CB48000'
        assert doc['name'] == meta['name'] == 'Spira'
        assert doc['min_runtime'] == meta['min_runtime'] == 25
        assert doc['requires_module'] and meta['requires_module']
        assert path.name == f"{meta['title_id']}-Spira-{meta['version']}.dsmod.zip"
        libraries = doc['module'].pop('libraries')
        assert doc == json.loads((source / 'manifest.json').read_bytes())
        assert list(libraries) == ['android-arm64-v8a']
        link = libraries['android-arm64-v8a']
        assert link['path'] == 'modules/android-arm64-v8a/0100BC300CB48000.so'
        entry = 'dualscreen/' + link['path']
        members = {'package.json', 'dualscreen/manifest.json', entry}
        for name in ('GPL-3.0.txt', 'Barlow-OFL.txt', 'Spectral-OFL.txt', 'Tabler-MIT.txt'):
            member = 'dualscreen/licenses/' + name
            members.add(member)
            assert z.read(member) == (source / 'licenses' / name).read_bytes()
        assert sorted(z.namelist()) == sorted(members)
        data = z.read(entry)
        assert sha256(data).hexdigest() == link['sha256']
        assert data[:4] == b'\x7fELF' and data[4] == 2 and int.from_bytes(data[18:20], 'little') == 183
        assert not any(p in data for p in (b'/Users/', b'/home/', b'SPIRAD ', b'SPIRAI4', b'SPIRAX ', b'SPIRAX2 '))
    print('Android ARM64 package content, manifest, licenses and hash passed')


if __name__ == '__main__':
    if not __debug__ or len(sys.argv) != 2:
        raise SystemExit('Run python3 tools/spira/checks.py <archive.dsmod.zip> without optimization')
    check_archive(Path(sys.argv[1]))
