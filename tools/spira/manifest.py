"""Write a runtime-25 touch map. Completion actions are native persistent flags."""
TITLE = '0100BC300CB48000'
BUILD = '1CE9F39DDB8A1A93D95309C346E66D9D00000000000000000000000000000000'


def manifest(group_sizes):
    # The release packager injects the actual module path and digest after compilation.
    module = {'abi': 1, 'build_ids': [BUILD]}
    widgets = [{'type': 'image', 'rect': [0, 0, 1240, 1080],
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

    for i in range(4):
        area((310*i, 957, 310, 123), 'tab', i)
    area((871, 155, 330, 90), 'history', 2, 'history')
    area((42, 844, 350, 100), 'history', -1, 'earlier')
    area((443, 844, 350, 100), 'history', 1, 'later')
    area((845, 844, 350, 100), 'history', 0, 'later')
    for i in range(2):
        area((879+164*i, 22, 164, 112), 'game', i)
        area((43+i*586, 695, 569, 233), 'tab', i+1, 'waiting')
        area((866+226*i, 157, 117, 98), 'turn', 2*i-1, 'paged')
    for i in range(1,8):
        area((40, 257+(i-1)*96, 1160, 95), 'group', i, 'overview')
    area((17,154,120,100), 'group', -1, 'back')
    area((466, 157, 196, 93), 'reveal', 0, 'guide')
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
    data = {'format': 1, 'title_id': TITLE, 'name': 'Spira', 'min_runtime': 25,
            'requires_module': True, 'module': module,
            'canvas_w': 1240, 'canvas_h': 1080, 'background': '#FF17143C', 'nav': False,
            'module_tick_hidden': False,
            'flags': flags, 'persist_flags': list(flags),
            'actions': actions, 'pages': [{'id': 'spira', 'widgets': widgets}]}
    return data
