#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Writes the package's manifest.json:  gen_manifest.py [OUT]
#                                      gen_manifest.py --check   # fail if the committed one differs
import json, os, sys
HOME = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../packages/DragonQuestMonstersTheWitheredWorld/dualscreen/manifest.json')
CHECK = '--check' in sys.argv; OUT = ([a for a in sys.argv[1:] if a != '--check'] or [HOME])[0]
W, H = 1240, 1080; AMBER, PALE, DIM, DARK = '#FFF2C46C', '#FFF6FAEC', '#FF9DBBA8', '#FF0A1B15'
card = lambda x, y, w, h, src='card', **k: dict(type='image', rect=[x, y, w, h], src=f'file:img/{src}.png', color='#FFFFFFFF', fill='slice', slice=[22, 22, 22, 22], **k)
label = lambda x, y, scale, colour, **k: dict(type='label', rect=[x, y, 0, 0], text_scale=scale, color=colour, **k)
bar = lambda x, y, w, h, n, k, **r: dict(type='bar', rect=[x, y, w, h], bind=n + k, max_bind=n + k + 'm', color=dict(hp='#FF2E8B50', mp='#FF2F68BE')[k], bg=DARK, frame=0, **r)
X0, STEP, CW, CY, CH = 16, 303, 293, 894, 172
def big():   # up to four monsters, nobody in reserve
    R = dict(repeat=4, repeat_bind='big.n', repeat_dx=STEP)
    w = [card(X0, CY, CW, CH, **R), label(X0 + 20, CY + 14, 5, PALE, bind_text='m{i}.name', wrap_width=185, max_lines=1, fit_text=True, text_min_scale=3, text_center_h=40, **R),
         label(X0 + CW - 20, CY + 16, 4, AMBER, align='right', bind_text='m{i}.lv', text_center_h=36, **R)]
    for k, y in (('hp', 66), ('mp', 116)):
        w += [bar(X0 + 20, CY + y, CW - 40, 38, 'm{i}.', k, **R), label(X0 + 30, CY + y, 3, PALE, text=k.upper(), text_center_h=38, **R), label(X0 + CW - 30, CY + y, 4, PALE, align='right', bind_text='m{i}.' + k + 't', text_center_h=38, **R)]
    return w
def small(group, count, y):   # one row of four, of two
    R = dict(repeat=4, repeat_bind=count, repeat_dx=STEP); n = group + '{i}.'; h = 82
    w = [card(X0, y, CW, h, **R), label(X0 + 16, y + 6, 4, PALE, bind_text=n + 'name', wrap_width=195, max_lines=1, fit_text=True, text_min_scale=3, text_center_h=34, **R),
         label(X0 + CW - 16, y + 7, 3, AMBER, align='right', bind_text=n + 'lv', text_center_h=32, **R)]
    for k, x in (('hp', 16), ('mp', 150)):
        w += [bar(X0 + x, y + 42, 127, 28, n, k, **R), label(X0 + x + 8, y + 42, 3, PALE, text=k.upper(), text_center_h=28, **R), label(X0 + x + 119, y + 42, 3, PALE, align='right', bind_text=n + k + 's', text_center_h=28, **R)]
    return w
tiles = [dict(src_bind=f't{i}', x0=i % 4 * 250, x1=i % 4 * 250 + 250, y0=750 - i // 4 * 250, y1=1000 - i // 4 * 250) for i in range(16)] + [dict(src='file:img/none.png', show_bind='map.view', x0=0, y0=0, x1=10, y1=10)]   # the last one is empty: its number tells the app that the view changed
pins = [dict(group='pins', count=60, x='n{i}.x', y='n{i}.y', icon_src_bind='n{i}.pic', size=52), dict(group='goals', count=4, x='g{i}.x', y='g{i}.y', icon_src_bind='g{i}.pic', size=84)]
error = [label(620, 470, 6, '#FFFFC9C9', align='center', need_bind='module_error', bind_text='module_error_message', wrap_width=1000, max_lines=5)]
leaf = [dict(type='image', rect=[620 - 60 + d, 300 + y, 120, 120], src=f'file:img/leaf{i}.png', color='#FFFFFFFF', need_bind='!module_error') for i, (d, y) in enumerate(((-130, 20), (0, 0), (130, 20)))]
m = dict(format=1, title_id='01000F1021FB0000', name='DRAGON QUEST MONSTERS: The Withered World map', min_runtime=22, requires_module=True,
         module={'abi': 1, 'build_ids': ['0AB1F8E1ADFA5416']}, _note="Read-only. The area maps are the running game's own, read from its memory; none are shipped. GPL-3.0-or-later; font Exo 2, SIL OFL 1.1.",
         canvas_w=W, canvas_h=H, background='#FF0B1F18', font='file:font.mfnt', font_atlas='file:font.png', nav=False,
         map=dict(style=dict(background='#FF10291F'), areas=dict(world=dict(min=[0, 0], max=[1000, 1000], image='file:img/blank.png', no_pin=False, dynamic_markers=pins))),
         preload=[f'file:img/{n}.png' for n in ('none', 'exit', 'arrow')], actions={'whole': dict(kind='view_reset', view='area_map')},
         page_binds=[dict(point='ww.ready', equals=1, when_equal=dict(page='map', transition='fade', duration_ms=200), when_not_equal=dict(page='wait', transition='fade', duration_ms=200))],
         pages=[dict(id='wait', title='wait', widgets=leaf + [
                    label(620, 480, 8, PALE, align='center', need_bind='!module_error', text='Open your adventure'),
                    label(620, 570, 5, DIM, align='center', need_bind='!module_error', text='The map fills in by itself once you can walk.')] + error),
                dict(id='map', title='map', widgets=[
                    label(40, 16, 8, PALE, bind_text='area.name', wrap_width=1160, max_lines=1, fit_text=True, text_min_scale=4, text_center_h=60),
                    card(16, 92, 1208, 792, 'window'),
                    dict(type='map', id='area_map', rect=[24, 100, 1192, 776], area='world', area_label=False, bg='#FF10291F', need_bind='map.on', pan_zoom=True, min_zoom=1, max_zoom=8, view_idle_ms=30000,
                         overlays=tiles, marker_x_bind='map.me_x', marker_y_bind='map.me_y', marker_rotate_bind='map.me_dir', marker_src='file:img/arrow.png', marker_size=[66, 66],
                         view_rect_x0_bind='map.x0', view_rect_y0_bind='map.y0', view_rect_x1_bind='map.x1', view_rect_y1_bind='map.y1', view_rect_pad=12),
                    label(620, 460, 6, DIM, align='center', need_bind='map.off', text='No map for this place'),
                    dict(type='image', rect=[1126, 786, 76, 76], src='file:img/whole.png', color='#FFFFFFFF', need_bind='map.on', on_tap='whole')]
                    + big() + small('m', 'front.n', CY) + small('r', 'rest.n', CY + 90) + error)])
text = json.dumps(m, indent=1, ensure_ascii=False) + '\n'
if CHECK: sys.exit('manifest.json is not what gen_manifest.py writes' if open(OUT, encoding='utf-8').read() != text else 0)
open(OUT, 'w', encoding='utf-8').write(text)
