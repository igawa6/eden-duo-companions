# SPDX-FileCopyrightText: Copyright 2026 SeverusQT
# SPDX-License-Identifier: GPL-3.0-or-later
"""Shared Peanuts Native dashboard for the FFI-V Pixel Remaster companions.

Left panel: the minimap or world map with the eased player marker and the
world-map landmarks; during battle the same panel lists every enemy with its
HP and ailments. Right panel: party level, HP, MP and ailments. Bottom strip:
gil and play time, and the enemy-details switch. The module publishes
every value; the names are documented in extras.h.

Themes: a widget's colours are fixed, so every panel exists once per theme and
is shown only while the published "theme" number equals its own. All themes
are dark with light text, so the text widgets are shared.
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
# shown only while no shop line is (landmark.shops_known is 0)
SHOPLESS = {"hide_bind": "landmark.shops_known", "keep_min": 0, "keep_max": 0}
ENEMY_SLOTS, LANDMARK_SLOTS, VEHICLE_SLOTS = 9, 24, 6
TOP = 136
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
]
# The theme each game starts on until the player picks another.
GAME_THEME = {"I": 4, "II": 5, "III": 6, "IV": 7, "V": 8}
PAGES = (("field", "Map", "show_field"), ("party", "Party", "show_party"),
         ("stats", "Stats", "show_stats"), ("log", "Enemies", "show_log"))
# Totals kept between sessions: saved switch -> the value the module publishes.
LIFETIME = {"life_battles": "life.battles", "life_defeated": "life.defeated",
            "life_dealt": "life.dealt", "life_minutes": "life.minutes"}
LOG_SLOTS, HISTORY_SLOTS, TRAIL_SLOTS = 14, 4, 6
BACKGROUND = THEMES[0][1]
CANVAS, PANEL, RAISED, TARGET = 1, 2, 3, 4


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


def themed_button(name, rect, action, role=RAISED):
    return [{"type": "button", "id": f"{name}_{index}", "rect": rect, "text": "",
             "bg": theme[role], "border": 0, "on_tap": action, **only(index)}
            for index, theme in enumerate(THEMES)]


def header(game_name, page):
    """Title, one tab per page (the current one lit) and the theme switch. A
    sideways swipe anywhere outside the map also moves to the next or previous page."""
    order = [entry[0] for entry in PAGES]
    here = order.index(page)
    widgets = themed([0, 0, CANVAS_W, CANVAS_H], CANVAS) + [
        # colour 0 draws nothing: this only catches swipes that no button takes
        {"type": "rect", "rect": [0, 0, CANVAS_W, CANVAS_H], "bg": "#00000000", "color": "#00000000",
         "on_swipe_left": PAGES[(here + 1) % len(PAGES)][2],
         "on_swipe_right": PAGES[(here - 1) % len(PAGES)][2]},
        label([40, 24, 290, 56], 6, text=game_name, wrap_width=290, max_lines=1, fit_text=True,
              text_min_scale=3),
    ]
    for index, (page_id, title, action) in enumerate(PAGES):
        x = 340 + index * 140
        lit = page_id == page
        widgets += themed_button(f"tab_{page_id}", [x, 22, 134, 56], action, TARGET if lit else RAISED)
        widgets.append(label([x + 67, 34, 0, 33], 4, text=title, align="center",
                             color=INK if lit else MUTED))
    # Theme switch: tapping moves to the next theme; the choice is saved.
    widgets += themed_button("theme", [904, 22, 296, 56], "next_theme")
    widgets += [label([1052, 34, 0, 33], 4, text=f"Theme: {theme[0]}", align="center",
                      color=MUTED, **only(index)) for index, theme in enumerate(THEMES)]
    return widgets


def loader_status():
    """The runtime's own message when the companion's reader could not be
    loaded or stopped, at the foot of every page but the screen-off one."""
    return [
        label([40, 1014, 1160, 25], 3, text="Companion loader error", color=WARN,
              need_bind="module_error"),
        label([40, 1042, 1160, 36], 2, bind_text="module_error_message", wrap_width=1160,
              max_lines=2, need_bind="module_error"),
    ]


def waiting_status():
    """Top right, left of the version: why there is nothing to show yet. The
    party status is empty while the reader is not running, so the two lines
    never draw text together."""
    return [
        label([1080, 98, 0, 25], 3, bind_text="party.status", align="right", color=MUTED,
              need_bind="!party.ready"),
        label([1080, 98, 0, 25], 3, text="Reader has not started", align="right", color=MUTED,
              need_bind="!module_ready"),
    ]


def stats_page(game_name, version):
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
    widgets = header(game_name, "stats") + [
        label([40, 92, 700, 33], 4, text="This session", color=MUTED),
        label([1200, 98, 0, 25], 3, text=f"v{version}", align="right", color=MUTED),
        *waiting_status(),
    ]
    widgets += themed([40, TOP, 1160, 804], PANEL)
    for index, (name, source) in enumerate(rows):
        y = TOP + 12 + index * 54
        widgets += themed([64, y, 1112, 46], RAISED, framed=False)
        widgets.append(label([92, y + 7, 600, 33], 4, text=name))
        if "bind" in source:
            widgets.append({"type": "value", "rect": [1148, y + 7, 0, 33], "text": "",
                            "text_scale": 4, "color": GOOD, "align": "right", "group": True,
                            "group_sep": ",", **source})
        else:
            widgets.append(label([1148, y + 7, 0, 33], 4, align="right", color=GOOD, **source))
    widgets += [
        label([64, 588, 600, 33], 4, text="Last fights", color=MUTED),
        label([92, 628, 900, 33], 4, text="No fights yet", color=MUTED, need_bind="hist.none"),
    ]
    for slot in range(HISTORY_SLOTS):
        widgets.append(label([92, 628 + slot * 42, 1056, 33], 4, bind_text=f"hist.{slot}.text",
                             wrap_width=1056, max_lines=1, fit_text=True,
                             color=INK if not slot else MUTED, need_bind=f"hist.{slot}.show"))
    # Totals over every session, kept in the dashboard's saved switches.
    widgets.append(label([64, 804, 600, 33], 4, text="All time, with this companion", color=MUTED))
    widgets += themed([64, 844, 1112, 84], RAISED, framed=False)
    for column, (title, key) in enumerate((("Battles", "life.battles"), ("Defeated", "life.defeated"),
                                           ("Damage", "life.dealt"))):
        x = 92 + column * 290
        widgets.append(label([x, 852, 280, 25], 3, text=title, color=MUTED))
        widgets.append({"type": "value", "rect": [x, 884, 280, 33], "text": "", "text_scale": 4,
                        "color": GOOD, "bind": key, "group": True, "group_sep": ","})
    widgets.append(label([962, 852, 200, 25], 3, text="Time", color=MUTED))
    widgets.append(label([962, 884, 200, 33], 4, bind_text="life.time", color=GOOD))
    widgets.append(label([40, 968, 800, 25], 3, color=MUTED,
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
    # Screen off: a black page for the OLED; a tap anywhere brings the map back.
    widgets += themed_button("screen_off", [884, 950, 316, 60], "show_off")
    widgets.append(label([1042, 964, 0, 33], 4, text="Screen off", align="center", color=MUTED))
    widgets += loader_status()
    return {"id": "stats", "title": "Session", "widgets": widgets}


def party_page(game_name, version, party_size, has_levels=True):
    """One wide card per member: level, experience, HP, magic, ailments and a
    line showing how HP moved over the last two minutes.

    The middle column (x 520 to 840) is one grid at both card heights: the HP
    caption and number at the top, the HP bar at y+62, then at y+86 LEVEL UP
    or the experience still needed on the left and the last HP change on the
    right, and the helpful conditions at y+114. A game without levels (FF II)
    has no Lv and EXP line, so its MP and ailment lines move up."""
    pitch = 200 if party_size <= 4 else 160
    widgets = header(game_name, "party") + [
        label([40, 92, 700, 33], 4, text="Party", color=MUTED),
        label([1200, 98, 0, 25], 3, text=f"v{version}", align="right", color=MUTED),
        label([620, 480, 0, 42], 5, bind_text="party.status", align="center", color=MUTED,
              need_bind="!party.ready"),
        # in the same place; the party status is empty until the reader runs
        label([620, 480, 0, 42], 5, text="Reader has not started", align="center", color=MUTED,
              need_bind="!module_ready"),
    ]
    for slot in range(party_size):
        prefix = f"party.{slot}"
        y = TOP + slot * pitch
        tall = pitch - 8
        present = {"need_bind": f"{prefix}.present"}
        widgets += themed([40, y, 1160, tall], PANEL, f"{prefix}.present")
        widgets.append({**box([43, y + 3, 10, tall - 6], WARN, f"{prefix}.low"), "pulse": True})
        widgets.append(box([43, y + 3, 10, tall - 6], BAD, f"{prefix}.ko"))
        widgets.append(label([72, y + 10, 420, 42], 5, bind_text=f"{prefix}.name", wrap_width=420,
                             max_lines=1, fit_text=True, text_min_scale=3, **present))
        if has_levels:
            widgets += [
                {"type": "value", "rect": [72, y + 62, 200, 33], "text": "Lv ", "text_scale": 4,
                 "color": MUTED, "bind": f"{prefix}.level", "need_bind": f"{prefix}.level_show"},
                {"type": "value", "rect": [200, y + 62, 300, 33], "text": "EXP ", "text_scale": 4,
                 "color": MUTED, "bind": f"{prefix}.exp", "group": True, "group_sep": ",",
                 "need_bind": f"{prefix}.exp_show"},
            ]
        magic, ailments = (104, 140 if pitch == 200 else 126) if has_levels else (62, 104)
        widgets += [
            label([72, y + magic, 420, 25], 3, bind_text=f"{prefix}.mp", color=MANA, wrap_width=420,
                  max_lines=1, fit_text=True, text_min_scale=2, need_bind=f"{prefix}.mp_show"),
            label([72, y + ailments, 420, 25], 3, bind_text=f"{prefix}.status", color=WARN,
                  wrap_width=420, max_lines=1, fit_text=True, text_min_scale=2,
                  need_bind=f"{prefix}.ailing"),
            label([520, y + 12, 80, 33], 4, text="HP", color=MUTED, **present),
        ]
        for state, color in (("ok", INK), ("low", WARN), ("ko", BAD)):
            widgets += [
                {"type": "value", "rect": [840, y + 10, 0, 42], "text": "", "text_scale": 5,
                 "color": color, "align": "right", "bind": f"{prefix}.roll",
                 "max_bind": f"{prefix}.max_hp", "max_sep": " / ", "need_bind": f"{prefix}.{state}"},
                {"type": "bar", "rect": [520, y + 62, 320, 14], "bind": f"{prefix}.bar",
                 "max_bind": f"{prefix}.bar_max", "frame": 0, "bg": TRACK,
                 "color": GOOD if state == "ok" else color, "need_bind": f"{prefix}.{state}"},
            ]
        widgets += [
            label([520, y + 86, 320, 25], 3, text="LEVEL UP", color=GOOD, need_bind=f"{prefix}.levelup"),
            # experience still needed, in the same place; never drawn together with LEVEL UP
            {"type": "value", "rect": [520, y + 86, 320, 25], "text": "Next ", "text_scale": 3,
             "color": MUTED, "bind": f"{prefix}.next", "group": True, "group_sep": ",",
             "need_bind": f"{prefix}.next_show"},
            # the last HP change, for a moment: damage in red, healing in green
            label([840, y + 86, 0, 33], 4, bind_text=f"{prefix}.hit", align="right", color=BAD,
                  need_bind=f"{prefix}.hurt"),
            label([840, y + 86, 0, 33], 4, bind_text=f"{prefix}.hit", align="right", color=GOOD,
                  need_bind=f"{prefix}.healed"),
            # in battle: Haste, Protect and the other helpful conditions
            label([520, y + 114, 320, 25], 3, bind_text=f"{prefix}.buffs", color=GOOD, wrap_width=320,
                  max_lines=1, fit_text=True, text_min_scale=2, need_bind=f"{prefix}.buffs_show"),
            # HP as a share of maximum, one point a second, two minutes across
            label([868, y + 10, 300, 25], 3, text="HP, last two minutes", color=MUTED, **present),
            {"type": "chart", "id": f"hp_history_{slot}", "rect": [868, y + 40, 308, tall - 56],
             "bind": f"{prefix}.pct", "samples": 120, "interval_ms": 1000, "style": "line",
             "min": 0, "max": 100, "bg": TRACK, "color": GOOD, **present},
        ]
    widgets += loader_status()
    return {"id": "party", "title": "Party", "widgets": widgets}


def log_page(game_name, version):
    """Every kind of enemy met this session: two columns of cards, in the order met."""
    widgets = header(game_name, "log") + [
        label([40, 92, 700, 33], 4, text="Enemies met this session", color=MUTED),
        label([1200, 98, 0, 25], 3, text=f"v{version}", align="right", color=MUTED),
        *waiting_status(),
        label([620, 480, 0, 42], 5, text="No enemies met yet", align="center", color=MUTED,
              need_bind="log.none"),
    ]
    for slot in range(LOG_SLOTS):
        prefix = f"log.{slot}"
        x, y = 40 + (slot % 2) * 588, TOP + (slot // 2) * 114
        widgets += themed([x, y, 572, 108], PANEL, f"{prefix}.show")
        widgets += [
            label([x + 20, y + 8, 532, 33], 4, bind_text=f"{prefix}.name", wrap_width=532,
                  max_lines=1, fit_text=True, need_bind=f"{prefix}.show"),
            label([x + 20, y + 46, 532, 25], 3, bind_text=f"{prefix}.line", color=MUTED,
                  wrap_width=532, max_lines=1, fit_text=True, need_bind=f"{prefix}.show"),
            label([x + 20, y + 76, 532, 25], 3, bind_text=f"{prefix}.extra", color=WARN,
                  wrap_width=532, max_lines=1, fit_text=True, text_min_scale=2,
                  need_bind=f"{prefix}.extra_show"),
        ]
    widgets.append(label([40, 968, 700, 25], 3, color=MUTED, need_bind="!@flag:details",
                         text="Levels and weaknesses show with Enemy details on."))
    widgets.append(label([40, 1004, 700, 25], 3, color=WARN, need_bind="log.full",
                         text="The list is full; newer kinds are not added."))
    widgets += details_switch()
    widgets += loader_status()
    return {"id": "log", "title": "Enemies", "widgets": widgets}


def off_page():
    return {"id": "off", "title": "Screen off", "widgets": [
        {"type": "button", "id": "wake", "rect": [0, 0, CANVAS_W, CANVAS_H], "text": "",
         "bg": "#FF000000", "border": 0, "on_tap": "show_field"},
        label([620, 520, 0, 33], 4, text="Tap to wake", align="center", color="#FF2A2A2A"),
    ]}


def details_switch():
    return themed_button("details", [784, 950, 416, 60], "toggle_details") + [
        label([992, 964, 0, 33], 4, text="Enemy details: OFF", align="center", color=MUTED,
              need_bind="!@flag:details"),
        label([992, 964, 0, 33], 4, text="Enemy details: ON", align="center", color=WARN,
              need_bind="@flag:details"),
    ]


def party_row(slot, roomy):
    """Name and level, HP numbers and bar, an MP line and an ailment line. The
    HP numbers and bar exist three times, one per state (fine, low, KO). With
    four members the rows are taller and spaced out; with five they are compact."""
    prefix = f"party.{slot}"
    pitch, tall, name, hp, bar, thick, magic, ail = \
        (200, 194, 12, 62, 104, 12, 126, 158) if roomy else (160, 154, 6, 50, 88, 10, 103, 127)
    y = TOP + slot * pitch
    present = {"need_bind": f"{prefix}.present"}
    widgets = themed([784, y, 416, tall], PANEL, f"{prefix}.present") + [
        box([787, y + 3, 410, tall - 6], "#FF4A2A1E", f"{prefix}.low"),
        box([787, y + 3, 410, tall - 6], "#FF3A1F2B", f"{prefix}.ko"),
        {**box([787, y + 3, 8, tall - 6], WARN, f"{prefix}.low"), "pulse": True},
        box([787, y + 3, 8, tall - 6], BAD, f"{prefix}.ko"),
        label([808, y + name, 250, 42], 5, bind_text=f"{prefix}.name",
              wrap_width=250, max_lines=1, fit_text=True, **present),
        {"type": "value", "rect": [1176, y + name + 6, 0, 33], "text": "Lv ", "text_scale": 4,
         "color": MUTED, "align": "right", "bind": f"{prefix}.level",
         "need_bind": f"{prefix}.level_show"},
    ]
    for state, color in (("ok", INK), ("low", WARN), ("ko", BAD)):
        gate = {"need_bind": f"{prefix}.{state}"}
        widgets += [
            {"type": "value", "rect": [808, y + hp, 368, 33], "text": "HP ", "text_scale": 4,
             "color": color, "bind": f"{prefix}.roll", "max_bind": f"{prefix}.max_hp",
             "max_sep": " / ", **gate},
            {"type": "bar", "rect": [808, y + bar, 368, thick], "bind": f"{prefix}.bar",
             "max_bind": f"{prefix}.bar_max", "frame": 0, "bg": TRACK,
             "color": GOOD if state == "ok" else color, **gate},
        ]
    widgets += [
        # the last HP change, for a moment: damage in red, healing in green
        label([1176, y + hp, 0, 33], 4, bind_text=f"{prefix}.hit", align="right", color=BAD,
              need_bind=f"{prefix}.hurt"),
        label([1176, y + hp, 0, 33], 4, bind_text=f"{prefix}.hit", align="right", color=GOOD,
              need_bind=f"{prefix}.healed"),
        label([808, y + magic, 290, 25], 3, bind_text=f"{prefix}.mp", color=MANA,
              wrap_width=290, max_lines=1, fit_text=True, text_min_scale=2,
              need_bind=f"{prefix}.mp_show"),
        label([1176, y + magic, 0, 25], 3, text="LOW", align="right", color=WARN,
              need_bind=f"{prefix}.low"),
        label([808, y + ail, 228, 25], 3, bind_text=f"{prefix}.status", color=WARN,
              wrap_width=228, max_lines=1, fit_text=True, text_min_scale=2,
              need_bind=f"{prefix}.ailing"),
        # LEVEL UP or, in battle, the first helpful condition and how many more
        label([1176, y + ail, 0, 25], 3, text="LEVEL UP", align="right", color=GOOD,
              need_bind=f"{prefix}.levelup"),
        label([1176, y + ail, 0, 25], 3, bind_text=f"{prefix}.buffs_short", align="right", color=GOOD,
              wrap_width=120, max_lines=1, fit_text=True, text_min_scale=2,
              need_bind=f"{prefix}.buffs_show"),
    ]
    return widgets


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


def live_manifest(title_id, name, game_name, module, party_size, version, theme=0, has_levels=True):
    """Create the UI only after a verified build and compiled module exist.
    has_levels is false for a game without character levels (FF II)."""
    if not module.get("build_ids") or "android-arm64-v8a" not in module.get("libraries", {}):
        raise ValueError("A verified build ID and Android module are required")
    x, top, side = MAP
    cx, cy = x + side // 2, top + side // 2

    widgets = header(game_name, "field")
    widgets += [
        # the map's own title (a floor or a town), else "Minimap"; also when no module runs
        label([x, 92, side, 33], 4, text="Minimap", color=MUTED, need_bind="!map.title_or_battle"),
        label([x, 92, 240, 33], 4, bind_text="map.title", wrap_width=240, max_lines=1, fit_text=True,
              text_min_scale=3, need_bind="map.title_show"),
        # how the fight opened, and whether the party can run
        label([x + side, 96, 0, 25], 3, bind_text="battle.opening", align="right", color=WARN,
              need_bind="battle.opening_show"),
        # with details on: how close the next random encounter is
        label([x + 330, 96, 0, 25], 3, text="Danger", align="right", color=MUTED,
              need_bind="encounter.show"),
        {"type": "bar", "rect": [x + 342, 102, 120, 12], "bind": "encounter.value",
         "max_bind": "encounter.max", "frame": 0, "bg": TRACK, "color": BAD,
         "need_bind": "encounter.show"},
        label([x, 92, side, 33], 4, text="Enemies", color=MUTED, need_bind="battle.active"),
        label([784, 92, 300, 33], 4, text="Party", color=MUTED),
        label([1200, 98, 0, 25], 3, text=f"v{version}", align="right", color=MUTED),
    ]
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
    widgets += [label([x + side, 96, 0, 25], 3, text=text, align="right", color=MUTED,
                      need_bind="minimap.ready", hide_bind="map.level", keep_min=level, keep_max=level)
                for level, text in enumerate(("Tap the map to zoom", "Zoom 1 of 2", "Zoom 2 of 2"))]
    # Parked vehicles: white squares in a fixed colour, like the landmarks, and
    # drawn before them: a vehicle by a town never hides whether the town was
    # visited. The legend names them under the map; the name line under the
    # map names the nearest one.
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
        # World-map legend and the place the party is standing next to.
        box([x, 852, 14, 14], PLACE, "landmark.any"),
        label([x + 22, 846, 150, 25], 3, text="Place", color=MUTED, need_bind="landmark.any"),
        box([x + 130, 852, 14, 14], EXIT, "landmark.any"),
        label([x + 152, 846, 150, 25], 3, text="Exit", color=MUTED, need_bind="landmark.any"),
        box([x + 240, 852, 14, 14], GATE, "landmark.any"),
        label([x + 262, 846, 150, 25], 3, text="Gate", color=MUTED, need_bind="landmark.any"),
        box([x + 350, 852, 14, 14], UNVISITED, "landmark.any"),
        label([x + 372, 846, 160, 25], 3, text="Not visited", color=MUTED, need_bind="landmark.any"),
        label([x + side, 846, 0, 25], 3, bind_text="landmark.progress", align="right", color=GOOD,
              need_bind="landmark.progress_show"),
        label([x, 876, side - 230, 33], 4, bind_text="landmark.name", wrap_width=side - 230,
              max_lines=1, fit_text=True, need_bind="landmark.near"),
        label([x + side, 880, 0, 25], 3, bind_text="landmark.chests", align="right", color=GOOD,
              need_bind="landmark.chests_known"),
        label([x, 912, side, 25], 3, bind_text="landmark.shops", color=PLACE, wrap_width=side,
              max_lines=1, fit_text=True, need_bind="landmark.shops_known"),
        # The legend row above is full, so the vehicles' entry takes the shop
        # line while there is a vehicle on the map and no shop line to show.
        {**box([x, 918, 14, 14], VEHICLE, "vehicle.any"), **SHOPLESS},
        label([x + 22, 912, 150, 25], 3, text="Vehicle", color=MUTED, need_bind="vehicle.any", **SHOPLESS),
    ]
    # Battle: this panel covers the map area until the battle ends.
    widgets += themed([x, top, side, side], PANEL, "battle.active")
    widgets.append(label([cx, cy - 36, 0, 72], 4, text="Reading enemies", align="center",
                         text_center_h=72, color=MUTED, need_bind="battle.empty"))
    for slot in range(ENEMY_SLOTS):
        widgets.extend(enemy_row(slot))
    # Under the enemy list: how the whole fight stands, and (with details on)
    # the experience and gil the enemies carry.
    widgets += [
        label([x, 852, side, 33], 4, bind_text="battle.summary", wrap_width=side, max_lines=1,
              fit_text=True, need_bind="battle.summary_show"),
        label([x, 888, side, 25], 3, bind_text="battle.stats", color=MUTED, wrap_width=side,
              max_lines=1, fit_text=True, need_bind="battle.summary_show"),
        label([x, 916, side, 25], 3, bind_text="battle.reward", color=PLACE, wrap_width=side,
              max_lines=1, fit_text=True, need_bind="battle.reward_show"),
    ]
    for slot in range(party_size):
        widgets.extend(party_row(slot, party_size <= 4))
    widgets += [
        label([808, TOP + 20, 368, 72], 4, bind_text="party.status", text_center_h=72,
              wrap_width=368, max_lines=3, need_bind="!party.ready"),
        label([808, TOP + 20, 368, 72], 4, text="Reader has not started", text_center_h=72,
              wrap_width=368, max_lines=2, need_bind="!module_ready"),
    ]
    # Bottom strip: gil and play time, then the optional enemy details.
    widgets += themed([x, 950, side, 60], RAISED, "info.show", framed=False)
    widgets += [
        label([x + 18, 964, 380, 33], 4, bind_text="info.text", wrap_width=380, max_lines=1,
              fit_text=True, need_bind="info.show"),
        # since the companion started
        label([x + side - 18, 968, 0, 25], 3, bind_text="session.text", align="right", color=MUTED,
              need_bind="session.show"),
        # for a few seconds after a fight, in the same place
        label([x + side - 18, 968, 0, 25], 3, bind_text="recap.text", align="right", color=GOOD,
              need_bind="recap.show"),
    ]
    widgets += details_switch()
    widgets += loader_status()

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
                    # The map page opens without a fade: a zoomed view is brought up to
                    # date one frame after its page is shown, and a fade would hold the
                    # out-of-date frame on screen for its whole length.
                    **{action: {"kind": "page", "page": page_id} if page_id == "field" else
                       {"kind": "page", "page": page_id, "transition": "fade", "duration_ms": 160}
                       for page_id, _, action in PAGES}},
        # every 20 seconds the totals the module publishes are stored in the saved switches
        "enforce": [{"action": f"keep_{flag}", "every_ms": 20000} for flag in LIFETIME],
        "pages": [{"id": "field", "title": "Map, battle and party", "widgets": widgets},
                  party_page(game_name, version, party_size, has_levels),
                  stats_page(game_name, version), log_page(game_name, version), off_page()],
    }
