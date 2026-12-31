"""Verify navigation and bounded virtual inputs on the actual release archive."""
import json, re, sys, hashlib
from pathlib import Path
from zipfile import ZipFile

root = Path(__file__).resolve().parents[1]
archive = Path(sys.argv[1]) if len(sys.argv)>1 else max(
    (root/'out').glob('010051C0134F8000-Kakarot-*.dsmod.zip'),
    key=lambda p: tuple(map(int,p.name.split('-')[-1].split('.')[:3])))
with ZipFile(archive) as z:
    package = json.loads(z.read('package.json'))
    assert archive.name == f"{package['title_id']}-Kakarot-{package['version']}.dsmod.zip"
    assert re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+',package['version'])
    assert len(z.namelist()) == len(set(z.namelist()))
    # 0.9.8: the data file's derived values moved here (Sparking! ZERO's 753 KB manifest loads on the Thor).
    assert z.getinfo('dualscreen/manifest.json').file_size < 768*1024
    # 0.9.8: the module reads the data points (kk_points.inc); the data file ships none.
    assert json.loads(z.read('dualscreen/E99DFFA39354B606.json')) == {'points': {}}
    assert package['title_id'] == '010051C0134F8000'
    mod = package['module']
    assert list(mod['libraries']) in (['android-arm64-v8a'], ['android-arm64-v8a', 'linux-x86_64'])
    lib = mod['libraries']['android-arm64-v8a']
    so = z.read('dualscreen/'+lib['path'])
    assert so[:5] == b'\x7fELF\x02' and int.from_bytes(so[18:20],'little') == 183
    assert hashlib.sha256(so).hexdigest() == lib['sha256']
    assert b'eden_dsmod_get_module' in so and b'eden_dsmod_get_extensions' in so
    assert 'dualscreen/'+mod['build_ids'][0][:16]+'.json' in z.namelist()
    raw = z.read('dualscreen/manifest.json')
    # Mirror the bounded title scan in Peanuts Native 0.2.2.1 rt_scan_root.
    match = re.search(rb'"title_id"\s*:\s*"([0-9A-Fa-f]{16})"', raw[:4095])
    assert match and match[1].decode().upper() == package['title_id'], 'Thor cannot find the title ID'
    meta = json.loads(raw)
    assert mod == meta['module'] and package['title_id'] == meta['title_id']
    assert package['min_runtime'] == meta['min_runtime'] == 17
    assert all(a['kind'] != 'view_zoom_step' for a in meta['actions'].values())
    assert len(meta['enforce']) <= 64  # Peanuts Native lists no package with more
    print(archive.name, z.getinfo('dualscreen/manifest.json').file_size, 'manifest bytes')
    assert z.testzip() is None
    m = json.loads(z.read('dualscreen/manifest.json'))
    assert z.read('dualscreen/modules/android-arm64-v8a/010051C0134F8000.so') == (
        root / 'native/kk/out/010051C0134F8000.so').read_bytes()
    assert not any(k.endswith(('.keys', '.nsp', '.ufont', '.pak')) for k in z.namelist())

assert m['map']['zone_area']=={key:key for key in m['map']['areas']}
pages = {p['id']: p['widgets'] for p in m['pages']}
assert next(iter(pages)) == 'live' and 'profiles' not in pages
for page,widgets in pages.items():
    waiting=[w for w in widgets if w.get('need_bind')=='!game.loaded']
    assert waiting and all(w['type']=='image' and 'on_tap' not in w for w in waiting),page
    assert any('Waiting for game data to load' in w['src'] for w in waiting)
    assert [d for d in m['derived'] if d['name']=='g']==[dict(name='g',expr='game.loaded')]
    known={d['name'] for d in m['derived']}
    for d in m['derived']:
        if d.get('expr','').startswith('game.loaded&&'):
            assert d['expr'].split('&&',1)[1] in known or not d['expr'].split('&&',1)[1].startswith(('fieldOnly','vlocal'))
    loaded={d['name'] for d in m['derived'] if d.get('expr','').startswith('game.loaded&&')}
    assert all(w.get('need_bind') in loaded|{'g','!game.loaded'} for w in widgets)
    for w in widgets:  # a list whose gate names nothing never scrolls (Items, 1.36 to 1.42.3)
        if isinstance(w.get('scroll'),dict):
            for k in ('show_bind',):
                assert w['scroll'][k] in loaded,(page,w['scroll']['id'],w['scroll'][k])
actions = m['actions']
assert not any(name.startswith('test') for name in actions)
assert 'kk.openMap' not in actions
balls=[w for w in pages['live'] if w.get('bind','').startswith('db.ball')]
assert [w['bind'] for w in balls]==[f'db.ball{i}' for i in range(7)]
for i,w in enumerate(balls):
    assert w['src_names']==[f'module:kk:ball:{i}:{v}' for v in (0,1)]
assert not any(w.get('bind')=='db.count' or 'North_Icon' in w.get('src','') for w in pages['live'])
objective=next(i for i,w in enumerate(pages['live']) if w.get('src_bind')=='kk.mapObjective')
for back in (3,4):  # the brown and the blue banner
    x,_,width,_=pages['live'][objective-back]['rect']
    assert x>0 and x*2+width==1240
def map_buttons(key):
    return [w['rect'] for w in pages['live'] if w.get('on_tap')==key]
left,middle,right=[map_buttons(k)[-1] for k in ('kk_world','kk_place','kk_key')]
assert map_buttons("kk_center")==[[636,28,108,84]]
assert [0,28,616,84] in map_buttons("kk_areaInfo")
assert middle[0]*2+middle[2]==1240 and left[0]+right[0]+right[2]==1240
assert left[1:]==middle[1:]==right[1:]
for i,bottom in enumerate((left[1],714)):
    plus,minus=[map_buttons(k)[i] for k in ('kk_zoom_in','kk_zoom_out')]
    assert plus[0]==minus[0] and plus[0]+plus[2]==1240-left[0]
    assert plus[1]-196==bottom-minus[1]-minus[3]>0
    assert plus[2:]==minus[2:] and plus[1]+plus[3]<minus[1]
# The arrow never waits for a decode: two marker slots, and one hidden image that loads every heading.
assert not m['preload']
me=[(k,d) for k,area in m['map']['areas'].items() for d in area.get('dynamic_markers',[]) if d['group']=='me']
assert len(me)>=2 and len({k for k,_ in me})==len(me)  # the skill tree areas have no player
assert all(d['count']==2 and d['icon_src_bind']=='kk.me{i}' for _,d in me)
assert sum(w.get('src_bind')=='kk.meWarm' for p in m['pages'] for w in p['widgets'])==1
for idx,area in m['map']['areas'].items():
    if int(idx)<1000:
        high=m['map']['areas'][str(int(idx)+1000)]
        assert high==dict(area,image=area['image']+':h2')
for key,area in m['map']['areas'].items():
    if 3000<=int(key)<3040:
        assert area['image']=='module:kk:tbg:'+str(int(key)-3000)
        assert area['dynamic_markers'][0]['group']=='skills'
        continue
    layers=[l for l in area['dynamic_markers'] if l['group'].startswith('search')]
    assert [l['size_world'] for l in layers]==[10000,40000,160000,640000]
    assert all(l['count']==16 and l['icon_src_bind']=='kk.s{i}src' and l['kind']=='kk.s{i}b'+str(i)
               for i,l in enumerate(layers))
# Native labels use specific layout dimensions, so a new layout needs a matching source.
# (kk_palette.inc). A different size here would stretch the letters.
sizes={'kk.mvS':(456,50),'kk.mvL':(430,62),'kk.mvW':(800,80),'kk.fmS':(440,60),'kk.fmL':(400,80),'kk.asR':(318,46),'kk.rwS':(288,60),
       'kk.rwM':(288,46),'kk.rfM':(264,60),'kk.n.kM':(200,36),'kk.n.c':(150,40),'kk.n.al':(250,40),'kk.n.phLine':(420,34),'kk.n.pkLine':(420,34),
       'kk.n.lv':(230,46),'kk.foeName':(900,70),'kk.countdown':(320,34),'kk.quickName':(470,60),'kk.quickTarget':(470,60),'kk.slotNow':(610,56),
       'kk.ve0':(380,60),'kk.vNext':(400,44),'kk.vWas':(230,50),'kk.wn':(206,44),'kk.wq':(116,46),'kk.wt':(156,34),'kk.wp':(160,46),
       'kk.passCurrent':(610,56),'kk.pass':(300,100),'kk.quickPage':(560,46),'kk.in':(166,52),'kk.n.b':(150,46),'kk.eh':(34,54)}
seen=set()
for page in ['fight','character','stats','know','victory']:
    for w in pages[page]:
        key=w.get('src_bind','')
        name=max((k for k in sizes if re.fullmatch(re.escape(k)+r'(R?[AXYB]|[0-9]+)?',key)),key=len,default=None)
        if name:
            seen.add(name);assert tuple(w['rect'][2:])==sizes[name],(page,key,w['rect'])
assert seen==set(sizes),set(sizes)-seen
tabs = ['live', 'items', 'character', 'story', 'community']
for page, widgets in pages.items():
    links = []
    for w in widgets:
        if 'on_tap' not in w:
            continue
        if '{i}' in w['on_tap']:
            assert all(w['on_tap'].replace('{i}',str(i)) in actions for i in range(w['repeat']))
        a = actions[w['on_tap'].replace('{i}','0')]
        if a['kind'] == 'page':
            assert page != 'fight' and a['page'] in pages and a['page'] != 'fight'
            if w['rect'][1] >= 923:
                links.append((w['rect'][0], a['page']))
    if page not in ('fight','victory'):
        assert [p for x, p in sorted(links)] == tabs, (page, links)
# 0.9.8: the data file's derived values ship at the end of the manifest's list.
tracking=m['derived']
for point in tracking:
    assert len(point.get('expr','').encode()) <= 4096, point['name']
assert dict(name='fight.route',hold_last_nonzero='fight.active',hold_gate='ue.world') in tracking
assert m['page_binds'] == [dict(point='game.stay',equals=0,when_equal=dict(page='live')),
    dict(point='fight.route', equals=1,
    when_equal=dict(page='fight'), when_not_equal=dict(page='live'))]+[dict(point='kk.nav',equals=i,when_equal=dict(page=d)) for i,d in enumerate(tabs+['victory'],1)]
for rule in m['enforce']:
    assert rule['flag'].startswith('cmd.') and m['flags'][rule['flag']] == 0
    assert rule['flag'] not in m['persist_flags']
    if rule['action']=='cm.sync':
        assert rule['flag']=='cmd.wake'
        assert actions['cm.sync']==dict(kind='flag',flag='cm.cursor',value='$cm.hand',enabled_bind='cm.moved')
    elif rule['action'] in ('map.home','tree.reset'):
        if rule['action']=='tree.reset':
            assert rule['flag']=='cmd.wake'
            assert actions['tree.reset']==dict(kind='view_reset',view='skillpan',enabled_bind='kk.tReset')
            continue
        assert rule['flag']=='cmd.zoom' and actions['map.home']==dict(kind='view_reset',view='kk_map',enabled_bind='kk.zoomAck')
    else:
        assert actions[rule['action']]['kind'] in ('button', 'flag')
# Rules that run while idle are logged as refused every time: only the slow wake poll may.
assert [(r['action'],r['every_ms']) for r in m['enforce'] if r.get('value') is False]==[('wake',64)]
# An '@' name swallows a ':' that touches it, so a ternary's ':' needs a space there.
import re
for d in m['derived']:
    for name in re.findall(r'@flag:([\w.:]+)',d.get('expr','')):
        assert ':' not in name,(d['name'],name)
assert not any(a['kind'] in ('write','call','sequence') for a in actions.values())
print('Verified module, ZIP, all tab links, automatic battle routing and idle input gates.')

