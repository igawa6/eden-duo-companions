# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
import os as _os
_R = _os.environ.get('RTDX_ROOT', '.')
_HERE = _os.path.dirname(_os.path.abspath(__file__))
"""Rescue Team DX companion manifest, template edition.

Pages carry no game text or tables: list and detail pages are templates the live module fills
from the player's own romfs. The manifest keeps only layout, the tick flags (by id) and the
rules that turn the module's short "pulses" into page changes and flag changes.
Usage: gen3.py <out dualscreen dir> [version]  (reads ids.json next to it)
"""
import sys, json, math, os

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = sys.argv[1] if len(sys.argv) > 1 else "."
FONT_PLACEHOLDER = "Explorer's Journal: the game font (glyph layout and pixels) is read from the player's own game files by the module (decode_font); this file only has to be non-empty.\n"
VERSION = sys.argv[2] if len(sys.argv) > 2 else "1.0.0"
os.makedirs(os.path.join(OUT, "ui"), exist_ok=True)
src = open(os.path.join(HERE, "gen.py"), encoding="utf-8").read()
exec(src)

# Which species and camps get tick flags, and how many dungeons are listed: ids only, committed in ids.json.
# Nothing from the game is read here and nothing from the game is written into the manifest.
IDS = json.load(open(os.path.join(HERE, "ids.json"), encoding="utf-8"))
camps = IDS["camps"]
trackable = sorted({ci for c in camps for ci in c["residents"]})
camp_ids = sorted(c["id"] for c in camps)
NCAMP, NDNG = len(camps), IDS["dungeon_count"]

THEMES = ["home", "plains", "forest", "water", "cave", "mount", "fire", "ice", "sky"]
flags = {f"m{ci}": 0 for ci in trackable}
flags.update({f"c{cid}": 0 for cid in camp_ids})
persist = sorted(flags)

# ---------------------------------------------------------------- pulses -> flags / pages
enforce = []


def rule(name, action, every=16, flag=None, value=None):
    actions[name] = action
    r = {"action": name, "every_ms": every}
    if flag is not None:
        r["flag"] = flag; r["value"] = value
    enforce.append(r)


for ci in trackable:
    f = f"m{ci}"
    rule(f"sync:{f}", {"kind": "flag", "flag": f, "value": f"$rcset{ci}"}, 1000, f, False)   # live auto-tick
    rule(f"on:{f}", {"kind": "flag", "flag": f, "value": f"$ton{ci}"}, 16, f, False)        # tapped on
    rule(f"off:{f}", {"kind": "flag", "flag": f, "value": f"$toff{ci}"}, 16, f, True)       # tapped off
for cid in camp_ids:
    f = f"c{cid}"
    rule(f"sync:{f}", {"kind": "flag", "flag": f, "value": f"$lc{cid}"}, 1000, f, False)
    rule(f"on:{f}", {"kind": "flag", "flag": f, "value": f"$con{cid}"}, 16, f, False)
    rule(f"off:{f}", {"kind": "flag", "flag": f, "value": f"$coff{cid}"}, 16, f, True)
NMAIL = 74  # Wonder Mail gift mails, numbered 1..74 (ticks only: nothing from the game's files is written here)
for _n in range(1, NMAIL + 1):
    f = f"wm{_n}"
    flags[f] = 0
    rule(f"on:{f}", {"kind": "flag", "flag": f, "value": f"$wmon{_n}"}, 16, f, False)
    rule(f"off:{f}", {"kind": "flag", "flag": f, "value": f"$wmoff{_n}"}, 16, f, True)
camp_pages = math.ceil(NCAMP / 12)
dng_pages = math.ceil(NDNG / 14)
NAV = ["dng", "dngi", "camp"] + [f"dungeons_{p + 1}" for p in range(5)] + [f"camps_{p + 1}" for p in range(5)] + ["mon", "mon2", "campr", "home", "rlog", "item", "wmc"]
for k, page in enumerate(NAV):
    flags[f"nv{k}"] = 0
    rule(f"nv:set:{k}", {"kind": "flag", "flag": f"nv{k}", "value": f"$navp{k}"})
    rule(f"nv:go:{k}", {"kind": "page", "page": page, "transition": "fade", "duration_ms": 120}, 16, f"nv{k}", True)
    rule(f"nv:clr:{k}", {"kind": "flag", "flag": f"nv{k}", "value": 0}, 16, f"nv{k}", True)


def mod(name, action, argument=0):
    actions[name] = {"kind": "module", "action": action, "argument": argument}
    return name


mod("m:od", "od", "$payload"); mod("m:oc", "oc", "$payload"); mod("m:ocur", "ocur")
mod("m:dprev", "dp", -1); mod("m:dnext", "dp", 1); mod("m:tab0", "tab", 0); mod("m:tab1", "tab", 1)
mod("m:back_d", "back_d"); mod("m:back_c", "back_c")
mod("m:hr", "hr", "$payload"); mod("m:hc", "hc", "$payload"); mod("m:tm", "tm"); mod("m:mp_prev", "mp", -1); mod("m:mp_next", "mp", 1)
mod("m:back_m", "back_m"); mod("m:ms", "ms"); mod("m:back_m2", "back_m2"); mod("m:mo", "mo", "$payload"); mod("m:tp", "tp", "$payload"); mod("m:rf0", "rf", 0); mod("m:rf1", "rf", 1); mod("m:rf2", "rf", 2); mod("m:bi", "bi", "$payload"); mod("m:io", "io", "$payload")
for _j in range(5): mod(f"m:rg{_j}", "rg", _j)
mod("m:rc", "rc", "$payload")
mod("m:wf0", "wf", 0); mod("m:wf1", "wf", 1); mod("m:wf2", "wf", 2); mod("m:wo", "wo", "$payload"); mod("m:wt", "wt")
mod("m:bagprev", "bagp", -1); mod("m:bagnext", "bagp", 1)
mod("m:tr", "tr", "$payload"); mod("m:tc", "tc", "$payload"); mod("m:tco", "tco")

settings = [
    {"flag": "set.jump", "label": T("Open the dungeon guide when I enter"), "type": "toggle", "default": 1},
    {"flag": "set.rec", "label": T("Tick Pokémon when they join"), "type": "toggle", "default": 1},
    {"flag": "set.camp", "label": T("Mark camps I've bought"), "type": "toggle", "default": 1},
    {"flag": "set.sprites", "label": T("Show camp sprites (off = icons)"), "type": "toggle", "default": 1},
    {"flag": "set.anim", "label": T("Animate Pokémon sprites"), "type": "toggle", "default": 1},
]
T("OFF ON Settings < BACK")
actions["open_settings"] = {"kind": "page", "page": "@settings", "transition": "fade", "duration_ms": 120}


def rep(w, n, **kw):
    w = dict(w); w["repeat"] = n; w.update(kw); return w


def theme_bgs(prefix):
    return [dict(bg(t), need_bind=f"{prefix}.th{k}") for k, t in enumerate(THEMES)]


def mheader(title_bind, back_action, sub_bind, right=None):
    w = [panel([24, 22, 1192, 150], "head.png", 26),
         dict(panel([46, 44, 106, 106], "btn_navy.png", 30), on_tap=back_action),
         img([71, 69, 56, 56], "chev_l.png", on_tap=back_action),
         dict(label([176, 38, 740, 60], "", 11, NAVY_T, wrap_width=740, max_lines=1), bind_text=title_bind),
         dict(label([178, 124, 740, 36], "", 6, SUB_T, wrap_width=740, max_lines=1), bind_text=sub_bind)]
    return w + (right or [])


pages = []
WAIT = "Reading your game data…"

# ---------------------------------------------------------------- home
# A painted banner, the two guides as picture tiles, and a game-style text box. All game art is
# drawn by the module from the player's own files; without it the watercolour paper shows.
CREAMT = "#FFFFFCF3"
home = [bg("plains"),
        {"type": "image", "rect": [0, 0, 1240, 1080], "src": "module:hm/0"}]
# progress ribbons over the banner's fading edge. Two layouts: while exploring they sit under the
# "where you are" card; otherwise that card is gone, the ribbons move up and the team box grows.
def nb(w, bind):
    return dict(w, need_bind=bind)


def home_top(dy, bind):
    out = []
    for k, (title, vb, mb, icon) in enumerate((("Camps owned", "co", "co.n", "module:ci/bg052/on@88"),
                                                ("Pokémon recruited", "mt", "mt.n", "module:p/pikachuu@80"))):
        x = 36 + k * 600
        out += [panel([x + 4, 210 + dy, 568, 114], "shadow.png", 30),
                dict(panel([x, 204 + dy, 568, 114], "card.png", 22), on_tap=go("rlog")) if k == 1 else panel([x, 204 + dy, 568, 114], "card.png", 22),
                img([x + 16, 222 + dy, 80, 80], "disc.png", tint="#FFF4D9B4"),
                {"type": "image", "rect": [x + 20, 226 + dy, 72, 72], "src": icon},
                label([x + 116, 212 + dy, 300, 30], title, 5, MUTED),
                dict(label([x + 116, 248 + dy, 420, 40], "", 7, INK), bind_text="hm." + vb),
                panel([x + 116, 292 + dy, 430, 16], "pill_gray.png", 8),
                {"type": "bar", "rect": [x + 116, 292 + dy, 430, 16], "bind": vb, "max_bind": mb,
                 "image": "file:ui/" + sliced("pill_gold.png", 8), "fill": "slice", "slice": [8, 8, 8, 8], "bg": "#00000000", "frame": 0}]
    return [nb(w_, bind) for w_ in out]


# your team (up to 6 slots; empty slots hide). big = the taller box used when not exploring
def home_team(top, h, disc, cy, name_y, sprite_bind, bind, empty_y, on, no):
    out = [panel([40, top + 6, 1168, h], "shadow.png", 30), panel([36, top, 1168, h], "card.png", 22),
           label([62, top + 10, 300, 30], "Your team", 5, MUTED),
           dict(label([900, top + 10, 280, 30], "", 5, GREEN, align="right"), bind_text="tm.cnt", need_bind="tm.ok")]
    out = [nb(w_, bind) for w_ in out]
    out.append(dict(label([62, empty_y, 1100, 60], "Team not readable yet. It shows once you load a save.", 5, MUTED, wrap_width=1100), need_bind=no))
    gt = dict(repeat_cols=6, repeat_dx=187, repeat_row_dy=0)
    cv = {120: 150, 168: 180}[disc]
    sk, ik = on.replace(".o", ".s"), on.replace(".o", ".i")
    ib = {"tm{i}.sp1": "tm{i}.ic1", "tm{i}.sp2": "tm{i}.ic2"}[sprite_bind]
    isz = 96 if disc == 120 else 144
    out += [rep(dict(img([36 + 97 - disc // 2, cy - disc // 2, disc, disc], "disc.png", tint="#FFC9C2A8"), need_bind=on, on_tap="m:tp", payload="{i}"), 6, **gt),
            rep({"type": "image", "rect": [36 + 97 - cv // 2, cy - cv // 2, cv, cv], "src_bind": sprite_bind, "need_bind": sk, "on_tap": "m:tp", "payload": "{i}"}, 6, **gt),
            rep({"type": "image", "rect": [36 + 97 - isz // 2, cy - isz // 2, isz, isz], "src_bind": ib, "need_bind": ik, "on_tap": "m:tp", "payload": "{i}"}, 6, **gt),
            rep(dict(label([36 + 97 - 90, name_y, 180, 28], "", 4 if disc == 120 else 5, INK, align="center", wrap_width=180, fit_text=True, text_min_scale=3), bind_text="tm{i}.name", need_bind=on), 6, **gt)]
    return out


home += home_top(0, "cur.ok") + home_top(-170, "!cur.ok")
home += home_team(332, 206, 120, 436, 500, "tm{i}.sp1", "cur.ok", 410, "tm{i}.o1", "tm.no1")
home += home_team(168, 370, 168, 338, 438, "tm{i}.sp2", "!cur.ok", 320, "tm{i}.o2", "tm.no2")
# your bag: 12 chips; more than 12 items -> 11 chips + "+N more" that opens the full bag page
home += [panel([40, 556, 1168, 236], "shadow.png", 30), panel([36, 550, 1168, 236], "card.png", 22),
         dict(panel([36, 550, 1168, 236], "card.png", 22), on_tap=go("bag"), need_bind="bg.ok"),
         label([62, 560, 300, 30], "In your bag", 5, MUTED),
         dict(label([900, 560, 280, 30], "", 5, GREEN, align="right"), bind_text="bg.cnt", need_bind="bg.ok"),
         dict(label([62, 640, 1100, 60], "Bag not readable yet.", 5, MUTED, wrap_width=1100), need_bind="!bg.ok"),
         dict(label([62, 640, 1100, 60], "Your bag is empty.", 5, MUTED, wrap_width=1100), need_bind="bg.empty")]
gb = dict(repeat_cols=3, repeat_dx=386, repeat_row_dy=46)
home += [rep(dict(panel([52, 600, 372, 40], "cell.png", 18), need_bind="bg{i}.on"), 12, **gb),
         rep({"type": "image", "rect": [54, 603, 34, 34], "src_bind": "bg{i}.img", "need_bind": "bg{i}.on"}, 12, **gb),
         rep(dict(label([94, 606, 214, 28], "", 4, INK, wrap_width=214, fit_text=True, text_min_scale=3), bind_text="bg{i}.name", need_bind="bg{i}.on"), 12, **gb),
         rep(dict(label([322, 606, 86, 28], "", 4, GREEN, align="right"), bind_text="bg{i}.n", need_bind="bg{i}.on"), 12, **gb),
         dict(panel([52 + 2 * 386, 600 + 3 * 46, 372, 40], "pill_gold.png", 18), on_tap=go("bag"), need_bind="bg.more"),
         dict(label([52 + 2 * 386, 606 + 3 * 46, 372, 28], "", 4, BROWN, align="center"), bind_text="bg.moretxt", need_bind="bg.more")]
# guide tiles
for k, (title, sub, act, pic) in enumerate((("Rescue Camps", "Who lives where, prices, recruits", go("camps_1"), "module:tl/bg045"),
                                             ("Dungeon Guide", "Pokémon by floor, levels, items", go("dungeons_1"), "module:tl/bg031"))):
    x = 36 + k * 600
    home += [panel([x + 4, 810, 568, 108], "shadow.png", 30),
             dict(panel([x, 804, 568, 108], "card.png", 22), on_tap=act),
             img([x + 8, 812, 150, 92], "cell.png", tint="#FFE9DFC6"),
             {"type": "image", "rect": [x + 8, 812, 150, 92], "src": pic, "on_tap": act},
             label([x + 176, 820, 300, 40], title, 7, INK, wrap_width=300, fit_text=True, text_min_scale=5),
             label([x + 178, 868, 300, 30], sub, 3, MUTED, wrap_width=300, fit_text=True, text_min_scale=3),
             dict(panel([x + 492, 826, 56, 56], "btn_navy.png", 28), on_tap=act),
             img([x + 502, 836, 36, 36], "chev_r.png", tint=CREAMT)]
# where you are (top) + settings / live (bottom)
home += [dict(panel([40, 64, 1160, 120], "dialog.png", 28), need_bind="cur.ok"),
         dict({"type": "image", "rect": [40, 64, 1160, 120], "src_bind": "cur.st"}, need_bind="cur.ok"),
         dict(panel([40, 64, 1160, 120], "ring.png", 28), need_bind="cur.ok", on_tap="m:ocur"),
         dict(panel([70, 38, 250, 52], "btn_navy.png", 26), need_bind="cur.ok"),
         dict(label([70, 48, 250, 34], "Exploring", 5, GOLD, align="center"), need_bind="cur.ok"),
         dict(label([76, 100, 860, 50], "", 7, INK, wrap_width=860, max_lines=1), bind_text="cur.name", need_bind="cur.ok"),
         dict(label([78, 148, 860, 30], "Tap to open this dungeon's guide", 4, MUTED), need_bind="cur.ok"),
         dict(img([1056, 76, 100, 100], "disc.png", tint="#FF24324A"), need_bind="cur.ok"),
         dict(label([1056, 86, 100, 24], "Floor", 3, SUB_T, align="center"), need_bind="cur.ok"),
         dict(label([1056, 112, 100, 52], "", 8, GOLD, align="center", wrap_width=100, fit_text=True, text_min_scale=5), bind_text="dng.floort", need_bind="cur.ok"),
         dict(panel([40, 940, 572, 84], "btn.png", 32), on_tap="open_settings"),
         label([40, 964, 572, 40], "Settings", 7, INK, align="center"),
         dict(panel([628, 940, 572, 84], "btn.png", 32), on_tap=go("wmail")),
         label([628, 964, 572, 40], "Wonder Mail", 7, INK, align="center")]
pages.append({"id": "home", "title": "Team Base", "widgets": home})


def waiting(gate):
    return [dict(label([40, 300, 1160, 40], WAIT, 7, MUTED), need_bind="db.wait"),
            dict(label([40, 300, 1160, 120], "Couldn't read your game data.", 7, MUTED, wrap_width=1160), need_bind="db.fail"),
            dict(label([40, 300, 1160, 120], "This page needs the companion's live module, which only runs on the game version it was made for.", 7, MUTED, wrap_width=1160), need_bind="!rtdx.live")]


def footer_static(prev_page, next_page, idx, total):
    return footer(prev_page, next_page, idx, total)


# ---------------------------------------------------------------- camp list (5 pages x 12)
for p in range(camp_pages):
    o = p * 12
    n = min(12, NCAMP - o)
    w = [bg("home")]
    w += header("Rescue Camps", "home", None, [value([860, 74, 330, 50], "co", 8, GOLD, align="right", max_bind="co.n", max_sep=" / ", suffix=" owned")])
    w.insert(1, {"type": "image", "rect": [0, 0, 1240, 1080], "src": "module:cf/bg055"})
    w += waiting("db.ok")
    g = dict(repeat_cols=2, repeat_dx=606, repeat_row_dy=134)
    x, y = 24, 196
    w += [rep(dict(panel([x, y, 586, 122], "card.png", 22), on_tap="m:oc", payload=f"{{i+{o}}}", need_bind=f"cl{{i+{o}}}.on"), n, **g),
          rep(panel([x + 12, y + 9, 104, 104], "cell_on.png", 18, need_bind=f"cl{{i+{o}}}.own"), n, **g),
          rep(panel([x + 12, y + 9, 104, 104], "cell.png", 18, need_bind=f"!cl{{i+{o}}}.own"), n, **g),
          rep({"type": "image", "rect": [x + 10, y + 7, 108, 108], "src_bind": f"cl{{i+{o}}}.icon", "need_bind": f"cl{{i+{o}}}.on"}, n, **g),
          rep(dict(label([x + 132, y + 18, 430, 50], "", 8, INK, wrap_width=430, fit_text=True, text_min_scale=5), bind_text=f"cl{{i+{o}}}.name"), n, **g),
          rep(dict(value([x + 134, y + 72, 200, 34], f"cl{{i+{o}}}.cc", 6, GREEN, max_bind=f"cl{{i+{o}}}.n", max_sep=" / "), need_bind=f"cl{{i+{o}}}.on"), n, **g),
          rep(dict(label([x + 330, y + 74, 232, 34], "", 6, BROWN, align="right"), bind_text=f"cl{{i+{o}}}.tag", need_bind=f"!cl{{i+{o}}}.own"), n, **g),
          rep(dict(label([x + 330, y + 74, 232, 34], "", 6, GREEN, align="right"), bind_text=f"cl{{i+{o}}}.tag", need_bind=f"cl{{i+{o}}}.own"), n, **g)]
    w += footer(f"camps_{p}" if p > 0 else None, f"camps_{p + 2}" if p + 1 < camp_pages else None, p + 1, camp_pages)
    pages.append({"id": f"camps_{p + 1}", "title": "Rescue Camps", "widgets": w})

# ---------------------------------------------------------------- camp pages (template)
# "camp" is the compact 18-row layout; "campr" is a roomier 10-row layout the module opens for camps
# with ten residents or fewer (most of them).
def camp_page(pid, roomy):
    w = [bg("home")] + theme_bgs("cd") + [{"type": "image", "rect": [0, 0, 1240, 1080], "src_bind": "cd.bg", "need_bind": "cd.ok"}]
    right = [dict(panel([940, 48, 250, 98], "pill_green.png", 32), on_tap="m:tco", need_bind="cd.own"),
             dict(label([940, 76, 250, 44], "Owned", 8, GREEN, align="center"), need_bind="cd.own"),
             dict(panel([940, 48, 250, 98], "pill_gray.png", 32), on_tap="m:tco", need_bind="cd.nown"),
             dict(label([940, 80, 250, 44], "Not owned", 6, GRAYT, align="center"), need_bind="cd.nown")]
    w += mheader("cd.name", "m:back_c", "cd.sub", right) + waiting("cd.ok")
    w += [panel([24, 182, 1192, 52], "cell.png", 18),
          label([42, 194, 640, 30], "Tap to mark as recruited  ·  hold for profile", 5, MUTED),
          dict(value([700, 192, 478, 34], "cd.cc", 6, GREEN, align="right", max_bind="cd.n", max_sep=" / ", suffix=" recruited"), need_bind="cd.ok")]
    x, y = 24, 246
    if not roomy:
        g = dict(repeat_cols=2, repeat_dx=606, repeat_row_dy=90)
        n = 18
        w += [rep(dict(panel([x, y, 586, 84], "cell.png", 18), on_tap="m:tc", on_hold="m:hc", hold_ms=450, payload="{i}", need_bind="cr{i}.on"), n, **g),
              rep(dict(panel([x, y, 586, 84], "cell_on.png", 18), on_tap="m:tc", on_hold="m:hc", hold_ms=450, payload="{i}", need_bind="cr{i}.rec"), n, **g),
              rep(img([x + 8, y + 8, 68, 68], "disc.png", tint="#FFC9C2A8", need_bind="cr{i}.on"), n, **g),
              rep({"type": "image", "rect": [x + 8, y + 8, 68, 68], "src_bind": "cr{i}.img", "need_bind": "cr{i}.on"}, n, **g),
              rep(dict(label([x + 88, y + 9, 400, 36], "", 7, INK, wrap_width=400, fit_text=True, text_min_scale=5), bind_text="cr{i}.name"), n, **g),
              rep({"type": "image", "rect": [x + 88, y + 52, 26, 26], "src_bind": "cr{i}.t1i", "need_bind": "cr{i}.on"}, n, **g),
              rep(dict(label([x + 120, y + 55, 140, 20], "", 4, MUTED), bind_text="cr{i}.t1"), n, **g),
              rep({"type": "image", "rect": [x + 266, y + 52, 26, 26], "src_bind": "cr{i}.t2i", "need_bind": "cr{i}.on"}, n, **g),
              rep(dict(label([x + 298, y + 55, 140, 20], "", 4, MUTED), bind_text="cr{i}.t2"), n, **g),
              rep(img([x + 512, y + 14, 56, 56], "box_off.png", need_bind="cr{i}.nrec"), n, **g),
              rep(img([x + 512, y + 14, 56, 56], "box_on.png", need_bind="cr{i}.rec"), n, **g)]
    else:
        g = dict(repeat_cols=2, repeat_dx=606, repeat_row_dy=162)
        n = 10
        w += [rep(dict(panel([x, y, 586, 150], "cell.png", 18), on_tap="m:tc", on_hold="m:hc", hold_ms=450, payload="{i}", need_bind="cr{i}.on"), n, **g),
              rep(dict(panel([x, y, 586, 150], "cell_on.png", 18), on_tap="m:tc", on_hold="m:hc", hold_ms=450, payload="{i}", need_bind="cr{i}.rec"), n, **g),
              rep(img([x + 12, y + 12, 126, 126], "disc.png", tint="#FFC9C2A8", need_bind="cr{i}.on"), n, **g),
              rep({"type": "image", "rect": [x + 12, y + 12, 126, 126], "src_bind": "cr{i}.img", "need_bind": "cr{i}.on"}, n, **g),
              rep(dict(label([x + 154, y + 20, 320, 44], "", 8, INK, wrap_width=320, fit_text=True, text_min_scale=5), bind_text="cr{i}.name"), n, **g),
              rep({"type": "image", "rect": [x + 154, y + 84, 36, 36], "src_bind": "cr{i}.t1i", "need_bind": "cr{i}.on"}, n, **g),
              rep(dict(label([x + 198, y + 90, 150, 26], "", 5, MUTED), bind_text="cr{i}.t1"), n, **g)]
        # second type sits beside the first when there is one
        w += [rep({"type": "image", "rect": [x + 354, y + 84, 36, 36], "src_bind": "cr{i}.t2i", "need_bind": "cr{i}.on"}, n, **g),
              rep(dict(label([x + 398, y + 90, 150, 26], "", 5, MUTED), bind_text="cr{i}.t2"), n, **g),
              rep(img([x + 490, y + 35, 80, 80], "box_off.png", need_bind="cr{i}.nrec"), n, **g),
              rep(img([x + 490, y + 35, 80, 80], "box_on.png", need_bind="cr{i}.rec"), n, **g)]
    pages.append({"id": pid, "title": "Camp", "widgets": w})


camp_page("camp", False)
camp_page("campr", True)

# ---------------------------------------------------------------- dungeon list (5 pages x 14)
for p in range(dng_pages):
    o = p * 14
    n = min(14, NDNG - o)
    w = [bg("home"), {"type": "image", "rect": [0, 0, 1240, 1080], "src": "module:cf/bg039"}] + header("Dungeon Guide", "home", "Floors, Pokémon and items, straight from your game") + waiting("db.ok")
    g = dict(repeat_cols=2, repeat_dx=606, repeat_row_dy=114)
    x, y = 24, 196
    w += [rep(dict(panel([x, y, 586, 104], "card.png", 22), on_tap="m:od", payload=f"{{i+{o}}}", need_bind=f"dl{{i+{o}}}.on"), n, **g),
          rep(dict(label([x + 28, y + 14, 530, 46], "", 8, INK, wrap_width=530, fit_text=True, text_min_scale=5), bind_text=f"dl{{i+{o}}}.name"), n, **g),
          rep(dict(label([x + 30, y + 64, 240, 30], "", 5, MUTED), bind_text=f"dl{{i+{o}}}.fl"), n, **g),
          rep(dict(value([x + 250, y + 64, 310, 30], f"dl{{i+{o}}}.dc", 5, GREEN, align="right", max_bind=f"dl{{i+{o}}}.rn", max_sep=" / ", suffix=" recruited"), need_bind=f"dl{{i+{o}}}.has"), n, **g)]
    w += footer(f"dungeons_{p}" if p > 0 else None, f"dungeons_{p + 2}" if p + 1 < dng_pages else None, p + 1, dng_pages)
    pages.append({"id": f"dungeons_{p + 1}", "title": "Dungeon Guide", "widgets": w})


# ---------------------------------------------------------------- dungeon pages (templates)
def dng_top(active):
    right = [dict(value([900, 74, 290, 50], "dd.dc", 7, GOLD, align="right", max_bind="dd.rn", max_sep=" / "), need_bind="dd.has")]
    w = [bg("home")] + theme_bgs("dd") + [{"type": "image", "rect": [0, 0, 1240, 1080], "src_bind": "dd.bg", "need_bind": "dd.hasbg"}] + mheader("dd.name", "m:back_d", "dd.sub", right)
    for j, (name, act) in enumerate((("Pokémon", "m:tab0"), ("Items", "m:tab1"))):
        x = 24 + j * 316
        on = (name == active)
        w += [dict(panel([x, 184, 300, 70], "btn_navy.png" if on else "btn.png", 30), on_tap=act),
              label([x, 198, 300, 44], name, 7, NAVY_T if on else INK, align="center")]
    w += [dict(panel([788, 190, 428, 58], "cell.png", 18), need_bind="!dd.here"),
          dict(label([680, 200, 520, 40], "Hold a Pokémon for details", 5, MUTED, align="right"), need_bind="!dd.here"),
          dict(panel([680, 184, 536, 70], "pill_gold.png", 35), need_bind="dd.here"),
          dict(label([704, 200, 300, 40], "You're here", 6, BROWN), need_bind="dd.here"),
          dict(label([1010, 196, 180, 46], "", 8, INK, align="right"), bind_text="dng.floort", need_bind="dd.here")]
    return w


w = dng_top("Pokémon") + waiting("dd.ok")
w.append(dict(label([40, 300, 1160, 40], "No wild Pokémon appear here.", 7, MUTED), need_bind="dd.empty"))
x, y, n = 24, 270, 7
g = dict(repeat_dy=98)
w += [rep(dict(panel([x, y, 1192, 92], "card.png", 22), on_tap="m:tr", on_hold="m:hr", hold_ms=450, payload="{i}", need_bind="dr{i}.on"), n, **g),
      rep(dict(panel([x, y, 1192, 92], "card_sel.png", 22), on_tap="m:tr", on_hold="m:hr", hold_ms=450, payload="{i}", need_bind="dr{i}.rec"), n, **g),
      rep(img([30, y + 6, 80, 80], "disc.png", tint="#FFC9C2A8", need_bind="dr{i}.on"), n, **g),
      rep({"type": "image", "rect": [30, y + 6, 80, 80], "src_bind": "dr{i}.img", "need_bind": "dr{i}.on"}, n, **g),
      rep(panel([448, y + 30, 92, 32], "pill_gold.png", 16, need_bind="dr{i}.here"), n, **g),
      rep(label([448, y + 38, 92, 22], "HERE", 4, BROWN, align="center", need_bind="dr{i}.here"), n, **g),
      rep(dict(label([124, y + 12, 430, 32], "", 6, INK, wrap_width=430, fit_text=True, text_min_scale=4), bind_text="dr{i}.name"), n, **g),
      rep(dict(label([126, y + 56, 430, 22], "", 4, MUTED, wrap_width=430, fit_text=True, text_min_scale=3), bind_text="dr{i}.sub"), n, **g),
      rep(label([560, y + 16, 520, 24], "Camp owned", 4, GREEN, need_bind="dr{i}.cown"), n, **g),
      rep(label([560, y + 16, 520, 24], "Camp needed", 4, BROWN, need_bind="dr{i}.cneed"), n, **g),
      rep(dict(label([560, y + 46, 540, 32], "", 6, INK, wrap_width=540, fit_text=True, text_min_scale=4), bind_text="dr{i}.camp"), n, **g),
      rep(label([560, y + 27, 600, 32], "Can't join your team", 6, GRAYT, need_bind="dr{i}.cant"), n, **g),
      rep(img([1132, y + 18, 56, 56], "box_off.png", need_bind="dr{i}.nrec"), n, **g),
      rep(img([1132, y + 18, 56, 56], "box_on.png", need_bind="dr{i}.rec"), n, **g)]
w += [dict(panel([24, 996, 300, 72], "btn.png", 30), on_tap="m:dprev", need_bind="dd.prev"),
      img([46, 1012, 40, 40], "chev_l.png", tint="#FF24324A", need_bind="dd.prev"),
      label([96, 1014, 200, 40], "Prev", 7, INK, need_bind="dd.prev"),
      dict(panel([916, 996, 300, 72], "btn.png", 30), on_tap="m:dnext", need_bind="dd.next"),
      label([946, 1014, 200, 40], "Next", 7, INK, need_bind="dd.next"),
      img([1154, 1012, 40, 40], "chev_r.png", tint="#FF24324A", need_bind="dd.next"),
      dict(panel([450, 1004, 340, 58], "cell.png", 18), need_bind="dd.multi"),
      dict(label([420, 1016, 400, 40], "", 7, MUTED, align="center"), bind_text="dd.pg", need_bind="dd.multi")]
pages.append({"id": "dng", "title": "Dungeon", "widgets": w})

w = dng_top("Items") + waiting("dd.ok")
w.append(dict(label([40, 300, 1160, 40], "No floor items listed for this dungeon.", 7, MUTED), need_bind="dd.noitems"))
g = dict(repeat_cols=2, repeat_dx=606, repeat_row_dy=60)
x, y, n = 24, 270, 24
w += [rep(panel([x, y, 586, 54], "cell.png", 18, need_bind="di{i}.on"), n, **g),
      rep(dict(label([x + 20, y + 11, 330, 34], "", 6, INK, wrap_width=330, fit_text=True, text_min_scale=4), bind_text="di{i}.name"), n, **g),
      rep(dict(label([x + 350, y + 15, 120, 28], "", 4, MUTED, wrap_width=120, fit_text=True, text_min_scale=3), bind_text="di{i}.fl"), n, **g),
      rep(label([x + 470, y + 15, 100, 28], "common", 4, GREEN, align="right", need_bind="di{i}.tc"), n, **g),
      rep(label([x + 470, y + 15, 100, 28], "uncommon", 4, BROWN, align="right", need_bind="di{i}.tu"), n, **g),
      rep(label([x + 470, y + 15, 100, 28], "rare", 4, "#FF8C4F9F", align="right", need_bind="di{i}.tr"), n, **g),
      dict(label([30, 1010, 1180, 40], "", 5, MUTED), bind_text="dd.inote")]
pages.append({"id": "dngi", "title": "Dungeon items", "widgets": w})


# ---------------------------------------------------------------- Pokémon card (template)
MON_TYPES = ["Normal", "Fire", "Water", "Grass", "Electric", "Ice", "Fighting", "Poison", "Ground", "Flying", "Psychic", "Bug", "Rock", "Ghost", "Dragon", "Dark", "Steel", "Fairy"]
w = [bg("home")] + theme_bgs("mc") + [{"type": "image", "rect": [0, 0, 1240, 1080], "src_bind": "mc.bg", "need_bind": "mc.hasbg"}]
w += mheader("mc.name", "m:back_m", "mc.no") + waiting("mc.ok")
# left card: the Pokémon's sprite on a panel tinted by its type, stats on the cream plate below
w += [panel([26, 186, 426, 476], "card.png", 22)]
w += [dict(img([28, 188, 422, 262], "tyart.png", tint=TYPE_COL[t]), need_bind=f"mc.ty{k}") for k, t in enumerate(MON_TYPES)]
w += [dict(img([28, 188, 422, 262], "tyfx.png"), need_bind="mc.ok"),
      img([114, 193, 250, 250], "disc.png", tint="#E6FBF6EA"),
      {"type": "image", "rect": [114, 193, 250, 250], "src_bind": "mc.spr", "need_bind": "mc.us"},
      {"type": "image", "rect": [159, 238, 160, 160], "src_bind": "mc.img", "need_bind": "mc.ui"},
      img([28, 448, 422, 3], "tyline.png")]
for k, (nm_, key) in enumerate((("HP", 0), ("Attack", 1), ("Sp. Atk", 2), ("Defense", 3), ("Sp. Def", 4), ("Speed", 5))):
    y = 466 + 33 * k
    w += [label([44, y, 110, 28], nm_, 4, INK),
          value([148, y, 56, 28], f"mc.s{key}", 4, GREEN, align="right"),
          panel([220, y + 6, 200, 16], "pill_gray.png", 8),
          {"type": "bar", "rect": [220, y + 6, 200, 16], "bind": f"mc.s{key}", "max_bind": "mc.smax0" if key == 0 else "mc.smax1",
           "image": "file:ui/" + sliced("pill_gold.png", 8), "fill": "slice", "slice": [8, 8, 8, 8], "bg": "#00000000", "frame": 0}]
w += [panel([472, 186, 742, 476], "card.png", 22),
      label([502, 206, 300, 30], "Types", 5, MUTED),
      {"type": "image", "rect": [502, 242, 52, 52], "src_bind": "mc.t1i", "need_bind": "mc.ok"},
      dict(label([566, 248, 200, 44], "", 7, INK), bind_text="mc.t1"),
      {"type": "image", "rect": [790, 242, 52, 52], "src_bind": "mc.t2i", "need_bind": "mc.ok"},
      dict(label([854, 248, 200, 44], "", 7, INK), bind_text="mc.t2"),
      label([502, 324, 300, 30], "Camp", 5, MUTED),
      dict(label([502, 356, 680, 50], "", 8, INK, wrap_width=680, fit_text=True, text_min_scale=5), bind_text="mc.camp", need_bind="mc.can"),
      dict(label([502, 412, 680, 30], "Camp owned", 5, GREEN), need_bind="mc.cown"),
      dict(label([502, 412, 680, 30], "Camp needed", 5, BROWN), need_bind="mc.cneed"),
      dict(label([502, 356, 680, 50], "Can't join your team", 7, GRAYT), need_bind="mc.cant"),
      dict(panel([502, 550, 420, 84], "pill_green.png", 32), on_tap="m:tm", need_bind="mc.rec"),
      dict(label([502, 572, 420, 44], "Recruited", 7, GREEN, align="center"), need_bind="mc.rec"),
      dict(panel([502, 550, 420, 84], "pill_gray.png", 32), on_tap="m:tm", need_bind="mc.nrec"),
      dict(label([502, 574, 420, 44], "Not recruited", 6, GRAYT, align="center"), need_bind="mc.nrec"),
      dict(panel([946, 550, 244, 84], "btn_navy.png", 30), on_tap="m:ms"),
      dict(label([946, 576, 244, 40], "Stats & moves", 5, NAVY_T, align="center", wrap_width=230, fit_text=True, text_min_scale=3)),
      panel([26, 678, 1188, 304], "card.png", 22),
      panel([44, 686, 176, 52], "btn_navy.png", 26),
      label([44, 697, 176, 34], "Found in", 5, GOLD, align="center"),
      dict(label([640, 698, 550, 30], "", 5, MUTED, align="right"), bind_text="mc.found", need_bind="mc.ok"),
      dict(label([50, 760, 1100, 40], "Still reading dungeons…", 6, MUTED), need_bind="mc.reading"),
      dict(label([50, 760, 1100, 40], "Doesn't appear in any dungeon.", 6, MUTED), need_bind="mc.none")]
g = dict(repeat_cols=2, repeat_dx=596, repeat_row_dy=46)
x, y, n = 40, 744, 10
w += [rep(dict(panel([x, y, 568, 42], "cell.png", 18), on_tap="m:mo", payload="{i}", need_bind="mr{i}.on"), n, **g),
      rep(dict(panel([x, y, 568, 42], "cell_on.png", 18), on_tap="m:mo", payload="{i}", need_bind="mr{i}.here"), n, **g),
      rep(dict(label([x + 18, y + 6, 270, 30], "", 5, INK, wrap_width=270, fit_text=True, text_min_scale=3), bind_text="mr{i}.name"), n, **g),
      rep(dict(label([x + 288, y + 9, 262, 24], "", 4, MUTED, wrap_width=262, fit_text=True, text_min_scale=3, align="right"), bind_text="mr{i}.sub"), n, **g)]
w += [dict(panel([24, 996, 300, 72], "btn.png", 30), on_tap="m:mp_prev", need_bind="mc.prev"),
      img([46, 1012, 40, 40], "chev_l.png", tint="#FF24324A", need_bind="mc.prev"),
      label([96, 1014, 200, 40], "Prev", 7, INK, need_bind="mc.prev"),
      dict(panel([916, 996, 300, 72], "btn.png", 30), on_tap="m:mp_next", need_bind="mc.next"),
      label([946, 1014, 200, 40], "Next", 7, INK, need_bind="mc.next"),
      img([1154, 1012, 40, 40], "chev_r.png", tint="#FF24324A", need_bind="mc.next"),
      dict(label([420, 1016, 400, 40], "", 7, MUTED, align="center"), bind_text="mc.pg", need_bind="mc.multi")]
pages.append({"id": "mon", "title": "Pokémon", "widgets": w})


# ---------------------------------------------------------------- Pokémon card, page 2: evolution, stats, moves
w = [bg("home")] + mheader("mc.name", "m:back_m2", "mc.no") + waiting("mc.ok")
w += [panel([24, 184, 1192, 244], "card.png", 22),
      dict(label([50, 202, 190, 34], "Evolves from", 4, MUTED), need_bind="mc.hasevf"),
      dict(label([252, 194, 700, 50], "", 7, INK, wrap_width=700, fit_text=True, text_min_scale=5), bind_text="mc.evf", need_bind="mc.hasevf"),
      dict(label([50, 200, 700, 34], "Base form", 5, MUTED), need_bind="mc.base"),
      dict(label([50, 200, 700, 34], "Doesn't evolve", 6, MUTED), need_bind="mc.noev"),
      dict(label([50, 248, 400, 24], "Evolves into", 4, MUTED), need_bind="mc.hasevt")]
g = dict(repeat_cols=2, repeat_dx=590, repeat_row_dy=36)
x, y, n = 36, 278, 8
w += [rep(panel([x, y, 570, 32], "cell.png", 16, need_bind="e{i}.on"), n, **g),
      rep(dict(label([x + 14, y + 3, 190, 26], "", 5, INK, wrap_width=190, fit_text=True, text_min_scale=3), bind_text="e{i}.name"), n, **g),
      rep(dict(label([x + 206, y + 5, 346, 22], "", 4, BROWN, wrap_width=346, fit_text=True, text_min_scale=3, align="right"), bind_text="e{i}.req"), n, **g)]
w += [panel([24, 440, 1192, 214], "card.png", 22),
      label([50, 450, 600, 36], "Base stats", 6, MUTED)]
for k, name in enumerate(("HP", "Attack", "Sp. Atk", "Defense", "Sp. Def", "Speed")):
    x0, y0 = 50 + (k // 3) * 580, 494 + (k % 3) * 52
    w += [label([x0, y0, 170, 36], name, 6, INK),
          value([x0 + 160, y0, 90, 36], f"mc.s{k}", 7, GREEN, align="right"),
          panel([x0 + 270, y0 + 8, 270, 22], "pill_gray.png", 11),
          {"type": "bar", "rect": [x0 + 270, y0 + 8, 270, 22], "bind": f"mc.s{k}", "max_bind": "mc.smax0" if k == 0 else "mc.smax1",
           "image": "file:ui/" + sliced("pill_gold.png", 11), "fill": "slice", "slice": [11, 11, 11, 11], "bg": "#00000000", "frame": 0}]
w += [panel([24, 666, 1192, 400], "card.png", 22),
      label([50, 676, 600, 36], "Level-up moves", 6, MUTED),
      dict(label([50, 730, 1100, 40], "No level-up moves.", 6, MUTED), need_bind="mc.nomoves")]
g = dict(repeat_cols=3, repeat_dx=396, repeat_row_dy=38)
x, y, n = 40, 722, 27
w += [rep(panel([x, y, 380, 34], "cell.png", 16, need_bind="ml{i}.on"), n, **g),
      rep(label([x + 14, y + 9, 40, 22], "Lv", 4, MUTED, need_bind="ml{i}.on"), n, **g),
      rep(dict(value([x + 50, y + 4, 50, 26], "ml{i}.lv", 5, GREEN)), n, **g),
      rep(dict(label([x + 108, y + 4, 262, 26], "", 5, INK, wrap_width=262, fit_text=True, text_min_scale=3), bind_text="ml{i}.name"), n, **g)]
pages.append({"id": "mon2", "title": "Pokémon stats", "widgets": w})


# ---------------------------------------------------------------- recruit log (scrolling grid of every camp resident)
w = [bg("home"), {"type": "image", "rect": [0, 0, 1240, 1080], "src": "module:bl/0"}] + header("Recruit Log", "home", None,
                          [dict(value([900, 74, 290, 50], "rl.c", 7, GOLD, align="right", max_bind="rl.cn", max_sep=" / "), need_bind="rl.ok")])
for j, name in enumerate(("All", "Recruited", "Missing")):
    x = 24 + j * 316
    w += [dict(panel([x, 184, 300, 70], "btn_navy.png", 30), on_tap=f"m:rf{j}", need_bind=f"rl.f{j}"),
          dict(label([x, 198, 300, 44], name, 7, NAVY_T, align="center"), need_bind=f"rl.f{j}"),
          dict(panel([x, 184, 300, 70], "btn.png", 30), on_tap=f"m:rf{j}", need_bind=f"rl.nf{j}"),
          dict(label([x, 198, 300, 44], name, 7, INK, align="center"), need_bind=f"rl.nf{j}")]
w += [panel([24, 268, 1192, 16], "pill_gray.png", 8),
      {"type": "bar", "rect": [24, 268, 1192, 16], "bind": "rl.c", "max_bind": "rl.cn",
       "image": "file:ui/" + sliced("pill_gold.png", 8), "fill": "slice", "slice": [8, 8, 8, 8], "bg": "#00000000", "frame": 0}]
w += waiting("rl.ok")
w.append(dict(label([40, 330, 1160, 40], "Nothing here yet.", 7, MUTED), need_bind="rl.empty"))
RL = dict(repeat_cols=8, repeat_dx=147, repeat_row_dy=150, repeat_bind="rl.n", scroll="rl.s")
w += [rep(dict(panel([32, 300, 139, 142], "card.png", 18), on_tap="m:rc", payload="{i}"), 448, **RL),
      rep(dict(panel([32, 300, 139, 142], "card_sel.png", 18), on_tap="m:rc", payload="{i}", need_bind="rl{i}.own"), 448, **RL),
      rep(img([61, 308, 80, 80], "disc.png", tint="#FFC9C2A8"), 448, **RL),
      rep({"type": "image", "rect": [61, 308, 80, 80], "src_bind": "rl{i}.img", "need_bind": "rl{i}.own"}, 448, **RL),
      rep({"type": "image", "rect": [61, 308, 80, 80], "src_bind": "rl{i}.img", "need_bind": "!rl{i}.own"}, 448, **RL),
      rep(img([61, 308, 80, 80], "cell.png", tint="#B0F0E8D2", need_bind="!rl{i}.own"), 448, **RL),
      rep(dict(label([36, 396, 131, 40], "", 4, INK, wrap_width=131, fit_text=True, text_min_scale=3, align="center"), bind_text="rl{i}.name", need_bind="rl{i}.own"), 448, **RL),
      rep(dict(label([36, 396, 131, 40], "", 4, GRAYT, wrap_width=131, fit_text=True, text_min_scale=3, align="center"), bind_text="rl{i}.name", need_bind="!rl{i}.own"), 448, **RL)]
pages.append({"id": "rlog", "title": "Recruit Log", "widgets": w,
              "scrolls": [{"id": "rl.s", "rect": [24, 292, 1192, 724], "count_bind": "rl.n", "row_h": 150, "cols": 8,
                           "reset_bind": "rl.key", "fling": True, "bar": "#FF24324A", "bar_track": "#30000000", "bar_w": 8}]})

# ---------------------------------------------------------------- full bag (scrolling, filtered by category)
mod("m:bf0", "bf", 0); mod("m:bf1", "bf", 1); mod("m:bf2", "bf", 2); mod("m:bf3", "bf", 3)
mod("m:bf4", "bf", 4); mod("m:bf5", "bf", 5); mod("m:bf6", "bf", 6); mod("m:bf7", "bf", 7)
w = [bg("home"), {"type": "image", "rect": [0, 0, 1240, 1080], "src_bind": "bp.bg"}] + header(
    "Your bag", "home", None, [dict(label([860, 62, 330, 50], "", 7, GOLD, align="right"), bind_text="bg.cnt"),
                               panel([850, 126, 340, 18], "pill_gray.png", 9),
                               {"type": "bar", "rect": [850, 126, 340, 18], "bind": "bg.n", "max_bind": "bg.capv",
                                "image": "file:ui/" + sliced("pill_gold.png", 8), "fill": "slice", "slice": [8, 8, 8, 8], "bg": "#00000000", "frame": 0}])
for j, name in enumerate(("All", "Food", "Orbs", "Wands", "Held", "Ammo", "TMs", "Other")):
    x = 24 + j * 150
    w += [dict(panel([x, 186, 142, 62], "btn_navy.png", 28), on_tap=f"m:bf{j}", need_bind=f"bp.f{j}"),
          dict(label([x, 200, 142, 40], name, 5, NAVY_T, align="center"), need_bind=f"bp.f{j}"),
          dict(panel([x, 186, 142, 62], "btn.png", 28), on_tap=f"m:bf{j}", need_bind=f"bp.nf{j}"),
          dict(label([x, 200, 142, 40], name, 5, INK, align="center"), need_bind=f"bp.nf{j}")]
w.append(dict(label([40, 300, 1160, 40], "Nothing in your bag here.", 7, MUTED), need_bind="bp.empty"))
BG = dict(repeat_cols=2, repeat_dx=606, repeat_row_dy=98, repeat_bind="bp.n", scroll="bp.s")
w += [rep(dict(panel([24, 266, 586, 90], "card.png", 22), on_tap="m:bi", payload="{i}", need_bind="bp{i}.on"), 96, **BG),
      rep(img([38, 272, 78, 78], "disc.png", tint="#FFC9C2A8", need_bind="bp{i}.on"), 96, **BG),
      rep({"type": "image", "rect": [38, 272, 78, 78], "src_bind": "bp{i}.img", "need_bind": "bp{i}.on"}, 96, **BG),
      rep(dict(label([130, 276, 360, 40], "", 6, INK, wrap_width=360, fit_text=True, text_min_scale=4), bind_text="bp{i}.name", need_bind="bp{i}.on"), 96, **BG),
      rep(dict(label([132, 320, 300, 26], "", 3, MUTED), bind_text="bp{i}.cat", need_bind="bp{i}.on"), 96, **BG),
      rep(dict(panel([492, 290, 100, 50], "btn_navy.png", 24), need_bind="bp{i}.on"), 96, **BG),
      rep(dict(label([492, 298, 100, 36], "", 5, CREAMT, align="center"), bind_text="bp{i}.n", need_bind="bp{i}.on"), 96, **BG)]
pages.append({"id": "bag", "title": "Your bag", "widgets": w,
              "scrolls": [{"id": "bp.s", "rect": [24, 258, 1192, 758], "count_bind": "bp.n", "row_h": 98, "cols": 2,
                           "reset_bind": "bp.key", "fling": True, "bar": "#FF24324A", "bar_track": "#30000000", "bar_w": 8}]})

# ---------------------------------------------------------------- Wonder Mail (list + code page)
# Titles, rewards and codes come from the player's own wonder_mail.bin / reward.bin at runtime; the
# manifest only has layout and the tick flags (wm1..wm74). Backdrop and icons are the player's own art.
w = [bg("home"), {"type": "image", "rect": [0, 0, 1240, 1080], "src": "module:mw/0"}] + header(
    "Wonder Mail", "home", None, [dict(label([860, 62, 330, 50], "", 7, GOLD, align="right"), bind_text="wm.cnt")])
for j, name in enumerate(("All", "To claim", "Claimed")):
    x = 24 + j * 150
    w += [dict(panel([x, 186, 142, 62], "btn_navy.png", 28), on_tap=f"m:wf{j}", need_bind=f"wm.f{j}"),
          dict(label([x, 200, 142, 40], name, 5, NAVY_T, align="center"), need_bind=f"wm.f{j}"),
          dict(panel([x, 186, 142, 62], "btn.png", 28), on_tap=f"m:wf{j}", need_bind=f"wm.nf{j}"),
          dict(label([x, 200, 142, 40], name, 5, INK, align="center"), need_bind=f"wm.nf{j}")]
w.append(dict(label([40, 300, 1160, 40], "Nothing here.", 7, MUTED), need_bind="wm.empty"))
WM = dict(repeat_cols=2, repeat_dx=606, repeat_row_dy=98, repeat_bind="wm.n", scroll="wm.s")
w += [rep(dict(panel([24, 266, 586, 90], "card.png", 22), on_tap="m:wo", payload="{i}", need_bind="wl{i}.on"), 80, **WM),
      rep(img([38, 272, 78, 78], "disc.png", tint="#FFC9C2A8", need_bind="wl{i}.on"), 80, **WM),
      rep({"type": "image", "rect": [46, 280, 62, 62], "src_bind": "wl{i}.img", "need_bind": "wl{i}.on"}, 80, **WM),
      rep(dict(label([130, 276, 350, 40], "", 6, INK, wrap_width=350, fit_text=True, text_min_scale=4), bind_text="wl{i}.name", need_bind="wl{i}.on"), 80, **WM),
      rep(dict(label([132, 320, 350, 26], "", 3, MUTED, wrap_width=350, fit_text=True, text_min_scale=2), bind_text="wl{i}.rw", need_bind="wl{i}.on"), 80, **WM),
      rep(dict(img([86, 320, 32, 32], "chk.png"), need_bind="wl{i}.cl"), 80, **WM),
      rep({"type": "image", "rect": [132, 316, 36, 36], "src_bind": "wl{i}.i0", "need_bind": "wl{i}.h0"}, 80, **WM),
      rep(dict(label([172, 320, 70, 28], "", 3, MUTED), bind_text="wl{i}.q0", need_bind="wl{i}.h0"), 80, **WM),
      rep({"type": "image", "rect": [250, 316, 36, 36], "src_bind": "wl{i}.i1", "need_bind": "wl{i}.h1"}, 80, **WM),
      rep(dict(label([290, 320, 70, 28], "", 3, MUTED), bind_text="wl{i}.q1", need_bind="wl{i}.h1"), 80, **WM),
      rep({"type": "image", "rect": [368, 316, 36, 36], "src_bind": "wl{i}.i2", "need_bind": "wl{i}.h2"}, 80, **WM),
      rep(dict(label([408, 320, 70, 28], "", 3, MUTED), bind_text="wl{i}.q2", need_bind="wl{i}.h2"), 80, **WM),
      rep(dict(panel([492, 290, 100, 50], "btn_navy.png", 24), need_bind="wl{i}.nc"), 80, **WM),
      rep(dict(panel([492, 290, 100, 50], "btn_navy.png", 24, tint="#FF3F6B32"), need_bind="wl{i}.cl"), 80, **WM),
      rep(dict(label([492, 298, 100, 36], "", 5, CREAMT, align="center"), bind_text="wl{i}.num", need_bind="wl{i}.on"), 80, **WM)]
w += waiting("wm.ok")
pages.append({"id": "wmail", "title": "Wonder Mail", "widgets": w,
              "scrolls": [{"id": "wm.s", "rect": [24, 258, 1192, 758], "count_bind": "wm.n", "row_h": 98, "cols": 2,
                           "reset_bind": "wm.key", "fling": True, "bar": "#FF24324A", "bar_track": "#30000000", "bar_w": 8}]})

w = [bg("home"), {"type": "image", "rect": [0, 0, 1240, 1080], "src": "module:mw/0"}] + mheader(
    "wc.name", go("wmail"), "wc.sub", [dict(label([860, 62, 330, 50], "", 7, GOLD, align="right"), bind_text="wc.num")])
w += [panel([24, 200, 1192, 520], "card.png", 22),
      label([52, 222, 700, 44], "Wonder Mail code", 6, MUTED),
      panel([60, 290, 1120, 230], "dialog.png", 28),
      dict(label([80, 346, 1080, 110], "", 18, INK, align="center", wrap_width=1080, fit_text=True, text_min_scale=10), bind_text="wc.code"),
      label([60, 548, 1120, 40], "Enter it at the Wonder Mail counter", 5, MUTED, align="center"),
      img([52, 596, 112, 112], "disc.png", tint="#FFC9C2A8"),
      {"type": "image", "rect": [52, 596, 112, 112], "src_bind": "wc.img"},
      label([190, 598, 400, 36], "Reward", 5, MUTED),
      dict(label([190, 640, 560, 72], "", 5, INK, wrap_width=560, max_lines=2), bind_text="wc.rw"),
      dict(img([100, 664, 48, 48], "chk.png"), need_bind="wc.cl"),
      dict({"type": "image", "rect": [190, 640, 60, 60], "src_bind": "wc.i0", "need_bind": "wc.h0"}),
      dict(label([258, 636, 156, 34], "", 4, INK, fit_text=True, text_min_scale=2), bind_text="wc.n0", need_bind="wc.h0"),
      dict(label([258, 670, 156, 30], "", 4, MUTED), bind_text="wc.q0", need_bind="wc.h0"),
      dict({"type": "image", "rect": [416, 640, 60, 60], "src_bind": "wc.i1", "need_bind": "wc.h1"}),
      dict(label([484, 636, 156, 34], "", 4, INK, fit_text=True, text_min_scale=2), bind_text="wc.n1", need_bind="wc.h1"),
      dict(label([484, 670, 156, 30], "", 4, MUTED), bind_text="wc.q1", need_bind="wc.h1"),
      dict({"type": "image", "rect": [642, 640, 60, 60], "src_bind": "wc.i2", "need_bind": "wc.h2"}),
      dict(label([710, 636, 156, 34], "", 4, INK, fit_text=True, text_min_scale=2), bind_text="wc.n2", need_bind="wc.h2"),
      dict(label([710, 670, 156, 30], "", 4, MUTED), bind_text="wc.q2", need_bind="wc.h2"),
      dict(panel([880, 612, 300, 84], "btn_navy.png", 32), on_tap="m:wt", need_bind="wc.nc"),
      dict(label([880, 640, 300, 36], "Mark as claimed", 6, NAVY_T, align="center"), need_bind="wc.nc"),
      dict(panel([880, 612, 300, 84], "btn.png", 32), on_tap="m:wt", need_bind="wc.cl"),
      dict(label([880, 640, 300, 36], "Claimed - tap to undo", 5, INK, align="center"), need_bind="wc.cl")]
pages.append({"id": "wmc", "title": "Wonder Mail code", "widgets": w})
T("Wonder Mail To claim Claimed Nothing here Mark as claimed Reward code Enter it at the counter Special request Gift mail tap undo ")

# ---------------------------------------------------------------- finish
def _fix(w):
    if w.get("type") in ("label", "value") and w.get("align") in ("center", "right"):
        r = list(w["rect"])
        r[0] += r[2] // 2 if w["align"] == "center" else r[2]
        w["rect"] = r
    if w.get("type") == "value" and "max" in w and "max_bind" not in w:
        w["max_bind"] = "k.unset"


# Text rects anchor at the top of the letters (scale * 5 tall), so a label sits well in its backdrop
# only when its rect is placed for it. Centre each group of text vertically in the small backdrop
# (cell, pill, button, row card) that holds it. Groups are text that overlaps in x.
CENTRE_LOG = []


def _is_text(w):
    return w.get("type") in ("label", "value") and not (w.get("wrap_width", 0) > 0 and not w.get("fit_text") and w.get("max_lines") != 1)


def centre_text(page):
    ws = page["widgets"]
    backs = [w for w in ws if w.get("type") == "image" and w.get("fill") == "slice" and "src_bind" not in w
             and w["rect"][3] <= 110 and w["src"].split("/")[-1].split("_")[0] in ("cell", "pill", "btn", "card")
             and not w["src"].endswith("shadow.png")]
    bars = [w for w in ws if w.get("type") == "bar"]
    groups = {}
    for t in ws:
        if not _is_text(t):
            continue
        x, y, tw, th = t["rect"]
        cx, cy = x + tw / 2, y + th / 2
        best = None
        for b in backs:
            bx, by, bw, bh = b["rect"]
            if bx <= cx <= bx + bw and by <= cy <= by + bh and (best is None or bw * bh < best["rect"][2] * best["rect"][3]):
                best = b
        if best is None:
            continue
        bx, by, bw, bh = best["rect"]
        if any(bx <= q["rect"][0] + q["rect"][2] / 2 <= bx + bw and by <= q["rect"][1] + q["rect"][3] / 2 <= by + bh for q in bars):
            continue  # progress cards keep their hand-placed text
        groups.setdefault(id(best), (best, []))[1].append(t)
    for best, items in groups.values():
        items.sort(key=lambda t: t["rect"][0])
        clusters = []
        for t in items:
            x0, x1 = t["rect"][0], t["rect"][0] + t["rect"][2]
            for c in clusters:
                if x0 < c["x1"] and x1 > c["x0"]:
                    c["m"].append(t); c["x0"] = min(c["x0"], x0); c["x1"] = max(c["x1"], x1); break
            else:
                clusters.append({"m": [t], "x0": x0, "x1": x1})
        by, bh = best["rect"][1], best["rect"][3]
        for c in clusters:
            top = min(t["rect"][1] for t in c["m"])
            bot = max(t["rect"][1] + t.get("text_scale", 3) * 5 for t in c["m"])
            d = round(by + (bh - (bot - top)) / 2 - top)
            if d:
                for t in c["m"]:
                    t["rect"] = [t["rect"][0], t["rect"][1] + d, t["rect"][2], t["rect"][3]]
                CENTRE_LOG.append((page["id"], best["src"].split("/")[-1], d, [t.get("text", t.get("bind_text", t.get("bind"))) for t in c["m"]]))


# The game's banner face for titles: its glyphs sit FA_BOFF above their normal code points in the one font atlas.
BOFF = 0x2400
BANNER_TITLES = {"Camps owned", "Pokémon recruited", "Your team", "In your bag", "Rescue Camps", "Dungeon Guide"}
BANNER_BINDS = set()


def shift(t):
    return "".join(chr(ord(c) + BOFF) if 0x20 <= ord(c) < 0x180 else c for c in t)


for p in pages:
    for w in p["widgets"]:
        if w.get("type") != "label":
            continue
        if not (w.get("text_scale", 0) >= 9 or w.get("text") in BANNER_TITLES or str(w.get("bind_text", "")).startswith("hm.")):
            continue
        if w.get("text"):
            w["text"] = shift(w["text"])
        elif w.get("bind_text"):
            BANNER_BINDS.add(w["bind_text"])
assert BANNER_BINDS == {"cd.name", "dd.name", "mc.name", "hm.co", "hm.mt", "wc.name", "wc.code"}, BANNER_BINDS
for p in pages:
    centre_text(p)
for p in pages:
    for w in p["widgets"]:
        _fix(w)

from PIL import Image, ImageDraw
for _src, _sl in sorted(EXTRA_ART):
    _r, _fill, _border, _bw = ARTSPEC[_src]
    _size, _ss = 2 * _sl + 12, 4
    _S = _size * _ss
    _im = Image.new("RGBA", (_S, _S), (0, 0, 0, 0)); _d = ImageDraw.Draw(_im)
    if _border:
        _d.rounded_rectangle([0, 0, _S - 1, _S - 1], _sl * _ss, fill=_border)
        _d.rounded_rectangle([_bw * _ss, _bw * _ss, _S - 1 - _bw * _ss, _S - 1 - _bw * _ss], max(0, _sl - _bw) * _ss, fill=_fill)
    else:
        _d.rounded_rectangle([0, 0, _S - 1, _S - 1], _sl * _ss, fill=_fill)
    _im.resize((_size, _size), Image.LANCZOS).save(os.path.join(OUT, "ui", f"{_src[:-4]}_{_sl}.png"), optimize=True)
# the two row backdrops changed: rewrite their base files too
for _src in ("cell.png", "cell_on.png"):
    _r, _fill, _border, _bw = ARTSPEC[_src]
    _S = 96 * 4
    _im = Image.new("RGBA", (_S, _S), (0, 0, 0, 0)); _d = ImageDraw.Draw(_im)
    _d.rounded_rectangle([0, 0, _S - 1, _S - 1], _r * 4, fill=_border)
    _d.rounded_rectangle([_bw * 4, _bw * 4, _S - 1 - _bw * 4, _S - 1 - _bw * 4], (_r - _bw) * 4, fill=_fill)
    _im.resize((96, 96), Image.LANCZOS).save(os.path.join(OUT, "ui", _src), optimize=True)
# type-tinted sprite panel: white base (tinted per type by the manifest), plus an overlay with a
# soft glow, a darker lower edge and sparkles; and a thin divider line
import random as _rnd
_W, _Hh, _R, _ss = 422, 262, 24, 4
_m = Image.new("L", (_W * _ss, _Hh * _ss), 0); _md = ImageDraw.Draw(_m)
_md.rounded_rectangle([0, 0, _W * _ss - 1, _Hh * _ss + 4 * _R * _ss], _R * _ss, fill=255)
_base = Image.new("RGBA", (_W * _ss, _Hh * _ss), (255, 255, 255, 255)); _base.putalpha(_m)
_base.resize((_W, _Hh), Image.LANCZOS).save(os.path.join(OUT, "ui", "tyart.png"), optimize=True)
_fx = Image.new("RGBA", (_W, _Hh), (0, 0, 0, 0)); _px = _fx.load()
for _y in range(_Hh):
    for _x in range(_W):
        _g = max(0.0, 1 - math.hypot(_x - _W / 2, _y - _Hh / 2) / 230.0)
        _dk = (_y / _Hh) ** 1.6 * 0.30
        _wa = int(255 * 0.55 * _g * (1 - _dk))
        _ka = int(255 * _dk * (1 - _g * 0.55))
        _px[_x, _y] = (255, 255, 255, _wa) if _wa >= _ka else (40, 30, 70, _ka)
_fd = ImageDraw.Draw(_fx); _rr = _rnd.Random(4)
for _ in range(26):
    _x, _y, _s = _rr.randint(10, _W - 10), _rr.randint(10, _Hh - 10), _rr.randint(2, 5)
    _fd.polygon([(_x, _y - _s * 2), (_x + _s // 2 + 1, _y), (_x, _y + _s * 2), (_x - _s // 2 - 1, _y)], fill=(255, 255, 255, 170))
    _fd.polygon([(_x - _s * 2, _y), (_x, _y + _s // 2 + 1), (_x + _s * 2, _y), (_x, _y - _s // 2 - 1)], fill=(255, 255, 255, 170))
_fx.save(os.path.join(OUT, "ui", "tyfx.png"), optimize=True)
Image.new("RGBA", (8, 3), (217, 204, 174, 255)).save(os.path.join(OUT, "ui", "tyline.png"), optimize=True)
if os.environ.get("CENTRE_LOG"):
    for _l in CENTRE_LOG:
        print(_l)



# ---------------------------------------------------------------- recruit log: generation tabs (second filter row)
_rl = [p for p in pages if p["id"] == "rlog"][0]
for _w in _rl["widgets"]:
    if _w.get("repeat_bind") == "rl.n" or _w.get("rect") == [40, 330, 1160, 40]:
        _w["rect"] = [_w["rect"][0], _w["rect"][1] + 72] + _w["rect"][2:]
_bars = [k for k, _w in enumerate(_rl["widgets"]) if _w.get("rect") == [24, 268, 1192, 16]]
for k in _bars:
    _rl["widgets"][k]["rect"] = [24, 342, 1192, 16]
_rl["scrolls"][0]["rect"] = [24, 372, 1192, 644]
_gw = []
for _j, _nm in enumerate(["All", "Gen 1", "Gen 2", "Gen 3", "Gen 4+"]):
    _x = 24 + _j * 240
    _gw += [dict(panel([_x, 264, 232, 56], "btn_navy.png", 28), on_tap=f"m:rg{_j}", need_bind=f"rl.g{_j}"),
            dict(label([_x + 116, 274, 232, 36], _nm, 6, NAVY_T, align="center"), need_bind=f"rl.g{_j}"),
            dict(panel([_x, 264, 232, 56], "btn.png", 28), on_tap=f"m:rg{_j}", need_bind=f"rl.ng{_j}"),
            dict(label([_x + 116, 274, 232, 36], _nm, 6, INK, align="center"), need_bind=f"rl.ng{_j}")]
_rl["widgets"][_bars[0]:_bars[0]] = _gw

# ---------------------------------------------------------------- item page (opened from the bag)
w = [bg("home"), {"type": "image", "rect": [0, 0, 1240, 1080], "src": "module:rw/0"}] + header("Item", "bag", None)
w += [panel([24, 196, 1192, 332], "card.png", 22),
      img([52, 218, 170, 160], "disc.png", tint="#FFC9C2A8"),
      dict({"type": "image", "rect": [64, 224, 146, 146]}, src_bind="it.img"),
      dict(label([280, 218, 880, 70], "", 11, INK, wrap_width=880, fit_text=True, text_min_scale=6), bind_text="it.name"),
      panel([282, 304, 260, 46], "pill_gold.png", 18), dict(label([412, 311, 260, 34], "", 5, BROWN, align="center"), bind_text="it.cat"),
      dict(label([52, 396, 1136, 124], "", 5, MUTED, wrap_width=1136, max_lines=3), bind_text="it.desc")]
for k, (t, b) in enumerate((("In bag", "it.have"), ("Dungeons", "it.nd"), ("Floors", "it.fl"))):
    x = 24 + k * 402
    w += [panel([x, 548, 388, 96], "card.png", 22), label([x + 22, 554, 344, 34], t, 5, MUTED),
          (dict(label([x + 22, 588, 344, 50], "", 9, INK), bind_text=b) if b == "it.have" else dict(value([x + 22, 588, 344, 50], b, 9, INK)))]
w += [panel([24, 664, 1192, 356], "card.png", 22), label([52, 674, 700, 44], "Where to get more", 7, INK),
      dict(label([52, 740, 1100, 40], "Not found on any dungeon floor.", 6, MUTED), need_bind="it.none")]
for k in range(8):
    x, y = 48 + (k % 2) * 580, 730 + (k // 2) * 70
    w += [dict(panel([x, y, 556, 64], "card_18.png", 18), on_tap="m:io", payload=str(k), need_bind=f"it.d{k}.on"),
          dict(label([x + 20, y + 14, 350, 36], "", 5, INK, wrap_width=350, fit_text=True, text_min_scale=4), bind_text=f"it.d{k}.name", need_bind=f"it.d{k}.on"),
          dict(panel([x + 372, y + 12, 170, 40], "pill_gold.png", 18), need_bind=f"it.d{k}.on"),
          dict(label([x + 457, y + 17, 170, 32], "", 4, BROWN, align="center"), bind_text=f"it.d{k}.cnt", need_bind=f"it.d{k}.on")]
pages.append({"id": "item", "title": "Item", "widgets": w})

# wrong game build: the host refuses the module and publishes module_error; cover every page
cover = [dict(bg("home"), need_bind="wrongver"),
         dict(label([60, 380, 1120, 90], "Needs Rescue Team DX 1.0.0 to 1.0.2", 7, INK, align="center"), need_bind="wrongver"),
         dict(label([60, 490, 1120, 200], "", 4, MUTED, align="center", wrap_width=1120, max_lines=4),
              bind_text="module_error_message", need_bind="wrongver")]
for _p in pages:
    _p["widgets"] = _p["widgets"] + cover

manifest = {
    "format": 1,
    "type": "dual-screen-mod",
    "title_id": "01003D200BAA2000",
    "name": "Explorer's Journal",
    "min_runtime": 18,
    "canvas_w": 1240, "canvas_h": 1080,
    "background": "#FFF5EFDF",
    "font": "file:ui/font.txt", "font_atlas": "module:fa/0",
    "_note": "Ships no game pictures, text or data: the native module reads them from the player's own game files (Rescue Team DX 1.0.0 to 1.0.2; builds CA19D0695861144B8A0FD0C438264A76, 9DDA1EFEEF70DE46821AEA8429CA22CF and 3AB632DEE82D59448599B2291F30994A).",
    "requires_module": True,
    "module": {"abi": 1, "build_ids": ["9DDA1EFEEF70DE46821AEA8429CA22CF00000000000000000000000000000000", "CA19D0695861144B8A0FD0C438264A7600000000000000000000000000000000", "3AB632DEE82D59448599B2291F30994A00000000000000000000000000000000"]},
    "haptics": {"enabled": True, "respect_system": True, "tap": "click"},
    "flags": flags,
    "persist_flags": sorted(f for f in flags if not f.startswith("nv")),
    "settings": settings,
    "enforce": enforce,
    "enforce_gate": {"point": "rtdx.live", "max": 1},
    "module_tick_hidden": False,
    "derived": [{"name": "wrongver", "cmp": "eq", "a": "module_error", "b": 1}],
    "actions": actions,
    "pages": pages,
}
# The module reads the real font from the player's own game; the package file only has to be non-empty.
with open(os.path.join(OUT, "ui", "font.txt"), "w", encoding="utf-8", newline="") as _f:
    _f.write(FONT_PLACEHOLDER)
json.dump(manifest, open(OUT + "/manifest.json", "w", encoding="utf-8"), ensure_ascii=False, separators=(",", ":"))
print("pages", len(pages), "actions", len(actions), "flags", len(flags), "enforce", len(enforce),
      "bytes", os.path.getsize(OUT + "/manifest.json"))
