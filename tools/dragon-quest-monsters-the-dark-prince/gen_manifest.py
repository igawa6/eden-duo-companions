#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Writes the package's manifest.json:  gen_manifest.py [OUT]
#                                      gen_manifest.py --check   # fail if the committed one differs
import json, os, sys
HOME = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../packages/DragonQuestMonstersTheDarkPrince/dualscreen/manifest.json')
CHECK = '--check' in sys.argv; OUT = ([a for a in sys.argv[1:] if a != '--check'] or [HOME])[0]
W, H = 1240, 1080; GOLD, PALE, DIM = '#FFE8D6A0', '#FFFFF8E6', '#FF9FB2CC'
card = lambda x, y, w, h, src='card', **k: dict(type='image', rect=[x, y, w, h], src=f'file:img/{src}.png', color='#FFFFFFFF', fill='slice', slice=[22, 22, 22, 22], **k)
label = lambda x, y, scale, colour, **k: dict(type='label', rect=[x, y, 0, 0], text_scale=scale, color=colour, **k)
X0, STEP, CW, CY = 16, 303, 293, 908
R = dict(repeat=4, repeat_bind='party.n', repeat_dx=STEP)
season = []
for i, s in enumerate(('spring', 'summer', 'autumn', 'winter')):
    x = 826 + i * 100
    season += [dict(type='image', rect=[x + 6, 20, 76, 76], src=f'file:img/{s}_off.png', color='#FFFFFFFF', need_bind=f'!season.is{i}'),
               dict(type='image', rect=[x - 2, 10, 94, 94], src=f'file:img/{s}.png', color='#FFFFFFFF', need_bind=f'season.is{i}')]
spots = [dict(group='spots', count=40, x='s{i}.x', y='s{i}.y', icon_src_bind='s{i}.pic', size=50),
         dict(group='story', count=4, x='p{i}.x', y='p{i}.y', icon_src_bind='p{i}.pic', size=150)]
error = [label(620, 470, 6, '#FFFFC9C9', align='center', need_bind='module_error', bind_text='module_error_message', wrap_width=1000, max_lines=5)]
m = dict(format=1, title_id='0100A77018EA0000', name='DRAGON QUEST MONSTERS: The Dark Prince map', min_runtime=22, requires_module=True,
         module={'abi': 1, 'build_ids': ['99C5DEFFA2A401BA']}, _note="Read-only. The area maps are put together at run time from the player's own game files; none are shipped. GPL-3.0-or-later; font Exo 2, SIL OFL 1.1.",
         canvas_w=W, canvas_h=H, background='#FF0B1626', font='file:font.mfnt', font_atlas='file:font.png', nav=False,
         map=dict(style=dict(background='#FF0D1F2F'), areas=dict(world=dict(min=[0, 0], max=[1000, 1000], image='file:img/blank.png', no_pin=False, dynamic_markers=spots))),
         preload=[f'file:img/{n}.png' for n in ('exit', 'inn', 'bank', 'shop', 'travel', 'ladder', 'pin', 'arrow')],
         actions={'whole': dict(kind='view_reset', view='area_map')},
         page_binds=[dict(point='dqm.ready', equals=1, when_equal=dict(page='map', transition='fade', duration_ms=200), when_not_equal=dict(page='wait', transition='fade', duration_ms=200))],
         pages=[dict(id='wait', title='wait', widgets=[
                    dict(type='image', rect=[620 - 47 + d * 110, 330, 94, 94], src=f'file:img/{s}.png', color='#FFFFFFFF', need_bind='!module_error') for s, d in (('spring', -1.5), ('summer', -.5), ('autumn', .5), ('winter', 1.5))] + [
                    label(620, 480, 8, PALE, align='center', need_bind='!module_error', text='Open your adventure'),
                    label(620, 570, 5, DIM, align='center', need_bind='!module_error', text='The map fills in by itself once you can walk.')] + error),
                dict(id='map', title='map', widgets=[
                    label(40, 26, 8, PALE, bind_text='area.name', wrap_width=620, max_lines=1, fit_text=True, text_min_scale=4, text_center_h=60),
                    label(806, 34, 6, GOLD, align='right', bind_text='season.clock', need_bind='season.runs', text_center_h=48)] + season + [
                    card(16, 116, 1208, 780, 'window'),
                    dict(type='map', id='area_map', rect=[24, 124, 1192, 764], area='world', area_label=False, bg='#FF0D1F2F', need_bind='map.on', pan_zoom=True, min_zoom=1, max_zoom=8, view_idle_ms=30000,
                         overlays=[dict(src_bind='map.src', x0=0, y0=0, x1=1000, y1=1000)], marker_x_bind='map.me_x', marker_y_bind='map.me_y', marker_rotate_bind='map.me_dir', marker_src='file:img/arrow.png', marker_size=[66, 66],
                         view_rect_x0_bind='map.x0', view_rect_y0_bind='map.y0', view_rect_x1_bind='map.x1', view_rect_y1_bind='map.y1', view_rect_pad=12),
                    label(620, 480, 6, DIM, align='center', need_bind='map.off', text='No map for this place'),
                    dict(type='image', rect=[1126, 798, 76, 76], src='file:img/whole.png', color='#FFFFFFFF', need_bind='map.on', on_tap='whole'),
                    card(X0, CY, CW, 158, **R),
                    label(X0 + 20, CY + 12, 5, PALE, bind_text='m{i}.name', wrap_width=185, max_lines=1, fit_text=True, text_min_scale=3, text_center_h=38, **R),
                    label(X0 + CW - 20, CY + 14, 4, GOLD, align='right', bind_text='m{i}.lv', text_center_h=34, **R)] + [w for k, y, c in (('hp', 58, '#FF2E8B50'), ('mp', 106, '#FF2F68BE')) for w in (
                    dict(type='bar', rect=[X0 + 20, CY + y, CW - 40, 36], bind='m{i}.' + k, max_bind='m{i}.' + k + 'm', color=c, bg='#FF0B1626', frame=0, **R),
                    label(X0 + 30, CY + y, 3, PALE, text=k.upper(), text_center_h=36, **R),
                    label(X0 + CW - 30, CY + y, 4, PALE, align='right', bind_text='m{i}.' + k + 't', text_center_h=36, **R))] + error)])
text = json.dumps(m, indent=1, ensure_ascii=False) + '\n'
if CHECK: sys.exit('manifest.json is not what gen_manifest.py writes' if open(OUT, encoding='utf-8').read() != text else 0)
open(OUT, 'w', encoding='utf-8').write(text)
