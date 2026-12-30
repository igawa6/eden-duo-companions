"""Write a runtime-25 touch map. Completion actions are native persistent flags."""
from status import party_widgets

TITLE = '0100BC300CB48000'
BUILD = '1CE9F39DDB8A1A93D95309C346E66D9D00000000000000000000000000000000'


def manifest(group_sizes):
    # The release packager injects the actual module path and digest after compilation.
    module = {'abi': 1, 'build_ids': [BUILD]}
    # An image behind the opaque canvas requests the next movie frame
    # without replacing the visible key before the host has drawn it.
    widgets = [{'type': 'image', 'rect': [0, 0, 1, 1], 'src_hold': False,
                'src_bind': 'spira.next', 'need_bind': 'spira.prefetch'},
               {'type': 'image', 'rect': [0, 0, 1240, 1080],
                'src_bind': 'spira.frame', 'src_hold': True}]
    flags, actions = {}, {}

    def area(rect, name, value=0, need='', flag='', binding='', match=0):
        if flag:
            key = 'mark.' + flag
            actions[key] = {'kind': 'flag', 'flag': flag}
            flags[flag] = False
        else:
            key = name + '.' + str(value).replace('-', 'minus')
            actions[key] = {'kind': 'module', 'action': name, 'argument': value}
        w = {'type': 'rect', 'rect': list(rect), 'color': '#00000000', 'on_tap': key}
        if need:
            w['need_bind'] = 'spira.' + need
        if binding:
            w.update(hide_bind='spira.' + binding, keep_min=match, keep_max=match)
        widgets.append(w)

    # A fixed-scale gesture target reports a held finger, and carries the
    # full tap coordinate so the sloping boundary can move. The controller
    # anchors turn the host's frame into an underline below each focused
    # logo. They always hit the same side, even at maximum panel travel.
    actions['launch']={'kind':'module','action':'launch','argument':'$payload'}
    widgets.append({'type':'rect','rect':[0,0,1240,1080],'color':'#00000000',
                    'id':'spira-launch','on_tap':'launch','need_bind':'spira.launcher',
                    'pan_zoom':True,'min_zoom':1,'max_zoom':1,'payload':'$tap'})
    for game, center in enumerate((324,858)):
        area((center-108,1059,216,8),'browse',game,'launcher')
        widgets[-1]['id']=('launch-x','launch-x2')[game]
    party_widgets(area)
    area((575,155,285,90), 'history', 3, 'history')
    for i in range(3):
        area((1096,253+152*i,101,152), 'history', 4+i, 'history')
    for i, tab in enumerate((5,0,1,2,3,4)):
        x = 1240*i//6
        area((x,957,1240*(i+1)//6-x,123),'tab',tab,'navigation')
    area((43,157,1154,88),'hub',0,'hub')
    # A shared Home layout keeps both titles' party and shortcuts aligned.
    for i in range(3):
        area((506,255+186*i,691,184),'hub',i+1,'hub')
    for i in range(4):
        area((43,255+140*i,440,134),'hub',4+i,'hub')
    area((43,824,792,110),'hub',8,'guidehome')
    area((838,824,359,110),'',flag='spira.reduce_motion',need='hub')
    area((871, 155, 330, 90), 'history', 2, 'history')
    area((42, 844, 350, 100), 'history', -1, 'earlier')
    area((443, 844, 350, 100), 'history', 1, 'later')
    area((845, 844, 350, 100), 'history', 0, 'later')
    for i in range(2):
        area((879+164*i, 22, 164, 112), 'game', i, 'switch_game')
        area((43+i*586, 695, 569, 233), 'shortcut', i, 'waiting')
        # The first equipment portrait starts at y=253.
        area((866+226*i, 157, 117, 96), 'turn', 2*i-1, 'paged')
    for i in range(8):
        area((40, 257+i*86, 1160, 85), 'group', i, 'overview')
    # The collection pages are independent of the eight persisted groups.
    area((732,157,465,88), 'fiends', 0, 'overview')
    def collection(page, action, rect):
        area(rect, 'fiends', action, binding='fiends', match=page)
    for page in range(1, 5):
        collection(page, 1, (43,157,243,88))
        if page < 3:  # X. Area index and per-species counts.
            collection(page, 2, (959,157,238,88))
            collection(page, 5, (43,852,322,94))
            collection(page, 6, (374,852,228,94))
            collection(page, 7, (611,852,586,94))
        else:  # X-2. Roster and Fiend Arena.
            collection(page, 3, (300,157,313,88))
            collection(page, 4, (622,157,315,88))
    for i in range(13):
        collection(1, 10+i, (43+582*(i//7),256+84*(i%7),572,81))
    collection(2, 8, (292,157,101,88))
    collection(2, 9, (848,157,101,88))
    collection(4, 2, (944,157,253,88))
    area((17,154,120,100), 'group', -1, 'back')
    area((596,157,122,93),'goal',0,'guide')
    area((718,157,140,93),'goal',1,'guide')
    area((415, 157, 181, 93), 'reveal', 0, 'guide')
    area((43, 803, 1157, 145), 'reveal', 1, 'guide')
    for n in range(6):
        area((162,261+n*89,1035,88), 'note', n, 'note.' + str(n))
    for game, groups in enumerate(group_sizes, start=1):
        assert len(groups) == 8
        for group, size in enumerate(groups):
            assert 1 <= size <= 60
            for i in range(size):
                # Only one flag per row can be visible. Owned items cannot modify manual notes.
                area((38,261+(i%6)*89,124,88), '', flag=f'spira.{game}.{group}.{i:02d}',
                     binding='row.'+str(i%6), match=game*10000+100*group+i)
    # Inventory selection cannot share a target with a journal mark.
    for i in range(3):
        area((43+262*i,157,256,88), 'loadout', i, 'loadout')
    for i in range(6):
        area((40,261+89*i,1160,88), 'gear_row', i, binding='gearrows', match=i+1)
        widgets[-1]['keep_max'] = 6
    for i in range(2):
        area((43+240*i,253,236,85), 'fight', i, 'fight')

    area((525,253,166,85),'recall',1,'older')
    area((847,253,166,85),'recall',-1,'newer')

    # Character, worn slot and piece share the equipment view. The
    # module lays them out based on the active and reserve roster.
    actions['outfit'] = {'kind':'module', 'action':'outfit', 'argument':'$payload'}
    widgets.append({'type':'rect', 'rect':[43,253,1154,546], 'color':'#00000000',
                    'on_tap':'outfit', 'need_bind':'spira.outfit', 'payload':'$tap'})

    # Crop the chart from the *same* module frame. The runtime transforms just
    # this region, including all its markers, without another asset or redraw.
    view = 'spira-chart'
    actions['pin'] = {'kind': 'module', 'action': 'pin', 'argument': '$payload'}
    widgets.append({
        'type': 'image', 'id': view, 'rect': [44,258,1152,564],
        # The host subtracts normalized float32 UVs before truncating the
        # resulting pixel width. The exact right edge loses a column at 1x.
        'src_rect': [44/1240,258/1080,1196.001/1240,822/1080], 'src_bind': 'spira.frame',
        # During movement the full image below is at 1x. Keep the same
        # transformed crop until the next complete frame can replace it.
        'src_hold': True, 'need_bind': 'spira.picture', 'on_tap': 'pin', 'payload': '$tap',
        'pan_zoom': True, 'min_zoom': 1, 'max_zoom': 4, 'pan_bounds': [0,0,1,1],
        'view_zoom_bind': 'spira.home', 'view_cx_bind': 'spira.cx',
        'view_cy_bind': 'spira.cy', 'view_reset_bind': 'spira.reset',
    })
    for i,x,w,gate in ((0,43,145,'map'),(1,191,148,'local'),(8,342,140,'floor'),
                       (2,485,127,'here'),(3,615,199,'memory')):
        area((x,157,w,88), 'chart', i, gate)
    area((889,830,206,117),'chart',9,'service')
    area((578,830,517,117), 'chart', 1, 'open')
    for i,x in enumerate((43,1097)):
        area((x,830,100,117), 'chart', 4+i, 'step')
    for i,x in enumerate((230,635)):
        area((x,612,375,88), 'chart', 6+i, 'confirm')
    for op,x,w,factor in (('minus',825,111,2/3), ('fit',938,143,0), ('plus',1083,113,1.5)):
        key = 'zoom.'+op
        actions[key] = {'kind': 'view_reset', 'view': view}
        if factor:
            actions[key].update(kind='view_zoom_step', factor=factor)
        widgets.append({'type': 'rect', 'rect': [x,157,w,88], 'color': '#00000000',
                        'need_bind': 'spira.local', 'on_tap': key})

    # Save visited rooms and a journal goal per game. The module's gate closes as soon as the
    # host confirms the change. No tap acts on these flags or on the game.
    store = []
    for title in (1,2):
        keys = [f'spira.goal.{title}'] + [f'spira.atlas.{title}.{word}' for word in range(10)]
        for key in keys:
            flags[key] = 0
            actions['save.'+key] = {'kind': 'set_value', 'flag': key, 'value': '$'+key}
            store.append({'action': 'save.'+key, 'every_ms': 1})
    # @nav is sampled after the native tick. Latch just a focus change
    # for the following tick. It never becomes a persistent preference.
    persisted=list(flags)
    flags['spira.pad']=0
    actions['remember.focus']={'kind':'set_value','flag':'spira.pad','value':'$spira.focus'}
    store.append({'action':'remember.focus','every_ms':1})
    derived=[
        {'name':'spira.focus','expr':'spira.launcher && @nav.active && @nav.index < 2 ? @nav.index + 1 : 0'},
        {'name':'spira.flush','expr':'spira.atlas.sync || (spira.launcher && spira.focus != @flag:spira.pad)'},
    ]
    # The gesture surface must never be a third choice. Keep the six
    # tabs together, followed by each panel in reading order, so a new
    # page's controls don't come between consecutive tab choices.
    def priority(w):
        x,y=w['rect'][:2]
        return (0 if w['on_tap'].startswith('browse.') else
                1 if w['on_tap'].startswith('tab.') else 2, y, x)
    for i,w in enumerate(widgets[3:]):
        w.setdefault('id',f'focus-{i}')
    order=[w['id'] for w in sorted(widgets[3:], key=priority)]
    data = {'format': 1, 'title_id': TITLE, 'name': 'Spira', 'min_runtime': 25,
            'requires_module': True, 'module': module,
            'canvas_w': 1240, 'canvas_h': 1080, 'background': '#FF17143C',
            'nav': {'enabled':True,'toggle':'Minus+ZR','color':'#FFFFDE94','frame':4}, 'derived':derived,
            'module_tick_hidden': False,
            'enforce_gate': {'point': 'spira.flush', 'max': 1}, 'enforce': store,
            'flags': flags, 'persist_flags': persisted,
            'actions': actions, 'pages': [{'id': 'spira', 'widgets': widgets,'nav_order':order}]}
    return data
