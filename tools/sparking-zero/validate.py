"""Check package references, hit areas and regressions in the proven input sequences."""
import json
from pathlib import Path
import zipfile
from PIL import Image

ROOT = Path(__file__).resolve().parent
PACKAGE = ROOT/'pkg'
manifest = json.loads((PACKAGE/'dualscreen/manifest.json').read_text())
oldzip = ROOT/'backups/010035F022078000-v0.1.0.dsmod.zip'
with zipfile.ZipFile(oldzip) as z:
    old = json.loads(z.read('dualscreen/manifest.json'))
assert manifest['title_id'] == '010035F022078000'
assert (manifest['canvas_w'],manifest['canvas_h']) == (1240,1080)
# Move inputs must stay as proven; the Transform/Switch wheel picks (tf*/sw*) were retimed in v0.11.2.
pick = lambda name: name.startswith(('tf','sw','st.','ob.','rt.'))  # v0.38: rt.* = Routes saga arrows  # v0.29: st.sel = Stats fighter choice
assert {k:v for k,v in manifest['flags'].items() if not pick(k)} == {k:v for k,v in old['flags'].items() if not pick(k)}, 'Input flags changed'
assert [e for e in manifest['enforce'] if not pick(e['flag'])] == [e for e in old['enforce'] if not pick(e['flag'])], 'Input timing changed'
retired = {'go.transform', 'go.switch'}  # v0.25: picker pages replaced by the Battle tab shortcuts
for name, action in old['actions'].items():
    if not pick(name) and name not in retired:
        assert manifest['actions'][name] == action, name
ids = {p['id'] for p in manifest['pages']}
assert len(ids) == len(manifest['pages'])
build_data = json.loads((Path(__file__).parent/'points.json').read_text())  # v0.40.11: the module reads the points
assert json.loads((PACKAGE/'dualscreen/68EDAFD68C7BC1A1.json').read_text()) == {'points': {}}
for name, point in build_data['points'].items():
    origin = point['ptr'][0] if 'ptr' in point else point['addr']
    assert origin.startswith('main+0x'), (name,origin)
gauge_names = {entry['name'] for entry in manifest['derived']}
gauge_names.update(build_data['points'])
for name,action in manifest['actions'].items():
    if action['kind'] == 'page':
        assert action['page'] in ids, name
for page in manifest['pages']:
    hits = []
    for widget in page['widgets']:
        x,y,w,h = widget['rect']
        assert x>=0 and y>=0 and w>0 and h>0 and x+w<=1240 and y+h<=1080, (page['id'],widget)
        for event in ('on_tap','on_hold'):
            if event in widget:
                assert widget[event].replace('{i}', '0') in manifest['actions'], widget[event]
        if 'repeat' in widget:  # repeat template: check element 0
            widget = json.loads(json.dumps(widget).replace('{i}', '0'))
        if widget['type'] in ('bar','value'):
            assert widget['bind'] in gauge_names, widget
            # any gate that is a derived value or a data point is fine (bars must never draw from garbage)
            assert widget['need_bind'].lstrip('!') in gauge_names or widget['need_bind'] in ('gauge.ready','hp.ready') or widget['need_bind'].endswith(('.short','.hp_ok','.hud','.seg1','.seg2','.seg3','.seg4','.seg5','.open','.fin')) or widget['need_bind']=='op.ready' or (widget['need_bind'].startswith('sz.o') and widget['need_bind'].endswith('_on')), widget
        if 'on_hold' in widget:
            assert widget['hold_ms'] == 350
            # detail pages; v0.38.1: Routes rows set rt.sel (the details overlay on the Objectives page)
            assert manifest['actions'][widget['on_hold']]['kind'] == 'page' or widget['on_hold'].startswith('rt.hold')
        if 'on_tap' in widget:
            for other, ogate in hits:
                # Stats picker: one card row per team size, only one of them shown (st.n<k>)
                if ogate != widget.get('need_bind') and ogate.startswith('st.n') and widget.get('need_bind','').startswith('st.n'):
                    continue
                # Objectives view pills: the Episode Battle set (ob.vtabs) and the map set (ob.mtabs) never show together
                if {ogate, widget.get('need_bind','')} in ({'ob.vtabs', 'ob.mtabs'}, {'ob.fon', 'rt.vis'}, {'ob.fon', 'rt.arrows'}):  # ob.fon needs rt.vis < 1
                    continue
                # Routes details overlay (rt.det): everything under it is gated off while it shows
                if 'rt.det' in (ogate, widget.get('need_bind','')) and {ogate, widget.get('need_bind','')} & {'rt.arrows', 'ob.vtabs', 'ob.mtabs', 'ob.fon'}:
                    continue
                xx,yy,ww,hh = other
                assert x+w<=xx or xx+ww<=x or y+h<=yy or yy+hh<=y, (page['id'],'overlapping hit areas')
            hits.append((widget['rect'], widget.get('need_bind','')))
        if widget['type']=='image' and 'src_format' in widget:
            # Live move names: one picture per fighter key, all the widget's size.
            fmt = widget['src_format'].replace('module:sz:art/', 'file:art/')  # v0.40: drawn by the module
            assert fmt.startswith(('file:art/n/','file:art/d/','file:art/o/','file:art/e/','file:art/hud/','file:art/bt/','file:art/st/','file:art/r/')) and fmt.endswith('_%d.png'), widget
            pics = sorted(p for p in (PACKAGE/'dualscreen'/fmt[5:]).parent.glob(fmt.rsplit('/',1)[1].replace('%d','*')) if p.name[len(fmt.rsplit('/',1)[1].split('%d')[0]):-4].isdigit())
            assert pics, fmt
            for pic in pics:
                with Image.open(pic) as im:
                    assert im.size == (w,h), (pic, im.size)
        elif widget['type']=='image' and 'src_bind' in widget:
            pass  # module image named at run time (portrait)
        elif widget['type']=='image':
            src = widget['src'].replace('module:sz:art/', 'file:art/')  # v0.40: drawn by the module
            assert src.startswith('file:art/')
            with Image.open(PACKAGE/'dualscreen'/src[5:]) as im:
                assert im.size == (w,h), (page['id'],widget['src'],im.size)
    if page['id'].startswith('info_'):
        assert all(not w.get('on_tap','').endswith('.tap') for w in page['widgets'])
    if page['id']=='battle':
        for move in ('b1','b2','s1','s2','ub'):
            target = next(w for w in page['widgets'] if w.get('on_tap')==move+'.tap')
            assert target['hide_bind']==move+'.gate'
            assert any(w.get('on_hold')=='go.info_'+move and w['rect']==target['rect'] and
                       not w.get('hide_bind') for w in page['widgets'])
    assert len([w for w in page['widgets'] if w.get('on_tap') in ('go.battle','go.objectives','go.stats')])>=3
print(f'PASS: {len(ids)} pages, assets, bounds, non-overlapping touch targets, safe detail pages.')
print(f'PASS: original move actions and timing rules unchanged (wheel picks retimed).')
