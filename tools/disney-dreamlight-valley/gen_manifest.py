# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes packages/DisneyDreamlightValley/package.json and dualscreen/manifest.json.

  python3 tools/disney-dreamlight-valley/gen_manifest.py          # write them
  python3 tools/disney-dreamlight-valley/gen_manifest.py --check  # fail if the committed ones differ

The valley map is a composite of the nine pieces the game's own map menu draws. Each layer is a
module: picture the module reads from the player's own game files; where the menu puts each piece
comes from the Pieces table in native/modules/ddv_art.h. Under the map, the quest card shows the
quest the game's HUD tracks; the Quests page lists the quests in progress; villagers are pins the
module draws (module:ddv:pin/<id>), with a pulsing ring on the one the tracked quest sends you to.
How many objective lines, quest rows and pins there are comes from native/modules/ddv_reader.h.
"""
import json, pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
PACKAGE = ROOT / "packages/DisneyDreamlightValley"
TITLE, BUILD, VERSION = "0100D39012C1A000", "9A239D3DB569756D", "1.1.0"  # game 1.25.3
art_h = (ROOT / "native/modules/ddv_art.h").read_text()
S = float(re.search(r"ArtScale = ([\d.]+);", art_h).group(1))
HALF_W, HALF_H = (float(v) for v in re.search(r"MapHalfW = ([\d.]+), MapHalfH = ([\d.]+);", art_h).groups())
PIECES = [(k, float(x), float(y), float(w), float(h)) for k, x, y, w, h in re.findall(
    r'\{"(\w+)", "\w+", ([-\d.]+), ([-\d.]+), ([\d.]+), ([\d.]+), \d\}', art_h)]
assert len(PIECES) == 9, "the Pieces table in ddv_art.h changed shape"
reader_h = (ROOT / "native/modules/ddv_reader.h").read_text()
LINES, ROWS, PINS = (int(v) for v in re.search(r"MaxLines = (\d+), MaxRows = (\d+), MaxPins = (\d+);", reader_h).groups())
WHITE, SOFT, DIM, PINKISH, NAVY, INK, SEA = "#FFFFFFFF", "#FFC9CEF6", "#FF6E78A8", "#FFFFC9C9", "#FF101A3C", "#FF283460", "#FF7A9CDE"
MUTED, GOLD, DARK_GOLD, SLATE, CLEAR = "#FF8A8FA8", "#FFC8A860", "#FF8C6A1E", "#FF4A5480", "#00000000"
CW, CH = round(2 * HALF_W * S), round(2 * HALF_H * S)
num = lambda v: int(v) if float(v).is_integer() else v
layers = [dict(src=f"module:ddv:map/{k}",
               rect=[num(round((x - w / 2 + HALF_W) * S, 2)), num(round((HALF_H - (y + h / 2)) * S, 2)), num(round(w * S, 2)), num(round(h * S, 2))])
          for k, x, y, w, h in PIECES]

def label(text, x, y, s, c, **kw):
    d = dict(type="label", rect=[x, y, 0, 0], text_scale=s, color=c, align="center", **kw)
    d["bind_text" if text.startswith("$") else "text"] = text.lstrip("$")
    return d
def fit(rect, s, c, min_scale, align="left", lines=1, **kw):
    """A label that wraps at its rect's width; one line shrinks to fit, down to min_scale."""
    d = dict(type="label", rect=rect, text_scale=s, color=c, align=align, wrap_width=rect[2], max_lines=lines, **kw)
    return dict(d, fit_text=True, text_min_scale=min_scale) if lines == 1 else d
def tap(rect, action):
    return dict(type="rect", rect=rect, color=CLEAR, bg=CLEAR, frame=0, on_tap=action)
def objective(w):  # one line of the quest card per objective the HUD shows
    return dict(w, repeat=LINES, repeat_bind="q.n", repeat_dy=58)
def row(w):  # one row of the Quests page per quest in progress
    return dict(w, repeat=ROWS, repeat_bind="ql.n", repeat_dy=176, scroll="ql.list")
pill = dict(type="image", src="file:img/pill.png", color=WHITE, fill="slice", slice=[36, 36, 36, 36])
MAP, CARD = [20, 112, 1200, 600], [20, 728, 1200, 332]
villagers = dict(group="villagers", count=PINS, x="v{i}.x", y="v{i}.y", icon_src_bind="v{i}.pic", size=104,
                 show_bind="@flag:v.on")
ring = dict(group="target", count=1, x="t.x", y="t.y", icon_src_bind="t.pic", size=150, show_bind="t.on",
            pulse=dict(period_ms=1400, alpha=[1.0, 1.0], scale=[0.55, 1.25], mode="grow"))
pages = [
    dict(id="wait", title="wait", widgets=[
        label("Waiting for your villager", 620, 500, 9, WHITE, need_bind="!module_error"),
        label("Load your save. The map fills in by itself.", 620, 590, 6, SOFT, need_bind="!module_error"),
        label("$ddv.diag", 620, 1030, 4, DIM, need_bind="!module_error"),
        label("$module_error_message", 620, 500, 6, PINKISH, need_bind="module_error", wrap_width=900, max_lines=5),
    ]),
    dict(id="map", title="map", widgets=[
        dict(pill, rect=[20, 18, 440, 76]),
        dict(fit([240, 30, 400, 56], 7, INK, 5, "center"), bind_text="map.area"),
        dict(pill, rect=[480, 18, 200, 76]),
        label("Quests", 580, 40, 6, INK),
        tap([480, 18, 200, 76], "open_quests"),
        dict(pill, rect=[700, 18, 220, 76]),
        label("Villagers", 810, 40, 6, INK, need_bind="@flag:v.on"),
        label("Villagers", 810, 40, 6, MUTED, need_bind="!@flag:v.on"),
        tap([700, 18, 220, 76], "toggle_villagers"),
        dict(pill, rect=[940, 18, 280, 76]),
        label("Whole map", 1080, 40, 6, INK),
        tap([940, 18, 280, 76], "whole_map"),
        dict(type="map", id="valley_map", rect=MAP, area="valley", area_label=False, bg=SEA, pan_zoom=True, min_zoom=1, max_zoom=6,
             marker_x_bind="map.me_x", marker_y_bind="map.me_y", marker_rotate_bind="map.heading",
             marker_src="file:img/me.png", marker_size=[60, 60]),
        label("The map could not be read from the game's files", 620, 380, 6, WHITE, need_bind="map.noart", wrap_width=1000, max_lines=2),
        dict(type="rect", rect=[20, 652, 1200, 60], bg="#C0101A3C", frame=0, color=CLEAR, need_bind="map.off"),
        label("Your marker comes back when you step out into the valley", 620, 664, 5, SOFT, need_bind="map.off"),
        # the quest card: the quest the game's HUD tracks, its objectives word for word
        dict(pill, rect=CARD),
        dict(fit([56, 748, 1128, 52], 6, INK, 5), bind_text="q.name", need_bind="q.some"),
        dict(type="rect", rect=[56, 804, 1128, 3], bg=GOLD, frame=0, color=CLEAR, need_bind="q.some"),
        objective(dict(type="image", rect=[56, 826, 40, 40], src="file:img/box.png", need_bind="q.open{i}")),
        objective(dict(type="image", rect=[56, 826, 40, 40], src="file:img/tick.png", need_bind="q.done{i}")),
        objective(dict(fit([112, 824, 940, 48], 5, INK, 4), bind_text="q.t{i}", need_bind="q.open{i}")),
        objective(dict(fit([112, 824, 940, 48], 5, MUTED, 4), bind_text="q.t{i}", need_bind="q.done{i}")),
        objective(dict(type="label", rect=[1184, 824, 0, 0], text_scale=5, color=DARK_GOLD, align="right", bind_text="q.a{i}")),
        label("No quest tracked", 620, 840, 6, INK, need_bind="q.none"),
        label("Track one in your quest log and it shows here", 620, 910, 5, MUTED, need_bind="q.none"),
        label("Your tracked quest shows here while you play", 620, 870, 5, MUTED, need_bind="!q.on"),
    ]),
    dict(id="quests", title="quests", widgets=[
        dict(pill, rect=[20, 18, 220, 76]),
        label("< Map", 130, 40, 6, INK),
        tap([20, 18, 220, 76], "open_map"),
        label("Quests in progress", 730, 36, 7, WHITE),
        row(dict(pill, rect=[20, 118, 1200, 164])),
        row(dict(type="rect", rect=[1016, 132, 168, 44], bg=GOLD, frame=0, color=CLEAR, need_bind="ql.tracked{i}")),
        row(label("Tracked", 1100, 138, 4, WHITE, need_bind="ql.tracked{i}")),
        row(dict(fit([56, 134, 940, 52], 6, INK, 5), bind_text="ql.name{i}")),
        row(dict(fit([56, 194, 1128, 80], 5, SLATE, 4, lines=2), bind_text="ql.next{i}")),
        label("No quests in progress", 620, 500, 6, SOFT, need_bind="!ql.n"),
    ], scrolls=[dict(id="ql.list", rect=[0, 112, 1240, 968], count_bind="ql.n", row_h=176,
                     bar="#80C8A860", bar_track="#22000000", bar_w=8)]),
]
binds = [dict(point="ddv.ready", equals=1, when_equal=dict(page="map", transition="fade", duration_ms=200),
              when_not_equal=dict(page="wait", transition="fade", duration_ms=200))]
common = dict(format=1, type="dual-screen-mod", title_id=TITLE, name="Disney Dreamlight Valley map",
              version=VERSION, requires_module=True, min_runtime=22)
manifest = dict(format=1, title_id=TITLE, name="Disney Dreamlight Valley", min_runtime=22, requires_module=True,
                module=dict(abi=1, build_ids=[BUILD]),
                _note="Generated by tools/disney-dreamlight-valley/gen_manifest.py. Read-only. The map pictures, area names, "
                      "quest and villager names and quest steps are read from the player's own game files; none are shipped. "
                      "GPL-3.0-or-later; font Exo 2, SIL OFL 1.1.",
                canvas_w=1240, canvas_h=1080, background=NAVY, font="file:font.mfnt", font_atlas="file:font.png", nav=False,
                composites=dict(valley=dict(w=CW, h=CH, background=SEA, levels=[0.5, 0.25], layers=layers)),
                map=dict(style=dict(background=SEA),
                         areas=dict(valley=dict(min=[num(-HALF_W), num(-HALF_H)], max=[num(HALF_W), num(HALF_H)], image="composite:valley", no_pin=False,
                                                dynamic_markers=[ring, villagers]))),
                flags={"v.on": 1}, persist_flags=["v.on"],
                haptics=dict(enabled=True, respect_system=True, tap="light"),
                preload=["file:img/me.png", "file:img/pill.png", "file:img/ring.png", "file:img/box.png", "file:img/tick.png",
                         "composite:valley"],
                actions=dict(whole_map=dict(kind="view_reset", view="valley_map"),
                             toggle_villagers=dict(kind="flag", flag="v.on"),
                             open_quests=dict(kind="page", page="quests", transition="slide_up", duration_ms=200),
                             open_map=dict(kind="page", page="map", transition="slide_down", duration_ms=200)),
                page_binds=binds, pages=pages)
files = {PACKAGE / "package.json": json.dumps(common, indent=1) + "\n",
         PACKAGE / "dualscreen/manifest.json": json.dumps(manifest, indent=1) + "\n"}
if "--check" in sys.argv[1:]:
    stale = [str(p.relative_to(ROOT)) for p, text in files.items() if not p.exists() or p.read_text() != text]
    sys.exit("out of date, run gen_manifest.py: " + ", ".join(stale) if stale else 0)
for path, text in files.items():
    path.write_text(text)
print(len(pages), "pages,", len(layers), "map pieces, composite", CW, "x", CH)
