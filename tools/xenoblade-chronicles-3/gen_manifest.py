#!/usr/bin/env python3
"""Generate the Xenoblade Chronicles 3 companion (Ver. 2.2.0): map, party, quests, items and the
Collectopaedia.

DEV=1 adds a controller page (probe builds): taps press the emulated pad.
"""
import json
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "packages/XenobladeChronicles3/dualscreen/manifest.json"
DEV = os.environ.get("DEV") == "1"

# Xenoblade 3's menu look: white type with a soft shadow on deep navy translucent panels, thin
# white rules, warm gold accents.
TEXT = "#FFFFFFFF"
SUB = "#FFC3CEDB"
DIM = "#FF8593A6"
GOLD = "#FFEFC56B"
RULE = "#5CFFFFFF"
SHADOW = "#B0000000"
CLEAR = "#00000000"
HP = "#FF4C8CF7"
HP_BG = "#E0101A2A"
# The quest menu's teal: selected rows, quest names, ticks.
TEAL = "#FF6EE7C5"
SELECTED = "#E0167A70"

# Item categories in the module's order (xc3_progress.h ItemCategory).
ITEM_TABS = ["Collectibles", "Accessories", "Key Items", "Cylinders"]
# Quest tabs in the module's order (010074F013262000.cpp QuestTab).
QUEST_TABS = ["All", "Story", "Hero", "Side", "Completed"]
QUEST_TAB_W = [84, 116, 108, 96, 192]  # canvas px, the list's width in total
# The module's row limits (MaxQuestRows, MaxItemRows, MaxCardRows, MaxConditions); quest rewards
# have up to four items, cards up to ten collectibles.
MAX_QUESTS = 300
MAX_ITEMS = 400
MAX_CARDS = 40
MAX_CONDITIONS = 4
MAX_REWARDS = 4
MAX_CARD_ITEMS = 10

# The region map floors as the module lays them out (xc3-map-tool <romfs>): name, the area's min x / y
# and max x / y (y = -z), the tile level of its picture, and the base level's tile columns / rows.
FLOORS = [
    ("ma01a_01", -1785, -2742, 519, 1610, 1, 18, 33),
    ("ma01a_02", -1596, -202, 68, 1590, 0, 13, 14),
    ("ma01a_03", -1645, -1389, -877, -1005, 0, 6, 3),
    ("ma04a_01", -1350, -2696, 1466, 1400, 1, 21, 32),
    ("ma04a_02", -1211, 373, -699, 885, 0, 4, 4),
    ("ma04a_03", 160, -488.022, 672, 23.977997, 0, 4, 4),
    ("ma07a_01", -1512.5, -725.61865, 2327.5, 1322.3813, 1, 29, 15),
    ("ma07a_02", 71, 18.22467, 327, 274.22467, 0, 2, 2),
    ("ma07a_03", 796, -51.940247, 1948, 972.05975, 0, 9, 8),
    ("ma09a_01", -1550.5, -2577.713, 1521.5, 1006.2871, 1, 24, 28),
    ("ma09a_02", -270, -1135.1643, 370, -367.1643, 0, 5, 6),
    ("ma09a_03", -270, -1202.4043, 370, -306.40424, 0, 5, 7),
    ("ma09a_04", -586, -1202.4043, 694, -306.40424, 0, 10, 7),
    ("ma09a_05", -586, -1202.4043, 694, -306.40424, 0, 10, 7),
    ("ma09a_06", -158, -1089.456, 226, -705.4561, 0, 3, 3),
    ("ma09a_07", 92.5, -745.2659, 604.5, -361.26593, 0, 4, 3),
    ("ma11a_01", -2962, 317.45557, 110, 5437.4556, 2, 54, 91),
    ("ma11a_02", -1501, 4901.4233, -1245, 5157.4233, 0, 2, 2),
    ("ma14a_01", -96, -201, 288, 55, 0, 3, 2),
    ("ma15a_01", -262.5, -260, 633.5, 380, 0, 7, 5),
    ("ma17a_01", -840, -1116, 824, 420, 0, 13, 12),
    ("ma21a_01", -262.5, -260, 633.5, 380, 0, 7, 5),
    ("ma22a_01", -565.5, -343.95483, 586.5, 424.04517, 0, 9, 6),
]
# Regions whose explored-cells fog the module knows (xc3_layout.h FogRegion).
FOGGED = ("ma01a",)
BASE_TILE_UNITS = 128
# On-screen size (px) of a detail chunk above which its full-resolution picture replaces the floor
# picture's, per tile level: the floor picture shows a level-1 chunk at about 170 px, level 2 at 115.
DETAIL_THRESHOLD = {1: 220, 2: 160}


def w(**kv):
    return kv


def text(kind, rect, scale, color=TEXT, shadow=True, **kv):
    out = w(type=kind, rect=rect, text_scale=scale, color=color, **kv)
    if shadow:
        out.update(outline=SHADOW, outline_px=3)
    return out


def only_when(bind, value):
    """Visibility keys: shown only while `bind` equals `value`."""
    return dict(hide_bind=bind, keep_min=value, keep_max=value)


TABS = (("main", 24, 110, "Map"), ("party", 140, 140, "Party"), ("quests", 286, 160, "Quests"),
        ("items", 452, 140, "Items"), ("cards", 598, 320, "Collectopaedia"))
SAVE_RECT = [1112, 28, 104, 60]


def top_bar(active):
    out = [
        w(type="image", rect=[0, 0, 1240, 170], src="module:xc3:shade"),
        w(type="rect", rect=[24, 104, 1192, 2], bg=RULE, color=CLEAR, frame=0),
    ]
    for tab, x, width, label in TABS:
        on = tab == active
        out.append(text("button", [x, 22, width, 76], 5, TEXT if on else DIM, shadow=False, text=label,
                        align="center", bg=CLEAR, border=0, on_tap="go_" + tab))
        if on:
            out.append(w(type="rect", rect=[x + 16, 94, width - 32, 5], bg=GOLD, color=CLEAR, frame=0))
    out += [
        text("value", [1052, 36, 0, 0], 6, bind="xc3.gold", group=True, align="right", need_bind="xc3.ctx"),
        text("label", [1092, 46, 0, 0], 4, GOLD, text="G", align="right", need_bind="xc3.ctx"),
        text("label", [1210, 50, 0, 0], 3, SUB, text="No save yet", align="right",
             hide_bind="xc3.ctx", keep_max=0),
        # The game's autosave (slot 0); dimmed while the game would refuse it or one is under way.
        text("button", SAVE_RECT, 4, TEXT, shadow=False, text="Save", align="center", bg="#C01A2738",
             border=2, on_tap="quick_save", need_bind="xc3.save.can"),
        text("label", [SAVE_RECT[0] + SAVE_RECT[2] // 2, 46, 0, 0], 4, DIM, shadow=False, text="Save",
             align="center", need_bind="xc3.ctx", hide_bind="xc3.save.can", keep_max=0),
    ]
    return out


def status_bar():
    return [
        w(type="image", rect=[640, 1036, 600, 44], src="module:xc3:panel", flip_x=True),
        text("label", [1212, 1048, 0, 0], 3, DIM, text="Module OK", align="right", need_bind="module_ready"),
        text("label", [1040, 1048, 0, 0], 3, DIM, text="Game link", align="right", need_bind="xc3.helper.ready"),
        text("label", [900, 1048, 0, 0], 3, GOLD, bind_text="xc3.notice", align="right",
             need_bind="xc3.notice.on"),
        text("label", [1212, 1048, 0, 0], 3, "#FFFF8A80", bind_text="module_error_message", align="right",
             hide_bind="module_ready", hide_eq=1),
    ]


def dev_corner():
    if not DEV:
        return []
    return [w(type="button", rect=[1180, 0, 60, 20], text="", bg="#30FFFFFF", border=0, on_tap="go_pad")]


PAD = [("ZL", 40, 130), ("L", 240, 130), ("Minus", 440, 130), ("Plus", 640, 130), ("R", 840, 130),
       ("ZR", 1040, 130), ("DUp", 240, 330), ("DLeft", 40, 480), ("DRight", 440, 480), ("DDown", 240, 630),
       ("X", 840, 330), ("Y", 640, 480), ("A", 1040, 480), ("B", 840, 630),
       ("LY-", 40, 830), ("LY+", 240, 830), ("LX-", 440, 830), ("LX+", 640, 830), ("RX-", 840, 830),
       ("RX+", 1040, 830), ("L3", 40, 960), ("R3", 240, 960), ("RY+", 640, 960), ("RY-", 840, 960)]

def pad_page():
    out = [text("label", [40, 40, 0, 0], 5, TEXT, text="Controller (dev)"),
           text("button", [1000, 20, 200, 80], 4, TEXT, shadow=False, text="Back", align="center", bg="#FF1A2738",
                border=2, on_tap="go_main"),
           text("button", [440, 20, 180, 80], 4, TEXT, shadow=False, text="Ping", align="center", bg="#FF1A2738",
                border=2, on_tap="helper_ping"),
           text("label", [640, 30, 0, 0], 3, SUB, bind_text="xc3.helper.last"),
           text("value", [640, 64, 0, 0], 3, SUB, bind="xc3.helper.oks"),
           text("value", [760, 64, 0, 0], 3, DIM, bind="xc3.helper.beat")]
    for b, x, y in PAD:
        out.append(text("button", [x, y, 180, 110], 5, TEXT, shadow=False, text=b, align="center", bg="#FF1A2738",
                        border=2, on_tap="pad_" + b))
    return {"id": "pad", "widgets": out}


def map_overlays():
    """Per floor, gated on xc3.fl.<floor>: the fogged floor picture (fogged regions, whose area picture
    is blank), then its full-resolution detail chunks, each one floor-picture tile."""
    out = []
    for name, x0, y0, x1, y1, level, cols, rows in FLOORS:
        gate = "xc3.fl." + name
        if name[:5] in FOGGED:
            out.append(dict(src_bind="xc3.base", x0=x0, y0=y0, x1=x1, y1=y1, show_bind=gate))
        if not level:
            continue
        n = 1 << level
        side = n * BASE_TILE_UNITS
        top = y1  # the tile grid starts at the world minimum z, the area's maximum y
        for cz in range((rows + n - 1) // n):
            for cx in range((cols + n - 1) // n):
                left = x0 + cx * side
                out.append(dict(src="module:xc3:blank", src_detail_bind="xc3.hd.%s.%d_%d" % (name, cx, cz),
                                detail_threshold=DETAIL_THRESHOLD[level], x0=left, x1=left + side,
                                y0=top - (cz + 1) * side, y1=top - cz * side, show_bind=gate))
    return out


def map_page():
    body = [
        w(type="image", rect=[0, 0, 1240, 1080], src="module:xc3:mapbg"),
        w(type="map", id="xc3_map", rect=[0, 0, 1240, 1080], area="ma01a_01", area_bind="xc3.area",
          area_label=False, pan_zoom=True, min_zoom=0.25, max_zoom=8.0, view_idle_ms=4000,
          marker_x_bind="xc3.px", marker_y_bind="xc3.py", follow_window=600.0,
          marker_src="module:xc3:arrow", marker_size=[128, 128], marker_anchor=[0.5, 0.5],
          marker_rotate_bind="xc3.heading", bg=CLEAR, color=TEXT, overlays=map_overlays()),
    ]
    tail = [
        w(type="image", rect=[0, 990, 700, 90], src="module:xc3:panel"),
        w(type="rect", rect=[32, 1000, 4, 64], bg=GOLD, color=CLEAR, frame=0),
        text("label", [52, 1012, 0, 0], 5, TEXT, bind_text="xc3.area_title", need_bind="xc3.map_on"),
        text("label", [52, 1016, 0, 0], 4, SUB, text="Locating player...", hide_bind="xc3.map_on", keep_max=0),
        text("button", [1030, 128, 186, 64], 4, TEXT, shadow=False, text="Center", align="center",
             pill=True, bg="#C80A1424", border=2, on_tap="map_center", hide_bind="view_custom:xc3_map",
             hide_eq=0),
    ]
    return {"id": "main", "widgets": body + top_bar("main") + tail + status_bar()[1:] + dev_corner()}


def party_page():
    rows = []
    for i in range(6):
        y = 124 + i * 150
        on = "xc3.p%d.on" % i
        k = lambda f: "xc3.p%d.%s" % (i, f)
        rows += [
            w(type="image", rect=[24, y, 1192, 138], src="module:xc3:panel", need_bind=on),
            w(type="rect", rect=[24, y, 1192, 1], bg="#33FFFFFF", color=CLEAR, frame=0, need_bind=on),
            w(type="image", rect=[36, y + 9, 120, 120], src_bind=k("face"), src_hold=False, need_bind=on),
            w(type="rect", rect=[36, y + 9, 120, 120], bg=CLEAR, color="#73FFFFFF", frame=2, need_bind=on),
            text("label", [184, y + 22, 0, 0], 7, bind_text=k("name"), need_bind=on),
            w(type="image", rect=[178, y + 80, 48, 48], src_bind=k("role_icon"), need_bind=on),
            text("label", [232, y + 94, 0, 0], 4, SUB, bind_text=k("role"), need_bind=on),
            text("label", [520, y + 40, 0, 0], 5, GOLD, text="Lv", need_bind=on),
            text("value", [576, y + 22, 0, 0], 7, bind=k("lv"), need_bind=on),
            text("label", [720, y + 30, 0, 0], 4, SUB, text="HP", need_bind=on),
            text("value", [1060, y + 22, 0, 0], 6, bind=k("hp"), align="right", need_bind=on),
            text("label", [1076, y + 30, 0, 0], 4, DIM, text="/", need_bind=on),
            text("value", [1192, y + 30, 0, 0], 4, SUB, bind=k("hp_max"), align="right", need_bind=on),
            w(type="bar", rect=[720, y + 90, 472, 14], bind=k("hp"), max_bind=k("hp_max"), color=HP, bg=HP_BG,
              frame=0, need_bind=on),
            w(type="rect", rect=[24, y + 137, 1192, 1], bg="#80EFC56B", color=CLEAR, frame=0, need_bind=on),
        ]
    waiting = [text("label", [620, 540, 0, 0], 5, SUB, text="Waiting for the party...", align="center",
                    hide_bind="xc3.party_on", keep_max=0)]
    return {"id": "party", "widgets": top_bar("party") + rows + waiting + status_bar() + dev_corner()}


# Two-pane pages like the game's quest menu: a list on the left, the selection's details on the right.
LIST_X, LIST_W = 24, 596
DETAIL_X, DETAIL_W = 636, 580
PANE_TOP, PANE_BOTTOM = 116, 1028
LIST_TOP, LIST_ROW = 248, 76
TEXT_X = DETAIL_X + 20
TEXT_W = DETAIL_W - 40
QUEST_TRACK_RECT = [TEXT_X + TEXT_W - 220, 236, 220, 56]


def section(y, label, need):
    """A detail pane heading with its rule."""
    return [text("label", [TEXT_X, y, 0, 0], 4, SUB, text=label, need_bind=need),
            w(type="rect", rect=[TEXT_X, y + 40, TEXT_W, 1], bg=RULE, color=CLEAR, frame=0, need_bind=need)]


def list_rows(rep, sel_bind, action, y=LIST_TOP):
    """A list row's backing, its selection highlight and its tap target."""
    h = LIST_ROW - 6
    return (
        [w(type="image", rect=[LIST_X, y, LIST_W, h], src="module:xc3:panel", **rep),
         w(type="rect", rect=[LIST_X, y, LIST_W, h], bg=SELECTED, color=TEXT, frame=3, **rep,
           **only_when(sel_bind, "{i}"))],
        [w(type="button", rect=[LIST_X, y, LIST_W, h], text="", bg=CLEAR, border=0, on_tap=action,
           payload="{i}", **rep)],
    )


def quests_page():
    """The quest menu: category tabs and the quests on the left (the tracked one marked), the selected
    quest's summary, conditions and rewards on the right. It selects the tracked quest when that changes."""
    tabs = []
    x = LIST_X
    for t, (label, tab_w) in enumerate(zip(QUEST_TABS, QUEST_TAB_W)):
        if t:
            x += QUEST_TAB_W[t - 1]
        tabs += [
            text("button", [x, PANE_TOP, tab_w, 64], 4, DIM, shadow=False, text=label, align="center", bg=CLEAR,
                 border=0, on_tap="quest_tab_%d" % t),
            text("label", [x + tab_w // 2, PANE_TOP + 18, 0, 0], 4, TEXT, text=label, align="center",
                 need_bind="xc3.q.on", **only_when("xc3.q.tab", t)),
            w(type="rect", rect=[x + 10, PANE_TOP + 60, tab_w - 20, 4], bg=TEAL, color=CLEAR, frame=0,
              need_bind="xc3.q.on", **only_when("xc3.q.tab", t)),
        ]
    tabs += [
        text("label", [LIST_X + 72, 200, 0, 0], 3, DIM, text="Quest", need_bind="xc3.q.on"),
        text("label", [LIST_X + LIST_W - 12, 200, 0, 0], 3, DIM, text="Rec. Level", align="right",
             need_bind="xc3.q.on"),
        w(type="rect", rect=[LIST_X, 236, LIST_W, 1], bg=RULE, color=CLEAR, frame=0),
    ]
    rep = dict(repeat=MAX_QUESTS, repeat_bind="xc3.q.count", repeat_dy=LIST_ROW, scroll="q_list")
    y = LIST_TOP
    k = lambda f: "xc3.q.{i}." + f
    backing, tap = list_rows(rep, "xc3.q.sel", "quest_select")
    rows = backing + [
        w(type="image", rect=[LIST_X + 12, y + 11, 48, 48], src_bind=k("icon"), src_hold=False, **rep),
        w(type="image", rect=[LIST_X + 38, y + 36, 30, 30], src="module:xc3:check", need_bind=k("done"), **rep),
        text("label", [LIST_X + 72, y + 22, 0, 0], 4, bind_text=k("name"), wrap_width=420, max_lines=1, **rep),
        text("value", [LIST_X + LIST_W - 16, y + 20, 0, 0], 4, GOLD, bind=k("lv"), align="right", **rep),
    ] + tap

    on = "xc3.qd.on"
    c = lambda f: "xc3.qd.c.{i}." + f
    r = lambda f: "xc3.qd.r.{i}." + f
    cond_rep = dict(repeat=MAX_CONDITIONS, repeat_bind="xc3.qd.cc", repeat_dy=76)
    reward_rep = dict(repeat=MAX_REWARDS, repeat_bind="xc3.qd.rc", repeat_cols=2, repeat_dx=TEXT_W // 2,
                      repeat_row_dy=38)
    cy, ry = 520, 962
    detail = [
        w(type="image", rect=[DETAIL_X, PANE_TOP, DETAIL_W, PANE_BOTTOM - PANE_TOP], src="module:xc3:panel"),
        *section(128, "Quest Details", on),
        w(type="image", rect=[TEXT_X, 186, 48, 48], src_bind="xc3.qd.icon", need_bind=on),
        text("label", [TEXT_X + 60, 194, 0, 0], 5, TEAL, bind_text="xc3.qd.name", wrap_width=TEXT_W - 60,
             max_lines=1, fit_text=True, text_min_scale=3, need_bind=on),
        text("label", [TEXT_X, 254, 0, 0], 3, DIM, text="Rec. Level", need_bind=on),
        text("value", [TEXT_X + 150, 248, 0, 0], 4, GOLD, bind="xc3.qd.lv", need_bind=on),
        text("label", [TEXT_X + TEXT_W, 254, 0, 0], 3, TEAL, text="Completed", align="right", need_bind="xc3.qd.done"),
        # The quest menu's Y, for side and hero quests in progress.
        *[text("button", QUEST_TRACK_RECT, 4, TEXT, shadow=False, text=label, align="center", bg="#C01A2738",
               border=2, on_tap="quest_track", need_bind=bind)
          for label, bind in (("Activate", "xc3.qd.activate"), ("Deactivate", "xc3.qd.deactivate"))],
        text("label", [QUEST_TRACK_RECT[0] + QUEST_TRACK_RECT[2] // 2, 252, 0, 0], 4, DIM, shadow=False,
             text="...", align="center", need_bind="xc3.qd.busy"),
        text("label", [TEXT_X, 300, 0, 0], 3, SUB, bind_text="xc3.qd.summary", wrap_width=TEXT_W, max_lines=4,
             line_gap=8, need_bind=on),
        *section(464, "Conditions", on),
        w(type="image", rect=[TEXT_X, cy, 32, 32], src="module:xc3:check", need_bind=c("done"), **cond_rep),
        w(type="rect", rect=[TEXT_X + 10, cy + 10, 12, 12], bg=TEAL, color=CLEAR, frame=0, hide_bind=c("done"),
          keep_max=0, **cond_rep),
        text("label", [TEXT_X + 44, cy + 4, 0, 0], 3, bind_text=c("text"), wrap_width=TEXT_W - 44, max_lines=2,
             line_gap=6, **cond_rep),
        *section(852, "Rewards", on),
        text("label", [TEXT_X, 916, 0, 0], 3, DIM, text="EXP", need_bind=on),
        text("value", [TEXT_X + 170, 910, 0, 0], 4, bind="xc3.qd.exp", align="right", group=True, need_bind=on),
        text("label", [TEXT_X + 200, 916, 0, 0], 3, DIM, text="Gold", need_bind=on),
        text("value", [TEXT_X + 380, 910, 0, 0], 4, GOLD, bind="xc3.qd.gold", align="right", group=True,
             need_bind=on),
        text("label", [TEXT_X + 410, 916, 0, 0], 3, DIM, text="SP", need_bind=on),
        text("value", [TEXT_X + TEXT_W, 910, 0, 0], 4, bind="xc3.qd.sp", align="right", need_bind=on),
        text("label", [TEXT_X, ry, 0, 0], 3, DIM, text="No item rewards", need_bind="xc3.qd.none"),
        text("label", [TEXT_X, ry, 0, 0], 3, bind_text=r("name"), wrap_width=TEXT_W // 2 - 70, max_lines=1,
             **reward_rep),
        text("label", [TEXT_X + TEXT_W // 2 - 20, ry, 0, 0], 3, GOLD, text="x", align="right", **reward_rep),
        text("value", [TEXT_X + TEXT_W // 2 - 20, ry - 2, 0, 0], 3, GOLD, bind=r("n"), **reward_rep),
    ]
    empty = [
        text("label", [620, 540, 0, 0], 5, SUB, text="Waiting for a save...", align="center",
             hide_bind="xc3.q.on", keep_max=0),
        text("label", [LIST_X + LIST_W // 2, 520, 0, 0], 4, SUB, text="No quests here", align="center",
             need_bind="xc3.q.on", **only_when("xc3.q.count", 0)),
    ]
    scrolls = [{"id": "q_list", "rect": [LIST_X, LIST_TOP, LIST_W, PANE_BOTTOM - LIST_TOP],
                "count_bind": "xc3.q.count", "row_h": LIST_ROW, "bar": "#C0EFC56B", "bar_track": "#22FFFFFF",
                "bar_w": 6, "show_bind": "xc3.q.on", "reset_bind": "xc3.q.tab"}]
    return {"id": "quests",
            "widgets": top_bar("quests") + tabs + rows + detail + empty + status_bar() + dev_corner(),
            "scrolls": scrolls}


def cards_page():
    """The Collectopaedia: a colony's cards on the left (collectibles held of those needed), the selected
    card's request, reward and items on the right. Held counts come from the inventory, so a card already
    turned in shows what is held now."""
    on = "xc3.cd.on"
    head = [
        text("button", [LIST_X, PANE_TOP + 4, 80, 64], 5, TEXT, shadow=False, text="<", align="center", pill=True,
             bg="#C80A1424", border=2, on_tap="cpd_prev", need_bind=on),
        text("button", [LIST_X + LIST_W - 80, PANE_TOP + 4, 80, 64], 5, TEXT, shadow=False, text=">",
             align="center", pill=True, bg="#C80A1424", border=2, on_tap="cpd_next", need_bind=on),
        text("label", [LIST_X + LIST_W // 2, PANE_TOP + 14, 0, 0], 5, TEAL, bind_text="xc3.cd.colony",
             align="center", wrap_width=400, max_lines=1, fit_text=True, text_min_scale=3, need_bind=on),
        text("label", [LIST_X + 24, 200, 0, 0], 3, DIM, text="Request", need_bind=on),
        text("value", [LIST_X + LIST_W - 70, 196, 0, 0], 3, DIM, bind="xc3.cd.ci", align="right", need_bind=on),
        text("label", [LIST_X + LIST_W - 60, 200, 0, 0], 3, DIM, text="/", need_bind=on),
        text("value", [LIST_X + LIST_W - 12, 196, 0, 0], 3, DIM, bind="xc3.cd.cn", align="right", need_bind=on),
        w(type="rect", rect=[LIST_X, 236, LIST_W, 1], bg=RULE, color=CLEAR, frame=0),
    ]
    rep = dict(repeat=MAX_CARDS, repeat_bind="xc3.cd.count", repeat_dy=LIST_ROW, scroll="cd_list")
    y = LIST_TOP
    k = lambda f: "xc3.cd.{i}." + f
    backing, tap = list_rows(rep, "xc3.cd.sel", "cpd_pick")
    rows = backing + [
        text("label", [LIST_X + 20, y + 10, 0, 0], 3, bind_text=k("req"), wrap_width=410, max_lines=2,
             line_gap=4, **rep),
        w(type="image", rect=[LIST_X + 446, y + 20, 30, 30], src="module:xc3:check", need_bind=k("full"), **rep),
        text("value", [LIST_X + 530, y + 20, 0, 0], 4, GOLD, bind=k("have"), align="right", **rep),
        text("label", [LIST_X + 538, y + 24, 0, 0], 3, DIM, text="/", **rep),
        text("value", [LIST_X + LIST_W - 16, y + 20, 0, 0], 4, bind=k("need"), align="right", **rep),
    ] + tap

    sel = "xc3.cdd.on"
    i = lambda f: "xc3.cdd.i.{i}." + f
    item_rep = dict(repeat=MAX_CARD_ITEMS, repeat_bind="xc3.cdd.ic", repeat_dy=46)
    iy = 552
    detail = [
        w(type="image", rect=[DETAIL_X, PANE_TOP, DETAIL_W, PANE_BOTTOM - PANE_TOP], src="module:xc3:panel"),
        *section(128, "Collectopaedia Card", sel),
        text("label", [TEXT_X, 190, 0, 0], 3, SUB, bind_text="xc3.cdd.req", wrap_width=TEXT_W, max_lines=5,
             line_gap=8, need_bind=sel),
        *section(390, "Reward", sel),
        text("label", [TEXT_X, 448, 0, 0], 4, GOLD, bind_text="xc3.cdd.reward", wrap_width=TEXT_W, max_lines=1,
             need_bind=sel),
        *section(496, "Required Items", sel),
        w(type="image", rect=[TEXT_X, iy, 32, 32], src="module:xc3:check", need_bind=i("ok"), **item_rep),
        text("label", [TEXT_X + 44, iy + 4, 0, 0], 3, bind_text=i("name"), wrap_width=380, max_lines=1, **item_rep),
        text("value", [TEXT_X + TEXT_W - 64, iy, 0, 0], 4, GOLD, bind=i("have"), align="right", **item_rep),
        text("label", [TEXT_X + TEXT_W - 56, iy + 4, 0, 0], 3, DIM, text="/", **item_rep),
        text("value", [TEXT_X + TEXT_W, iy, 0, 0], 4, bind=i("need"), align="right", **item_rep),
    ]
    empty = [text("label", [620, 540, 0, 0], 5, SUB, text="Waiting for a save...", align="center",
                  hide_bind=on, keep_max=0)]
    scrolls = [{"id": "cd_list", "rect": [LIST_X, LIST_TOP, LIST_W, PANE_BOTTOM - LIST_TOP],
                "count_bind": "xc3.cd.count", "row_h": LIST_ROW, "bar": "#C0EFC56B", "bar_track": "#22FFFFFF",
                "bar_w": 6, "show_bind": on, "reset_bind": "xc3.cd.ci"}]
    return {"id": "cards", "widgets": top_bar("cards") + head + rows + detail + empty + status_bar() + dev_corner(),
            "scrolls": scrolls}


ITEM_TOP, ITEM_ROW, ITEM_COL = 296, 68, 596
# The items page's sort chips, in xc3::ItemSort order.
ITEM_SORTS = [("Most Recent", 196), ("A-Z", 92), ("Default", 140)]


def items_page():
    tabs = []
    for c, label in enumerate(ITEM_TABS):
        x = 32 + c * 296
        tabs += [
            text("button", [x, 120, 280, 84], 4, DIM, shadow=False, text="", bg=CLEAR, border=0,
                 on_tap="items_tab_%d" % c),
            text("label", [x + 20, 140, 0, 0], 4, DIM, text=label, need_bind="xc3.it.on"),
            text("label", [x + 20, 140, 0, 0], 4, TEXT, text=label, need_bind="xc3.it.on",
                 **only_when("xc3.it.tab", c)),
            text("value", [x + 270, 140, 0, 0], 4, GOLD, bind="xc3.it.c%d" % c, align="right",
                 need_bind="xc3.it.on"),
            w(type="rect", rect=[x + 12, 194, 256, 4], bg=GOLD, color=CLEAR, frame=0, need_bind="xc3.it.on",
              **only_when("xc3.it.tab", c)),
        ]
    tabs.append(w(type="rect", rect=[32, 210, 1176, 1], bg=RULE, color=CLEAR, frame=0))
    tabs.append(text("label", [44, 236, 0, 0], 4, SUB, text="Sort", need_bind="xc3.it.on"))
    x = 132
    for s, (label, width) in enumerate(ITEM_SORTS):
        tabs += [
            text("button", [x, 222, width, 56], 4, DIM, shadow=False, text="", bg=CLEAR, border=0,
                 on_tap="items_sort_%d" % s, need_bind="xc3.it.on"),
            text("label", [x + width // 2, 236, 0, 0], 4, DIM, text=label, align="center",
                 need_bind="xc3.it.on"),
            text("label", [x + width // 2, 236, 0, 0], 4, TEAL, text=label, align="center",
                 need_bind="xc3.it.on", **only_when("xc3.it.sort", s)),
            w(type="rect", rect=[x + 10, 274, width - 20, 3], bg=TEAL, color=CLEAR, frame=0,
              need_bind="xc3.it.on", **only_when("xc3.it.sort", s)),
        ]
        x += width + 16
    rep = dict(repeat=MAX_ITEMS, repeat_bind="xc3.it.count", repeat_cols=2, repeat_dx=ITEM_COL,
               repeat_row_dy=ITEM_ROW, scroll="it_list")
    y = ITEM_TOP
    k = lambda f: "xc3.it.{i}." + f
    rows = [
        w(type="image", rect=[24, y, ITEM_COL - 12, ITEM_ROW - 8], src="module:xc3:panel", **rep),
        text("label", [44, y + 20, 0, 0], 4, bind_text=k("name"), color_markup=True, **rep),
        text("value", [ITEM_COL - 12, y + 18, 0, 0], 5, GOLD, bind=k("n"), align="right", **rep),
    ]
    empty = [
        text("label", [620, 560, 0, 0], 5, SUB, text="Waiting for a save...", align="center",
             hide_bind="xc3.it.on", keep_max=0),
        text("label", [620, 560, 0, 0], 5, SUB, text="Nothing here yet", align="center",
             need_bind="xc3.it.on", **only_when("xc3.it.count", 0)),
    ]
    scrolls = [{"id": "it_list", "rect": [24, ITEM_TOP, 1192, 1028 - ITEM_TOP], "count_bind": "xc3.it.count",
                "row_h": ITEM_ROW, "cols": 2, "bar": "#C0EFC56B", "bar_track": "#22FFFFFF", "bar_w": 6,
                "show_bind": "xc3.it.on", "reset_bind": "xc3.it.tab"}]
    return {"id": "items", "widgets": top_bar("items") + tabs + rows + empty + status_bar() + dev_corner(),
            "scrolls": scrolls}


manifest = {
    "format": 1,
    "title_id": "010074F013262000",
    "name": "Xenoblade Chronicles 3 dual screen",
    "min_runtime": 25,
    "canvas_w": 1240,
    "canvas_h": 1080,
    "background": "#FF0E1622",
    "font": "module:xc3:font",
    "font_atlas": "module:xc3:font_atlas",
    "map": {"areas_src": "module:xc3:areas", "areas": {}},
    "load_plan": "guest/<build>/load-plan.json",
    "actions": {
        "map_center": {"kind": "view_reset", "view": "xc3_map", "haptic": "light"},
        **{"go_" + tab: {"kind": "page", "page": tab, "transition": "fade", "duration_ms": 150}
           for tab, _, _, _ in TABS},
        **{"items_tab_%d" % c: {"kind": "module", "action": "items_tab", "argument": c, "haptic": "light"}
           for c in range(len(ITEM_TABS))},
        **{"items_sort_%d" % s: {"kind": "module", "action": "items_sort", "argument": s, "haptic": "light"}
           for s in range(len(ITEM_SORTS))},
        **{"quest_tab_%d" % t: {"kind": "module", "action": "quest_tab", "argument": t, "haptic": "light"}
           for t in range(len(QUEST_TABS))},
        "quest_select": {"kind": "module", "action": "quest_select", "argument": "$payload", "haptic": "light"},
        "cpd_prev": {"kind": "module", "action": "cpd_prev", "argument": 0, "haptic": "light"},
        "cpd_next": {"kind": "module", "action": "cpd_next", "argument": 0, "haptic": "light"},
        "cpd_pick": {"kind": "module", "action": "cpd_pick", "argument": "$payload", "haptic": "light"},
        "helper_ping": {"kind": "module", "action": "helper_ping", "argument": 0, "haptic": "light"},
        "quick_save": {"kind": "module", "action": "quick_save", "argument": 0, "haptic": "click"},
        "quest_track": {"kind": "module", "action": "quest_track", "argument": 0, "haptic": "click"},
    },
    "pages": [map_page(), party_page(), quests_page(), items_page(), cards_page()],
}
if DEV:
    manifest["pages"].append(pad_page())
    manifest["actions"]["go_pad"] = {"kind": "page", "page": "pad"}
    for b, _, _ in PAD:
        manifest["actions"]["pad_" + b] = {"kind": "button", "button": b,
                                           "frames": 30 if b[1:2] in "XY" else 6}


def dump(m):
    # One widget per line, like the hand-written manifests.
    lines = ["{"]
    for k in (k for k in m if k != "pages"):
        if k == "actions":
            lines.append(' "actions": {')
            items = list(m[k].items())
            for j, (name, a) in enumerate(items):
                lines.append('  %s: %s%s' % (json.dumps(name), json.dumps(a), "," if j < len(items) - 1 else ""))
            lines.append(" },")
        else:
            lines.append(" %s: %s," % (json.dumps(k), json.dumps(m[k])))
    lines.append(' "pages": [')
    for pi, page in enumerate(m["pages"]):
        lines.append("  {")
        lines.append('   "id": %s,' % json.dumps(page["id"]))
        if "scrolls" in page:
            lines.append('   "scrolls": %s,' % json.dumps(page["scrolls"]))
        lines.append('   "widgets": [')
        ws = page["widgets"]
        for j, wd in enumerate(ws):
            lines.append("    %s%s" % (json.dumps(wd), "," if j < len(ws) - 1 else ""))
        lines.append("   ]")
        lines.append("  }%s" % ("," if pi < len(m["pages"]) - 1 else ""))
    lines.append(" ]")
    lines.append("}")
    return "\n".join(lines) + "\n"


OUT.write_text(dump(manifest))
json.loads(OUT.read_text())
print("ok")
