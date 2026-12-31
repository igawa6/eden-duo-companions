#!/usr/bin/env python3
"""Generate package/KirbyAndTheForgottenLand/dualscreen/manifest.json (never edit it by hand).

  gen_manifest.py [<out.json>]   write the manifest (and kfl_font.txt beside it)
  gen_manifest.py --check        exit 1 if the committed files differ from what this makes

Four pages, one per tab (NOW, STAGES, COLLECTION, TOWN), drawn like the game: sky, pink scalloped
top bar, cream cards with white borders (rounded boxes the module generates), the game's font
and icons. Every picture is a module:kfl:... key: the module decodes it from the player's own
romfs (or draws the plain shapes, module:kfl:gen/...); nothing of the game is shipped. The values
are published by native/modules/kfl_view.cpp.
"""
import json
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from companion_text import localize  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
# the companion's own repo (tools/) or eden-duo-companions (tools/kirby-forgotten-land/)
UPSTREAM = os.path.isdir(os.path.join(HERE, "..", "..", "packages"))
ROOT = os.path.join(HERE, "..", "..") if UPSTREAM else os.path.join(HERE, "..")
OUT = os.path.join(ROOT, "packages" if UPSTREAM else "package", "KirbyAndTheForgottenLand", "dualscreen",
                   "manifest.json")

W, H = 1240, 1080
INK = "#FF3A2A4A"       # dark plum text
GREY = "#FF8A7A99"      # small labels
PINK = "#FFF27BA8"      # Kirby pink
CREAM = "#FFFFF8EC"     # card
WHITE = "#FFFFFFFF"
SHADOW = "#2E3A2A4A"
FAINT = "#FFB4A9C2"     # hidden / locked text
GOLD = "#FFF2B21B"

FONT_SPEC = "FOT-RodinNTLGPro-UB:40"  # keep in sync with dualscreen/kfl_font.txt; text_scale 8 draws it 1:1
K = "module:kfl:"
ART = {
    "coin": K + "lyt/AbilityList/Parts/PointStarIcon^l",
    "stone": K + "lyt/AbilityList/Parts/RarePieceIcon^u",
    "star": K + "lyt/Cmn/Mission/Parts/PointStarIcon^u",
    "dee": K + "lyt/Cmn/Mission/Parts/MissionIconSolo01^q",
    "dee2": K + "lyt/Cmn/Mission/Parts/MissionIconSolo02^q",
    "group": K + "lyt/Cmn/Mission/Parts/MissionIconGroup^u",
    "cage": K + "lyt/Cmn/Mission/Parts/MissionIconCageSmall^u",
    "town_dees": K + "lyt/Town/Main/Parts/ComebackTotalCountIcon^u",
}
ABILITIES = ["Bomb", "Crash", "Cutter", "Drill", "Fire", "Hammer", "Ice", "Needle", "Ranger", "Sleep", "Sword",
             "Tornado"]  # kfl_view.h AbilityKinds
EVOLUTIONS = ["ChainBomb", "SearchBomb", "TimeCrash", "ChakramCutter", "MetalCutter", "PencilDrill", "TwinDrill",
              "VolcanoFire", "DragonFire", "ToyHammer", "RockHammer", "DededeHammer", "FrostyIce", "BlizzardIce",
              "JunkNeedle", "CrystalNeedle", "EliteRanger", "SpaceRanger", "DeepSleep", "GigantSword", "MetaSword",
              "MorphoSword", "SwanTornado", "StormTornado"]  # kfl_view.h Evolutions
PLACE_ICONS = ["BluePrint", None, None, "MetaSword", "Star", None, "Ice", None]  # kfl_view.h Places
TABS = [("now", "NOW"), ("town", "TOWN"), ("collection", "COLLECTION"), ("stages", "STAGES")]


def ability_icon(name):
    return K + f"lyt/AbilityList/Parts/AbilityList{name}^u"


# ---- building blocks ----

def box(x, y, w, h, r, color, **extra):
    """A rounded box the module draws (white), tinted."""
    return dict({"type": "image", "rect": [x, y, w, h], "src": f"{K}gen/round/{w}/{h}/{r}", "tint": color}, **extra)


def card(x, y, w, h, **extra):
    """Cream card with a white border and a soft shadow, as in the mockup."""
    return [box(x, y + 8, w, h, 34, SHADOW, **extra), box(x, y, w, h, 34, WHITE, **extra),
            box(x + 6, y + 6, w - 12, h - 12, 28, CREAM, **extra)]


def label(x, y, text=None, bind=None, scale=5, color=INK, **extra):
    w = {"type": "label", "rect": [x, y, 0, 0], "text": text or "", "text_scale": scale, "color": color}
    if bind:
        w["bind_text"] = bind
    w.update(extra)
    return w


def value(x, y, bind, scale=8, color=INK, **extra):
    return dict({"type": "value", "rect": [x, y, 0, 0], "bind": bind, "text_scale": scale, "color": color,
                 "group": True}, **extra)


def icon(x, y, size, src, **extra):
    return dict({"type": "image", "rect": [x, y, size, size], "src": src}, **extra)


def tap(rect, action, **extra):
    """An invisible tap (or swipe) area."""
    w = {"type": "rect", "rect": rect, "color": "#00000000", "bg": "#00000000", "frame": 0}
    if action:
        w["on_tap"] = action
    w.update(extra)
    return w


STAR_TINTS = ["#FFC8C0D4", "#70FFFFFF", WHITE]  # secret, open, done


# Motions (module kfl_anim): kfl.anim.in0 slides a tab's whole content in as one piece, sway<p> /
# breathe<p> are gentle icon waves, tw<p> a star's occasional twinkle (4 phases), kfl.hop.<name> the
# little hop of a number while it counts to a new value.
def slide(widgets, group=0):
    """The widgets slide in with the rest of the tab when it opens: one group, the whole area under
    the top bar (`group` only says where they sat in the old card-by-card order)."""
    for w in widgets:
        w["anim"] = {"bind": "kfl.anim.in0", "group": "tab", "from": "bottom", "ms": 220, "easing": "ease_out",
                     "box": [0, 130, W, H - 130]}
    return widgets


def sway(w, phase):
    """An icon that sways about its bottom centre."""
    w["rotate_bind"] = f"kfl.anim.sway{phase % 4}"
    w["pivot"] = [w["rect"][2] // 2, w["rect"][3]]
    return w


def bob(w, phase):
    """An icon that breathes (grows and shrinks a little about its bottom centre)."""
    w["scale_bind"] = f"kfl.anim.breathe{phase % 4}"
    w["pivot"] = [w["rect"][2] // 2, w["rect"][3]]
    return w


def hop(w, name):
    """A number that hops while it counts (kfl.<name>)."""
    w["y_bind"] = "kfl.hop." + name
    return w


def only(bind, lo, hi=None):
    """Visibility: shown while `bind` is in [lo, hi]."""
    return {"hide_bind": bind, "keep_min": lo, "keep_max": lo if hi is None else hi}


def header(page, sub=False):
    out = [
        {"type": "image", "rect": [0, 0, W, H], "src": f"{K}gen/sky/{W}/{H}"},
        box(-80, 930, 440, 230, 115, "#D8FFFFFF"),
        box(880, 960, 480, 220, 110, "#D8FFFFFF"),
        {"type": "rect", "rect": [0, 0, W, 124], "bg": PINK},
        {"type": "image", "rect": [0, 104, 60, 60], "src": f"{K}gen/round/60/60/30", "tint": PINK,
         "repeat": 21, "repeat_dx": 60},
        {"type": "rect", "rect": [0, 124, W, 6], "bg": WHITE},
    ]
    x = 28
    for pid, name in TABS:
        on = pid == page
        width = 60 + len(name) * 26
        out.append({"type": "button", "rect": [x, 28, width, 72], "text": name, "align": "center", "pill": True,
                    "text_scale": 5, "border": 5, "color": PINK if on else WHITE, "bg": CREAM if on else PINK,
                    **({} if on and not sub else {"on_tap": "tab_" + pid})})
        x += width + 14
    return out


def waiting():
    """Shown until a save file is loaded."""
    return [*card(170, 420, 900, 220, need_bind="!kfl.progress"),
            label(W // 2, 495, "Load a save file to begin", scale=7, align="center", need_bind="!kfl.progress")]


# the "?" on a locked mission's star: lifts the glyph by this much to sit on the star's middle
# (measured on a headless shot, 0.14.0: 16 left it 4 px high)
QMARK_UP = 12


def mission_rows(prefix, x, y, w, dy, scale=5, gate=None, counts=False):
    """The stage's missions: "Clear the stage" and the 4 custom ones (star icons by state). With
    counts, an open mission shows how far it is in this run at the right ("2/5", module <key>.count)."""
    out = []
    g = {"need_bind": gate} if gate else {}
    size = min(48, dy - 4)
    for m in range(5):
        key = f"{prefix}m{m}"
        yy = y + m * dy
        out += [
            icon(x, yy, size, ART["star"], tint_bind=key, tint_colors=STAR_TINTS, **g, **only(key, 0, 2)),
            icon(x, yy, size, ART["star"], scale_bind=f"kfl.anim.tw{m % 4}", **g, **only(key, 2)),
            label(x + size // 2, yy + size // 2 - QMARK_UP, "?", scale=5, color=WHITE, align="center", **g, **only(key, 0)),
            label(x + size + 18, yy + 6, bind=f"{key}.text", scale=scale, color=INK, wrap_width=w - (230 if counts else 80),
                  max_lines=1,
                  fit_text=True, text_min_scale=3, **g, **only(key, 1, 2)),
            label(x + size + 18, yy + 6, bind=f"{key}.text", scale=scale, color=FAINT, **g, **only(key, 0)),
        ]
        if counts and m > 0:
            out.append(label(x + w, yy + 6, bind=f"{key}.count", scale=scale, color=PINK, align="right", **g,
                             **only(key, 1)))
        if m < 4:
            out.append({"type": "rect", "rect": [x, yy + dy - 5, w, 3], "bg": "#FFEADFD2", "color": "#FFEADFD2", "frame": 0,
                        **g, **only(key, -1, 2)})
    return out


def hidden_dees(prefix, x, y, size=64, dx=74, gate=None):
    out = []
    g = {"need_bind": gate} if gate else {}
    for k in range(5):
        key = f"{prefix}h{k}"
        out.append(icon(x + k * dx, y, size, ART["dee"], tint_bind=key, tint_colors=["#00FFFFFF", "#60FFFFFF", WHITE],
                        **g, **only(key, 1, 2)))
    return out


# ---- pages ----

def page_now():
    w = header("now")
    # Star Coins and Rare Stones
    w += slide([box(760, 176, 250, 80, 40, WHITE), bob(icon(774, 184, 64, ART["coin"]), 0),
                hop(value(850, 198, "kfl.coins", scale=7), "coins"),
                box(1030, 176, 170, 80, 40, WHITE), bob(icon(1042, 184, 64, ART["stone"]), 2),
                hop(value(1118, 198, "kfl.stones", scale=7), "stones")], 0)
    ok = {"need_bind": "kfl.now.ok"}
    # the stage
    w += slide(card(40, 176, 700, 210, **ok) + [
          {"type": "image", "rect": [400, 228, 330, 140], "src_bind": "kfl.now.world_pic", **ok},
          label(80, 206, bind="kfl.now.world_name", scale=4, color=GREY, **ok),
          label(560, 200, bind="kfl.now.mode", scale=3, color=PINK, **ok),
          label(80, 250, bind="kfl.now.stage_name", scale=7, wrap_width=620, max_lines=1, fit_text=True,
                text_min_scale=4, **ok),
          icon(80, 316, 44, ART["coin"], **ok), label(132, 324, "Best", scale=4, color=GREY, **ok),
          value(210, 320, "kfl.now.best", scale=5, **ok)], 1)
    # Waddle Dees in the stage
    w += slide(card(40, 410, 1160, 150, **ok) + [
          sway(icon(70, 432, 100, ART["group"], **ok), 0),
          label(190, 436, "WADDLE DEES IN THIS STAGE", scale=4, color=GREY, **ok),
          value(190, 476, "kfl.now.dees", scale=8, max_bind="kfl.now.dees_max", max_sep=" / ", **ok),
          label(640, 436, "HIDDEN", scale=4, color=GREY, **only("kfl.now.hidden", 1, 5)),
          *hidden_dees("kfl.now.", 640, 470, gate="kfl.now.ok")], 2)
    # missions
    w += slide(card(40, 586, 1160, 440, **ok) + [label(80, 610, "MISSIONS", scale=4, color=GREY, **ok)] +
               mission_rows("kfl.now.", 80, 660, 1080, 72, scale=6, gate="kfl.now.ok", counts=True), 3)
    # no story stage picked
    w += slide(card(140, 420, 960, 240, need_bind="!kfl.now.ok") + [
          label(W // 2, 470, "No stage picked yet", scale=7, align="center", need_bind="!kfl.now.ok"),
          label(W // 2, 560, "Pick a stage on the world map and it shows up here.", scale=4, color=GREY,
                align="center", need_bind="!kfl.now.ok")], 1)
    # a diagnostic while the live values are missing in a stage (module kfl.live.step, 0 otherwise):
    # 1 no SceneChangeCtrl found, 2 its Modules unreadable, 3.<n> the missions (kfl_live.h Failure),
    # then "(seen/turned down)" from the scene finder's last whole pass
    w.append(label(24, 1036, bind="kfl.live.why", scale=2, color=INK, **only("kfl.live.step", 1, 99)))
    w.append(label(24, 1058, bind="kfl.live.mods", scale=2, color=INK, **only("kfl.live.step", 1, 99)))
    return w + waiting()


def page_stages():
    w = header("stages")
    # worlds 1..6
    worlds = []
    for k in range(1, 7):
        x = 40 + (k - 1) * 196
        is_open = {"need_bind": f"kfl.w{k}.open"}
        # worlds not reached yet are left out entirely (no spoilers)
        worlds += [box(x, 168, 180, 96, 30, PINK, **only("kfl.sel.world", k), **is_open),
              box(x, 168, 180, 96, 30, WHITE, hide_bind="kfl.sel.world", hide_eq=k, **is_open),
              label(x + 90, 176, f"World {k}", scale=4, align="center", color=INK, hide_bind="kfl.sel.world",
                    hide_eq=k, **is_open),
              label(x + 90, 176, f"World {k}", scale=4, align="center", color=WHITE, **only("kfl.sel.world", k), **is_open),
              label(x + 90, 220, bind=f"kfl.w{k}.dees", scale=4, align="center", color=GREY,
                    hide_bind="kfl.sel.world", hide_eq=k, **is_open),
              label(x + 90, 220, bind=f"kfl.w{k}.dees", scale=4, align="center", color=WHITE,
                    **only("kfl.sel.world", k), **is_open),
              tap([x, 168, 180, 96], f"world_{k}", **is_open)]
    w += slide(worlds, 0)
    # the world's stages
    rows = card(40, 284, 1160, 486) + [label(80, 304, bind="kfl.sel.world_name", scale=6),
                                       {"type": "image", "rect": [880, 290, 300, 110], "src_bind": "kfl.sel.world_pic"}]
    for r in range(6):
        y = 370 + r * 66
        row = f"kfl.row{r}."
        show = {"need_bind": row + "show"}
        rows += [box(60, y, 1120, 60, 30, "#FFFFE3EE", **only(row + "sel", 1)),
              icon(76, y + 6, 48, ART["star"], tint_bind=row + "state",
                   tint_colors=STAR_TINTS, **show),
              label(140, y + 14, bind=row + "name", scale=5, wrap_width=560, max_lines=1, fit_text=True,
                    text_min_scale=3, **show),
              icon(730, y + 4, 52, ART["dee"], **show),
              label(790, y + 14, bind=row + "dees", scale=5, **show),
              icon(940, y + 6, 48, ART["star"], **show),
              label(996, y + 14, bind=row + "missions", scale=5, **show),
              tap([60, y, 1120, 60], f"stage_{r + 1}", **show)]
    w += slide(rows, 1)
    # the picked stage's missions
    w += slide(card(40, 790, 1160, 260) + [label(80, 806, bind="kfl.sd.stage_name", scale=4, color=GREY),
                                           *hidden_dees("kfl.sd.", 820, 800, size=40, dx=46)] +
               mission_rows("kfl.sd.", 80, 846, 1080, 40, scale=4), 2)
    return w + waiting()


def page_collection():
    w = header("collection")
    w += slide(card(40, 176, 1160, 150) + [
          bob(icon(76, 200, 100, ART["coin"]), 0), label(196, 206, "STAR COINS", scale=4, color=GREY),
          hop(value(196, 246, "kfl.coins", scale=8), "coins"),
          bob(icon(620, 200, 100, ART["stone"]), 2), label(740, 206, "RARE STONES", scale=4, color=GREY),
          hop(value(740, 246, "kfl.stones", scale=8), "stones")], 0)
    # copy abilities
    abil = card(40, 350, 1160, 190) + [
        label(80, 370, "COPY ABILITIES", scale=4, color=GREY),
        hop(value(1160, 366, "kfl.col.abilities", scale=5, max=len(ABILITIES), max_sep=" / ", align="right"),
            "col.abilities")]
    for k, name in enumerate(ABILITIES):
        key = f"kfl.col.ab{k}"
        abil.append(icon(70 + k * 92, 420, 88, ability_icon(name), tint_bind=key, tint_colors=["#50303040", WHITE]))
    w += slide(abil, 1)
    # evolutions
    evo = card(40, 564, 1160, 270) + [
        label(80, 584, "EVOLUTIONS", scale=4, color=GREY),
        hop(value(1160, 580, "kfl.col.evolved", scale=5, max=len(EVOLUTIONS), max_sep=" / ", align="right"),
            "col.evolved")]
    for k, name in enumerate(EVOLUTIONS):
        key = f"kfl.col.evo{k}"
        x, y = 70 + (k % 12) * 92, 630 + (k // 12) * 96
        evo.append(icon(x, y, 88, ability_icon(name), tint_bind=key, tint_colors=["#50303040", "#C0FFFFFF", WHITE]))
    evo += [label(1100, 594, "TAP FOR DETAILS  >", scale=3, color=PINK, align="right")]
    w += slide(evo, 2)
    w += [tap([40, 350, 1160, 484], "open_abilities")]
    # figures, Treasure Roads, blueprints
    tiles = [("FIGURES", "kfl.col.figures", "kfl.col.figures_total"),
             ("TREASURE ROADS", "kfl.col.roads", "kfl.col.roads_total"),
             ("BLUEPRINTS", "kfl.col.blueprints", None)]
    for i, (title, bind, total) in enumerate(tiles):
        x = 40 + i * 393
        tile = card(x, 858, 374, 190) + [
            label(x + 36, 878, title, scale=4, color=GREY),
            hop(value(x + 36, 920, bind, scale=8, **({"max_bind": total} if total else {"max": len(EVOLUTIONS)}),
                      max_sep=" / "), bind[4:]),
            {"type": "bar", "rect": [x + 36, 1000, 302, 22], "bind": bind,
             **({"max_bind": total} if total else {"max": len(EVOLUTIONS)}), "color": PINK, "bg": "#FFEDE3F2",
             "frame": 0}]
        if i < 2:
            tile += [label(x + 338, 924, ">", scale=8, color=PINK, align="right")]
        w += slide(tile, 3 + i)
        if i < 2:
            w += [tap([x, 858, 374, 190], ["open_figures", "open_roads"][i])]
    return w + waiting()


def page_town():
    w = header("town")
    w += slide(card(40, 176, 1160, 250) + [
          label(80, 200, "WADDLE DEES RESCUED", scale=4, color=GREY),
          sway(icon(80, 246, 88, ART["dee"]), 1),
          hop(value(184, 252, "kfl.town.dees", scale=9, max_bind="kfl.town.dees_max", max_sep=" / "), "town.dees"),
          sway({"type": "image", "rect": [960, 200, 200, 150], "src": ART["group"]}, 3),
          label(80, 352, "TOWN LEVEL", scale=4, color=GREY), value(300, 348, "kfl.town.level", scale=5),
          {"type": "bar", "rect": [480, 360, 440, 26], "bind": "kfl.town.dees", "max_bind": "kfl.town.dees_max",
           "color": PINK, "bg": "#FFEDE3F2", "frame": 0}], 0)
    w += slide([label(50, 450, "PLACES IN TOWN", scale=4, color=GREY)])
    places = [[], []]
    for k in range(8):
        x, y = 40 + (k % 4) * 296, 500 + (k // 4) * 186
        key = f"kfl.town.f{k}"
        name = PLACE_ICONS[k]
        src = ability_icon(name) if name else {1: ART["coin"], 2: ART["dee"], 5: ART["cage"]}.get(k, ART["star"])
        places[k // 4] += [box(x, y + 6, 276, 166, 28, SHADOW), box(x, y, 276, 166, 28, WHITE),
              box(x + 6, y + 6, 264, 154, 22, CREAM, **only(key, 1)),
              box(x + 6, y + 6, 264, 154, 22, "#FFEEE9F3", **only(key, 0)),
              sway(icon(x + 102, y + 14, 72, src, tint_bind=key, tint_colors=["#40303040", WHITE]), k),
              label(x + 138, y + 92, bind=key + ".name", scale=4, align="center", wrap_width=250, max_lines=2,
                    color=INK, **only(key, 1)),
              label(x + 138, y + 100, bind=key + ".name", scale=4, align="center", color=FAINT, **only(key, 0))]
    w += slide(places[0], 1) + slide(places[1], 2)
    w += slide(card(40, 884, 1160, 140) + [
          label(80, 906, "WADDLE LIVE! LEVEL", scale=4, color=GREY), value(80, 950, "kfl.town.live", scale=7),
          label(640, 906, "SPENT AT THE CAFE", scale=4, color=GREY), bob(icon(640, 946, 56, ART["coin"]), 1),
          value(710, 950, "kfl.town.cafe", scale=7)], 3)
    return w + waiting()


# ---- collection detail pages ----

def enum_list(name):
    """An enum order from native/modules/kfl_enums.h (generated from the save's table keys)."""
    text = open(os.path.join(ROOT, "native", "modules", "kfl_enums.h"), encoding="utf-8").read()
    body = text.split(f" {name}{{", 1)[1].split("};", 1)[0]
    return [t.strip().strip('"') for t in body.split(",") if t.strip()]


# the shop's family order (TownAbilityRoomData NewPerformanceOrder), each with its evolutions
FAMILIES = ["Sword", "Cutter", "Fire", "Crash", "Hammer", "Ranger", "Bomb", "Tornado", "Drill", "Sleep", "Needle", "Ice"]
FAMILY_OF = {"TimeCrash": "Crash", "DeepSleep": "Sleep", "DededeHammer": "Hammer", "ToyHammer": "Hammer",
             "RockHammer": "Hammer", "GigantSword": "Sword", "MetaSword": "Sword", "MorphoSword": "Sword"}
STATE_TINTS = ["#60303040", "#C0FFFFFF", WHITE]  # not found (dark), blueprint, yours


def back_button():
    return [box(40, 172, 200, 54, 27, WHITE), label(140, 182, "< BACK", scale=4, align="center", color=PINK),
            tap([40, 172, 200, 54], "tab_collection")]


def page_abilities():
    w = header("collection", sub=True) + back_button()
    subs = enum_list("SubKinds")
    fam = {f: [] for f in FAMILIES}
    for i, n in enumerate(subs):
        if i == 0:
            continue
        base = FAMILY_OF.get(n) or next((f for f in FAMILIES if n.endswith(f)), None)
        fam[base].append((i, n))
    w += card(40, 236, 700, 816)
    for k, f in enumerate(FAMILIES):
        col, row = k // 6, k % 6
        x0, y0 = 66 + col * 340, 256 + row * 132
        for j, (i, n) in enumerate(fam[f]):
            x = x0 + j * 80
            key = f"kfl.ab.s{i}"
            w += [box(x - 4, y0 - 4, 84, 84, 20, "#FFFFE3EE", **only("kfl.ab.sel", i)),
                  icon(x, y0, 76, ability_icon(n), tint_bind=key, tint_colors=STATE_TINTS),
                  tap([x - 4, y0 - 4, 84, 84], "ability", payload=str(i))]
    # the picked ability, as in Waddle Dee's Weapons Shop
    w += card(760, 236, 440, 816)
    pick = {"hide_bind": "kfl.ab.sel", "hide_eq": 0}
    known = {"need_bind": "kfl.ab.known"}
    w += [label(980, 560, "Tap an ability", scale=5, align="center", color=GREY, **only("kfl.ab.sel", 0)),
          bob({"type": "image", "rect": [880, 262, 200, 200], "src_bind": "kfl.ab.icon", "tint": WHITE, **known}, 0),
          {"type": "image", "rect": [880, 262, 200, 200], "src_bind": "kfl.ab.icon", "tint": "#60303040",
           "need_bind": "!kfl.ab.known", **pick},
          label(980, 480, bind="kfl.ab.name", scale=6, align="center", wrap_width=400, max_lines=1, fit_text=True,
                text_min_scale=4, **pick)]
    for r, (title, prefix) in enumerate([("POWER", "kfl.ab.atk"), ("RAPID-FIRE", "kfl.ab.rap")]):
        y = 560 + r * 84
        w += [label(790, y + 12, title, scale=4, color=GREY, **known)]
        for k in range(5):
            # the shop's own star shape, coloured by the module: 0 empty, 1 half, 2 full
            for n, fill in enumerate(("empty", "half", "full")):
                star = icon(980 + k * 42, y, 40, f"{K}gen/star/{fill}", **only(f"{prefix}{k}", n), **known)
                if fill == "full":
                    star["scale_bind"] = f"kfl.anim.tw{(k + r) % 4}"
                w.append(star)
    w += [label(790, 740, bind="kfl.ab.detail", scale=4, color=INK, wrap_width=380, max_lines=8, **known),
          label(980, 640, "Not found yet", scale=4, align="center", color=FAINT, need_bind="!kfl.ab.known", **pick)]
    return w


def page_figures():
    w = header("collection", sub=True) + back_button()
    w += [value(1200, 176, "kfl.col.figures", scale=6, max_bind="kfl.col.figures_total", max_sep=" / ",
                align="right")]
    w += card(40, 236, 1160, 816)
    rep = {"repeat": 256, "repeat_bind": "kfl.fig.count", "repeat_cols": 8, "repeat_dx": 143, "repeat_row_dy": 176,
           "scroll": "figs"}
    f = "kfl.fig{i}."
    # a figure not found yet is only the game's question mark, named "???"
    w += [{"type": "image", "rect": [76, 256, 116, 116], "src_bind": f + "img", **rep},
          label(134, 378, bind=f + "name", scale=2, align="center", color=INK, wrap_width=136, max_lines=2, **rep)]
    scroll = {"id": "figs", "rect": [56, 250, 1128, 790], "count_bind": "kfl.fig.count", "cols": 8, "row_h": 176,
              "pad": 20, "bar": "#FFF27BA8", "bar_w": 6}
    return w, [scroll]


def page_roads():
    w = header("collection", sub=True) + back_button()
    w += [value(1200, 176, "kfl.col.roads", scale=6, max_bind="kfl.col.roads_total", max_sep=" / ", align="right")]
    w += card(40, 236, 1160, 816)
    rep = {"repeat": 64, "repeat_bind": "kfl.road.count", "repeat_dy": 72, "scroll": "roads"}
    r = "kfl.road{i}."
    head = {"hide_bind": r + "kind", "keep_min": 0, "keep_max": 0}
    road = {"hide_bind": r + "kind", "keep_min": 1, "keep_max": 1}
    w += [label(80, 268, bind=r + "text", scale=6, color=PINK, **head, **rep),
          icon(84, 262, 48, ART["star"], tint_bind=r + "state", tint_colors=STAR_TINTS, **road, **rep),
          label(150, 270, bind=r + "text", scale=5, color=INK, wrap_width=560, max_lines=1, fit_text=True,
                text_min_scale=3, **road, **rep),
          label(730, 280, bind=r + "sub", scale=3, color=GREY, wrap_width=260, max_lines=1, **road, **rep),
          label(1160, 274, bind=r + "time", scale=4, color=INK, align="right", **road, **rep)]
    scroll = {"id": "roads", "rect": [56, 250, 1128, 790], "count_bind": "kfl.road.count", "row_h": 72, "pad": 20,
              "bar": "#FFF27BA8", "bar_w": 6}
    return w, [scroll]


# every page, numbered for the module's kfl.ui.page (1 = TOWN, shown first; 2 = NOW): tabs, swipes
# and the detail pages go through the module, so it knows which page is shown and since when
PAGES = ["town", "now", "stages", "collection", "abilities", "figures", "roads"]


def actions():
    a = {}
    for pid, _ in TABS:
        a["tab_" + pid] = {"kind": "module", "action": "go", "argument": PAGES.index(pid) + 1}
    for k in range(1, 7):
        a[f"world_{k}"] = {"kind": "module", "action": "world", "argument": k}
        a[f"stage_{k}"] = {"kind": "module", "action": "stage", "argument": k}
    a["ability"] = {"kind": "module", "action": "ability", "argument": "$payload"}
    for pid in ("abilities", "figures", "roads"):
        a["open_" + pid] = {"kind": "module", "action": "go", "argument": PAGES.index(pid) + 1}
    return a


def manifest():
    # TOWN first: the page shown when the game starts (the tab order stays as in TABS)
    pages = [{"id": "town", "title": "Town", "widgets": page_town()},
             {"id": "now", "title": "Now", "widgets": page_now()},
             {"id": "stages", "title": "Stages", "widgets": page_stages()},
             {"id": "collection", "title": "Collection", "widgets": page_collection()}]
    figs, figs_scroll = page_figures()
    roads, roads_scroll = page_roads()
    order = [p for p, _ in TABS]
    for p in pages:  # swipe between the tabs, in tab order
        i = order.index(p["id"])
        swipe = tap([0, 140, W, H - 140], None)
        if i + 1 < len(order):
            swipe["on_swipe_left"] = "tab_" + order[i + 1]
        if i > 0:
            swipe["on_swipe_right"] = "tab_" + order[i - 1]
        p["widgets"].insert(1, swipe)
    # the collection's detail pages (no swipe: the lists scroll)
    pages += [{"id": "abilities", "title": "Copy Abilities", "widgets": page_abilities()},
              {"id": "figures", "title": "Figures", "widgets": figs, "scrolls": figs_scroll},
              {"id": "roads", "title": "Treasure Roads", "widgets": roads, "scrolls": roads_scroll}]
    return {
        "format": 1,
        "title_id": "01004D300C5AE000",
        "name": "Kirby and the Forgotten Land",
        "min_runtime": 22,
        "requires_module": True,
        "module": {"abi": 1, "build_ids": ["A6CE40DC3AEDB1BECACD2F1FF4515307C7F2E630000000000000000000000000"]},
        "canvas_w": W,
        "canvas_h": H,
        "background": "#FF7FCDF2",
        "font": "file:kfl_font.txt",
        "font_atlas": f"{K}font/{FONT_SPEC}",
        "_note": "Generated by tools/kirby-forgotten-land/gen_manifest.py.",
        "preload": [ART["coin"], ART["stone"], ART["star"], ART["dee"], f"{K}gen/sky/{W}/{H}"],
        "actions": actions(),
        "pages": pages,
        # kfl.ui.page (module): the page to show; the module also switches to NOW on entering a stage and
        # to TOWN on entering the town
        "page_binds": [{"point": "kfl.ui.page", "equals": PAGES.index(p["id"]) + 1,
                        "when_equal": {"page": p["id"], "transition": "none"}} for p in pages],
    }


FONT_TXT = ("# Game font for the companion pages: <font>[:<cap height px>]. The module builds it from the\n"
            "# player's own romfs at runtime; nothing is shipped.\n" + FONT_SPEC + "\n")


def outputs(out):
    """The files this script makes: the manifest and kfl_font.txt beside it."""
    return {out: json.dumps(localize(manifest(), "kirby-forgotten-land", fit=True), indent=1) + "\n",
            os.path.join(os.path.dirname(out), "kfl_font.txt"): FONT_TXT}


def main():
    if sys.argv[1:] == ["--check"]:
        stale = []
        for path, text in outputs(OUT).items():
            try:
                with open(path, encoding="utf-8", newline="") as f:
                    if f.read() != text:
                        stale.append(path)
            except OSError:
                stale.append(path)
        for path in stale:
            print("out of date:", os.path.normpath(path))
        sys.exit(1 if stale else 0)
    out = sys.argv[1] if len(sys.argv) > 1 else OUT
    for path, text in outputs(out).items():
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    print(os.path.normpath(out))


if __name__ == "__main__":
    main()
