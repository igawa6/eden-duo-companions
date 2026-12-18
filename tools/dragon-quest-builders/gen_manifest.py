# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes packages/DragonQuestBuilders/package.json and dualscreen/manifest.json.

  python3 tools/dragon-quest-builders/gen_manifest.py          # write them
  python3 tools/dragon-quest-builders/gen_manifest.py --check  # fail if the committed ones differ
"""
import json, pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
PACKAGE = ROOT / "packages/DragonQuestBuilders"
BUILD = "93A84D948C179001"  # game 1.0.0 and 1.0.1 are the same program
WHITE, SOFT, DIM, GOLD, PINK, RED = "#FFFFFFFF", "#FFC9CEF6", "#FF9AA2DC", "#FFFFD05C", "#FFFF8FB0", "#FFFF6A6A"
groups = re.findall(r'"([^"]*)"', re.search(r"GroupNames\[\] = \{(.*?)\};", (ROOT / "native/modules/dqb1_items.inc").read_text(), re.S).group(1))
actions, pages = {}, []

def act(name, **kw): actions[name] = kw; return name
def mod(action, arg=0): return act(f"{action}.{arg}", kind="module", action=action, argument=arg)
def go(page): return act(f"go.{page}", kind="page", page=page, transition="fade", duration_ms=140)
def img(src, x, y, w, h, **kw): return dict(type="image", rect=[x, y, w, h], src=f"file:img/{src}.png", color=WHITE, **kw)
def slab(src, x, y, w, h, **kw): return img(src, x, y, w, h, fill="slice", slice=[26, 26, 26, 26], **kw)
def label(text, x, y, s=6, c=WHITE, align="left", wrap=0, **kw):
    d = dict(type="label", rect=[x, y, 0, 0], text_scale=s, color=c, align=align, **kw)
    d["bind_text" if text.startswith("$") else "text"] = text.lstrip("$")
    if wrap: d.update(wrap_width=wrap, max_lines=1, fit_text=True, text_min_scale=4)
    return d
def value(bind, x, y, s=6, c=WHITE, align="right", **kw):
    return dict(type="value", rect=[x, y, 0, 0], bind=bind, text_scale=s, color=c, align=align, **kw)
def hit(x, y, w, h, tap, **kw):
    return dict(type="rect", rect=[x, y, w, h], color="#00000000", bg="#00000000", frame=0, on_tap=tap, **kw)
def button(text, x, y, w, h, tap, s=6, src="key", **kw):
    return [slab(src, x, y, w, h), label(text, x + w // 2, y + (h - s * 5) // 2, s, align="center", **kw), hit(x, y, w, h, tap)]

def page(pid, art, widgets, tabs=True, **kw):
    w = [img(art, 0, 0, 1240, 1080)] + widgets
    if tabs:
        for k, (p, icon, name) in enumerate([("you", "tab_you", "You"), ("bag", "tab_bag", "Items"), ("map", "tab_map", "Map"), ("isle", "tab_isle", "Island")]):
            x = 24 + k * 302; on = p == pid or (p == "bag" and pid == "types")
            left = {"You": 62, "Items": 46, "Map": 58, "Island": 38}[name] # icon and word centred together
            w += [slab("chip_on" if on else "chip", x, 962, 286, 98), img(icon, x + left, 984, 54, 54), label(name, x + left + 72, 994, 6)]
            if not (p == pid): w.append(hit(x, 962, 286, 98, go(p)))
    pages.append(dict(id=pid, title=pid, widgets=w, **kw))

# -- before a save is loaded -------------------------------------------------------------------
page("wait", "wait", [
    label("Looking for your builder", 620, 508, 9, align="center", need_bind="!module_error"),
    label("Load your save in the game.", 620, 594, 6, SOFT, "center", need_bind="!module_error"),
    label("This screen fills in by itself.", 620, 642, 6, SOFT, "center", need_bind="!module_error"),
    label("$dq.diag", 620, 712, 4, DIM, "center", need_bind="!module_error"),
    label("This companion can't start", 620, 508, 9, align="center", need_bind="module_error"),
    label("$module_error_message", 620, 600, 4, SOFT, "center", wrap_width=900, max_lines=5, need_bind="module_error"),
], tabs=False)

# -- you ---------------------------------------------------------------------------------------
def meter(y, bind, top, art, low):
    k = {"max_bind": top} if isinstance(top, str) else {"max": top}
    b = dict(type="bar", rect=[336, y, 524, 46], bind=bind, image=f"file:img/{art}.png", bg="#FF1B1A44", color="#FFDEE0FF", frame=3, **k)
    return [b]
page("you", "you", [
    label("$you.name", 66, 61, 12, wrap=1100),
    *meter(222, "you.hp", "you.maxhp", "hp", "you.hplow"), *meter(340, "you.hunger", 100, "food", "you.hungry"),
    value("you.hp", 1176, 225, 8, max_bind="you.maxhp", max_sep=" / ", need_bind="!you.hplow"),
    value("you.hp", 1176, 225, 8, RED, max_bind="you.maxhp", max_sep=" / ", need_bind="you.hplow"),
    value("you.hunger", 1176, 343, 8, suffix="%", need_bind="!you.hungry"), value("you.hunger", 1176, 343, 8, RED, suffix="%", need_bind="you.hungry"),
    value("you.attack", 572, 482, 12), value("you.defense", 1178, 482, 12),
    *[label(f"$worn.name{i}", 126 + i % 3 * 384, 654 + i // 3 * 106, 6, wrap=296, need_bind=f"worn.on{i}") for i in range(9)],
    *[label("-", 126 + i % 3 * 384, 654 + i // 3 * 106, 6, DIM, need_bind=f"!worn.on{i}") for i in range(9)],
])

# -- items -------------------------------------------------------------------------------------
rep = dict(repeat=287, repeat_bind="list.count", repeat_cols=2, repeat_dx=576, repeat_row_dy=87, scroll="items")
def rows(x, y, kw, w=560):
    return [slab("row", x, y, w, 78, **kw),
            label("$row.name{i}", x + 20, y, 6, wrap=w - 150, text_center_h=78, need_bind="!row.here{i}", **kw),
            label("$row.name{i}", x + 20, y + 12, 6, wrap=w - 150, need_bind="row.here{i}", **kw),
            label("on you", x + 20, y + 50, 4, "#FF8FF0CC", need_bind="row.here{i}", **kw),
            value("row.count{i}", x + w - 20, y + 24, 6, GOLD, group=True, need_bind="row.many{i}", **kw)]
bag = [slab("chip", 24, 22, 560, 78), img("find", 48, 38, 46, 46),
       label("Search", 116, 46, 6, DIM, need_bind="!q.has"), label("$q.text", 116, 46, 6, need_bind="q.has", wrap=380), hit(24, 22, 560, 78, go("search")),
       label("X", 544, 46, 6, SOFT, "center", need_bind="q.has"), hit(500, 22, 84, 78, mod("key", 0), need_bind="q.has"),
       slab("chip", 600, 22, 346, 78, need_bind="!f.grouped"), slab("chip_on", 600, 22, 346, 78, need_bind="f.grouped"),
       label("$f.group.name", 773, 46, 6, align="center", wrap=316), hit(600, 22, 346, 78, go("types")),
       slab("chip", 962, 22, 254, 78), label("$f.sort.name", 1089, 46, 6, align="center", wrap=226), hit(962, 22, 254, 78, mod("sort"))]
for s, (name, w, x) in enumerate([("All", 170, 24), ("On you", 220, 206), ("In coffer", 250, 438)]):
    bag += [slab("chip", x, 114, w, 76, need_bind=f"!f.s{s}"), slab("chip_on", x, 114, w, 76, need_bind=f"f.s{s}"),
            label(name, x + w // 2, 137, 6, align="center"), hit(x, 114, w, 76, mod("scope", s))]
bag += [value("coffer.used", 1204, 137, 6, SOFT, suffix=" / 192", need_bind="!coffer.full"), value("coffer.used", 1204, 137, 6, RED, suffix=" / 192", need_bind="coffer.full"),
        label("Coffer", 990, 137, 6, DIM, "right"), *rows(44, 228, rep), label("Nothing here matches", 620, 540, 8, SOFT, "center", need_bind="list.none"),
        label("You have nothing yet", 620, 540, 8, SOFT, "center", need_bind="list.bare")]
page("bag", "bag", bag, scrolls=[dict(id="items", rect=[40, 226, 1164, 698], count_bind="list.count", cols=2, row_h=87, pad=2,
     reset_bind="list.epoch", bar="#FFDEE0FF", bar_track="#30FFFFFF", bar_w=8)])

keys = [label("$q.text", 146, 70, 6, wrap=900, need_bind="q.has"), label("Type part of a name", 146, 70, 6, DIM, need_bind="!q.has"),
        label("$list.found", 1176, 70, 6, GOLD, "right", need_bind="q.has")]
grid = dict(repeat=4, repeat_bind="list.count", repeat_cols=2, repeat_dx=576, repeat_row_dy=100)
keys += rows(52, 230, grid) + [label("Nothing matches that", 620, 314, 8, SOFT, "center", need_bind="list.none"),
                            label("You have nothing yet", 620, 314, 8, SOFT, "center", need_bind="list.bare")]
for r, line in enumerate(("QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM")):
    x0 = 24 + [0, 60, 120][r]
    for i, ch in enumerate(line): keys += button(ch, x0 + i * 120, 524 + r * 136, 112, 124, mod("key", ord(ch)), 8)
keys += button("Delete", 984, 796, 232, 124, mod("key", 8)) + button("Clear", 24, 932, 232, 124, mod("key", 0)) + button("Space", 268, 932, 592, 124, mod("key", 32)) + button("Done", 872, 932, 344, 124, go("bag"), src="chip_on")
page("search", "search", keys, tabs=False)

types = []
for g, name in enumerate(groups):
    x, y = 24 + g % 3 * 404, 124 + g // 3 * 206
    types += [slab("chip", x, y, 384, 188, need_bind=f"!f.g{g}"), slab("chip_on", x, y, 384, 188, need_bind=f"f.g{g}"),
              label(name, x + 192, y + 79, 6, align="center", wrap=356), hit(x, y, 384, 188, mod("group", g))]
page("types", "types", types)

# -- map: the picture and your place on it are worked out by the module; 1000 x 1000 is the square it shows ------
page("map", "map", [
    dict(type="map", id="isle_map", rect=[36, 34, 1168, 898], area="isle", area_label=False, bg="#FF2438A8", need_bind="map.on",
         pan_zoom=True, min_zoom=1, max_zoom=8, image_bind="map.src", marker_x_bind="map.me_x", marker_y_bind="map.me_y", marker_src="file:img/me.png", marker_size=[56, 56],
         view_rect_x0_bind="map.x0", view_rect_y0_bind="map.y0", view_rect_x1_bind="map.x1", view_rect_y1_bind="map.y1", view_rect_pad=0),
    # Asks for the next picture while the last one stays up. Out of sight beneath the button's white
    # dot: the app skips whatever lies wholly under a map.
    dict(type="image", rect=[1135, 865, 2, 2], src_bind="map.next", color=WHITE, need_bind="map.on"),
    *[dict(w, need_bind="map.on") for w in (slab("chip", 1086, 818, 100, 96), img("aim", 1109, 839, 54, 54), hit(1086, 818, 100, 96, act("find_me", kind="view_reset", view="isle_map")))],
    label("The map appears once you are on land", 620, 440, 8, SOFT, "center", need_bind="map.off"),
])

# -- island ------------------------------------------------------------------------------------
page("isle", "isle", [
    *[w for k, (n, b, m) in enumerate([("Items on you", "carry", 15), ("Gear on you", "gear", 16), ("Items in coffer", "coffer", 192), ("Gear in coffer", "cgear", 64)])
      for y in [154 + k * 106]
      for w in (label(n, 66, y + 8, 6, SOFT), dict(type="bar", rect=[440, y, 470, 46], bind=f"{b}.used", max=m, image="file:img/bagfill.png", bg="#FF1B1A44", color="#FFDEE0FF", frame=3),
                value(f"{b}.used", 1176, y + 4, 8, suffix=f" / {m}"))],
    *[value(f"isle.{a}", 222 + k * 398, 826, 12, align="center") for k, a in enumerate("xyz")],
])

binds = [dict(point="dq.ready", equals=1, when_equal=dict(page="you", transition="fade", duration_ms=200), when_not_equal=dict(page="wait", transition="fade", duration_ms=200)),
         dict(point="types.close", equals=1, when_equal=dict(page="bag", transition="fade", duration_ms=140))]
common = dict(format=1, type="dual-screen-mod", title_id="010008900705C000", name="Dragon Quest Builders dual screen",
              version="1.1.0", requires_module=True, min_runtime=22)
manifest = dict(format=1, title_id="010008900705C000", name="Dragon Quest Builders", min_runtime=22, requires_module=True,
                module=dict(abi=1, build_ids=[BUILD]),
                _note="Generated by tools/dragon-quest-builders/gen_manifest.py. Read-only. GPL-3.0-or-later; font Exo 2, SIL OFL 1.1.",
                canvas_w=1240, canvas_h=1080, background="#FF0B0C28", font="file:font.mfnt", font_atlas="file:font.png", nav=False,
                map=dict(style=dict(background="#FF2438A8"), areas=dict(isle=dict(min=[0, 0], max=[1000, 1000], image="file:img/sea.png", no_pin=False))),
                haptics=dict(enabled=True, respect_system=True, tap="light"),
                preload=[f"file:img/{n}.png" for n in ("bag", "isle", "map", "search", "types", "you")], actions=actions, page_binds=binds, pages=pages)
files = {PACKAGE / "package.json": json.dumps(common, indent=1) + "\n",
         PACKAGE / "dualscreen/manifest.json": json.dumps(manifest, indent=1) + "\n"}
if "--check" in sys.argv[1:]:
    stale = [str(p.relative_to(ROOT)) for p, text in files.items() if not p.exists() or p.read_text() != text]
    sys.exit("out of date, run gen_manifest.py: " + ", ".join(stale) if stale else 0)
for path, text in files.items():
    path.write_text(text)
print(len(pages), "pages", sum(len(p["widgets"]) for p in pages), "widgets", len(actions), "actions")
