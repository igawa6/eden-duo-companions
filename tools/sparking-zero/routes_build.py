"""Episode Battle routes (the chart map of each saga) for the Routes view of the Objectives tab.
Source: companion/data/routes_blocks.json, parsed from ureflect dumps of every SSDragonAdventureIFEventBlockDataAsset
(singleton +0x1F8 DragonAdventureIFChartData -> PtrRecords -> ChartCharaData +0xF0 EventBlockData; notes v0.38).
Titled blocks are story nodes; untitled ones are path tiles between them (followed along EventSelectDir[3]).
NextEventInfo = branches: target block -> ST_ADIF_BRANCH text (a choice in a talk, or the condition in a battle).
Writes companion/data/routes.json (rows per saga, for gen) and native/sz/routes_gen.h (row table for the module)."""
import json, pathlib
R = pathlib.Path(__file__).resolve().parent.parent
D = json.load(open(R / 'companion/data/routes_blocks.json'))
LOC = json.load(open(R / 'companion/data/loc_ep2.json'))  # Event.locres (tools/pak.py + locres.py): + synopses
SAGAS = [('0000_40', "Goku's Saga"), ('0020_60', "Vegeta's Saga"), ('0032_00', "Gohan's Saga"), ('0040_00', "Piccolo's Saga"),
         ('0080_30', "Future Trunks's Saga"), ('0153_00', "Frieza's Saga"), ('0800_00', "Goku Black's Saga"),
         ('0930_00', "Jiren's Saga")]


def T(k, tab):
    return LOC.get(f'{tab}|{k}', '').replace('　', ' ').strip() if k else ''


def build(ch):
    B = {b['name']: b for b in D[ch]}

    def resolve(n):
        seen = set()
        while n in B and not B[n].get('Title'):
            if n in seen: return None
            seen.add(n)
            d = B[n].get('dir', [])
            n = d[3] if len(d) > 3 else None
        return n if n in B else None
    G = {}
    for n, b in B.items():
        if not b.get('Title'): continue
        if b.get('next'): succ = [(resolve(t), p) for t, p in b['next']]
        else:
            d = b.get('dir', [])
            succ = [(resolve(d[3]), None)] if len(d) > 3 and d[3] != 'None' else []
        G[n] = [(s, p) for s, p in succ if s and s != n]
    arc = lambda n: (B[n].get('RouteTitle') or 'ST_ADIF_ROUTE_TITLE_99').startswith('ST_ADIF_ROUTE_TITLE_99')
    alt = lambda n: int(n[11:15]) >= 100  # main-story blocks are 00xx; 99xx / <story>xx are alternate beats
    title = lambda n: T(B[n]['Title'], 'ST_ADIF_TITLE') or '?'
    route = lambda n: T(B[n].get('RouteTitle'), 'ST_ADIF_ROUTE_TITLE')
    preds = {s for v in G.values() for s, _ in v}
    starts = [n for n in sorted(G) if n not in preds and arc(n)] or sorted(G)[:1]
    rows, placed, if_routes = [], set(), []

    def node(n, kind):
        placed.add(n)
        rows.append({'t': 'node', 'block': n, 'title': title(n), 'tkey': B[n].get('Title') or '',
                     'talk': not B[n].get('battle'), 'route': kind})

    def branches(n, skip):
        for s, p in G[n]:
            if s == skip: continue
            cond = T(p, 'ST_ADIF_BRANCH')
            if s in placed and not cond: continue  # a plain link back (the end of a loop), not a choice
            if arc(s) and not alt(s) and s in placed: kind = 'rejoin'
            elif arc(s): kind = 'alt'
            else:
                kind = 'if'
                if route(s) not in [r for r, _ in if_routes]: if_routes.append((route(s), s))
            rows.append({'t': 'branch', 'block': s, 'kind': kind, 'title': title(s), 'route': route(s), 'cond': cond,
                         'tkey': B[s].get('Title') or '',
                         'choice': not B[n].get('battle')})
    # main story: follow the arc-titled successors that are not 99xx alternate beats
    n, cur_arc = starts[0], None
    spine = []
    while n and n not in spine:
        spine.append(n)
        nxt = [s for s, _ in G[n] if arc(s) and not alt(s) and s not in spine]
        if not nxt: nxt = [s for s, _ in G[n] if arc(s) and s not in spine]
        n = nxt[0] if nxt else None
    for k, n in enumerate(spine):
        a = route(n) or cur_arc
        if a != cur_arc:
            rows.append({'t': 'section', 'title': a, 'if': False}); cur_arc = a
        node(n, 'main')
        branches(n, spine[k + 1] if k + 1 < len(spine) else None)
    def section(name, is_if):
        last = next((r for r in reversed(rows) if r['t'] == 'section'), None)
        if not last or last['title'] != name: rows.append({'t': 'section', 'title': name, 'if': is_if})

    def walk(n, rname):
        seen = []
        while n and n not in seen and n not in placed:
            seen.append(n)
            same = [x for x, _ in G[n] if route(x) == rname and x not in seen and x not in placed]
            node(n, 'if')
            branches(n, same[0] if same else None)
            n = same[0] if same else None
    k = 0
    while k < len(if_routes):
        rname, s = if_routes[k]; k += 1
        section(rname, True)
        starts = [r['block'] for r in rows if r['t'] == 'branch' and r['route'] == rname]
        starts += sorted(x for x in G if route(x) == rname)
        for st in starts:
            walk(st, rname)
    titles = {r['title'] for r in rows if r['t'] == 'node'}
    for n in sorted(G):  # anything not reached above (alternate beats are listed as branches only)
        if n in placed or any(r.get('block') == n for r in rows) or title(n) in titles or not route(n): continue
        titles.add(title(n))
        section(route(n), not arc(n))
        node(n, 'main' if arc(n) else 'if')
    # Hold-for-details: one entry per block shown (nodes and branch targets)
    det_keys = {k.split('|')[1][19:] for k in LOC if k.startswith('ST_ADIF_BTL_DETAIL|')}
    details = {}
    for r in rows:
        if r['t'] == 'section' or r['block'] in details: continue
        b = B[r['block']]
        ev = next((e for e in b.get('events', []) if any(d.startswith(e[6:] + '_') for d in det_keys)), '')
        bid = ev[6:]
        objs = sorted(d for d in det_keys if d.startswith(bid + '_')) if bid else []
        txt = lambda d: T('ST_ADIF_BTL_DETAIL_' + d, 'ST_ADIF_BTL_DETAIL')
        details[r['block']] = {
            'block': r['block'], 'title': title(r['block']), 'event': ev,
            'route': route(r['block']), 'is_if': not arc(r['block']),
            'chapter': T(b.get('ChapterName'), 'ST_ADIF_CHAPTER'),
            'syn': T(b.get('Explanation'), 'ST_ADIF_SYNOPSIS').replace('\r', ''),
            'obj': [txt(d) for d in objs if d[-2] == '0'], 'alt': [txt(d) for d in objs if d[-2] == '1'],
            # opponent (team leader) for the bust; story ids "S_0020_00_2" -> "0020_00"
            'enemy': (b.get('enemy') or '').replace('S_', '')[:7] if ev else ''}
    # Path tiles (untitled blocks): the map cursor stops on them too; show the episode the path leads to.
    tiles = {n: resolve(n) for n, b in B.items() if not b.get('Title')}
    tiles = {k: v for k, v in tiles.items() if v}
    return rows, list(details.values()), tiles


out = {'sagas': []}
g = gd = 0
for ch, name in SAGAS:
    rows, details, tiles = build(ch)
    for r in rows:
        r['pic'] = g; g += 1  # pictures r/t_<2*pic+variant>.png: 0 = bright / found, 1 = locked
    for d in details:
        d['pic'] = gd; gd += 1  # detail pictures r/d_<pic>.png
    di = {d['block']: d['pic'] for d in details}
    for r in rows:
        r['det'] = di.get(r.get('block'), -1)
    out['sagas'].append({'id': ch, 'name': name, 'rows': rows, 'details': details, 'tiles': tiles})
    print(ch, name, len(rows), 'rows', sum(r['t'] == 'node' for r in rows), 'nodes', sum(r['t'] == 'branch' for r in rows), 'branches')
json.dump(out, open(R / 'companion/data/routes.json', 'w'), ensure_ascii=False, indent=0)

# Module table: per row kind (0 section, 1 node, 2 branch), flag (is_if, see below), picture, block FName text, title key.
h = ['// Generated by tools/routes_build.py from companion/data/routes_blocks.json: Routes view rows per saga.',
     '#pragma once', '#include <cstdint>',
     'struct RouteRow { uint8_t kind; uint8_t is_if; uint16_t pic; int16_t det; uint8_t has_alt; const char* block; const char* tkey; const char* event; const char* enemy; };',
     'struct RouteSaga { const char* id; int first; int n; };', 'static const RouteRow kRouteRows[] = {']
first = 0
sagas = []
for sg in out['sagas']:
    for r in sg['rows']:
        kind = {'section': 0, 'node': 1, 'branch': 2}[r['t']]
        # node: 1 = on a what-if route (title hidden while locked); branch: 0 alternate, 1 what-if, 2 back to the story
        is_if = (1 if r['route'] == 'if' else 0) if r['t'] == 'node' else {'alt': 0, 'if': 1, 'rejoin': 2}.get(r.get('kind'), 0)
        dt = next((d for d in sg['details'] if d['block'] == r.get('block')), {})
        h.append(f'    {{{kind}, {is_if}, {r["pic"]}, {r["det"]}, {1 if dt.get("alt") else 0}, "{r.get("block", "")}", '
                 f'"{r.get("tkey", "")}", "{dt.get("event", "")}", "{dt.get("enemy", "")}"}},')
    sagas.append((sg['id'], first, len(sg['rows']))); first += len(sg['rows'])
h += ['};', 'static const RouteSaga kRouteSagas[] = {'] + [f'    {{"{i}", {f}, {n}}},' for i, f, n in sagas] + ['};']
story = {}
for k, sg in enumerate(out['sagas']):
    for r in sg['rows']:
        if r.get('tkey', '').startswith('ST_ADIF_TITLE_'): story.setdefault(int(r['tkey'][14:16]), k)
h += ['// Map path tiles -> the episode block they lead to (saga index, tile, block)',
      'struct RouteTile { int8_t saga; const char* tile; const char* block; };', 'static const RouteTile kRouteTiles[] = {']
for k, sg in enumerate(out['sagas']):
    h += [f'    {{{k}, "{t}", "{b}"}},' for t, b in sorted(sg['tiles'].items())]
h += ['};']
h += ['// Story number (ST_ADIF_TITLE_<story>_..) -> saga index', 'static const int8_t kStorySaga[100] = {']
h += ['    ' + ', '.join(str(story.get(i, -1)) for i in range(100)), '};', '']
(R / 'native/sz/routes_gen.h').write_text('\n'.join(h), encoding='utf-8')
print('max rows', max(len(sg['rows']) for sg in out['sagas']), 'pictures', g, 'stories', story)
