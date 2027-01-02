#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes packages/Bayonetta3/{package.json,dualscreen/manifest.json}. --check only verifies that they are up to date."""
import json, pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[2] / "packages/Bayonetta3"
TITLE, VERSION = "01004A4010FEA000", "1.0.1"
INK, LILAC, GOLD, PINK, DIM, GREEN = "#FFF4ECFF", "#FFBFA3F0", "#FFF0CF8A", "#FFFF7FD0", "#FF9C8BC0", "#FF8CF0B8"

def img(r, **k):
    if k.get("src", "").startswith("module:s:"): k["src"] = f"module:z:{r[2]}:{r[3]}:" + k["src"][9:]
    return {"type": "image", "rect": r, **k}
def lab(r, scale, color=INK, align="left", **k):
    # r = x, y, width, height of the line box
    x = r[0] + (r[2] // 2 if align == "center" else r[2] if align == "right" else 0)
    w = {"type": "label", "rect": [x, r[1], 0, 0], "text_scale": scale, "color": color, "align": align, "wrap_width": r[2], "max_lines": 1, **k}
    if w["max_lines"] == 1: w.update(fit_text=True, text_min_scale=max(5, scale - 4))
    return w
def bar(r, bind, mx, fill, **k):
    return {"type": "bar", "rect": r, "bind": bind, ("max_bind" if isinstance(mx, str) else "max"): mx, "image": f"module:bar:{fill}", "color": "#FFFFFFFF", "bg": "#00000000", "frame": 0, **k}
def tap(r, action, **k): return {"type": "rect", "rect": r, "color": "#00000000", "bg": "#00000000", "frame": 0, "on_tap": action, **k}

TABS = ["battle", "chapter", "arsenal", "records"]
def frame(page):
    w = [img([0, 0, 1240, 1080], src=f"module:page:{page}"),
         img([24, 6, 420, 58], src_bind="hd.kind"), lab([26, 58, 560, 36], 7, LILAC, bind_text="hd.name")]
    w += [lab([756 + 176 * i, 32, 128, 44], 8, INK, bind_text=f"hd.m{i}") for i in range(3)]
    w.append(lab([24, 94, 1190, 30], 3, GOLD, bind_text="b3.note", need_bind="b3.bad"))
    w += [tap([24 + 300 * i, 976, 292, 104], f"go_{t}") for i, t in enumerate(TABS) if t != page]
    i = TABS.index(page)
    w.append({"type": "rect", "rect": [0, 110, 1240, 860], "color": "#00000000", "bg": "#00000000", "frame": 0,
              "on_swipe_left": f"go_{TABS[(i + 1) % 4]}", "on_swipe_right": f"go_{TABS[(i - 1) % 4]}", "swipe_px": 140})
    return w

def battle():
    w = frame("battle")
    w += [img([52, 126, 396, 452], src_bind="bt.face", tint_bind="b3.live", tint_colors=["#FF5A4A78", "#FFFFFFFF"]),
          img([48, 568, 404, 78], src_bind="bt.name"), lab([48, 640, 404, 36], 7, LILAC, "center", bind_text="bt.alias"),
          lab([52, 678, 180, 40], 8, GOLD, text="Vitality"), lab([208, 678, 240, 40], 8, INK, "right", bind_text="bt.hpt"),
          bar([52, 722, 396, 24], "bt.hp", "bt.hpmax", 0, hide_bind="bt.low", hide_eq=1), bar([52, 722, 396, 24], "bt.hp", "bt.hpmax", 4, need_bind="bt.low"),
          lab([52, 762, 180, 40], 8, GOLD, text="Magic"), lab([208, 762, 240, 40], 8, INK, "right", bind_text="bt.mpt"),
          bar([52, 806, 396, 24], "bt.mp", "bt.mpmax", 1)]
    w += [img([60, 866, 76, 76], src="module:s:item_icon_use_09", need_bind="bt.red"), lab([140, 880, 110, 46], 10, PINK, bind_text="bt.redt", need_bind="bt.red"),
          img([256, 866, 76, 76], src="module:s:item_icon_use_11", need_bind="bt.yel"), lab([336, 880, 110, 46], 10, GOLD, bind_text="bt.yelt", need_bind="bt.yel"),
          img([54, 870, 66, 66], src="module:s:item_icon_sp_04", need_bind="bt.calm"), lab([122, 882, 120, 42], 8, INK, bind_text="bt.hearts", need_bind="bt.calm"),
          img([250, 870, 66, 66], src="module:s:item_icon_sp_06", need_bind="bt.calm"), lab([318, 882, 120, 42], 8, INK, bind_text="bt.pearls", need_bind="bt.calm")]
    w += [img([516, 124, 300, 70], src_bind="vs.title"),
          lab([800, 140, 388, 44], 8, GREEN, "right", bind_text="vs.msg", need_bind="vs.pure"), lab([800, 140, 388, 44], 8, LILAC, "right", bind_text="vs.msg", hide_bind="vs.pure", hide_eq=1)]
    for i, name in enumerate(["Combo", "Time", "Damage"]):
        y = 206 + 138 * i
        w += [img([516, y + 12, 92, 92], src_bind=f"vs.m{i}", need_bind=f"vs.r{i}"), img([524, y + 20, 76, 76], src="module:s:menu_main_slot_02", tint="#60C9A6FF", hide_bind=f"vs.r{i}", hide_eq=1),
              lab([624, y + 6, 200, 44], 9, GOLD, text=name), lab([800, y - 2, 388, 70], 14, INK, "right", bind_text=f"vs.v{i}"),
              lab([624, y + 46, 400, 36], 7, LILAC, bind_text=f"vs.n{i}")]
    w += [bar([624, 290, 564, 16], "vs.b0p", 1000, 1), bar([624, 290, 564, 16], "vs.b0", 1000, 2),
          bar([624, 428, 564, 16], "vs.b1", 1000, 3, hide_bind="vs.late", hide_eq=1), bar([624, 428, 564, 16], "vs.b1", 1000, 4, need_bind="vs.late"),
          bar([624, 566, 564, 16], "vs.b2", 1000, 4)]
    w += [img([519 + 138 * i, 699, 118, 118], src_bind=f"ld.di{i}", need_bind=f"ld.d{i}") for i in range(3)]
    w += [img([952 + 134 * i, 700, 116, 116], src_bind=f"ld.wi{i}", need_bind=f"ld.w{i}") for i in range(2)]
    w += [lab([516, 850, 600, 36], 7, GOLD, text="Medals this run"), lab([516, 900, 676, 40], 8, DIM, text="No verses finished yet", need_bind="rn.none")]
    w += [img([514 + 43 * i, 900, 42, 42], src_bind=f"rn.i{i}", need_bind=f"rn.{i}") for i in range(16)]
    return w

def chapter():
    w = frame("chapter")
    for i in range(3):
        y = 206 + 168 * i
        w += [img([48, y, 140, 140], src="module:s:menu_circle_01", tint="#28C9A6FF", need_bind="ch.tears"), img([40, y - 8, 156, 156], src="module:s:menu_main_slot_04", tint="#90C9A6FF", need_bind="ch.tears"),
              img([66, y + 22, 104, 96], src_bind=f"tr.i{i}", need_bind="ch.tears"),
              lab([204, y + 30, 184, 44], 8, INK, bind_text=f"tr.n{i}"),
              lab([204, y + 70, 184, 38], 7, LILAC, bind_text=f"tr.s{i}", hide_bind=f"tr.g{i}", hide_eq=1), lab([204, y + 70, 184, 38], 7, GREEN, bind_text=f"tr.s{i}", need_bind=f"tr.g{i}")]
    w += [lab([48, 420, 332, 120], 8, DIM, "center", text="No Umbran Tears are hidden in this chapter", max_lines=3, line_gap=2, need_bind="ch.notears"),
          img([54, 800, 136, 136], src_bind="ch.award", need_bind="ch.hasaward"), lab([204, 838, 184, 80], 8, INK, bind_text="ch.awardt", max_lines=2, line_gap=2, need_bind="ch.hasaward"),
          lab([48, 830, 332, 44], 8, DIM, "center", bind_text="ch.awardt", hide_bind="ch.hasaward", hide_eq=1)]
    w += [lab([620, 126, 400, 36], 7, LILAC, "right", bind_text="ch.diff"), lab([620, 160, 400, 36], 7, GOLD, "right", bind_text="ch.pure"),
          lab([446, 212, 600, 44], 9, INK, bind_text="ch.title"), lab([1040, 216, 150, 38], 7, PINK, "right", text="You are here", need_bind="ch.now"),
          lab([1040, 216, 150, 38], 7, LILAC, "right", text="Go to current", hide_bind="ch.now", hide_eq=1),
          tap([1020, 200, 196, 62], "here", hide_bind="ch.now", hide_eq=1), tap([1026, 122, 92, 80], "prev"), tap([1118, 122, 98, 80], "next")]
    w += [{"type": "rect", "rect": [620, 144, 6, 34], "bg": PINK, "color": "#00000000", "frame": 0, "need_bind": "ch.fresh"}, lab([636, 142, 150, 38], 7, PINK, text="This run", need_bind="ch.fresh")]
    for i in range(16):
        x, y = 440 + 384 * (i // 8), 266 + 86 * (i % 8)
        w += [{"type": "rect", "rect": [x, y, 372, 78], "bg": "#48482A80", "color": "#00000000", "frame": 0, "need_bind": f"vr.{i}"},
              {"type": "rect", "rect": [x, y, 6, 78], "bg": PINK, "color": "#00000000", "frame": 0, "need_bind": f"vr.r{i}"},
              lab([x + 8, y + 16, 44, 50], 9, GOLD, "center", text=str(i + 1), need_bind=f"vr.{i}"),
              img([x + 56, y + 6, 66, 66], src_bind=f"vr.i{i}", need_bind=f"vr.h{i}"),
              lab([x + 132, y + 2, 126, 40], 8, INK, bind_text=f"vr.t{i}", need_bind=f"vr.h{i}"), lab([x + 132, y + 38, 130, 36], 7, LILAC, bind_text=f"vr.d{i}", need_bind=f"vr.h{i}"),
              lab([x + 256, y + 4, 108, 38], 7, PINK, "right", bind_text=f"vr.c{i}", need_bind=f"vr.h{i}"),
              lab([x + 66, y + 20, 290, 38], 7, DIM, text="No record yet", need_bind=f"vr.e{i}")]
    return w

OWN = ["#FF3A2A60", "#FFFFFFFF"]
W_ICON = [1, 2, 3, 4, 6, 7, 5, 8, 9, 10, 11, 12, 14, 15, 13]   # kWeaponOrder in the module
W_IDS = [9, 0, 1, 2, 6, 4, 5, 3, 10, 8, 7, 11, 12, 13, 14]
WEAPON = {0: 2, 1: 3, 2: 4, 3: 8, 4: 6, 5: 7, 6: 5, 7: 11, 8: 10, 9: 1, 10: 9, 11: 12, 12: 14, 13: 15, 14: 13}
DEMON = [2, 3, 4, 8, 6, 7, 5, 11, 10, 1, 9, 12]
CHARM = [16, 1, 2, 3, 4, 5, 6, 7, 8, 11, 9, 10, 12, 13, 14, 15]
def arsenal():
    w = frame("arsenal")
    w.append(img([44, 168, 76, 76], src="module:s:menu_main_slot_02", tint="#FFFF7FD0", x_bind="dt.cx", y_bind="dt.cy"))
    def cell(x, y, s, src, own, eq, sel):
        o = [img([x, y, s, s], src=src, tint_bind=own, tint_colors=OWN)]
        if eq: o.append({"type": "rect", "rect": [x + s // 2 - 18, y + s - 2, 36, 5], "bg": "#FFFF7FD0", "color": "#00000000", "frame": 0, "need_bind": eq})
        return o + [tap([x, y - 2, s, s + 6], f"sel_{sel}")]
    for i, d in enumerate(W_IDS): w += cell(46 + 76 * i, 170, 72, f"module:s:core_weapon_icon_{WEAPON[d]:03d}", f"aw.{i}", f"aw.e{i}", i)
    for i, d in enumerate([9, 0, 1, 2, 6, 4, 5, 3, 10, 8, 7, 11]): w += cell(46 + 76 * i, 302, 72, f"module:s:core_beast_icon_small_{DEMON[d]:02d}_01", f"ad.{i}", f"ad.e{i}", 100 + i)
    for i, c in enumerate(CHARM): w += cell(46 + 71 * i, 436, 68, f"module:s:accessory_icon_{c:02d}", f"aa.{i}", f"aa.e{i}", 200 + i)
    for i in range(10): w += cell(46 + 112 * i, 566, 72, f"module:s:item_icon_use_{i + 4:02d}", f"ai.{i}", None, 300 + i) + [lab([116 + 112 * i, 594, 44, 40], 7, INK, bind_text=f"ai.n{i}")]
    w += [lab([980, 126 + 132 * i, 212, 36], 7, LILAC, "right", bind_text=f"ar.n{i}") for i in range(3)]
    w += [lab([990, 310, 130, 36], 6, LILAC, text="Witch Hearts"), lab([1120, 308, 74, 36], 7, INK, "right", bind_text="bt.hearts"), lab([990, 344, 130, 36], 6, LILAC, text="Moon Pearls"), lab([1120, 342, 74, 36], 7, INK, "right", bind_text="bt.pearls")]
    w += [img([62, 708, 220, 220], src_bind="dt.icon", tint_bind="dt.have", tint_colors=OWN), lab([326, 678, 860, 64], 12, GOLD, bind_text="dt.name"), lab([328, 734, 860, 38], 7, PINK, bind_text="dt.kind"),
          lab([328, 780, 860, 190], 7, INK, bind_text="dt.text", max_lines=5, line_gap=1),
          lab([860, 734, 328, 36], 7, LILAC, "right", bind_text="dt.leaf", need_bind="dt.more"), tap([24, 668, 1192, 302], "more", need_bind="dt.more")]
    return w

CH = ["P", "1", "2", "3", "S1", "4", "5", "6", "S2", "7", "8", "9", "S3", "10", "11", "12", "S4", "13", "14"]
TEAR = {1: (0, 2, 1), 2: (1, 0, 2), 3: (2, 1, 0), 5: (1, 0, 2), 6: (0, 2, 1), 7: (0, 1, 2), 9: (1, 2, 0), 10: (2, 1, 0), 11: (2, 1, 0), 13: (1, 0, 2), 14: (1, 2, 0), 15: (1, 2, 0), 17: (0, 2, 1)}
def records():
    w = frame("records")
    for i, n in enumerate(["Casual", "Standard", "Expert", "Infinite Climax"]):
        x = 24 + 300 * i
        w += [{"type": "rect", "rect": [x, 122, 292, 56], "bg": "#FF6A1C80", "color": "#FFFF9BE0", "frame": 2, "need_bind": f"rc.d{i}"}, {"type": "rect", "rect": [x, 122, 292, 56], "bg": "#B0180B30", "color": "#FF5A4290", "frame": 2, "hide_bind": f"rc.d{i}", "hide_eq": 1},
              lab([x, 130, 292, 44], 9, INK, "center", text=n), tap([x, 116, 292, 68], f"diff_{i}")]
    for i, n in enumerate(CH):
        x, y = (24 if i < 10 else 624), 196 + 78 * (i % 10)
        w += [{"type": "rect", "rect": [x + 4, y + 10, 5, 50], "bg": "#FFFF7FD0", "color": "#00000000", "frame": 0, "need_bind": f"rc.h{i}"},
              lab([x + 12, y + 12, 50, 48], 9, GOLD, "center", text=n), lab([x + 68, y + 18, 282, 42], 7, INK, bind_text=f"rc.n{i}"),
              img([x + 514, y + 7, 56, 56], src_bind=f"rc.ai{i}", need_bind=f"rc.a{i}"), img([x + 520, y + 13, 44, 44], src="module:s:menu_main_slot_02", tint="#50C9A6FF", hide_bind=f"rc.a{i}", hide_eq=1)]
        for k, a in enumerate(TEAR.get(i, ())):
            r = [x + 352 + 33 * k, y + 20, 32, 30]
            w += [img(r, src=f"module:t:32:30:1:{a + 1}", need_bind=f"rc.g{i}_{k}"), img(r, src=f"module:t:32:30:0:{a + 1}", hide_bind=f"rc.g{i}_{k}", hide_eq=1)]
        w += [lab([x + 440, y + 18, 60, 40], 7, PINK, "right", bind_text=f"rc.p{i}"), tap([x, y, 592, 70], f"pick_{i}")]
    w += [lab([640, 912, 560, 34], 6, DIM, "center", text="Tap a chapter to open it")]
    return w

def wait():
    return [img([0, 0, 1240, 1080], src="module:page:wait"), lab([220, 800, 800, 60], 11, INK, "center", text="Load your save to begin", need_bind="module_ready"),
            lab([220, 866, 800, 40], 7, LILAC, "center", text="Tap to look around", need_bind="module_ready"),
            lab([120, 790, 1000, 160], 8, GOLD, "center", bind_text="module_error_message", need_bind="module_error", max_lines=4), tap([0, 0, 1240, 1080], "go_records")]

fade = lambda p: {"kind": "page", "page": p, "transition": "fade", "duration_ms": 160, "easing": "ease_out"}
mod = lambda a, v: {"kind": "module", "action": a, "argument": v}
actions = {f"go_{t}": fade(t) for t in TABS}
actions.update(more=mod("more", 0), here=mod("here", 0), prev=mod("step", -1), next=mod("step", 1))
actions.update({f"diff_{i}": mod("diff", i) for i in range(4)})
actions.update({f"sel_{c * 100 + i}": mod("sel", c * 100 + i) for c, n in enumerate((15, 12, 16, 10)) for i in range(n)})
actions.update({f"pick_{i}": mod("pick", i) for i in range(len(CH))})
pages = [{"id": "wait", "title": "Bayonetta 3", "widgets": wait()}] + [{"id": t, "title": t.title(), "widgets": f()} for t, f in zip(TABS, (battle, chapter, arsenal, records))]
mod_block = {"abi": 1, "build_ids": ["B47CC79B88B7091EA514B2B725C50AE01C6F00DF000000000000000000000000"]}
manifest = {"format": 1, "title_id": TITLE, "name": "Bayonetta 3 companion", "min_runtime": 22, "canvas_w": 1240, "canvas_h": 1080, "background": "#FF0B0719", "nav": False,
            "requires_module": True, "module": mod_block, "font": "file:fonts/b3.font", "font_atlas": "module:font",
            "_about": "Live battle pacing, chapter records, Umbran Tears and arsenal for Bayonetta 3 1.2.0. Read-only. Art, text and fonts come from the player's own game files.",
            "haptics": {"enabled": True, "respect_system": True, "tap": "click", "refused": "off"},
            "preload": [f"module:page:{t}" for t in TABS], "actions": actions,
            "page_binds": [{"point": "b3.seen", "equals": 1, "when_equal": {"page": "battle", "transition": "fade", "duration_ms": 300}},
                           {"point": "ch.jump", "equals": 1, "when_equal": {"page": "chapter", "transition": "fade", "duration_ms": 160}}],
            "pages": pages}
used = {w.get(k) for p in pages for w in p["widgets"] for k in ("on_tap", "on_swipe_left", "on_swipe_right")} - {None}
assert used <= set(actions), used - set(actions)
package = {"format": 1, "type": "dual-screen-mod", "title_id": TITLE, "name": "Bayonetta 3 companion", "version": VERSION, "requires_module": True, "module": mod_block, "min_runtime": 22}
stale = []
for path, data in ((ROOT / "dualscreen/manifest.json", manifest), (ROOT / "package.json", package)):
    text = json.dumps(data, indent=1) + "\n"
    if "--check" not in sys.argv[1:]:
        path.write_text(text, encoding="utf-8")
    elif not path.exists() or path.read_text(encoding="utf-8") != text:
        stale.append(path.name)
if stale:
    sys.exit("out of date, run gen_manifest.py: " + ", ".join(stale))
