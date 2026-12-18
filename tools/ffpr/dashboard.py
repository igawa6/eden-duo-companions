# SPDX-FileCopyrightText: Copyright 2026 SeverusQT
# SPDX-License-Identifier: GPL-3.0-or-later
"""Shared Peanuts Native dashboard for the FFI-V Pixel Remaster companions.

Every page shares one frame (chrome): a header with the area, the game's
title and the HUD's name, a row of seven tabs, a footer with gil, play time,
battles and EXP, and a bottom row of read-only chips and companion switches.
The pages: HUD, Party, Map (the minimap or world map with the eased player
marker and the landmarks; in battle the same panel lists every enemy),
Stats, Enemies, History and Options. The module publishes every value; the
names are documented in extras.h. The pictures (icons, frames, scrollwork)
are the companion's own, drawn in ui_art.h and handed over by the module as
one atlas.

Themes: a widget's colours are fixed, so every panel exists once per theme and
is shown only while the published "theme" number equals its own. All themes
are dark with light text, so the text widgets are shared. The Battle HUD theme
also gets the gold ornaments (outer frame, scrollwork, title shadow).
"""

CANVAS_W, CANVAS_H = 1240, 1080
INK = "#FFF5F6FF"
MUTED = "#FFABB6CC"
TRACK = "#FF36465C"
GOOD = "#FF65D9AB"
WARN = "#FFFFC857"
BAD = "#FFFF6B6B"
MANA = "#FF8FC7FF"
PLACE, EXIT, GATE, UNVISITED = "#FFFFD84A", "#FF5BE0FF", "#FFE08BFF", "#FF8A93A6"
VEHICLE = "#FFFFFFFF"
# Shared in every theme: section titles and footer labels, the game title and its
# shadow, the reticle's tint, and an alpha-black well that darkens any panel.
GOLD_LABEL = "#FFE6C77F"
TITLE_GOLD = "#FFEBCF7E"
TITLE_SHADOW = "#FF4A3410"
RETICLE = "#FFDD7771"
TILE = "#59000000"
ENEMY_SLOTS, LANDMARK_SLOTS, VEHICLE_SLOTS = 9, 24, 6
# The pages' own content sits between the tabs (y 76..120) and the footer (y 856).
TOP, BOTTOM = 136, 846
MAP = (40, TOP, 704)

# name, canvas, panel, raised panel, target highlight, frame width, frame colour.
# The count must equal ThemeCount in extras.h.
THEMES = [
    ("Midnight", "#FF111927", "#FF202D41", "#FF2B3B55", "#FF3A5E96", 1, "#FFC8D2E6"),
    ("Classic", "#FF00001C", "#FF101E8C", "#FF1B30B0", "#FF4868E0", 3, "#FFE8E8F0"),
    ("Black", "#FF000000", "#FF0D0D10", "#FF1A1A20", "#FF2A3F66", 1, "#FF34343C"),
    ("Crystal", "#FF140F24", "#FF251A40", "#FF34255A", "#FF2C6C78", 2, "#FF6C58A8"),
    # one per game: navy and gold, rose, teal crystal, lunar indigo, sky and amber
    ("Light", "#FF080E2C", "#FF142258", "#FF1E3278", "#FF8A6A1E", 2, "#FFD8B450"),
    ("Rose", "#FF1A0A10", "#FF331420", "#FF4A1C2E", "#FF8A2E4A", 2, "#FFC86080"),
    ("Tower", "#FF06181A", "#FF0E2C30", "#FF164046", "#FF1E7A70", 2, "#FF58C8B8"),
    ("Lunar", "#FF0C0C1E", "#FF1A1A3A", "#FF262654", "#FF5A5AA8", 1, "#FFB8B8E0"),
    ("Wind", "#FF081A22", "#FF10303E", "#FF184456", "#FF8A5E1E", 2, "#FFE0A850"),
    # dark navy panels with gold borders, the look of the 3.0 HUD
    ("Battle HUD", "#FF0B1428", "#FF17325E", "#FF1F4072", "#FF8C6A2C", 2, "#FFC9A253"),
]
HUD_THEME = 9
# The theme each game starts on until the player picks another: the Battle HUD
# for all five. A theme saved by the player is kept.
GAME_THEME = {"I": HUD_THEME, "II": HUD_THEME, "III": HUD_THEME, "IV": HUD_THEME, "V": HUD_THEME}
# The tabs, in order (also the swipe order): page id, tab text, action, tab icon.
# The first tab reads BATTLE in a fight and FIELD outside one.
PAGES = (("hud", None, "show_hud", "sword"), ("party", "Party", "show_party", "figure"),
         ("field", "Map", "show_field", "map"), ("items", "Items", "show_items", "pouch"),
         ("log", "Enemies", "show_log", "horned"), ("history", "History", "show_history", "scroll"),
         ("options", "Options", "show_options", "gear"))
# The Items tab (and the bottom row's ITEMS cell) where the module reads the item
# list (items.on); where it does not, the same tab is STATS. The session stats
# page is no tab of its own: it stays one tap away on OPTIONS, and it swipes
# like the Items page.
ITEMS_TAB = 3
STATS_PAGE = ("stats", "Stats", "show_stats", "bars")
# Totals kept between sessions: saved switch -> the value the module publishes.
LIFETIME = {"life_battles": "life.battles", "life_defeated": "life.defeated",
            "life_dealt": "life.dealt", "life_minutes": "life.minutes"}
LOG_SLOTS, HISTORY_SLOTS, TRAIL_SLOTS = 14, 4, 6
# the pages that show the map picture (opened without a fade)
MAP_PAGES = ("hud", "field")
BACKGROUND = THEMES[HUD_THEME][1]
CANVAS, PANEL, RAISED, TARGET = 1, 2, 3, 4

# The module's picture atlas: where each picture sits (x, y, width, height). This
# must equal ui_cells in native/modules/ffpr/ui_art.h (build_all.py checks it;
# tools/ffpr/make_ui_art.py --dict prints it).
ATLAS_KEY, ATLAS_SIDE = "module:ffpr:ui:atlas", 256
ATLAS = {
    "el_fire": (196, 52, 10, 10), "el_ice": (220, 52, 10, 10), "el_lightning": (232, 52, 10, 10),
    "el_earth": (184, 52, 10, 10), "el_poison": (244, 52, 10, 10), "el_holy": (208, 52, 10, 10),
    "el_water": (2, 74, 10, 10), "el_wind": (14, 74, 10, 10), "el_dark": (172, 52, 10, 10),
    "st_ok": (230, 74, 10, 10), "st_sleep": (14, 86, 10, 10), "st_poison": (242, 74, 10, 10),
    "st_ko": (218, 74, 10, 10), "st_haste": (206, 74, 10, 10), "st_protect": (2, 86, 10, 10),
    "st_ailment": (194, 74, 10, 10), "coin": (148, 52, 10, 10), "clock": (136, 52, 10, 10),
    "swords": (50, 86, 10, 10), "star": (26, 86, 10, 10), "sword": (38, 86, 10, 10),
    "figure": (50, 74, 10, 10), "map": (86, 74, 10, 10), "pouch": (134, 74, 10, 10),
    "bars": (112, 52, 10, 10), "horned": (74, 74, 10, 10), "scroll": (170, 74, 10, 10),
    "gear": (62, 74, 10, 10), "sparkle": (182, 74, 10, 10), "noescape": (98, 74, 10, 10),
    "eye": (26, 74, 10, 10), "palette": (110, 74, 10, 10), "bottle": (124, 52, 10, 10),
    "phial": (122, 74, 10, 10), "feather": (38, 74, 10, 10), "school_white": (158, 74, 10, 10),
    "school_black": (146, 74, 10, 10), "pin": (62, 86, 7, 10), "crest_small": (160, 52, 10, 10),
    "reticle": (78, 2, 21, 21), "frame_plain": (52, 2, 24, 24), "frame_ornate": (2, 2, 48, 48),
    "wing_l": (24, 52, 42, 18), "wing_r": (68, 52, 42, 18), "divider": (71, 86, 32, 6),
    "em_crest": (123, 2, 20, 20), "em_warrior": (233, 2, 20, 20), "em_thief": (211, 2, 20, 20),
    "em_monk": (145, 2, 20, 20), "em_redmage": (167, 2, 20, 20), "em_whitemage": (2, 52, 20, 20),
    "em_blackmage": (101, 2, 20, 20), "em_rim": (189, 2, 20, 20),
}
# 9-slice insets of the frames, in atlas pixels (the frames are stored at twice
# their design size, so the corners keep the 2 px look of the 2x icons).
SLICES = {"frame_plain": 8, "frame_ornate": 16}


def label(rect, scale, **bindings):
    return {"type": "label", "rect": rect, "text_scale": scale, "color": INK, **bindings}


def box(rect, color, need):
    """A plain filled box. The runtime outlines every rectangle in its "color"
    (at least 1 px, seen on the device), so the outline is given the fill colour."""
    return {"type": "rect", "rect": rect, "bg": color, "color": color, "frame": 0, "need_bind": need}


def only(theme):
    """Show a widget only while this theme is the chosen one."""
    return {"hide_bind": "theme", "keep_min": theme, "keep_max": theme}


def themed(rect, role, need=None, framed=True):
    """One rectangle per theme in that theme's colour for the given role."""
    widgets = []
    for index, theme in enumerate(THEMES):
        frame = theme[5] if framed and role != CANVAS else 0
        widget = {"type": "rect", "rect": rect, "bg": theme[role], "frame": frame,
                  "color": theme[6] if frame else theme[role], **only(index)}
        if need:
            widget["need_bind"] = need
        widgets.append(widget)
    return widgets


def themed_button(name, rect, action, role=RAISED, need=None):
    gate = {"need_bind": need} if need else {}
    return [{"type": "button", "id": f"{name}_{index}", "rect": rect, "text": "",
             "bg": theme[role], "border": 0, "on_tap": action, **gate, **only(index)}
            for index, theme in enumerate(THEMES)]


def src_rect(name):
    x, y, w, h = ATLAS[name]
    return [x / ATLAS_SIDE, y / ATLAS_SIDE, (x + w) / ATLAS_SIDE, (y + h) / ATLAS_SIDE]


def icon(name, x, y, scale, color="#FFFFFFFF", **gate):
    """One of the module's own pictures at a whole-number scale (nearest sampling
    keeps it crisp). White draws the picture as drawn; another colour tints it."""
    _, _, w, h = ATLAS[name]
    return {"type": "image", "rect": [x, y, w * scale, h * scale], "src": ATLAS_KEY,
            "src_rect": src_rect(name), "fill": "stretch", "color": color, **gate}


def frame_image(name, rect, **gate):
    """A 9-slice frame from the atlas stretched over rect: corners one to one."""
    inset = SLICES[name]
    return {"type": "image", "rect": rect, "src": ATLAS_KEY, "src_rect": src_rect(name),
            "fill": "slice", "slice": [inset] * 4, "color": "#FFFFFFFF", **gate}


def page_actions():
    return [entry[2] for entry in PAGES]


def swipe_targets(page):
    order = [entry[0] for entry in PAGES]
    here = order.index("items" if page == "stats" else page)
    return {"on_swipe_left": PAGES[(here + 1) % len(PAGES)][2],
            "on_swipe_right": PAGES[(here - 1) % len(PAGES)][2]}


def header(roman, page, version):
    """The top of every page: the area, the game's title (gold, with a shadow
    and scrollwork in the Battle HUD theme), the HUD's name and version, and a
    sideways swipe anywhere to the next or previous page."""
    title = f"FINAL FANTASY {roman}"
    # "FINAL FANTASY III" is 408 px at scale 6: it drops to scale 5 to stay between the wings
    fit = {"wrap_width": 360, "max_lines": 1, "fit_text": True, "text_min_scale": 5}
    widgets = themed([0, 0, CANVAS_W, CANVAS_H], CANVAS)
    # Invisible swipe regions sit behind the map and the other controls.
    hit_area = {"type": "rect", "rect": [0, 0, CANVAS_W, CANVAS_H],
                "bg": "#00000000", "color": "#00000000"}
    targets = swipe_targets(page)
    if "show_items" in targets.values():
        widgets.append({**hit_area, **targets, "need_bind": "items.on"})
        fallback = {direction: "show_stats" if action == "show_items" else action
                    for direction, action in targets.items()}
        widgets.append({**hit_area, **fallback, "need_bind": "!items.on"})
    else:
        widgets.append({**hit_area, **targets})
    widgets.append(frame_image("frame_ornate", [4, 4, 1232, 1072], **only(HUD_THEME)))
    widgets += themed([12, 8, 1216, 60], PANEL)
    widgets += [
        label([28, 14, 0, 10], 2, text="AREA", color=GOLD_LABEL),
        label([28, 32, 308, 25], 3, bind_text="hud.area", wrap_width=308, max_lines=1, fit_text=True,
              text_min_scale=2, need_bind="hud.area_show"),
        label([28, 32, 0, 15], 3, text="-", color=MUTED, need_bind="!hud.area_show"),
        icon("wing_l", 348, 20, 2, **only(HUD_THEME)),
        icon("wing_r", 808, 20, 2, **only(HUD_THEME)),
        label([623, 26, 0, 30], 6, text=title, align="center", color=TITLE_SHADOW, **fit,
              **only(HUD_THEME)),
        label([620, 23, 0, 30], 6, text=title, align="center", color=TITLE_GOLD, **fit),
        label([1212, 18, 0, 15], 3, text="BATTLE HUD", align="right", need_bind="battle.active"),
        label([1212, 18, 0, 15], 3, text="FIELD HUD", align="right", need_bind="!battle.active"),
        label([1212, 44, 0, 10], 2, text=f"V{version}", align="right", color=MUTED),
        label([1118, 44, 0, 10], 2, bind_text="party.status", wrap_width=208, max_lines=1,
              align="right", color=MUTED, need_bind="!party.ready",
              hide_bind="module_ready", keep_min=1, keep_max=1),
        label([1118, 44, 0, 10], 2, text="Waiting for reader", align="right", color=MUTED,
              need_bind="!module_ready", hide_bind="module_error", keep_min=0, keep_max=0),
    ]
    return widgets


def tabs(page):
    """Seven tabs at y 76: icon and name; the current page's tab is lit. The
    fourth is ITEMS where the module reads the item list and STATS where it does
    not (two gated copies in one place); it is lit on either page."""
    widgets = []
    for index, entry in enumerate(PAGES):
        x = 12 + index * 174
        variants = [(entry, None)] if index != ITEMS_TAB else [(entry, "items.on"), (STATS_PAGE, "!items.on")]
        for (page_id, title, action, picture), need in variants:
            gate = {"need_bind": need} if need else {}
            lit = page_id == page or (index == ITEMS_TAB and page in (entry[0], STATS_PAGE[0]))
            widgets += themed_button(f"tab_{page_id}", [x, 76, 166, 44], action, TARGET if lit else RAISED, need)
            if lit:
                widgets.append({"type": "rect", "rect": [x, 76, 166, 44], "bg": "#00000000",
                                "color": THEMES[HUD_THEME][6], "frame": 3, **gate, **only(HUD_THEME)})
            widgets.append(icon(picture, x + 12, 88, 2, **gate))
            colour = INK if lit else MUTED
            if title is None:
                widgets += [label([x + 40, 91, 0, 15], 3, text="BATTLE", color=colour, need_bind="battle.active"),
                            label([x + 40, 91, 0, 15], 3, text="FIELD", color=colour, need_bind="!battle.active")]
            else:
                widgets.append(label([x + 40, 91, 0, 15], 3, text=title.upper(), color=colour, **gate))
    return widgets


def footer():
    """Gil, play time, battles this session and EXP, in four cells at y 856."""
    widgets = themed([12, 856, 1216, 52], PANEL)
    cells = (("coin", "GIL", "foot.gil", "foot.gil_show"), ("clock", "TIME", "foot.time", "foot.time_show"),
             ("swords", "BATTLES", None, None))
    for index, (picture, title, key, shown) in enumerate(cells):
        x = 12 + index * 304
        at = x + 50 + len(title) * 12 + 12
        widgets += [icon(picture, x + 12, 867, 3),
                    label([x + 50, 875, 0, 15], 3, text=title, color=GOLD_LABEL)]
        if key:
            widgets += [label([at, 872, 0, 20], 4, bind_text=key, need_bind=shown),
                        label([at, 872, 0, 20], 4, text="-", color=MUTED, need_bind=f"!{shown}")]
        else:
            widgets.append({"type": "value", "rect": [at, 872, 0, 20], "text": "", "text_scale": 4,
                            "color": INK, "bind": "session.battles", "group": True, "group_sep": ","})
    # EXP: in a fight what the enemies defeated so far carry (with Enemy details
    # on), after it the last fight's total; FF II has no EXP and shows the dash
    x = 12 + 3 * 304
    widgets += [
        icon("star", x + 12, 867, 3),
        label([x + 50, 875, 0, 15], 3, text="EXP", color=GOLD_LABEL, need_bind="!foot.exp_last"),
        label([x + 50, 875, 0, 15], 3, text="LAST EXP", color=GOLD_LABEL, need_bind="foot.exp_last"),
        label([x + 98, 872, 198, 20], 4, bind_text="foot.exp", color=GOOD, wrap_width=198, max_lines=1,
              fit_text=True, text_min_scale=3, need_bind="!foot.exp_last"),
        label([x + 158, 872, 138, 20], 4, bind_text="foot.exp", color=GOOD, wrap_width=138, max_lines=1,
              fit_text=True, text_min_scale=3, need_bind="foot.exp_last"),
        label([x + 98, 872, 0, 20], 4, text="-", color=MUTED, need_bind="!foot.exp_show"),
    ]
    return widgets


def bottom_row(page):
    """Seven cells at y 918. The first two are read-only chips (how the fight
    opened, and whether the game bars running); the rest switch the companion
    only: Enemy details, the theme, and three page shortcuts. None of them
    touches the game."""
    widgets = []
    xs = [12 + index * 174 for index in range(7)]
    # 0: how the fight opened
    x = xs[0]
    widgets += themed([x, 918, 166, 66], PANEL)   # flat panels: the chips are not buttons
    widgets += [icon("sparkle", x + 10, 936, 3),
                label([x + 48, 930, 0, 10], 2, text="OPENING", color=GOLD_LABEL),
                label([x + 48, 952, 110, 10], 2, bind_text="chip.opening", wrap_width=110, max_lines=1,
                      fit_text=True, need_bind="chip.opening_show"),
                label([x + 48, 952, 0, 10], 2, text="-", color=MUTED, need_bind="!chip.opening_show")]
    # 1: no escape, only while the game marks the fight so
    x = xs[1]
    widgets += themed([x, 918, 166, 66], PANEL)
    widgets += [icon("noescape", x + 10, 936, 3, need_bind="chip.no_escape"),
                label([x + 48, 930, 0, 10], 2, text="ESCAPE", color=GOLD_LABEL, need_bind="!chip.no_escape"),
                label([x + 48, 944, 0, 15], 3, text="NO ESCAPE", color=BAD, need_bind="chip.no_escape"),
                label([x + 48, 952, 0, 10], 2, text="-", color=MUTED, need_bind="!chip.no_escape")]
    # 2: Enemy details
    x = xs[2]
    widgets += themed_button(f"details_{page}", [x, 918, 166, 66], "toggle_details")
    widgets += [icon("eye", x + 10, 936, 3),
                label([x + 48, 930, 0, 10], 2, text="DETAILS", color=GOLD_LABEL),
                label([x + 48, 950, 0, 15], 3, text="OFF", color=MUTED, need_bind="!@flag:details"),
                label([x + 48, 950, 0, 15], 3, text="ON", color=WARN, need_bind="@flag:details")]
    # 3: the theme, with its name
    x = xs[3]
    widgets += themed_button(f"theme_{page}", [x, 918, 166, 66], "next_theme")
    widgets += [icon("palette", x + 10, 936, 3),
                label([x + 48, 930, 0, 10], 2, text="THEME", color=GOLD_LABEL)]
    widgets += [label([x + 48, 952, 0, 10], 2, text=theme[0].upper(), **only(index))
                for index, theme in enumerate(THEMES)]
    # 4-6: page shortcuts; the middle one is ITEMS or STATS, as the fourth tab
    for x, picture, lines, action, need in ((xs[4], "scroll", ("COMBAT", "LOG"), "show_history", None),
                                            (xs[5], "pouch", ("ITEMS",), "show_items", "items.on"),
                                            (xs[5], "bars", ("STATS",), "show_stats", "!items.on"),
                                            (xs[6], "map", ("FULL", "MAP"), "show_field", None)):
        gate = {"need_bind": need} if need else {}
        widgets += themed_button(f"go_{action}_{x}", [x, 918, 166, 66], action, need=need)
        widgets.append(icon(picture, x + 10, 936, 3, **gate))
        first = 944 if len(lines) == 1 else 932
        widgets += [label([x + 48, first + row * 22, 0, 15], 3, text=text, **gate) for row, text in enumerate(lines)]
    return widgets


def chrome(roman, page, version):
    """Everything every tabbed page shares, drawn first: content goes on top."""
    return header(roman, page, version) + tabs(page) + footer() + bottom_row(page)


def loader_status():
    """The runtime's own message when the companion's reader could not be
    loaded or stopped, at the foot of every page but the screen-off one."""
    return [
        label([40, 1014, 1160, 25], 3, text="Companion loader error", color=WARN,
              need_bind="module_error"),
        label([40, 1042, 1160, 36], 2, bind_text="module_error_message", wrap_width=1160,
              max_lines=2, need_bind="module_error"),
    ]


# ---- the HUD page -------------------------------------------------------------
# Two variants share the page: one for a fight, one for the field. Each variant's
# texts carry a second gate on battle.active (as hide_bind, so their own need_bind
# stays free), which also tells the layout check that the two never draw together.
HUD_TOP = 128
FIGHT = {"hide_bind": "battle.active", "keep_min": 1, "keep_max": 1}
FIELD = {"hide_bind": "battle.active", "keep_min": 0, "keep_max": 0}
ELEMENTS = ("el_fire", "el_ice", "el_lightning", "el_earth", "el_poison", "el_holy", "el_water", "el_wind",
            "el_dark")
# A hint or combat log line in one colour per kind, and the hint's icon.
KINDS = (("info", INK, "sparkle"), ("warn", WARN, "st_ailment"), ("bad", BAD, "st_ko"), ("good", GOOD, "st_ok"),
         ("muted", MUTED, "eye"))
# The reticle over the focus card while the game's cursor is on that enemy.
RETICLE_AT = (288, 244)


def section(rect, title, need=None, variant=None, title_width=0):
    """A panel with its gold title; in the Battle HUD theme an ornate gold frame
    goes over its edge."""
    x, y, _, _ = rect
    gate = {"need_bind": need} if need else {}
    widgets = themed(rect, PANEL, need)
    widgets.append(frame_image("frame_plain", rect, **gate, **only(HUD_THEME)))
    widgets.append(label([x + 12, y + 10, title_width, 15], 3, text=title, color=GOLD_LABEL, **(variant or {})))
    return widgets


def hud_enemies():
    """ENEMIES: the focus card (the enemy under the game's cursor, else the first
    one standing) and the other enemies in rows."""
    widgets = section([12, HUD_TOP, 380, 520], "ENEMIES", "battle.active", FIGHT)
    widgets += themed([20, 164, 364, 244], RAISED, "focus.present", framed=False)
    widgets.append({**box([20, 164, 6, 244], WARN, "focus.targeted"), "pulse": True})
    widgets += [
        label([34, 174, 176, 20], 4, bind_text="focus.name", wrap_width=176, max_lines=1, fit_text=True,
              text_min_scale=3, need_bind="focus.plain_alive", **FIGHT),
        label([34, 174, 176, 20], 4, bind_text="focus.name", wrap_width=176, max_lines=1, fit_text=True,
              text_min_scale=3, color=PLACE, need_bind="focus.boss_alive", **FIGHT),
        {"type": "value", "rect": [372, 178, 0, 15], "text": "", "text_scale": 3, "color": INK, "align": "right",
         "bind": "focus.roll", "max_bind": "focus.max_hp", "max_sep": " / ", "need_bind": "focus.present", **FIGHT},
        label([34, 200, 0, 10], 2, text="TARGET", color=WARN, need_bind="focus.targeted", **FIGHT),
        # the last hit, large: red on the raised card needs the large-text size
        label([372, 197, 0, 20], 4, bind_text="focus.hit", align="right", color=BAD, need_bind="focus.hurt", **FIGHT),
        label([372, 197, 0, 20], 4, bind_text="focus.hit", align="right", color=GOOD, need_bind="focus.healed",
              **FIGHT),
    ]
    widgets += [{"type": "bar", "rect": [34, 220, 338, 12], "bind": "focus.bar", "max_bind": "focus.bar_max",
                 "frame": 0, "bg": TRACK, "color": colour, "need_bind": f"focus.{state}", **FIGHT}
                for state, colour in (("high", GOOD), ("mid", WARN), ("low", BAD))]
    # with Enemy details on: level and stats, weaknesses, resistances, what it carries
    widgets += [
        label([34, 242, 250, 10], 2, bind_text="focus.stats", color=MUTED, wrap_width=250, max_lines=1,
              fit_text=True, text_min_scale=1, need_bind="focus.stats_show", **FIGHT),
        label([34, 266, 0, 10], 2, text="WEAK", color=GOLD_LABEL, need_bind="focus.details", **FIGHT),
        label([100, 266, 0, 10], 2, text="-", color=MUTED, need_bind="focus.weak_none", **FIGHT),
        label([34, 294, 0, 10], 2, text="RESISTS", color=GOLD_LABEL, need_bind="focus.details", **FIGHT),
        label([100, 294, 0, 10], 2, text="-", color=MUTED, need_bind="focus.res_none", **FIGHT),
        label([34, 336, 0, 10], 2, text="CARRIES", color=GOLD_LABEL, need_bind="focus.details", **FIGHT),
        icon("coin", 100, 331, 2, need_bind="focus.details", **FIGHT),
        {"type": "value", "rect": [124, 334, 0, 15], "text": "", "text_scale": 3, "color": INK, "bind": "focus.gil",
         "need_bind": "focus.details", **FIGHT},
        icon("star", 196, 331, 2, need_bind="focus.exp_show", **FIGHT),
        {"type": "value", "rect": [220, 334, 0, 15], "text": "", "text_scale": 3, "color": INK, "bind": "focus.exp",
         "need_bind": "focus.exp_show", **FIGHT},
        label([34, 266, 250, 10], 2, text="ENEMY DETAILS OFF", color=MUTED, need_bind="focus.nodetails", **FIGHT),
        label([34, 362, 338, 36], 2, bind_text="focus.status", color=WARN, wrap_width=338, max_lines=2,
              need_bind="focus.status_show", **FIGHT),
    ]
    # element icons: one picture per element in each slot, shown while the slot
    # holds that element's number (only with details on; the number is 0 otherwise)
    for slot in range(4):
        for number, name in enumerate(ELEMENTS, 1):
            widgets.append(icon(name, 100 + slot * 26, 261, 2, need_bind="battle.active",
                                hide_bind=f"focus.weak.{slot}", keep_min=number, keep_max=number))
            widgets.append(icon(name, 100 + slot * 34, 289, 2, need_bind="battle.active",
                                hide_bind=f"focus.res.{slot}", keep_min=number, keep_max=number))
        for kind, tag in ((1, "1/2"), (2, "NUL"), (3, "ABS")):
            widgets.append(label([110 + slot * 34, 312, 0, 10], 2, text=tag, align="center", color=MUTED,
                                 need_bind="battle.active", hide_bind=f"focus.res_kind.{slot}", keep_min=kind,
                                 keep_max=kind))
    widgets.append({"type": "image", "rect": [*RETICLE_AT, 84, 84], "src_bind": "focus.art",
                    "need_bind": "focus.art_show", **FIGHT})
    widgets.append(icon("reticle", *RETICLE_AT, 4, RETICLE, need_bind="focus.targeted", **FIGHT))
    # the other enemies, in the game's order
    for row in range(8):
        prefix, y = f"foe.{row}", 418 + row * 28
        widgets.append(box([20, y - 1, 4, 20], TITLE_GOLD, f"{prefix}.target"))
        for need, colour in (("plain_alive", INK), ("boss_alive", PLACE), ("down", MUTED)):
            widgets.append(label([30, y, 184, 15], 3, bind_text=f"{prefix}.name", wrap_width=184, max_lines=1,
                                 fit_text=True, text_min_scale=2, color=colour, need_bind=f"{prefix}.{need}",
                                 **FIGHT))
        for need, colour in (("fine", INK), ("low", WARN)):
            widgets.append({"type": "value", "rect": [376, y, 0, 15], "text": "", "text_scale": 3, "color": colour,
                            "align": "right", "bind": f"{prefix}.roll", "max_bind": f"{prefix}.max_hp",
                            "max_sep": " / ", "need_bind": f"{prefix}.{need}", **FIGHT})
            widgets.append({"type": "bar", "rect": [30, y + 17, 346, 4], "bind": f"{prefix}.bar",
                            "max_bind": f"{prefix}.bar_max", "frame": 0, "bg": TRACK,
                            "color": BAD if need == "fine" else WARN, "need_bind": f"{prefix}.{need}", **FIGHT})
        widgets.append(label([376, y + 3, 0, 10], 2, text="DEFEATED", align="right", color=MUTED,
                             need_bind=f"{prefix}.down", **FIGHT))
    return widgets


# The magic panel in a fight. Where the module reads the item list (hud.magic 2)
# QUICK ITEMS takes its top and the magic rows shrink below it; where it does not
# (hud.magic 1) the magic rows fill the panel. hud.magic is 0 outside a fight.
MAGIC = (12, 656, 380, 190)
MAGIC_FULL = {"hide_bind": "hud.magic", "keep_min": 1, "keep_max": 1}
MAGIC_QUICK = {"hide_bind": "hud.magic", "keep_min": 2, "keep_max": 2}
QUICK_CELLS = (20, 686, 88, 76, 92)   # x, y, width, height, pitch of the four item cells
QUICK_SLOTS = 4
COMPACT_TOP = 762                     # the shrunk magic rows: 20 px apart, 16 for five members


def compact_pitch(party_size):
    return 20 if party_size <= 4 else 16


def hud_magic(party_size, charges):
    """SPELL CHARGES (I, III: what is left on each spell level) or MAGIC (the MP
    games): one row per party slot; with the item list, QUICK ITEMS above
    smaller rows."""
    title = "SPELL CHARGES" if charges else "MAGIC"
    widgets = section(list(MAGIC), title, "battle.active", MAGIC_FULL)
    widgets += magic_rows(party_size, charges) + quick_items() + compact_magic_rows(party_size, charges)
    return widgets


def magic_rows(party_size, charges):
    """The magic panel's rows at full size (no item list)."""
    widgets = []
    if charges:
        for slot in range(party_size):
            prefix, y = f"party.{slot}", 694 + slot * 36
            widgets += [icon("crest_small", 22, y, 3, TITLE_GOLD, need_bind=f"{prefix}.present", **MAGIC_FULL),
                        label([58, y + 8, 96, 15], 3, bind_text=f"{prefix}.name", wrap_width=96, max_lines=1,
                              fit_text=True, text_min_scale=2, need_bind=f"{prefix}.present", **MAGIC_FULL),
                        label([160, y + 10, 0, 10], 2, text="NO SPELLS", color=MUTED, need_bind=f"{prefix}.nocast",
                              **MAGIC_FULL)]
            for level in range(8):
                x, key = 158 + level * 28, f"{prefix}.ch.{level}"
                widgets.append({**box([x, y + 2, 26, 26], TILE, f"{key}.max"), **MAGIC_FULL})
                for state, colour in (("left", INK), ("out", MUTED)):
                    widgets.append({"type": "value", "rect": [x + 13, y + 8, 0, 15], "text": "", "text_scale": 3,
                                    "color": colour, "align": "center", "bind": f"{key}.n",
                                    "need_bind": f"{key}.{state}", **MAGIC_FULL})
        return widgets
    pitch, first = (34, 692) if party_size <= 4 else (30, 690)
    for slot in range(party_size):
        prefix, y = f"party.{slot}", first + slot * pitch
        widgets += [
            label([24, y, 180, 15], 3, bind_text=f"{prefix}.name", wrap_width=180, max_lines=1, fit_text=True,
                  text_min_scale=2, need_bind=f"{prefix}.present", **MAGIC_FULL),
            {"type": "value", "rect": [380, y, 0, 15], "text": "MP ", "text_scale": 3, "color": MANA, "align": "right",
             "bind": f"{prefix}.mp_now", "max_bind": f"{prefix}.mp_most", "max_sep": " / ",
             "need_bind": f"{prefix}.mp_bar", **MAGIC_FULL},
            {"type": "bar", "rect": [24, y + 17, 356, 6], "bind": f"{prefix}.mp_now", "max_bind": f"{prefix}.mp_most",
             "frame": 0, "bg": TRACK, "color": MANA, "need_bind": f"{prefix}.mp_bar", **MAGIC_FULL},
        ]
    return widgets


def quick_items():
    """QUICK ITEMS: the first four items in the game's own item order that are
    items rather than weapons or armor, each with its count and name read from
    the game and the companion's own pouch picture. Nothing here can be tapped:
    using an item would control the game."""
    x0, y0, width, height, pitch = QUICK_CELLS
    widgets = [label([24, 666, 0, 15], 3, text="QUICK ITEMS", color=GOLD_LABEL, **MAGIC_QUICK),
               label([170, 670, 0, 10], 2, text="FIRST FOUR, GAME ORDER", color=MUTED, **MAGIC_QUICK)]
    for slot in range(QUICK_SLOTS):
        x, key = x0 + slot * pitch, f"item.{slot}"
        widgets += themed([x, y0, width, height], RAISED, "hud.quick", framed=False)
        widgets += [
            icon("pouch", x + 4, y0 + 4, 3, need_bind=f"{key}.show", **MAGIC_QUICK),
            {"type": "value", "rect": [x + 38, y0 + 12, 0, 15], "text": "x", "text_scale": 3, "color": INK,
             "bind": f"{key}.count", "need_bind": f"{key}.show", **MAGIC_QUICK},
            label([x + 4, y0 + 40, width - 8, 26], 2, bind_text=f"{key}.name", wrap_width=width - 8, max_lines=2,
                  fit_text=True, text_min_scale=1, need_bind=f"{key}.show", **MAGIC_QUICK),
        ]
    widgets.append(label([32, y0 + 30, 0, 15], 3, text="NO ITEMS", color=MUTED, need_bind="item.none", **MAGIC_QUICK))
    return widgets


def compact_magic_rows(party_size, charges):
    """The magic rows under QUICK ITEMS: the same values at text scale 2, 20 px
    apart (16 for FF IV's five members)."""
    widgets, pitch = [], compact_pitch(party_size)
    for slot in range(party_size):
        prefix, y = f"party.{slot}", COMPACT_TOP + slot * pitch
        if charges:
            widgets += [label([24, y + 5, 96, 10], 2, bind_text=f"{prefix}.name", wrap_width=96, max_lines=1,
                              fit_text=True, text_min_scale=1, need_bind=f"{prefix}.present", **MAGIC_QUICK),
                        label([128, y + 5, 0, 10], 2, text="NO SPELLS", color=MUTED, need_bind=f"{prefix}.nocast",
                              **MAGIC_QUICK)]
            for level in range(8):
                x, key = 126 + level * 32, f"{prefix}.ch.{level}"
                widgets.append({**box([x, y + 1, 30, 18], TILE, f"{key}.max"), **MAGIC_QUICK})
                for state, colour in (("left", INK), ("out", MUTED)):
                    widgets.append({"type": "value", "rect": [x + 15, y + 5, 0, 10], "text": "", "text_scale": 2,
                                    "color": colour, "align": "center", "bind": f"{key}.n",
                                    "need_bind": f"{key}.{state}", **MAGIC_QUICK})
            continue
        # one line per member: name, a short MP bar, the MP numbers
        text_y = y + (5 if pitch == 20 else 3)
        widgets += [
            label([24, text_y, 96, 10], 2, bind_text=f"{prefix}.name", wrap_width=96, max_lines=1, fit_text=True,
                  text_min_scale=1, need_bind=f"{prefix}.present", **MAGIC_QUICK),
            {"type": "bar", "rect": [128, text_y + 3, 132, 4], "bind": f"{prefix}.mp_now",
             "max_bind": f"{prefix}.mp_most", "frame": 0, "bg": TRACK, "color": MANA,
             "need_bind": f"{prefix}.mp_bar", **MAGIC_QUICK},
            {"type": "value", "rect": [380, text_y, 0, 10], "text": "MP ", "text_scale": 2, "color": MANA,
             "align": "right", "bind": f"{prefix}.mp_now", "max_bind": f"{prefix}.mp_most", "max_sep": " / ",
             "need_bind": f"{prefix}.mp_bar", **MAGIC_QUICK},
        ]
    return widgets


def hud_fight_map():
    """MINI-MAP in a fight. The module reads no map during a fight (minimap.ready
    is never on then), so the panel says so and shows how the fight stands."""
    widgets = section([402, HUD_TOP, 420, 320], "MINI-MAP:", "battle.active", FIGHT, title_width=108)
    widgets += [
        label([534, 138, 276, 15], 3, bind_text="hud.area", wrap_width=276, max_lines=1, fit_text=True,
              text_min_scale=2, need_bind="hud.area_show", **FIGHT),
        {**box([412, 164, 272, 272], TILE, "battle.active")},
        icon("map", 508, 220, 8, MUTED, need_bind="battle.active"),
        label([548, 324, 0, 10], 2, text="MAP RETURNS AFTER THE FIGHT", align="center", color=MUTED,
              need_bind="!minimap.ready", **FIGHT),
        label([696, 170, 0, 10], 2, text="THIS FIGHT", color=GOLD_LABEL, **FIGHT),
    ]
    rows = (("LEFT", {"bind": "battle.left", "max_bind": "battle.total", "max_sep": " / "}),
            ("TIME", {"bind_text": "battle.clock"}), ("DEALT", {"bind": "battle.dealt"}),
            ("TAKEN", {"bind": "battle.taken"}))
    for index, (title, source) in enumerate(rows):
        y = 200 + index * 58
        widgets.append(label([696, y, 0, 10], 2, text=title, color=MUTED, need_bind="battle.summary_show", **FIGHT))
        if "bind_text" in source:
            widgets.append(label([696, y + 14, 116, 15], 3, wrap_width=116, max_lines=1, fit_text=True,
                                 text_min_scale=2, need_bind="battle.summary_show", **source, **FIGHT))
        else:
            widgets.append({"type": "value", "rect": [696, y + 14, 0, 15], "text": "", "text_scale": 3,
                            "color": INK, "group": True, "group_sep": ",", "need_bind": "battle.summary_show",
                            **source, **FIGHT})
    return widgets


def hint_lines(x, y, pitch, width, variant):
    """Four hint lines, each in its kind's colour with its kind's icon."""
    widgets = [label([x + 28, y, width, 15], 3, text="NOTHING TO POINT OUT", color=MUTED, need_bind="hint.none",
                     **variant)]
    for n in range(4):
        for kind, colour, picture in KINDS:
            gate = {"need_bind": f"hint.{n}.{kind}", **variant}
            widgets.append(icon(picture, x, y + n * pitch - 3, 2, **gate))
            widgets.append(label([x + 28, y + n * pitch, width, 15], 3, bind_text=f"hint.{n}.text", color=colour,
                                 wrap_width=width, max_lines=1, fit_text=True, text_min_scale=2, **gate))
    return widgets


def hud_fight_hints():
    widgets = section([402, 458, 420, 200], "HINTS", "battle.active", FIGHT)
    widgets.append(label([414, 490, 0, 10], 2, text="FROM WHAT THE COMPANION READS", color=MUTED, **FIGHT))
    return widgets + hint_lines(414, 514, 34, 370, FIGHT)


def hud_combat_log():
    widgets = section([402, 668, 420, 178], "COMBAT LOG", "battle.active", FIGHT)
    widgets.append(label([414, 704, 0, 15], 3, text="NO HITS YET", color=MUTED, need_bind="clog.none", **FIGHT))
    for n in range(5):
        for kind, colour, _ in KINDS:
            widgets.append(label([414, 704 + n * 27, 396, 15], 3, bind_text=f"clog.{n}.text", color=colour,
                                 wrap_width=396, max_lines=1, fit_text=True, text_min_scale=2,
                                 need_bind=f"clog.{n}.{kind}", **FIGHT))
    return widgets


# The HUD's party cards. Four members: 168 px apart, the crest at 4x. Five (FF IV):
# 134 px apart, the crest at 3x and smaller lines. Offsets are from the card's top.
HUD_CARD_ROOMY = {"pitch": 168, "tall": 160, "tile": 88, "crest": 4, "text_x": 948, "name": (10, 4),
                  "lvline": 38, "hp": (54, 3), "bar": (74, 10), "magic": 92, "status": 112, "next": 138,
                  "mp_bar": (1060, 152)}
HUD_CARD_TIGHT = {"pitch": 134, "tall": 128, "tile": 68, "crest": 3, "text_x": 926, "name": (8, 3),
                  "lvline": 30, "hp": (46, 3), "bar": (64, 8), "magic": 78, "status": 94, "next": 112,
                  "mp_bar": (1060, 152)}


def hud_card_layout(party_size, has_levels):
    """Where each line of a HUD party card goes: the card dict above. A game
    without levels (FF II) has no level line, so the HP, bar, magic and status
    lines move up into its place and the card keeps no empty row."""
    card = dict(HUD_CARD_ROOMY if party_size <= 4 else HUD_CARD_TIGHT)
    if not has_levels:
        shift = card["hp"][0] - card["lvline"]
        card["hp"] = (card["hp"][0] - shift, card["hp"][1])
        card["bar"] = (card["bar"][0] - shift, card["bar"][1])
        card["magic"] -= shift
        card["status"] -= shift
    return card


def hud_party(party_size, has_levels, charges):
    """PARTY STATUS, on both variants: a crest with the member's first letter
    (job emblems come with the job data), name, level, HP, magic, status, buffs
    and the experience still needed."""
    card = hud_card_layout(party_size, has_levels)
    widgets = section([832, HUD_TOP, 396, 718], "PARTY STATUS")
    tx = card["text_x"]
    for slot in range(party_size):
        prefix, y = f"party.{slot}", 164 + slot * card["pitch"]
        tall, tile = card["tall"], card["tile"]
        present = {"need_bind": f"{prefix}.present"}
        widgets += themed([840, y, 380, tall], RAISED, f"{prefix}.present", framed=False)
        widgets.append({**box([840, y, 6, tall], WARN, f"{prefix}.low"), "pulse": True})
        widgets.append(box([840, y, 6, tall], BAD, f"{prefix}.ko"))
        widgets.append(box([848, y + 8, tile, tile], TILE, f"{prefix}.present"))
        side = 20 * card["crest"]
        cx, cy = 848 + tile // 2, y + 8 + tile // 2
        fallback = {"hide_bind": f"{prefix}.art_show", "keep_min": 0, "keep_max": 0}
        for state, colour in (("ok", TITLE_GOLD), ("low", TITLE_GOLD), ("ko", MUTED)):
            widgets.append(icon("em_crest", cx - side // 2, cy - side // 2, card["crest"], colour,
                                need_bind=f"{prefix}.{state}", **fallback))
        # the letter on the crest: dark on gold, measured against the crest (check_hud)
        letter = 5 if party_size <= 4 else 4
        widgets.append(label([cx, cy - letter * 5 // 2 - 2, 0, 5 * letter], letter, bind_text=f"{prefix}.initial",
                             align="center", color=TITLE_SHADOW, **present, **fallback))
        widgets.append({"type": "image", "rect": [cx - side // 2, cy - side // 2, side, side],
                        "src_bind": f"{prefix}.art", "need_bind": f"{prefix}.art_show"})
        name_y, name_scale = card["name"]
        # the last HP change at the large-text size (red on the raised card needs it)
        hit_y = y + name_y - (20 - 5 * name_scale) // 2
        widgets += [
            label([tx, y + name_y, 1212 - tx - 100, 5 * name_scale], name_scale, bind_text=f"{prefix}.name",
                  wrap_width=1212 - tx - 100, max_lines=1, fit_text=True, text_min_scale=2, **present),
            label([1212, hit_y, 0, 20], 4, bind_text=f"{prefix}.hit", align="right", color=BAD,
                  need_bind=f"{prefix}.hurt"),
            label([1212, hit_y, 0, 20], 4, bind_text=f"{prefix}.hit", align="right", color=GOOD,
                  need_bind=f"{prefix}.healed"),
        ]
        if has_levels:
            widgets.append(label([tx, y + card["lvline"], 260, 10], 2, bind_text=f"{prefix}.lvline", color=MUTED,
                                 wrap_width=260, max_lines=1, fit_text=True, need_bind=f"{prefix}.level_show"))
        hp_y, hp_scale = card["hp"]
        bar_y, bar_h = card["bar"]
        widgets.append(label([tx, hp_y + y + 3, 0, 10], 2, text="HP", color=MUTED, **present))
        # the numbers in ink, amber when low, grey when down (the bar and the strip are red)
        for state, colour in (("ok", INK), ("low", WARN), ("ko", MUTED)):
            widgets += [
                {"type": "value", "rect": [tx + 24, y + hp_y, 0, 15], "text": "", "text_scale": hp_scale,
                 "color": colour, "bind": f"{prefix}.roll", "max_bind": f"{prefix}.max_hp", "max_sep": " / ",
                 "need_bind": f"{prefix}.{state}"},
                {"type": "bar", "rect": [tx, y + bar_y, 1212 - tx, bar_h], "bind": f"{prefix}.bar",
                 "max_bind": f"{prefix}.bar_max", "frame": 0, "bg": TRACK,
                 "color": {"ok": GOOD, "low": WARN, "ko": BAD}[state],
                 "need_bind": f"{prefix}.{state}"},
            ]
        mx, mw = card["mp_bar"]
        widgets += [
            # "Spells 5-3-1" (I, III) or "MP 30 / 45"; the MP games also get a bar
            label([tx, y + card["magic"], 1212 - tx if charges else mx - tx - 8, 10], 2, bind_text=f"{prefix}.mp", color=MANA,
                  wrap_width=1212 - tx if charges else mx - tx - 8, max_lines=1, fit_text=True,
                  text_min_scale=1, need_bind=f"{prefix}.mp_show"),
            {"type": "bar", "rect": [mx, y + card["magic"] + 2, mw, 6], "bind": f"{prefix}.mp_now",
             "max_bind": f"{prefix}.mp_most", "frame": 0, "bg": TRACK, "color": MANA, "need_bind": f"{prefix}.mp_bar"},
            label([tx, y + card["status"], 0, 10], 2, text="STATUS", color=MUTED, **present),
            label([tx + 56, y + card["status"], 0, 10], 2, text="OK", color=GOOD, need_bind=f"{prefix}.status_ok"),
            label([tx + 56, y + card["status"], 1212 - tx - 56, 10], 2, bind_text=f"{prefix}.status", color=WARN,
                  wrap_width=1212 - tx - 56, max_lines=1, fit_text=True, text_min_scale=1,
                  need_bind=f"{prefix}.ailing"),
            # in a fight: the helpful conditions, right-aligned on the last line
            label([1212, y + card["next"], 0, 10], 2, bind_text=f"{prefix}.buffs_short", align="right", color=GOOD,
                  need_bind=f"{prefix}.buffs_show"),
        ]
        if has_levels:
            widgets += [
                label([848, y + card["next"], 0, 10], 2, text="LEVEL UP", color=GOOD, need_bind=f"{prefix}.levelup"),
                {"type": "value", "rect": [848, y + card["next"], 0, 10], "text": "NEXT ", "text_scale": 2,
                 "color": MUTED, "bind": f"{prefix}.next", "group": True, "group_sep": ",",
                 "need_bind": f"{prefix}.next_show"},
            ]
    return widgets


def hud_field_map():
    """The field variant's map: the same picture as the Map page at 500 px, with
    the pin, the places, the vehicles and the trail scaled to it, a tap to zoom,
    and what the map shows beside it."""
    x, y, side = 22, 160, 500
    scale = side / MAP[2]
    cx, cy = x + side // 2, y + side // 2
    widgets = section([12, HUD_TOP, 810, 540], "MINI-MAP:", "!battle.active", FIELD, title_width=108)
    widgets += [
        label([140, 138, 668, 15], 3, bind_text="hud.area", wrap_width=668, max_lines=1, fit_text=True,
              text_min_scale=2, need_bind="hud.area_show", **FIELD),
        {**box([x, y, side, side], TILE, "!battle.active")},
        {"type": "image", "id": "hud_map_next", "rect": [cx, cy, 1, 1], "src_bind": "minimap.next",
         "src_hold": False, "need_bind": "minimap.ready"},
        {"type": "image", "id": "hud_map", "rect": [x, y, side, side], "src_bind": "minimap.source",
         "src_hold": False, "need_bind": "minimap.ready", "pan_zoom": True, "min_zoom": 1, "max_zoom": 64,
         "view_zoom_bind": "map.zoom", "view_cx_bind": "map.cx", "view_cy_bind": "map.cy"},
    ]
    at = {"x_scale": scale, "y_scale": scale}
    widgets += [{"type": "rect", "rect": [cx - 5, cy - 5, 10, 10], "bg": VEHICLE, "color": "#FF101010", "frame": 2,
                 "x_bind": f"veh.{slot}.x", "y_bind": f"veh.{slot}.y", **at, "need_bind": f"veh.{slot}.show"}
                for slot in range(VEHICLE_SLOTS)]
    for slot in range(LANDMARK_SLOTS):
        widgets += [{"type": "rect", "rect": [cx - 5, cy - 5, 10, 10], "bg": colour, "color": "#FF101010",
                     "frame": 2, "x_bind": f"lm.{slot}.x", "y_bind": f"lm.{slot}.y", **at,
                     "need_bind": f"lm.{slot}.{kind}"}
                    for kind, colour in (("dim", UNVISITED), ("place", PLACE), ("exit", EXIT), ("gate", GATE))]
    widgets += [{"type": "rect", "rect": [cx - 2, cy - 2, 4, 4], "bg": "#FFFFB0A8", "color": "#FFFFB0A8",
                 "frame": 0, "x_bind": f"trail.{slot}.x", "y_bind": f"trail.{slot}.y", **at,
                 "need_bind": f"trail.{slot}.show"} for slot in range(1, TRAIL_SLOTS)]
    # the pin's tip on the party's point
    widgets.append({**icon("pin", cx - 7, cy - 19, 2, need_bind="minimap.marker"),
                    "x_bind": "minimap.x", "y_bind": "minimap.y", **at})
    widgets += [
        {"type": "button", "id": "hud_map_tap", "rect": [x, y, side, side], "text": "", "bg": "#00000000",
         "border": 0, "on_tap": "next_zoom", "input_block": True, "need_bind": "minimap.ready"},
        label([cx, cy - 36, 0, 72], 4, bind_text="minimap.status", align="center", text_center_h=72,
              need_bind="!minimap.ready", **FIELD),
    ]
    col, width = 534, 278
    widgets += [label([col, 166, 0, 10], 2, text=text, color=MUTED, need_bind="minimap.ready",
                      hide_bind="map.level", keep_min=level, keep_max=level)
                for level, text in enumerate(("TAP THE MAP TO ZOOM", "ZOOM 1 OF 2", "ZOOM 2 OF 2"))]
    widgets += [
        label([col, 190, width, 39], 3, bind_text="landmark.name", wrap_width=width, max_lines=2,
              need_bind="landmark.near", **FIELD),
        label([col, 238, width, 42], 2, bind_text="landmark.shops", color=PLACE, wrap_width=width, max_lines=3,
              need_bind="landmark.shops_known", **FIELD),
        label([col, 288, width, 10], 2, bind_text="landmark.chests", color=GOOD, wrap_width=width, max_lines=1,
              fit_text=True, need_bind="landmark.chests_known", **FIELD),
        label([col, 308, width, 10], 2, bind_text="landmark.progress", color=GOOD, wrap_width=width, max_lines=1,
              fit_text=True, need_bind="landmark.progress_show", **FIELD),
        label([col, 334, 0, 10], 2, text="DANGER", color=MUTED, need_bind="encounter.show", **FIELD),
        {"type": "bar", "rect": [col + 64, 335, width - 64, 8], "bind": "encounter.value",
         "max_bind": "encounter.max", "frame": 0, "bg": TRACK, "color": BAD, "need_bind": "encounter.show"},
    ]
    legend = (("landmark.any", PLACE, "PLACE"), ("landmark.any", EXIT, "EXIT"), ("landmark.any", GATE, "GATE"),
              ("landmark.any", UNVISITED, "NOT VISITED"), ("vehicle.any", VEHICLE, "VEHICLE"))
    for index, (need, colour, text) in enumerate(legend):
        ly = 366 + index * 24
        widgets += [box([col, ly, 12, 12], colour, need),
                    label([col + 22, ly + 1, 0, 10], 2, text=text, color=MUTED, need_bind=need, **FIELD)]
    widgets += [
        label([col, 630, width, 10], 2, bind_text="session.text", color=MUTED, wrap_width=width, max_lines=1,
              fit_text=True, text_min_scale=1, need_bind="session.show", **FIELD),
        label([col, 630, width, 10], 2, bind_text="recap.text", color=GOOD, wrap_width=width, max_lines=1,
              fit_text=True, text_min_scale=1, need_bind="recap.show", **FIELD),
    ]
    return widgets


def hud_field_hints():
    widgets = section([12, 678, 400, 168], "HINTS", "!battle.active", FIELD)
    return widgets + hint_lines(24, 718, 31, 352, FIELD)


def hud_last_fights():
    widgets = section([422, 678, 400, 168], "LAST FIGHTS", "!battle.active", FIELD)
    widgets.append(label([434, 718, 0, 15], 3, text="NO FIGHTS YET", color=MUTED, need_bind="hist.none", **FIELD))
    for slot in range(HISTORY_SLOTS):
        widgets.append(label([434, 718 + slot * 30, 376, 15], 3, bind_text=f"hist.{slot}.text", wrap_width=376,
                             max_lines=1, fit_text=True, text_min_scale=2, color=INK if not slot else MUTED,
                             need_bind=f"hist.{slot}.show", **FIELD))
    return widgets


def hud_page(roman, version, party_size=4, has_levels=True, charges=False):
    """The HUD: in a fight ENEMIES, the magic panel, MINI-MAP, HINTS and COMBAT
    LOG; on the field the map with what it shows, HINTS and LAST FIGHTS; PARTY
    STATUS on both. charges: the game counts spell charges per level (I, III)."""
    widgets = chrome(roman, "hud", version)
    widgets += hud_enemies() + hud_magic(party_size, charges) + hud_fight_map() + hud_fight_hints()
    widgets += hud_combat_log()
    widgets += hud_field_map() + hud_field_hints() + hud_last_fights()
    widgets += hud_party(party_size, has_levels, charges)
    widgets += loader_status()
    return {"id": "hud", "title": "HUD", "widgets": widgets}


# The History page: the combat log in full (the module keeps 16 lines; 14 fit),
# and beside it the last fights, this session and the totals over every session.
HISTORY_LOG_LINES, HISTORY_LOG_TOP, HISTORY_LOG_PITCH = 14, 196, 46
HISTORY_LOG = [12, HUD_TOP, 640, 718]


def history_page(roman, version):
    """The whole combat log of the current or last fight, newest first, with
    the last fights, this session and the totals kept over every session."""
    widgets = chrome(roman, "history", version)
    x, y, width, _ = HISTORY_LOG
    widgets += section(HISTORY_LOG, "COMBAT LOG")
    widgets += [
        label([x + 12, 166, 0, 10], 2, text="THE CURRENT OR LAST FIGHT, NEWEST FIRST", color=MUTED),
        label([x + 12, HISTORY_LOG_TOP, 0, 15], 3, text="NO HITS YET", color=MUTED, need_bind="clog.none"),
    ]
    for n in range(HISTORY_LOG_LINES):
        line_y = HISTORY_LOG_TOP + n * HISTORY_LOG_PITCH
        if n % 2:                         # a faint band on every other line, for the eye
            widgets.append(box([x + 8, line_y - 14, width - 16, HISTORY_LOG_PITCH - 2], TILE, f"clog.{n}.show"))
        widgets += [label([x + 12, line_y, width - 24, 15], 3, bind_text=f"clog.{n}.text", color=colour,
                          wrap_width=width - 24, max_lines=1, fit_text=True, text_min_scale=2,
                          need_bind=f"clog.{n}.{kind}") for kind, colour, _ in KINDS]
    # the right-hand column
    col, cw = 662, 566
    widgets += section([col, HUD_TOP, cw, 224], "LAST FIGHTS")
    widgets.append(label([col + 12, 172, 0, 15], 3, text="NO FIGHTS YET", color=MUTED, need_bind="hist.none"))
    for slot in range(HISTORY_SLOTS):
        widgets.append(label([col + 12, 172 + slot * 42, cw - 24, 15], 3, bind_text=f"hist.{slot}.text",
                             wrap_width=cw - 24, max_lines=1, fit_text=True, text_min_scale=2,
                             color=INK if not slot else MUTED, need_bind=f"hist.{slot}.show"))
    widgets += section([col, 362, cw, 150], "THIS SESSION")
    widgets += [
        label([col + 12, 406, cw - 24, 15], 3, bind_text="session.text", wrap_width=cw - 24, max_lines=1,
              fit_text=True, text_min_scale=2, need_bind="session.show"),
        label([col + 12, 406, cw - 24, 15], 3, bind_text="recap.text", wrap_width=cw - 24, max_lines=1,
              fit_text=True, text_min_scale=2, color=GOOD, need_bind="recap.show"),
        label([col + 12, 442, 0, 10], 2, text="SESSION TIME", color=MUTED),
        label([col + 12, 460, 250, 15], 3, bind_text="stats.session_time"),
        label([col + 282, 442, 0, 10], 2, text="IN BATTLE", color=MUTED),
        label([col + 282, 460, 250, 15], 3, bind_text="stats.battle_time"),
    ]
    widgets += section([col, 522, cw, 324], "ALL TIME, WITH THIS COMPANION")
    for index, (title, key) in enumerate((("BATTLES", "life.battles"), ("DEFEATED", "life.defeated"),
                                          ("DAMAGE DEALT", "life.dealt"), ("PLAY TIME", None))):
        cx, cy = col + 12 + (index % 2) * 270, 570 + (index // 2) * 96
        widgets.append(label([cx, cy, 0, 10], 2, text=title, color=MUTED))
        if key:
            widgets.append({"type": "value", "rect": [cx, cy + 22, 250, 20], "text": "", "text_scale": 4,
                            "color": GOOD, "bind": key, "group": True, "group_sep": ","})
        else:
            widgets.append(label([cx, cy + 22, 250, 20], 4, bind_text="life.time", color=GOOD))
    widgets.append(label([col + 12, 790, cw - 24, 26], 2, color=MUTED, wrap_width=cw - 24, max_lines=2,
                         text="Totals are saved. Session numbers start again with the game."))
    widgets += loader_status()
    return {"id": "history", "title": "History", "widgets": widgets}


# The Options page: what each line of the About panel says. The last two name
# what was new in 3.0 and is checked on a PC only, until someone reports it
# working on a device.
ABOUT_LINES = (
    "Reads game memory only. It never presses a button or changes the game.",
    "Every picture is drawn for this companion. Nothing is taken from the game.",
    "Hints and combat log lines are worded by the companion from what it reads.",
)
PC_TESTED_LINES = (
    "The HUD page, hints, combat log, footer, chips and item list are new in 3.0.",
    "They were checked on a PC with test data, not yet on a device.",
    "The item list was also checked against the code of each game.",
)
SWATCH = (24, 256, 107, 44, 119)   # x, y, width, height, pitch of the ten theme tiles


def options_page(roman, version):
    """The companion's own switches, the ten themes side by side, and what the
    companion is; none of them touches the game."""
    widgets = chrome(roman, "options", version)
    widgets += section([12, HUD_TOP, 1216, 250], "DISPLAY")
    widgets += themed_button("opt_theme", [24, 166, 580, 72], "next_theme")
    widgets += [icon("palette", 40, 187, 3), label([88, 178, 0, 15], 3, text="THEME", color=GOLD_LABEL)]
    widgets += [label([88, 204, 0, 20], 4, text=theme[0].upper(), **only(index))
                for index, theme in enumerate(THEMES)]
    widgets += themed_button("opt_details", [636, 166, 580, 72], "toggle_details")
    widgets += [icon("eye", 652, 187, 3), label([700, 178, 0, 15], 3, text="ENEMY DETAILS", color=GOLD_LABEL),
                label([700, 204, 0, 20], 4, text="OFF", color=MUTED, need_bind="!@flag:details"),
                label([700, 204, 0, 20], 4, text="ON", color=WARN, need_bind="@flag:details")]
    # the ten themes side by side, each in its own panel and frame colour, with
    # its name (display only: THEME above steps through them); a gold bar marks
    # the one in use
    sx, sy, sw, sh, pitch = SWATCH
    for index, theme in enumerate(THEMES):
        x = sx + index * pitch
        widgets.append({"type": "rect", "rect": [x, sy, sw, sh], "bg": theme[2], "color": theme[6],
                        "frame": max(1, theme[5])})
        widgets.append(label([x + sw // 2, sy + sh + 8, 0, 10], 2, text=theme[0].upper(), align="center",
                             color=MUTED))
        widgets.append({"type": "rect", "rect": [x, sy + sh + 24, sw, 6], "bg": GOLD_LABEL, "color": GOLD_LABEL,
                        "frame": 0, **only(index)})
    widgets += section([12, 388, 1216, 120], "PAGES")
    widgets += themed_button("opt_off", [24, 426, 580, 72], "show_off")
    widgets += [icon("eye", 40, 447, 3, MUTED), label([88, 452, 0, 20], 4, text="SCREEN OFF")]
    widgets += themed_button("opt_stats", [636, 426, 580, 72], "show_stats")
    widgets += [icon("bars", 652, 447, 3), label([700, 452, 0, 20], 4, text="SESSION STATS")]
    widgets += section([12, 518, 1216, 328], "ABOUT")
    widgets.append(label([24, 556, 0, 15], 3, text=f"FINAL FANTASY {roman} COMPANION V{version}"))
    widgets += [label([24, 588 + n * 30, 1192, 15], 3, text=text, color=MUTED)
                for n, text in enumerate(ABOUT_LINES)]
    widgets.append(label([24, 694, 0, 15], 3, text="PC-TESTED ONLY", color=GOLD_LABEL))
    widgets += [label([24, 726 + n * 30, 1192, 15], 3, text=text, color=MUTED)
                for n, text in enumerate(PC_TESTED_LINES)]
    widgets += loader_status()
    return {"id": "options", "title": "Options", "widgets": widgets}


# The Items page: two columns of twenty, name and count, in the game's own item
# order (the order of its battle item list).
ITEM_COLUMNS, ITEM_ROWS, ITEM_TOP, ITEM_PITCH, ITEM_COLUMN_WIDTH = (24, 632), 20, 176, 33, 592
INV_SLOTS = len(ITEM_COLUMNS) * ITEM_ROWS


def items_page(roman, version):
    """Every item the party carries, as the game counts it, the first forty in
    the game's own order; how many more there are; and, where the module does
    not read the item list, a line that says so (the fourth tab is then STATS)."""
    widgets = chrome(roman, "items", version)
    widgets += section([12, HUD_TOP, 1216, 718], "ITEMS")
    widgets += [
        label([100, 142, 0, 10], 2, text="IN THE ORDER THE GAME KEEPS", color=MUTED, need_bind="items.on"),
        label([100, 142, 0, 10], 2, text="THIS BUILD DOES NOT READ THE ITEM LIST", color=MUTED,
              need_bind="!items.on"),
        {"type": "value", "rect": [1212, 138, 0, 15], "text": "TOTAL ", "text_scale": 3, "color": INK,
         "align": "right", "bind": "inv.total", "need_bind": "items.on"},
        label([24, ITEM_TOP, 0, 15], 3, text="NO ITEMS", color=MUTED, need_bind="inv.none"),
    ]
    for slot in range(INV_SLOTS):
        column, row = divmod(slot, ITEM_ROWS)
        x, y, key = ITEM_COLUMNS[column], ITEM_TOP + row * ITEM_PITCH, f"inv.{slot}"
        if row % 2:                       # a faint band on every other row, for the eye
            widgets.append(box([x, y - 8, ITEM_COLUMN_WIDTH, ITEM_PITCH - 2], TILE, f"{key}.show"))
        widgets += [
            label([x + 8, y, 470, 15], 3, bind_text=f"{key}.name", wrap_width=470, max_lines=1, fit_text=True,
                  text_min_scale=2, need_bind=f"{key}.show"),
            {"type": "value", "rect": [x + ITEM_COLUMN_WIDTH - 8, y, 0, 15], "text": "x", "text_scale": 3,
             "color": INK, "align": "right", "bind": f"{key}.count", "need_bind": f"{key}.show"},
        ]
    widgets.append({"type": "value", "rect": [24, 826, 0, 10], "text": "MORE NOT SHOWN: ", "text_scale": 2,
                    "color": MUTED, "bind": "inv.extra", "need_bind": "inv.more"})
    widgets += loader_status()
    return {"id": "items", "title": "Items", "widgets": widgets}


def stats_page(roman, version):
    """Session records since the companion started, the last few fights, and
    the totals kept over every session."""
    rows = [
        ("Session time", {"bind_text": "stats.session_time"}),
        ("Time in battle", {"bind_text": "stats.battle_time"}),
        ("Battles", {"bind": "session.battles"}),
        ("Enemies defeated", {"bind": "session.defeated"}),
        ("Damage dealt", {"bind": "stats.dealt"}),
        ("Biggest hit", {"bind": "stats.best"}),
        ("Damage taken", {"bind": "stats.taken"}),
        ("Gil from fights", {"bind": "stats.gil"}),
    ]
    widgets = chrome(roman, "stats", version)
    widgets += themed([40, TOP, 1160, BOTTOM - TOP], PANEL)
    for index, (name, source) in enumerate(rows):
        y = TOP + 12 + index * 44
        widgets += themed([64, y, 1112, 38], RAISED, framed=False)
        widgets.append(label([92, y + 9, 600, 20], 4, text=name))
        if "bind" in source:
            widgets.append({"type": "value", "rect": [1148, y + 9, 0, 20], "text": "",
                            "text_scale": 4, "color": GOOD, "align": "right", "group": True,
                            "group_sep": ",", **source})
        else:
            widgets.append(label([1148, y + 9, 0, 20], 4, align="right", color=GOOD, **source))
    widgets += [
        label([64, 506, 600, 15], 3, text="LAST FIGHTS", color=GOLD_LABEL),
        label([92, 532, 900, 15], 3, text="No fights yet", color=MUTED, need_bind="hist.none"),
    ]
    for slot in range(HISTORY_SLOTS):
        widgets.append(label([92, 532 + slot * 30, 1056, 15], 3, bind_text=f"hist.{slot}.text",
                             wrap_width=1056, max_lines=1, fit_text=True,
                             color=INK if not slot else MUTED, need_bind=f"hist.{slot}.show"))
    # Totals over every session, kept in the dashboard's saved switches.
    widgets.append(label([64, 656, 600, 15], 3, text="ALL TIME, WITH THIS COMPANION", color=GOLD_LABEL))
    widgets += themed([64, 680, 1112, 84], RAISED, framed=False)
    for column, (title, key) in enumerate((("Battles", "life.battles"), ("Defeated", "life.defeated"),
                                           ("Damage", "life.dealt"))):
        x = 92 + column * 290
        widgets.append(label([x, 690, 280, 15], 3, text=title, color=MUTED))
        widgets.append({"type": "value", "rect": [x, 724, 280, 20], "text": "", "text_scale": 4,
                        "color": GOOD, "bind": key, "group": True, "group_sep": ","})
    widgets.append(label([962, 690, 200, 15], 3, text="Time", color=MUTED))
    widgets.append(label([962, 724, 200, 20], 4, bind_text="life.time", color=GOOD))
    widgets.append(label([64, 790, 800, 15], 3, color=MUTED,
                         text="Session numbers start again with the game. Totals are saved."))
    # How the town map is being drawn, readable from a photo; the loader's
    # error takes this place when there is one.
    calm = {"need_bind": "!module_error"}
    widgets.append(label([40, 1004, 330, 25], 3, text="Scrolling map pictures", color=MUTED, **calm))
    widgets.append({"type": "value", "rect": [372, 1004, 90, 25], "text": "", "text_scale": 3,
                    "color": MUTED, "bind": "map.pictures", **calm})
    widgets.append(label([470, 1004, 120, 25], 3, text="dropped", color=MUTED, **calm))
    widgets.append({"type": "value", "rect": [592, 1004, 90, 25], "text": "", "text_scale": 3,
                    "color": MUTED, "bind": "map.dropped", **calm})
    widgets += loader_status()
    return {"id": "stats", "title": "Session", "widgets": widgets}


# The Party page's cards. Four members: 176 px apart. Five (FF IV): 142 px apart,
# with smaller lines. Offsets are from the card's top.
CARD_ROOMY = {"pitch": 176, "name": (10, 5), "level": (62, 4), "magic": 104, "ailments": 140,
              "caption": (12, 4), "roll": (10, 5), "bar": (62, 14), "next": 86, "buffs": 114,
              "chart": 40}
CARD_TIGHT = {"pitch": 142, "name": (8, 4), "level": (38, 3), "magic": 64, "ailments": 90,
              "caption": (10, 3), "roll": (6, 4), "bar": (36, 12), "next": 58, "buffs": 84,
              "chart": 34}


def party_card_layout(party_size, has_levels):
    """Where each line of a Party card goes: the card dict above, with the MP
    and ailment lines moved up for a game without levels (FF II)."""
    card = dict(CARD_ROOMY if party_size <= 4 else CARD_TIGHT)
    if not has_levels:
        card["magic"], card["ailments"] = card["level"][0], card["magic"]
    return card


def party_page(roman, version, party_size, has_levels=True):
    """One wide card per member: level, experience, HP, magic, ailments and a
    line showing how HP moved over the last two minutes.

    The middle column (x 520 to 840) is one grid: the HP caption and number at
    the top, then the HP bar, LEVEL UP or the experience still needed on the
    left and the last HP change on the right, and the helpful conditions. A
    game without levels (FF II) has no Lv and EXP line, so its MP and ailment
    lines move up."""
    card = party_card_layout(party_size, has_levels)
    pitch = card["pitch"]
    widgets = chrome(roman, "party", version) + [
        label([620, 480, 0, 42], 5, bind_text="party.status", align="center", color=MUTED,
              need_bind="!party.ready"),
        # in the same place; the party status is empty until the reader runs
        label([620, 480, 0, 42], 5, text="Reader has not started", align="center", color=MUTED,
              need_bind="!module_ready"),
    ]
    big, small = card["roll"][1], card["level"][1]
    for slot in range(party_size):
        prefix = f"party.{slot}"
        y = TOP + slot * pitch
        tall = pitch - 8
        present = {"need_bind": f"{prefix}.present"}
        widgets += themed([40, y, 1160, tall], PANEL, f"{prefix}.present")
        widgets.append({**box([43, y + 3, 10, tall - 6], WARN, f"{prefix}.low"), "pulse": True})
        widgets.append(box([43, y + 3, 10, tall - 6], BAD, f"{prefix}.ko"))
        name_y, name_scale = card["name"]
        widgets.append(label([72, y + name_y, 336, 5 * name_scale], name_scale, bind_text=f"{prefix}.name",
                             wrap_width=336, max_lines=1, fit_text=True, text_min_scale=3, **present))
        widgets.append({"type": "image", "rect": [426, y + (tall - 80) // 2, 80, 80],
                        "src_bind": f"{prefix}.art", "need_bind": f"{prefix}.art_show"})
        if has_levels:
            level_y = card["level"][0]
            widgets += [
                {"type": "value", "rect": [72, y + level_y, 200, 5 * small], "text": "Lv ", "text_scale": small,
                 "color": MUTED, "bind": f"{prefix}.level", "need_bind": f"{prefix}.level_show"},
                {"type": "value", "rect": [200, y + level_y, 216, 5 * small], "text": "EXP ", "text_scale": small,
                 "color": MUTED, "bind": f"{prefix}.exp", "group": True, "group_sep": ",",
                 "need_bind": f"{prefix}.exp_show"},
            ]
        widgets += [
            label([72, y + card["magic"], 336, 15], 3, bind_text=f"{prefix}.mp", color=MANA, wrap_width=336,
                  max_lines=1, fit_text=True, text_min_scale=2, need_bind=f"{prefix}.mp_show"),
            label([72, y + card["ailments"], 336, 15], 3, bind_text=f"{prefix}.status", color=WARN,
                  wrap_width=336, max_lines=1, fit_text=True, text_min_scale=2,
                  need_bind=f"{prefix}.ailing"),
            label([520, y + card["caption"][0], 80, 5 * card["caption"][1]], card["caption"][1], text="HP",
                  color=MUTED, **present),
        ]
        bar_y, bar_h = card["bar"]
        for state, color in (("ok", INK), ("low", WARN), ("ko", BAD)):
            widgets += [
                {"type": "value", "rect": [840, y + card["roll"][0], 0, 5 * big], "text": "", "text_scale": big,
                 "color": color, "align": "right", "bind": f"{prefix}.roll",
                 "max_bind": f"{prefix}.max_hp", "max_sep": " / ", "need_bind": f"{prefix}.{state}"},
                {"type": "bar", "rect": [520, y + bar_y, 320, bar_h], "bind": f"{prefix}.bar",
                 "max_bind": f"{prefix}.bar_max", "frame": 0, "bg": TRACK,
                 "color": GOOD if state == "ok" else color, "need_bind": f"{prefix}.{state}"},
            ]
        hit = 4 if party_size <= 4 else 3
        if has_levels:
            widgets += [
                label([520, y + card["next"], 320, 15], 3, text="LEVEL UP", color=GOOD,
                      need_bind=f"{prefix}.levelup"),
                # experience still needed, in the same place; never drawn together with LEVEL UP
                {"type": "value", "rect": [520, y + card["next"], 320, 15], "text": "Next ", "text_scale": 3,
                 "color": MUTED, "bind": f"{prefix}.next", "group": True, "group_sep": ",",
                 "need_bind": f"{prefix}.next_show"},
            ]
        widgets += [
            # the last HP change, for a moment: damage in red, healing in green
            label([840, y + card["next"], 0, 5 * hit], hit, bind_text=f"{prefix}.hit", align="right", color=BAD,
                  need_bind=f"{prefix}.hurt"),
            label([840, y + card["next"], 0, 5 * hit], hit, bind_text=f"{prefix}.hit", align="right", color=GOOD,
                  need_bind=f"{prefix}.healed"),
            # in battle: Haste, Protect and the other helpful conditions
            label([520, y + card["buffs"], 320, 15], 3, bind_text=f"{prefix}.buffs", color=GOOD, wrap_width=320,
                  max_lines=1, fit_text=True, text_min_scale=2, need_bind=f"{prefix}.buffs_show"),
            # HP as a share of maximum, one point a second, two minutes across
            label([868, y + 10, 300, 15], 3, text="HP, last two minutes", color=MUTED, **present),
            {"type": "chart", "id": f"hp_history_{slot}", "rect": [868, y + card["chart"], 308,
                                                                   tall - card["chart"] - 12],
             "bind": f"{prefix}.pct", "samples": 120, "interval_ms": 1000, "style": "line",
             "min": 0, "max": 100, "bg": TRACK, "color": GOOD, **present},
        ]
    widgets += loader_status()
    return {"id": "party", "title": "Party", "widgets": widgets}


def log_page(roman, version):
    """Every kind of enemy met this session: two columns of cards, in the order met."""
    widgets = chrome(roman, "log", version) + [
        label([620, 480, 0, 42], 5, text="No enemies met yet", align="center", color=MUTED,
              need_bind="log.none"),
    ]
    for slot in range(LOG_SLOTS):
        prefix = f"log.{slot}"
        x, y = 40 + (slot % 2) * 588, TOP + (slot // 2) * 101
        widgets += themed([x, y, 572, 96], PANEL, f"{prefix}.show")
        widgets += [
            {"type": "image", "rect": [x + 12, y + 10, 64, 64], "src_bind": f"{prefix}.art",
             "need_bind": f"{prefix}.art_show"},
            label([x + 86, y + 8, 466, 20], 4, bind_text=f"{prefix}.name", wrap_width=466,
                  max_lines=1, fit_text=True, need_bind=f"{prefix}.show"),
            label([x + 86, y + 40, 466, 15], 3, bind_text=f"{prefix}.line", color=MUTED,
                  wrap_width=466, max_lines=1, fit_text=True, need_bind=f"{prefix}.show"),
            label([x + 86, y + 66, 466, 15], 3, bind_text=f"{prefix}.extra", color=WARN,
                  wrap_width=466, max_lines=1, fit_text=True, text_min_scale=2,
                  need_bind=f"{prefix}.extra_show"),
        ]
    widgets.append(label([40, 994, 600, 10], 2, color=MUTED, need_bind="!@flag:details",
                         text="Levels and weaknesses show with Enemy details on."))
    widgets.append(label([700, 994, 500, 10], 2, color=WARN, need_bind="log.full",
                         text="The list is full; newer kinds are not added."))
    widgets += loader_status()
    return {"id": "log", "title": "Enemies", "widgets": widgets}


def off_page():
    return {"id": "off", "title": "Screen off", "widgets": [
        {"type": "button", "id": "wake", "rect": [0, 0, CANVAS_W, CANVAS_H], "text": "",
         "bg": "#FF000000", "border": 0, "on_tap": "show_hud"},
        label([620, 520, 0, 33], 4, text="Tap to wake", align="center", color="#FF2A2A2A"),
    ]}


def enemy_row(slot):
    """Name, HP numbers and bar, and one line for ailments and optional details.
    The numbers and bar turn amber at a quarter of maximum HP or less. The
    last HP change sits between the name and the numbers, clear of both even
    for a boss with five-digit HP ("65535 / 65535") and a six-digit change."""
    prefix = f"enemy.{slot}"
    x, top, side = MAP
    y = top + 6 + slot * 77
    down = {"need_bind": f"{prefix}.down"}
    # The targeted row keeps the raised fill, so its red and amber text stays
    # readable, and gets a thick frame in the target colour instead.
    target = [{"type": "rect", "rect": [x + 8, y, side - 16, 72], "bg": theme[RAISED], "color": theme[TARGET],
               "frame": 4, "need_bind": f"{prefix}.target", **only(index)}
              for index, theme in enumerate(THEMES)]
    return (themed([x + 8, y, side - 16, 72], RAISED, f"{prefix}.present", framed=False) + target + [
        {**box([x + 8, y, 10, 72], WARN, f"{prefix}.target"), "pulse": True},
        # the name: a boss's in the place colour, any other in ink; exactly one draws
        label([x + 30, y + 4, 320, 33], 4, bind_text=f"{prefix}.name", wrap_width=320,
              max_lines=1, fit_text=True, need_bind=f"{prefix}.plain_alive"),
        label([x + 30, y + 4, 320, 33], 4, bind_text=f"{prefix}.name", wrap_width=320,
              max_lines=1, fit_text=True, color=PLACE, need_bind=f"{prefix}.boss_alive"),
        label([x + 30, y + 4, 320, 33], 4, bind_text=f"{prefix}.name", wrap_width=320,
              max_lines=1, fit_text=True, color=MUTED, **down),
        {"type": "value", "rect": [x + side - 24, y + 4, 0, 33], "text_scale": 4, "color": INK,
         "align": "right", "bind": f"{prefix}.roll", "max_bind": f"{prefix}.max_hp",
         "max_sep": " / ", "need_bind": f"{prefix}.fine"},
        {"type": "value", "rect": [x + side - 24, y + 4, 0, 33], "text_scale": 4, "color": WARN,
         "align": "right", "bind": f"{prefix}.roll", "max_bind": f"{prefix}.max_hp",
         "max_sep": " / ", "need_bind": f"{prefix}.low"},
        label([x + side - 240, y + 4, 0, 33], 4, bind_text=f"{prefix}.hit", align="right",
              color=BAD, need_bind=f"{prefix}.hurt"),
        label([x + side - 240, y + 4, 0, 33], 4, bind_text=f"{prefix}.hit", align="right",
              color=GOOD, need_bind=f"{prefix}.healed"),
        label([x + side - 24, y + 4, 0, 33], 4, text="Defeated", align="right", color=MUTED, **down),
        {"type": "bar", "rect": [x + 30, y + 39, side - 54, 8], "bind": f"{prefix}.bar",
         "max_bind": f"{prefix}.bar_max", "frame": 0, "bg": TRACK, "color": BAD,
         "need_bind": f"{prefix}.fine"},
        {"type": "bar", "rect": [x + 30, y + 39, side - 54, 8], "bind": f"{prefix}.bar",
         "max_bind": f"{prefix}.bar_max", "frame": 0, "bg": TRACK, "color": WARN,
         "need_bind": f"{prefix}.low"},
        label([x + 30, y + 48, side - 54, 23], 3, bind_text=f"{prefix}.note", color=WARN,
              wrap_width=side - 54, max_lines=1, fit_text=True, text_min_scale=2,
              need_bind=f"{prefix}.note_show"),
    ])


def landmark(slot):
    x, top, side = MAP
    cx, cy = x + side // 2, top + side // 2
    spot = {"x_bind": f"lm.{slot}.x", "y_bind": f"lm.{slot}.y"}
    return [
        {"type": "rect", "rect": [cx - 7, cy - 7, 14, 14], "bg": color, "color": "#FF101010",
         "frame": 2, "need_bind": f"lm.{slot}.{kind}", **spot}
        for kind, color in (("dim", UNVISITED), ("place", PLACE), ("exit", EXIT), ("gate", GATE))
    ]


def map_page(roman, version):
    """The Map tab (page id "field", kept for saved state): the map or the
    battle's enemy list on the left, what the map shows on the right."""
    x, top, side = MAP
    cx, cy = x + side // 2, top + side // 2
    col, width = 784, 400                 # the right-hand column
    widgets = chrome(roman, "field", version)
    widgets += themed([x, top, side, side], PANEL)
    # The picture is a view the module steers: whole map, or a window that
    # follows the party at 2 or 4 dashboard pixels per picture pixel. "src_hold"
    # stays off, as in every earlier version: a held picture of the previous map
    # would sit under the new map's marker while the new picture is prepared.
    # One hidden pixel under the map loads the next picture of a stitched town
    # map ahead of time, so the map never blinks when the module switches to it.
    widgets.append({"type": "image", "id": "map_next", "rect": [x + side // 2, top + side // 2, 1, 1],
                    "src_bind": "minimap.next", "src_hold": False, "need_bind": "minimap.ready"})
    widgets.append({"type": "image", "id": "map_view", "rect": [x, top, side, side],
                    "src_bind": "minimap.source", "src_hold": False,
                    "need_bind": "minimap.ready", "pan_zoom": True, "min_zoom": 1, "max_zoom": 64, "view_zoom_bind": "map.zoom",
                    "view_cx_bind": "map.cx", "view_cy_bind": "map.cy"})
    # Parked vehicles: white squares in a fixed colour, like the landmarks, and
    # drawn before them: a vehicle by a town never hides whether the town was
    # visited. The legend names them; the name line names the nearest one.
    widgets += [{"type": "rect", "rect": [cx - 7, cy - 7, 14, 14], "bg": VEHICLE, "color": "#FF101010",
                 "frame": 2, "x_bind": f"veh.{slot}.x", "y_bind": f"veh.{slot}.y",
                 "need_bind": f"veh.{slot}.show"} for slot in range(VEHICLE_SLOTS)]
    for slot in range(LANDMARK_SLOTS):
        widgets.extend(landmark(slot))
    # where the party has just walked: small dots, cleared on every map change
    widgets += [{"type": "rect", "rect": [cx - 3, cy - 3, 6, 6], "bg": "#FFFFB0A8", "color": "#FFFFB0A8",
                 "frame": 0, "x_bind": f"trail.{slot}.x", "y_bind": f"trail.{slot}.y",
                 "need_bind": f"trail.{slot}.show"} for slot in range(1, TRAIL_SLOTS)]
    widgets += [
        {"type": "rect", "rect": [cx - 9, cy - 9, 18, 18], "bg": "#FFFF524C", "color": "#FFF9F2E8",
         "frame": 2, "x_bind": "minimap.x", "y_bind": "minimap.y", "need_bind": "minimap.marker"},
        # A tap on the map steps the zoom. This also keeps fingers off the view
        # itself, so it can never be dragged away from the marker.
        {"type": "button", "id": "map_tap", "rect": [x, top, side, side], "text": "",
         "bg": "#00000000", "border": 0, "on_tap": "next_zoom", "input_block": True,
         "need_bind": "minimap.ready"},
        label([cx, cy - 36, 0, 72], 4, bind_text="minimap.status", align="center",
              text_center_h=72, need_bind="!minimap.ready"),
    ]
    # Battle: this panel covers the map area until the battle ends.
    widgets += themed([x, top, side, side], PANEL, "battle.active")
    widgets.append(label([cx, cy - 36, 0, 72], 4, text="Reading enemies", align="center",
                         text_center_h=72, color=MUTED, need_bind="battle.empty"))
    for slot in range(ENEMY_SLOTS):
        widgets.extend(enemy_row(slot))
    # The right-hand column: the map's own title (a floor or a town), else
    # "Minimap"; in battle "Enemies" and how the fight stands.
    widgets += themed([col - 16, top, width + 32, side], PANEL)
    widgets += [
        label([col, 152, 0, 20], 4, text="MINIMAP", color=GOLD_LABEL, need_bind="!map.title_or_battle"),
        label([col, 152, width, 20], 4, bind_text="map.title", wrap_width=width, max_lines=1, fit_text=True,
              text_min_scale=3, color=GOLD_LABEL, need_bind="map.title_show"),
        label([col, 152, 0, 20], 4, text="ENEMIES", color=GOLD_LABEL, need_bind="battle.active"),
        # how the fight opened, and whether the party can run
        label([col, 190, width, 15], 3, bind_text="battle.opening", color=WARN, wrap_width=width, max_lines=1,
              fit_text=True, text_min_scale=2, need_bind="battle.opening_show"),
    ]
    widgets += [label([col, 190, 0, 15], 3, text=text, color=MUTED, need_bind="minimap.ready",
                      hide_bind="map.level", keep_min=level, keep_max=level)
                for level, text in enumerate(("Tap the map to zoom", "Zoom 1 of 2", "Zoom 2 of 2"))]
    widgets += [
        # with details on: how close the next random encounter is
        label([col, 222, 0, 15], 3, text="Danger", color=MUTED, need_bind="encounter.show"),
        {"type": "bar", "rect": [col + 96, 224, 200, 12], "bind": "encounter.value",
         "max_bind": "encounter.max", "frame": 0, "bg": TRACK, "color": BAD,
         "need_bind": "encounter.show"},
        # World-map legend: three rows
        box([col, 266, 14, 14], PLACE, "landmark.any"),
        label([col + 22, 266, 150, 15], 3, text="Place", color=MUTED, need_bind="landmark.any"),
        box([col + 200, 266, 14, 14], EXIT, "landmark.any"),
        label([col + 222, 266, 150, 15], 3, text="Exit", color=MUTED, need_bind="landmark.any"),
        box([col, 294, 14, 14], GATE, "landmark.any"),
        label([col + 22, 294, 150, 15], 3, text="Gate", color=MUTED, need_bind="landmark.any"),
        box([col + 200, 294, 14, 14], UNVISITED, "landmark.any"),
        label([col + 222, 294, 160, 15], 3, text="Not visited", color=MUTED, need_bind="landmark.any"),
        box([col, 322, 14, 14], VEHICLE, "vehicle.any"),
        label([col + 22, 322, 150, 15], 3, text="Vehicle", color=MUTED, need_bind="vehicle.any"),
        # the place the party is standing next to, its progress, chests and shops
        label([col, 364, width, 20], 4, bind_text="landmark.name", wrap_width=width,
              max_lines=1, fit_text=True, need_bind="landmark.near"),
        label([col, 398, width, 15], 3, bind_text="landmark.progress", color=GOOD,
              need_bind="landmark.progress_show"),
        label([col, 424, width, 15], 3, bind_text="landmark.chests", color=GOOD,
              need_bind="landmark.chests_known"),
        label([col, 450, width, 39], 3, bind_text="landmark.shops", color=PLACE, wrap_width=width,
              max_lines=2, need_bind="landmark.shops_known"),
        # Under the enemy list's title: how the whole fight stands, and (with
        # details on) the experience and gil the enemies carry.
        label([col, 560, width, 15], 3, bind_text="battle.summary", wrap_width=width, max_lines=1,
              fit_text=True, text_min_scale=2, need_bind="battle.summary_show"),
        label([col, 590, width, 15], 3, bind_text="battle.stats", color=MUTED, wrap_width=width,
              max_lines=1, fit_text=True, text_min_scale=2, need_bind="battle.summary_show"),
        label([col, 620, width, 15], 3, bind_text="battle.reward", color=PLACE, wrap_width=width,
              max_lines=1, fit_text=True, text_min_scale=2, need_bind="battle.reward_show"),
        # since the companion started, or for a few seconds after a fight
        label([col, 800, width, 15], 3, bind_text="session.text", color=MUTED, wrap_width=width,
              max_lines=1, fit_text=True, text_min_scale=2, need_bind="session.show"),
        label([col, 800, width, 15], 3, bind_text="recap.text", color=GOOD, wrap_width=width,
              max_lines=1, fit_text=True, text_min_scale=2, need_bind="recap.show"),
    ]
    widgets += loader_status()
    return {"id": "field", "title": "Map", "widgets": widgets}


def live_manifest(title_id, name, game_name, module, party_size, version, theme=0, has_levels=True,
                  charges=False):
    """Create the UI only after a verified build and compiled module exist.
    has_levels is false for a game without character levels (FF II); charges is
    true for the games that count spell charges per level (FF I, FF III)."""
    if not module.get("build_ids") or "android-arm64-v8a" not in module.get("libraries", {}):
        raise ValueError("A verified build ID and Android module are required")
    roman = game_name.split()[-1]
    return {
        "format": 1, "name": name, "title_id": title_id, "min_runtime": 25,
        "canvas_w": CANVAS_W, "canvas_h": CANVAS_H, "background": BACKGROUND,
        "requires_module": True, "module": {**module, "texture_readback": True},
        "nav": False,
        "flags": {"details": 0, "theme": theme, "zoom": 0, **{flag: 0 for flag in LIFETIME}},
        "persist_flags": ["details", "theme", "zoom", *LIFETIME],
        "actions": {"toggle_details": {"kind": "flag", "flag": "details"},
                    "next_theme": {"kind": "flag", "flag": "theme", "cycle": len(THEMES)},
                    "next_zoom": {"kind": "flag", "flag": "zoom", "cycle": 3},
                    "show_off": {"kind": "page", "page": "off"},
                    **{f"keep_{flag}": {"kind": "flag", "flag": flag, "value": f"${key}"}
                       for flag, key in LIFETIME.items()},
                    # The two pages with a map open without a fade: a zoomed view is
                    # brought up to date one frame after its page is shown, and a fade
                    # would hold the out-of-date frame on screen for its whole length.
                    **{action: {"kind": "page", "page": page_id} if page_id in MAP_PAGES else
                       {"kind": "page", "page": page_id, "transition": "fade", "duration_ms": 160}
                       for page_id, _, action, _ in PAGES + (STATS_PAGE,)}},
        # every 20 seconds the totals the module publishes are stored in the saved switches
        "enforce": [{"action": f"keep_{flag}", "every_ms": 20000} for flag in LIFETIME],
        # in tab order; the HUD, first, is the page shown on start
        "pages": [hud_page(roman, version, party_size, has_levels, charges),
                  party_page(roman, version, party_size, has_levels), map_page(roman, version),
                  items_page(roman, version), stats_page(roman, version), log_page(roman, version),
                  history_page(roman, version), options_page(roman, version), off_page()],
    }
