"""Generate, build and check the Sea of Stars companion.

    python3 tools/sea-of-stars/package.py manifest
        Writes packages/SeaOfStars/dualscreen/manifest.json, the HUD icons and the chart marker
        atlas. Needs Pillow only: no game files.
    python3 tools/sea-of-stars/package.py module --sdk <Eden Duo checkout>/src --llvm-bin <bin> [--out DIR]
        Builds the stripped Android arm64 module and runs the module tests on this machine.
    python3 tools/sea-of-stars/package.py load-plan --llvm-bin <bin> [--nso <update exefs main> | --layout JSON]
        Writes packages/SeaOfStars/dualscreen/guest/<build>/load-plan.json from the update's main NSO
        (default: $SEA_OF_STARS_DUMP/update/exefs/main; needs lz4), or from the layout numbers of
        its header given as JSON.
    python3 tools/sea-of-stars/package.py user-folder [--out DIR]
        Writes the player's user folder (charts, icons, portraits, enemy portraits, fonts) from the
        extraction outputs next to this script. Needs the player's own dump; nothing of it is shipped.
    python3 tools/sea-of-stars/package.py headers
        Regenerates the three lookup headers from the extraction outputs (maintainers only).
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
from struct import iter_unpack
import subprocess
from hud_icons import TYPE_ART, hud_icon_pngs, navigation_atlas_png
from extract_portraits import OPTIONAL as OPTIONAL_PORTRAITS, PORTRAITS


ROOT = Path(__file__).resolve().parent
REPO = ROOT.parents[1]
SOURCE = REPO / "native" / "modules" / "sea-of-stars"
PACKAGE = REPO / "packages" / "SeaOfStars" / "dualscreen"
TITLE = "01008C0016544000"
VERSION = "1.0.0"
NAME = "Sea of Stars"
BUILD = re.search(r'#define BUILD "([0-9A-F]{64})"', (SOURCE / "companion.c").read_text())[1]
DEFAULT_FONT = "copy1056"
MIN_RUNTIME = 25
INK = "#FFF1F4F2"
MUTED = "#FFB3CDE4"
PANEL = "#FF111F39"
EDGE = "#FF345472"
GOLD = "#FFFFDA89"
TEAL = "#FF6BF2DD"
CORAL = "#FFDE9A70"
LAVENDER = "#FFC1A5FF"
TABS = ("Chart", "Gear", "Skills", "Bag", "Relics", "Lineup", "Bestiary")


def label(x, y, w, text=None, bind=None, color=INK, scale=4, **options):
    item = {"type": "label", "rect": [x, y, w, 45], "color": color,
            "text_scale": scale, "max_lines": 1, **options}
    if w:
        item.update(wrap_width=w, fit_text=True, text_min_scale=2)
    if text is not None:
        item["text"] = text
    if bind is not None:
        item["bind_text"] = bind
    return item


def box(x, y, w, h, fill=PANEL, frame=None, **options):
    return {"type": "rect", "rect": [x, y, w, h], "bg": fill,
            "color": frame or fill, "frame": 2 if frame else 0, **options}


def value(x, y, w, prefix, bind, color=INK, **options):
    return {"type": "value", "rect": [x, y, w, 42], "text": prefix,
            "text_scale": 4, "color": color, "bind": bind, **options}


def tab_gate(index):
    return {"hide_bind": "ui.tab", "keep_min": index, "keep_max": index}


def touch_row(name, x, y, width, height, **gate):
    return {"type": "button", "id": name, "rect": [x, y, width, height], "text": "",
            "bg": "#00000000", "border": 0, "on_tap": name, **gate}


def battle_inspector():
    chart = tab_gate(0)
    picked = {"need_bind": "battle.inspect", **chart}
    widgets = [
        box(58, 278, 646, 655, "#FF142943", EDGE, **picked),
        box(77, 290, 122, 128, "#FF132630", EDGE, **picked),
        portrait(82, 298, 111, "inspect.art", "inspect.art_show", **chart),
        value(138, 343, 0, "Foe ", "inspect.index", align="center", text_scale=3,
              color=MUTED, need_bind="inspect.no_art", **chart),
        label(215, 301, 308, bind="inspect.name", color=GOLD, scale=5, **picked),
        value(215, 365, 253, "HP ", "inspect.hp", color=CORAL, need_bind="inspect.raw_show", **chart),
        value(215, 365, 253, "HP ", "inspect.hp", color=CORAL, max_bind="inspect.maximum",
              max_sep=" / ", need_bind="inspect.max_show", **chart),
        value(675, 365, 0, "", "inspect.percent", color=CORAL, align="right",
              suffix="%", need_bind="inspect.max_show", **chart),
        {"type": "bar", "rect": [215, 407, 461, 9], "bg": "#FF374B57", "color": CORAL,
         "bind": "inspect.hp", "max_bind": "inspect.maximum", "need_bind": "inspect.max_show", **chart},
        value(78, 494, 338, "Locks ", "inspect.lock_count", color=TEAL, text_scale=3,
              max_bind="inspect.lock_initial", max_sep=" / ", need_bind="inspect.lock_show", **chart),
        value(322, 494, 254, "Visible matches ", "inspect.matches", color=TEAL, text_scale=3,
              need_bind="inspect.match_show", **chart),
        value(675, 339, 0, "Turns to act ", "inspect.turns", color=GOLD, align="right", text_scale=3,
              need_bind="inspect.turns_show", **chart),
        label(675, 339, 0, "Ready to act", color=GOLD, align="right", scale=3,
              need_bind="inspect.cast_ready", **chart),
        label(675, 339, 0, "Defeated", color=MUTED, align="right", scale=3,
              need_bind="inspect.defeated", **chart),
        value(675, 494, 0, "+", "inspect.more", color=MUTED, align="right", text_scale=3,
              need_bind="inspect.more_show", **chart),
        label(78, 680, 599, "Recent HP changes", color=GOLD, need_bind="inspect.details", **chart),
        label(78, 734, 592, "No changes observed", color=MUTED, scale=3,
              need_bind="inspect.history_empty", **chart),
        label(78, 514, 590, "Affinity data unavailable", color=MUTED, scale=3,
              need_bind="affinity.unavailable", **chart),
        label(78, 514, 590, "No weaknesses or resistances", color=MUTED, scale=3,
              need_bind="affinity.neutral", **chart),
        box(78, 807, 598, 54, "#FF1B3250", EDGE, need_bind="affinity.move_show", **chart),
        label(92, 825, 403, "Listed move types", color=TEAL, scale=3,
              need_bind="affinity.move_show", **chart),
        label(660, 821, 0, bind="affinity.move_factor", color=TEAL, align="right",
              need_bind="affinity.move_show", **chart),
        label(78, 510, 596, "Active shields", color=GOLD, need_bind="inspect.shields", **chart),
        label(78, 561, 596, "Shield data unavailable", color=MUTED, scale=3,
              need_bind="shield.unavailable", **chart),
        label(78, 561, 596, "No active shields", color=MUTED, scale=3, need_bind="shield.empty", **chart),
    ]
    widgets.extend(touch_button("battle_back", "Back", 523, 290, 154, 42, **picked))
    widgets.extend(touch_button("battle_prev", "Prev", 481, 885, 92, 40, need_bind="inspect.prev", **chart))
    widgets.extend(touch_button("battle_next", "Next", 585, 885, 92, 40, need_bind="inspect.next", **chart))
    bestiary = touch_button("battle_bestiary", "Bestiary", 78, 885, 154, 40, need_bind="inspect.book_show", **chart)
    bestiary[0]["payload"] = "$inspect.book_id"
    widgets.extend(bestiary)
    for button, text, x, width, active in (
        ("battle_affinities", "Weaknesses", 78, 170, "inspect.affinities"),
        ("battle_cast_hp", "Cast and HP", 260, 185, "inspect.details"),
        ("battle_shields", "Shields", 457, 172, "inspect.shields"),
    ):
        control = touch_button(button, text, x, 439, width, 43, **picked)
        control[1]["text_scale"] = 3
        widgets.extend(control)
        widgets.append(box(x + 4, 478, width - 8, 3, TEAL, need_bind=active, **chart))
    for i in range(5):
        key, y = f"shield.{i}", 552 + 61 * i
        show = {"need_bind": key + ".show", **chart}
        widgets.extend([
            box(78, y, 598, 52, "#FF1B3250", EDGE, **show),
            label(95, y + 13, 285, bind=key + ".name", **show),
            value(661, y + 15, 0, "", key + ".remaining", color=LAVENDER, align="right",
                  text_scale=3, suffix=" HP left", need_bind=key + ".hp", **chart),
            value(661, y + 15, 0, "", key + ".remaining", color=LAVENDER, align="right",
                  text_scale=3, suffix=" hits left", need_bind=key + ".hits", **chart),
        ])
    for i in range(15):
        key = f"affinity.{i}"
        x, y = 78 + 201 * (i % 3), 505 + 57 * (i // 3)
        show = {"need_bind": key + ".show", **chart}
        widgets.extend([
            box(x, y, 195, 50, "#FF1B3250", EDGE, **show),
            box(x, y, 195, 50, "#FF254753", TEAL, need_bind=key + ".match", **chart),
            portrait(x + 8, y + 9, 33, key + ".type", key + ".show", **chart),
            label(x + 49, y + 6, 134, bind=key + ".type", scale=3, **show),
            label(x + 185, y + 28, 0, bind=key + ".factor", color=INK, align="right", scale=2, **show),
            label(x + 49, y + 29, 70, "Weak", color=GOLD, scale=2, need_bind=key + ".weak", **chart),
            label(x + 49, y + 29, 70, "Resists", color=TEAL, scale=2, need_bind=key + ".resist", **chart),
            label(x + 49, y + 29, 70, "Immune", color=LAVENDER, scale=2, need_bind=key + ".immune", **chart),
        ])
    for i in range(24):
        key = f"inspectlock.{i}"
        x, y = 78 + 100 * (i % 6), 532 + 35 * (i // 6)
        widgets.extend([
            box(x, y, 93, 34, "#FF344956", need_bind=key + ".show", **chart),
            box(x, y, 93, 34, "#FF245848", TEAL, need_bind=key + ".match", **chart),
            portrait(x + 5, y + 5, 24, key + ".name", key + ".show", **chart),
            label(x + 32, y + 10, 58, bind=key + ".name", scale=2, need_bind=key + ".show", **chart),
        ])
    for i in range(4):
        key, y = f"hpchange.{i}", 722 + 39 * i
        widgets.extend([
            box(77, y, 600, 38, "#FF1B3250", need_bind=key + ".show", **chart),
            value(93, y + 7, 240, "", key + ".delta", color=CORAL, text_scale=3,
                  need_bind=key + ".loss", **chart),
            value(93, y + 7, 240, "+", key + ".delta", color=TEAL, text_scale=3,
                  need_bind=key + ".gain", **chart),
            value(662, y + 7, 0, "HP after change ", key + ".after", align="right", text_scale=3,
                  need_bind=key + ".show", **chart),
        ])
    return widgets


def battle_log_widgets(chart):
    visible = {"need_bind": "battle.log", **chart}
    widgets = [
        box(54, 242, 654, 702, PANEL, **visible),
        label(76, 261, 423, "Enemy HP log", color=GOLD, scale=5, **visible),
        label(77, 317, 606, "Latest observed changes", color=MUTED, scale=3, **visible),
        label(77, 398, 606, "No enemy HP changes observed yet", color=MUTED, scale=3,
              need_bind="battle.log_empty", **chart),
    ]
    widgets += touch_button("battle_log_close", "Back", 536, 253, 146, 50, **visible)
    for i in range(8):
        key, y = f"blog.{i}", 356 + 70 * i
        show = {"need_bind": key + ".show", **chart}
        widgets.extend([
            box(75, y, 609, 62, "#FF1B3250" if i % 2 == 0 else "#FF142943", **show),
            value(89, y + 21, 36, "", key + ".index", color=MUTED, text_scale=3, **show),
            label(135, y + 19, 260, bind=key + ".name", **show),
            value(519, y + 20, 0, "", key + ".delta", color=CORAL, align="right", text_scale=3,
                  need_bind=key + ".loss", **chart),
            value(519, y + 20, 0, "+", key + ".delta", color=TEAL, align="right", text_scale=3,
                  need_bind=key + ".gain", **chart),
            value(665, y + 20, 0, "HP ", key + ".hp", align="right", text_scale=3, **show),
        ])
    return widgets


def threat_widgets(chart):
    visible = {"need_bind": "battle.threats", **chart}
    widgets = [
        box(54, 242, 654, 702, PANEL, **visible),
        label(76, 261, 430, "Enemy threats", color=GOLD, scale=5, **visible),
        box(77, 334, 178, 3, TEAL, need_bind="threat.by_turn", **chart),
        box(267, 334, 178, 3, TEAL, need_bind="threat.by_hp", **chart),
        value(680, 313, 0, "Ready ", "threat.ready_count", color=GOLD, align="right",
              text_scale=3, need_bind="threat.ready_show", **chart),
        label(77, 395, 600, "No living enemies", color=MUTED, scale=3, need_bind="threat.empty", **chart),
        portrait(78, 339, 24, "battle.move_art", "threat.move_art_show", **chart),
        label(113, 342, 545, bind="battle.move", color=TEAL, scale=3, need_bind="threat.move_show", **chart),
    ]
    widgets += touch_button("sort_turn", "Next turn", 77, 292, 178, 42, **visible)
    widgets += touch_button("sort_hp", "Lowest HP", 267, 292, 178, 42, **visible)
    widgets += touch_button("battle_threats_close", "Back", 536, 253, 146, 50, **visible)
    for i in range(8):
        key, y = f"threat.{i}", 370 + 70 * i
        show = {"need_bind": key + ".show", **chart}
        hit = touch_row(f"threat_row_{i}", 66, y, 627, 64, **show)
        hit.update(on_tap="threat_inspect", payload="$" + key + ".id")
        widgets.extend([
            box(66, y, 627, 64, "#FF1B3250", **show),
            box(66, y, 627, 64, "#FF303D40", GOLD, need_bind=key + ".ready", **chart),
            box(66, y, 627, 64, "#FF254753", TEAL, need_bind=key + ".target", **chart),
            portrait(73, y + 5, 53, key + ".art", key + ".art_show", **chart),
            hud_icon("bestiary", 86, y + 16, 25, need_bind=key + ".no_art", **chart),
            value(75, y + 49, 32, "", key + ".index", color=MUTED, text_scale=2, **show),
            label(138, y + 8, 338, bind=key + ".name", **show),
            value(678, y + 10, 0, "HP ", key + ".hp", color=CORAL, align="right", text_scale=3,
                  need_bind=key + ".raw_show", **chart),
            value(678, y + 10, 0, "HP ", key + ".hp", color=CORAL, align="right", text_scale=3,
                  max_bind=key + ".max", max_sep="/", need_bind=key + ".max_show", **chart),
            hud_icon("hidden", 137, y + 36, 18, need_bind=key + ".locks_show", **chart),
            value(159, y + 42, 94, "Locks ", key + ".locks", color=MUTED, text_scale=2,
                  need_bind=key + ".locks_show", **chart),
            value(255, y + 42, 119, "Matches ", key + ".matches", color=TEAL, text_scale=2,
                  need_bind=key + ".matches_show", **chart),
            hud_icon("gear", 385, y + 36, 18, need_bind=key + ".shield", **chart),
            label(408, y + 42, 93, "Shielded", color=LAVENDER, scale=2, need_bind=key + ".shield", **chart),
            label(678, y + 39, 0, "Ready to act", color=GOLD, align="right", scale=3,
                  need_bind=key + ".ready", **chart),
            value(678, y + 39, 0, "", key + ".turns", color=GOLD, align="right", text_scale=3,
                  suffix=" to act", need_bind=key + ".turns_show", **chart),
            label(678, y + 41, 0, "Countdown unknown", color=MUTED, align="right", scale=2,
                  need_bind=key + ".turns_unknown", **chart),
            hit,
        ])
    return widgets


def bestiary_panel():
    gate = tab_gate(6)
    detail = {"need_bind": "book.ready", **gate}
    widgets = [
        box(742, 173, 458, 788, PANEL, EDGE, **gate),
        label(62, 193, 275, "Bestiary", color=GOLD, scale=5, **gate),
        value(686, 199, 0, "Seen this session ", "book.count", color=TEAL, align="right", text_scale=3, **gate),
        label(78, 339, 585, "Encounter a monster to add it here.", color=MUTED, scale=3,
              need_bind="book.no_discoveries", **gate),
        label(78, 339, 585, "No monsters recorded in this battle.", color=MUTED, scale=3,
              need_bind="book.no_battle", **gate),
        label(78, 339, 585, "Mark a monster as a favorite to find it here.", color=MUTED, scale=3,
              need_bind="book.no_favorites", **gate),
        label(765, 197, 411, bind="book.name", color=GOLD, scale=5, **detail),
        box(763, 240, 142, 139, "#FF132630", EDGE, **detail),
        portrait(768, 244, 132, "book.art", "book.art_show", **gate),
        hud_icon("bestiary", 804, 277, 60, need_bind="book.no_art", **gate),
        label(918, 241, 264, "Observed max HP", color=MUTED, scale=3, **detail),
        value(918, 270, 263, "", "book.hp_low", color=CORAL, text_scale=4, need_bind="book.hp_single", **gate),
        value(918, 270, 263, "", "book.hp_low", color=CORAL, text_scale=4,
              max_bind="book.hp_high", max_sep="-", need_bind="book.hp_range", **gate),
        label(918, 274, 260, "Unavailable", color=MUTED, scale=3, need_bind="book.hp_unknown", **gate),
        value(918, 319, 263, "Battles seen ", "book.battles", color=TEAL, text_scale=3, **detail),
        value(918, 350, 263, "Alive now ", "book.live", color=GOLD, text_scale=3,
              need_bind="book.live_show", **gate),
        label(918, 392, 262, "Last seen in", color=MUTED, scale=2, need_bind="book.area_show", **gate),
        label(918, 414, 262, bind="book.area", color=INK, scale=3, need_bind="book.area_show", **gate),
        box(764, 470, 414, 2, EDGE, **detail),
        label(765, 489, 258, "Observed affinities", color=GOLD, scale=3, need_bind="book.profile", **gate),
        label(765, 489, 258, "Live targets", color=GOLD, scale=3, need_bind="book.open_profile", **gate),
        label(765, 537, 411, "Affinity data unavailable", color=MUTED, scale=3,
              need_bind="book.affinity_unknown", **gate),
        label(765, 537, 411, "No weaknesses or resistances observed", color=MUTED, scale=3,
              need_bind="book.affinity_neutral", **gate),
        label(765, 542, 411, "No targets of this type remain", color=MUTED, scale=3,
              need_bind="book.live_empty", **gate),
        value(383, 908, 0, "", "book.page", color=MUTED, align="center", text_scale=3,
              max_bind="book.pages", max_sep=" / ", **detail),
    ]
    actions = {}
    for action, title, bind, mode in (
        ("book_show_live", "Live targets", "book.open_live", 1),
        ("book_show_profile", "Affinities", "book.open_profile", 0),
    ):
        widgets += touch_button(action, title, 1027, 477, 150, 39, need_bind=bind, **gate)
        actions[action] = {"kind": "module", "action": "book_mode", "argument": mode}
    actions["book_inspect"] = {"kind": "module", "action": "book_inspect", "argument": "$payload"}
    for action, title, x, w, argument, indicator in (
        ("book_all", "All", 59, 125, 0, "book.all"),
        ("book_battle", "This battle", 196, 167, 1, "book.battle"),
        ("book_favorites", "Favorites", 375, 153, 2, "book.favorites"),
    ):
        widgets += touch_button(action, title, x, 237, w, 45, **gate)
        widgets.append(box(x + 5, 277, w - 10, 3, TEAL, need_bind=indicator, **gate))
        actions[action] = {"kind": "module", "action": "book_filter", "argument": argument}
    widgets += [
        touch_row("book_sort", 540, 237, 163, 45, **gate),
        box(540, 237, 163, 45, "#FF204262", **gate),
        label(622, 251, 0, "A-Z", color=TEAL, align="center", scale=3, need_bind="book.az", **gate),
        label(622, 251, 0, "Discovery order", align="center", scale=2, need_bind="book.discovery", **gate),
    ]
    actions["book_sort"] = {"kind": "module", "action": "book_sort"}
    for action, text, x, direction, show in (
        ("book_prev", "Previous", 59, -1, "book.prev"), ("book_next", "Next", 557, 1, "book.next")
    ):
        widgets += touch_button(action, text, x, 892, 145, 49, need_bind=show, **gate)
        actions[action] = {"kind": "module", "action": "book_page", "argument": direction}
    for action, text, show in (
        ("book_star", "Favorite", "book.can_favorite"), ("book_unstar", "Favorited", "book.favorite")
    ):
        control = touch_button(action, text, 763, 392, 142, 48, need_bind=show, **gate)
        control[0]["payload"] = "$book.id"
        widgets += control
        actions[action] = {"kind": "module", "action": "book_favorite", "argument": "$payload"}
    actions["book_select"] = {"kind": "module", "action": "book_select", "argument": "$payload"}
    for i in range(8):
        key, y = f"bookrow.{i}", 298 + i * 72
        show = {"need_bind": key + ".show", **gate}
        hit = touch_row(f"book_entry_{i}", 59, y, 644, 64, **show)
        hit.update(on_tap="book_select", payload="$" + key + ".id")
        widgets += [
            box(59, y, 644, 64, "#FF1B3250", **show),
            box(59, y, 644, 64, "#FF254753", TEAL, need_bind=key + ".pick", **gate),
            portrait(71, y + 4, 56, key + ".art", key + ".art_show", **gate),
            hud_icon("bestiary", 83, y + 16, 32, need_bind=key + ".no_art", **gate),
            label(142, y + 20, 374, bind=key + ".name", **show),
            value(651, y + 22, 0, "Alive ", key + ".living", color=TEAL, align="right", text_scale=3,
                  need_bind=key + ".active", **gate),
            hud_icon("sun", 666, y + 20, 24, need_bind=key + ".favorite", **gate),
            hit,
        ]
    for i in range(15):
        key = f"booktype.{i}"
        x, y = 763 + 209 * (i % 2), 526 + 52 * (i // 2)
        show = {"need_bind": key + ".show", **gate}
        widgets.extend([
            box(x, y, 203, 47, "#FF1B3250", EDGE, **show),
            portrait(x + 7, y + 8, 29, key + ".type", key + ".show", **gate),
            label(x + 43, y + 6, 155, bind=key + ".type", scale=3, **show),
            label(x + 194, y + 26, 0, bind=key + ".factor", align="right", scale=2, **show),
        ])
        for kind, text, color in (("weak", "Weak", GOLD), ("resist", "Resists", TEAL), ("immune", "Immune", LAVENDER)):
            widgets.append(label(x + 43, y + 27, 70, text, color=color, scale=2,
                                 need_bind=key + "." + kind, **gate))
    for i in range(8):
        key, y = f"booklive.{i}", 527 + i * 53
        show = {"need_bind": key + ".show", **gate}
        hit = touch_row(f"booklive_target_{i}", 763, y, 414, 49, **show)
        hit.update(on_tap="book_inspect", payload="$" + key + ".id")
        widgets += [
            box(763, y, 414, 49, "#FF1B3250", **show),
            box(763, y, 414, 49, "#FF254753", TEAL, need_bind=key + ".target", **gate),
            portrait(769, y + 4, 41, key + ".art", key + ".art_show", **gate),
            hud_icon("bestiary", 779, y + 14, 21, need_bind=key + ".no_art", **gate),
            value(819, y + 8, 81, "Foe ", key + ".index", color=INK, text_scale=3, **show),
            value(1165, y + 8, 0, "HP ", key + ".hp", color=CORAL, text_scale=3, align="right",
                  need_bind=key + ".raw_show", **gate),
            value(1165, y + 8, 0, "HP ", key + ".hp", color=CORAL, text_scale=3, align="right",
                  max_bind=key + ".max", max_sep="/", need_bind=key + ".max_show", **gate),
            {"type": "bar", "rect": [819, y + 34, 218, 5], "bg": "#FF374B57", "color": CORAL,
             "bind": key + ".hp", "max_bind": key + ".max", "need_bind": key + ".max_show", **gate},
            hud_icon("gear", 1046, y + 26, 19, need_bind=key + ".shield", **gate),
            value(1165, y + 32, 0, "", key + ".turns", color=GOLD, align="right", text_scale=2,
                  suffix=" to act", need_bind=key + ".turn_show", **gate),
            label(1165, y + 32, 0, "Ready", color=GOLD, align="right", scale=2, need_bind=key + ".ready", **gate),
            label(1165, y + 32, 0, "Defeated", color=MUTED, align="right", scale=2, need_bind=key + ".defeated", **gate),
            hit,
        ]
    return widgets, actions


def skills_panel():
    gate = tab_gate(2)
    selected = {"need_bind": "skills.selected", **gate}
    widgets = [label(62, 194, 250, "Move set", color=GOLD, scale=5, **gate),
               label(689, 201, 0, bind="skills.actor", color=TEAL, align="right",
                     scale=4, need_bind="party.ready", **gate),
               label(72, 272, 595, "No skills available", color=MUTED, need_bind="!skills.ready", **gate),
               value(75, 735, 0, "Casts with current MP  ", "skills.casts", text_scale=3,
                     color=TEAL, need_bind="skills.castable", **gate),
               value(686, 735, 0, "MP after one cast  ", "skills.after", text_scale=3,
                     color=LAVENDER, align="right", need_bind="skills.castable", **gate),
               box(58, 763, 646, 165, "#FF142943", EDGE, **selected),
               portrait(72, 776, 58, "skills.art", "skills.art_show", **gate),
               label(145, 778, 324, bind="skills.name", color=GOLD, **selected),
               value(684, 781, 0, "Need ", "skills.shortfall", suffix=" more MP",
                     color=CORAL, align="right", text_scale=3, need_bind="skills.shortfall", **gate),
               label(145, 814, 531, bind="skills.description", scale=3, max_lines=3,
                     rect=[145, 814, 531, 66], **selected),
               value(688, 892, 0, "+", "skills.more_types", color=MUTED, align="right", text_scale=3,
                     need_bind="skills.more_types_show", **gate),
               label(906, 201, 171, "Tap member", color=MUTED, scale=3, need_bind="edit.ready", **gate)]
    for i in range(5):
        key, x = f"skilltype.{i}", 145 + 102 * i
        show = {"need_bind": key + ".show", **gate}
        widgets.extend([
            box(x, 883, 96, 34, "#FF1B3250", EDGE, **show),
            portrait(x + 4, 887, 26, key + ".name", key + ".show", **gate),
            label(x + 35, 893, 58, bind=key + ".name", color=TEAL, scale=2, **show),
        ])
    actions = {}
    for slot in range(11):
        y = 248 + slot * 44
        key = f"skills.{slot}"
        name = f"skill_{slot}"
        show = {"need_bind": key + ".show", **gate}
        widgets.extend([box(58, y, 646, 39, "#FF1B3250", **show),
                        box(58, y, 646, 39, "#FF254753", "#FF4E7D83", need_bind=key + ".pick", **gate),
                        box(58, y, 5, 39, CORAL, need_bind=key + ".short", **gate),
                        portrait(73, y + 3, 33, key + ".art", key + ".art_show", **gate),
                        label(117, y + 8, 431, bind=key + ".left", scale=3, **show),
                        label(684, y + 8, 0, bind=key + ".right", align="right",
                              color=TEAL, scale=3, **show),
                        touch_row(name, 58, y, 646, 39, **show)])
        actions[name] = {"kind": "module", "action": "skill_select", "argument": slot}
    for slot in range(8):
        key, y, name = f"party.{slot}", 247 + 86 * slot, f"skills_party_{slot}"
        widgets.extend([box(760, y, 5, 75, TEAL, need_bind=key + ".skill_pick", **gate),
                        touch_row(name, 760, y, 422, 75, need_bind=key + ".show", **gate)])
        actions[name] = {"kind": "module", "action": "skill_actor", "argument": slot}
    return widgets, actions


def touch_button(action, text, x, y, w, h, **gate):
    return [
        {"type": "button", "id": action, "rect": [x, y, w, h], "text": "",
         "bg": "#FF204262", "border": 0, "on_tap": action, **gate},
        label(x + w // 2, y + (h - 19) // 2, 0, text, align="center",
              scale=2 if len(text) > 7 and w < 178 else 3, **gate),
    ]


def inventory_controls():
    widgets, actions = [], {}

    def button(name, text, x, y, w, h, operation, argument, **gate):
        if text:
            widgets.extend(touch_button(name, text, x, y, w, h, **gate))
        else:
            widgets.append(touch_row(name, x, y, w, h, **gate))
        actions[name] = {"kind": "module", "action": operation, "argument": argument}

    for mode, title in [(3, "Inventory"), (4, "Owned relics")]:
        gate = tab_gate(mode)
        widgets.extend([
            label(62, 189, 315, title, color=GOLD, scale=5, **gate),
            label(72, 270, 595, "No items in this view", color=MUTED,
                  need_bind="!inventory.ready", **gate),
            box(58, 734, 646, 170, "#FF142943", EDGE, need_bind="inventory.selected", **gate),
            portrait(72, 749, 62, "inventory.art", "inventory.art_show", **gate),
            label(148, 748, 370 if mode == 3 else 539, bind="inventory.name", color=GOLD,
                  need_bind="inventory.selected", **gate),
            label(148, 789, 539, bind="inventory.description", scale=3, max_lines=2,
                  rect=[148, 789, 539, 54], need_bind="inventory.selected", **gate),
            label(64, 913, 635, bind="touch.status", scale=3, color=MUTED, **gate),
        ])
        for i in range(8):
            y, key = 248 + 54 * i, f"inventory.{i}"
            show = {"need_bind": f"{key}.show", **gate}
            widgets.extend([
                box(58, y, 646, 47, "#FF1B3250", **show),
                box(58, y, 646, 47, "#FF254753", "#FF4E7D83", need_bind=f"{key}.pick", **gate),
                portrait(72, y + 4, 39, f"{key}.art", f"{key}.art_show", **gate),
                label(125, y + 10, 430, bind=f"{key}.left", **show),
                label(685, y + 12, 0, bind=f"{key}.right", color=TEAL, align="right", **show),
            ])
            button(f"inventory_{mode}_row_{i}", "", 58, y, 646, 47, "inventory_select", i,
                   need_bind=f"{key}.tap", **gate)
        for name, caption, x, direction, bind in (
            ("previous", "Previous", 58, -1, "inventory.previous"),
            ("next", "Next", 571, 1, "inventory.next"),
        ):
            button(f"inventory_{mode}_{name}", caption, x, 684, 133, 42,
                   "inventory_page", direction, need_bind=bind, **gate)

    bag = tab_gate(3)
    widgets.append(value(689, 751, 0, "Owned ", "inventory.quantity", align="right",
                         color=TEAL, text_scale=3, need_bind="inventory.selected", **bag))
    for text, x, argument, bind in (
        ("All", 479, 0, "inventory.all_items"), ("Food", 593, 1, "inventory.food_only"),
    ):
        button(f"bag_filter_{argument}", text, x, 195, 104, 41, "inventory_filter", argument, **bag)
        widgets.append(box(x + 4, 232, 96, 3, TEAL, need_bind=bind, **bag))
    widgets.append(label(72, 863, 432, bind="inventory.target", color=TEAL,
                         need_bind="inventory.selected", **bag))
    button("bag_use", "Use item", 513, 845, 176, 49, "inventory_apply", 0,
           need_bind="inventory.use", **bag)
    for i in range(8):
        y, key = 247 + 86 * i, f"party.{i}"
        widgets.append(box(760, y, 5, 75, TEAL, need_bind=f"{key}.food_pick", **bag))
        button(f"food_target_{i}", "", 760, y, 422, 75, "inventory_target", i,
               need_bind=f"{key}.food_target", **bag)
    for verb in ("enable", "disable"):
        button(f"relic_{verb}", f"{verb.title()} relic", 481, 845, 208, 49,
               "inventory_apply", 0, need_bind=f"inventory.{verb}", **tab_gate(4))
    return widgets, actions


def menu_controls(mode):
    suffix = TABS[mode].lower()
    gate = {"need_bind": "touch.controller", **tab_gate(mode)}
    widgets = [
        label(62, 663, 630, "Use the game menu to apply changes", color=MUTED, scale=3, **gate),
    ]
    controls = [
        ("Plus", "+", 60, 766), ("X", "X", 160, 766), ("Y", "Y", 160, 846),
        ("DUp", "Up", 343, 691), ("DLeft", "Left", 247, 766),
        ("DRight", "Right", 439, 766), ("DDown", "Down", 343, 846),
        ("A", "A", 592, 766), ("B", "B", 592, 846),
    ]
    actions = {}
    for button, label_text, x, y in controls:
        key = f"{suffix}_{button}"
        widgets += touch_button(key, label_text, x, y, 89, 66, **gate)
        actions[key] = {"kind": "button", "button": button, "frames": 5}
    return widgets, actions


def portrait(x, y, size, source, visible, **gate):
    return {"type": "image", "rect": [x, y, size, size], "src_bind": source, "src_hold": False,
            "need_bind": visible, **gate}


def hud_icon(name, x, y, size, **gate):
    return {"type": "image", "rect": [x, y, size, size], "src": f"file:hud/{name}.png", **gate}


def comparison_widgets(gate):
    preview = {"need_bind": "gear.preview", **gate}
    compared = {"need_bind": "gear.compared", **gate}
    widgets = [
        box(58, 309, 144, 144, "#FF1B3250", EDGE, **preview),
        portrait(62, 313, 136, "gear.portrait", "gear.portrait_show", **gate),
        label(217, 314, 475, bind="gear.character", color=GOLD, scale=5, **preview),
        label(217, 363, 114, "Wearing", color=MUTED, scale=3, **preview),
        label(331, 360, 364, bind="touch.equipped", scale=3, **preview),
        label(217, 412, 114, "Compare", color=MUTED, scale=3, **preview),
        label(331, 408, 364, bind="gear.item", color=TEAL, scale=4, **preview),
        box(58, 464, 648, 2, EDGE, **preview),
        label(72, 482, 115, "Stat", color=MUTED, scale=3, **compared),
        label(318, 482, 0, "Char now", color=MUTED, scale=2, align="right", **compared),
        label(449, 482, 0, "Gear now", color=MUTED, scale=2, align="right", **compared),
        label(577, 482, 0, "Gear new", color=MUTED, scale=2, align="right", **compared),
        label(690, 482, 0, "Change", color=MUTED, scale=2, align="right", **compared),
        label(72, 793, 622, bind="gear.description", scale=3, max_lines=2, need_bind="gear.desc_show", **gate),
        label(72, 855, 622, "Conditional effects shown in item text", color=MUTED, scale=2,
              need_bind="gear.special", **gate),
    ]
    for i, stat in enumerate(("Max HP", "Max MP", "Attack", "Defense", "Magic atk", "Magic def")):
        y = 514 + 43 * i
        key = f"stat.{i}"
        widgets += [box(58, y, 648, 39, "#FF1B3250", **compared),
                    label(72, y + 10, 183, stat, scale=3, **compared),
                    *[value(x, y + 10, 0, "", key + "." + field, align="right", **compared)
                      for x, field in ((318, "current"), (449, "old"), (577, "new"))],
                    value(690, y + 10, 0, "+", key + ".delta", color=TEAL, align="right",
                          need_bind=key + ".plus", **gate),
                    value(690, y + 10, 0, "", key + ".delta", color="#FFFFA99B", align="right",
                          need_bind=key + ".minus", **gate),
                    label(690, y + 10, 0, "-", color=MUTED, align="right", need_bind=key + ".equal", **gate)]
    return widgets


def gear_controls():
    widgets = []
    actions = {}
    gear = tab_gate(1)
    lineup = tab_gate(5)

    def action(name, operation, argument):
        actions[name] = {"kind": "module", "action": operation, "argument": argument}

    def hit(name, x, y, w, h, gate):
        widgets.append({"type": "button", "id": name, "rect": [x, y, w, h], "text": "",
                        "bg": "#00264452", "border": 0, "on_tap": name, **gate})

    direct = {"need_bind": "touch.helper", **gear}
    widgets += [
        label(62, 190, 540, "Tap an item to compare", color=GOLD, need_bind="gear.browse", **gear),
        label(62, 190, 540, "Gear comparison", color=GOLD, need_bind="gear.preview", **gear),
        label(62, 301, 210, "Equipped", color=MUTED, scale=3, need_bind="gear.browse", **gear),
        label(205, 296, 482, bind="touch.equipped", color=TEAL, need_bind="gear.browse", **gear),
        label(65, 365, 624, "No items for this slot", color=MUTED, need_bind="touch.empty", **gear),
        label(200, 914, 365, bind="touch.status", color=GOLD, scale=3, **direct),
        label(62, 662, 630, "Tap two members to swap their order", color=MUTED, scale=3,
              need_bind="touch.helper", **lineup),
        label(62, 709, 630, bind="touch.status", color=GOLD, scale=3,
              need_bind="touch.helper", **lineup),
    ]
    widgets += comparison_widgets(gear)
    widgets += touch_button("gear_back", "Back", 58, 899, 132, 46, need_bind="gear.back", **gear)
    widgets += touch_button("gear_confirm", "Equip", 571, 899, 135, 46, need_bind="gear.confirm", **gear)
    action("gear_back", "gear_back", 0)
    action("gear_confirm", "gear_equip", 0)
    for i, text in enumerate(("Weapon", "Armor", "Trinket 1", "Trinket 2", "Group"), 1):
        x = 58 + 131 * (i - 1)
        name = f"gear_slot_{i}"
        action(name, "gear_slot", i)
        widgets += touch_button(name, text, x, 236, 124, 48, **direct)
        widgets.append(box(x + 5, 278, 114, 4, TEAL, need_bind=f"gear_slot.{i}.pick", **gear))
    for i in range(8):
        y = 351 + i * 62
        name = f"gear_item_{i}"
        key = f"choice.{i}"
        show = {"need_bind": key + ".show", **gear}
        widgets += [box(58, y, 648, 54, "#FF1B3250", **show),
                    label(72, y + 12, 445, bind=key + ".left", **show),
                    label(689, y + 14, 0, bind=key + ".right", align="right",
                          color=TEAL, scale=3, **show)]
        hit(name, 58, y, 648, 54, {"need_bind": key + ".tap", **gear})
        action(name, "gear_preview", i)

        key = f"party.{i}"
        for name, y, x, w, h, gate, operation, pick in [
            (f"gear_character_{i}", 247 + i * 86, 760, 422, 75, gear, "gear_actor", "gear_pick"),
            (f"lineup_member_{i}", 244 + i * 49, 58, 646, 43, lineup, "lineup_select", "swap_pick"),
        ]:
            widgets.append(box(x + 1, y + 1, 5, h - 2, TEAL, need_bind=f"{key}.{pick}", **gate))
            hit(name, x, y, w, h, {"need_bind": key + ".touch", **gate})
            action(name, operation, i)
    for name, text, x, direction, bind in [
        ("gear_previous", "Previous", 58, -1, "touch.prev"),
        ("gear_next", "Next", 571, 1, "touch.next"),
    ]:
        widgets += touch_button(name, text, x, 850, 135, 43, need_bind=bind, **gear)
        action(name, "gear_page", direction)
    return widgets, actions


def team_panel():
    show = {"need_bind": "team.show"}
    card = {"need_bind": "team.card"}
    recap = {"need_bind": "team.recap"}
    battle = {"need_bind": "team.battle"}
    widgets = [
        box(760, 610, 422, 132, "#FF152E4B", EDGE, **card),
        box(760, 610, 4, 132, GOLD, **card),
        portrait(778, 634, 84, "team.face", "team.card"),
        label(882, 627, 268, "Lowest HP ratio", scale=3, color=GOLD, need_bind="team.focus"),
        label(882, 627, 268, "Lowest MP", scale=3, color=LAVENDER, need_bind="team.overview"),
        label(882, 660, 278, bind="team.name", scale=5, **card),
        value(882, 702, 0, "", "team.percent", suffix="%", color=TEAL,
              text_scale=3, need_bind="team.focus"),
        value(1160, 702, 0, "", "team.missing", suffix=" HP missing", align="right",
              text_scale=3, need_bind="team.focus"),
        value(882, 702, 0, "MP ", "team.least_mp", text_scale=3, need_bind="team.overview"),
        label(1162, 627, 0, "Recap", align="right", scale=3, color=TEAL,
              need_bind="team.open_recap"),
        box(760, 509, 422, 92, "#FF1B3250", EDGE, need_bind="team.peak_show"),
        portrait(770, 515, 80, "team.peak_art", "team.peak_image"),
        label(865, 523, 300, "Largest HP drop", color=MUTED, scale=3, need_bind="team.peak_show"),
        label(865, 560, 300, bind="team.peak_name", color=GOLD, scale=4, need_bind="team.peak_show"),
        box(760, 610, 422, 132, "#FF152E4B", EDGE, **recap),
        box(760, 610, 4, 132, CORAL, **recap),
        label(780, 624, 260, bind="team.recap_title", scale=4, color=GOLD, **recap),
        label(1162, 627, 0, "Party", align="right", scale=3, color=TEAL, **recap),
        label(780, 661, 108, "HP lost", scale=3, color=MUTED, **recap),
        label(905, 661, 115, "Healed", scale=3, color=MUTED, **recap),
        label(1032, 661, 139, "Peak loss", scale=3, color=MUTED, **recap),
        value(780, 698, 0, "", "team.lost", color=CORAL, text_scale=3, **recap),
        value(905, 698, 0, "", "team.restored", color=TEAL, text_scale=3, **recap),
        value(1032, 698, 0, "", "team.peak", color=GOLD, text_scale=3, **recap),
        touch_row("toggle_recap", 760, 610, 422, 132, need_bind="team.switch"),
        box(760, 765, 422, 2, EDGE, **show),
        label(768, 781, 250, "Party totals", color=GOLD, scale=4, **show),
        value(1170, 784, 0, "", "team.count", suffix=" in party", text_scale=3,
              color=MUTED, align="right", **show),
        value(771, 906, 0, "Low HP  ", "team.low", color=GOLD, **battle),
        value(1165, 906, 0, "KO  ", "team.down", color=CORAL, align="right", **battle),
    ]
    widgets += touch_button("recap_older", "Older", 760, 886, 130, 54, need_bind="team.older")
    widgets += touch_button("recap_newer", "Newer", 1052, 886, 130, 54, need_bind="team.newer")
    widgets.append(value(971, 904, 0, "Battle ", "team.fight", text_scale=3, color=GOLD,
                         align="center", need_bind="team.history"))
    for x, stat, icon, color in [(768, "hp", "health", TEAL), (978, "mp", "mana", LAVENDER)]:
        widgets += [
            hud_icon(icon, x, 819, 30, **show),
            value(x + 39, 823, 0, stat.upper() + " ", "team." + stat, color=color, **show),
            {"type": "bar", "rect": [x, 859, 190, 6], "bg": EDGE, "color": color,
             "bind": "team." + stat, "max_bind": "team." + stat + "_cap",
             "need_bind": "team." + stat + "_bar"},
        ]
    for i, (tab, title) in enumerate([(2, "Skills"), (3, "Bag"), (5, "Lineup")]):
        x = 760 + i * 144
        gate = {"need_bind": "team.field"}
        hit = touch_row("quick_" + str(tab), x, 886, 134, 54, **gate)
        hit["on_tap"] = "show_" + str(tab)
        widgets += [box(x, 886, 134, 54, "#FF204262", EDGE, **gate),
                    hud_icon(title.lower(), x + 9, 900, 25, **gate),
                    label(x + 82, 904, 0, title, align="center", scale=3, **gate), hit]
    return widgets


def manifest(module, sprite_map):
    widgets = [hud_icon("eclipse", 40, 23, 56),
               label(114, 31, 596, bind="area.name", scale=7),
               label(1198, 40, 0, "SEA OF STARS", color=GOLD, align="right", need_bind="!battle.strip"),
               box(40, 100, 1160, 2, EDGE),
               box(40, 173, 682, 788, PANEL, EDGE), box(742, 173, 458, 788, PANEL, EDGE),
               box(40, 100, 138, 3, GOLD),
               box(42, 175, 678, 3, TEAL), box(744, 175, 454, 3, GOLD),
               label(766, 195, 120, "Party", color=GOLD, scale=4),
               value(1175, 198, 0, "Lv ", "party.level", align="right",
                     need_bind="party.level_show", color=TEAL),
               label(770, 260, 385, "Waiting for your party", color=MUTED, need_bind="!party.ready"),
               label(42, 992, 1100, bind="module_error_message", color=GOLD, need_bind="module_error"),
               box(760, 975, 260, 51, "#FF1B3250", EDGE, need_bind="party.gold_show"),
               hud_icon("gold", 773, 982, 36, need_bind="party.gold_show"),
               value(820, 992, 180, "Gold ", "party.gold", color=GOLD, text_scale=3,
                     group=True, need_bind="party.balance"),
               label(820, 992, 180, bind="party.net_text", scale=3, color=GOLD, need_bind="party.net"),
               touch_row("toggle_gold", 760, 975, 260, 51, need_bind="party.gold_show"),
               box(1030, 975, 152, 51, "#FF1B3250", EDGE, need_bind="party.time_show"),
               hud_icon("clock", 1040, 985, 30, need_bind="party.time_show"),
               label(1080, 992, 92, bind="party.time", color=MUTED, scale=3, need_bind="party.time_show")]
    widgets += team_panel()
    session = {"need_bind": "session.show", "hide_bind": "module_error", "keep_max": 0}
    widgets += [
        box(40, 975, 682, 51, "#FF152E4B", EDGE, **session),
        hud_icon("moon", 55, 986, 28, **session),
        label(95, 992, 174, "This session", color=GOLD, scale=3, **session),
        value(281, 992, 0, "Battles  ", "session.battles", color=INK, text_scale=3, **session),
        hud_icon("bestiary", 485, 986, 28, **session),
        value(525, 992, 0, "Species  ", "session.species", color=TEAL, text_scale=3, **session),
    ]
    species_link = touch_row("session_book", 476, 975, 246, 51, **session)
    species_link["on_tap"] = "show_6"
    widgets.append(species_link)
    for i in range(8):
        x, key = 728 + 58 * i, f"enemy_strip.{i}"
        hit = touch_row(f"enemy_strip_{i}", x, 21, 54, 63, need_bind=key + ".show")
        hit.update(payload="$" + key + ".id", on_tap="strip_inspect")
        widgets.extend([
            box(x, 21, 54, 63, "#FF1B3250", EDGE, need_bind=key + ".show"),
            box(x, 21, 54, 63, "#FF274E56", TEAL, need_bind=key + ".target"),
            portrait(x + 3, 24, 48, key + ".art", key + ".art_show"),
            value(x + 27, 42, 0, "", key + ".index", color=MUTED, align="center",
                  text_scale=3, need_bind=key + ".no_art"),
            {"type": "bar", "rect": [x + 4, 76, 46, 4], "bg": "#FF374B57",
             "color": CORAL, "bind": key + ".hp", "max_bind": key + ".max",
             "need_bind": key + ".hp_show"},
            hit,
        ])
    for index, text in enumerate(TABS):
        x = 40 + 166 * index
        widgets.extend([
            {"type": "button", "id": f"tab_{index}", "rect": [x, 114, 164, 45],
             "text": "", "bg": "#FF162A47", "border": 0, "on_tap": f"show_{index}"},
            box(x, 114, 164, 45, "#FF215473", **tab_gate(index)),
            box(x + 6, 153, 152, 3, TEAL, **tab_gate(index)),
            hud_icon(text.lower(), x + 8, 123, 25),
            label(x + 97, 126, 0, text, align="center", scale=3 if len(text) >= 7 else 4),
        ])
    for slot in range(8):
        y = 247 + 86 * slot
        key = f"party.{slot}"
        show = {"need_bind": key + ".show"}
        widgets.extend([box(760, y, 422, 75, "#FF1B3250", **show),
                        box(760, y, 422, 75, "#FF38313C", "#FF95656E", need_bind=key + ".low"),
                        box(760, y, 422, 75, "#FF342934", CORAL, need_bind=key + ".down"),
                        portrait(767, y + 4, 66, key + ".portrait", key + ".portrait_show"),
                        label(844, y + 8, 315, bind=key + ".name", scale=4, need_bind=key + ".normal_name"),
                        label(844, y + 8, 228, bind=key + ".name", scale=4, need_bind=key + ".warning"),
                        label(1159, y + 13, 0, "Low HP", color=GOLD, align="right", scale=3, need_bind=key + ".low"),
                        label(1159, y + 13, 0, "KO", color=CORAL, align="right", scale=3, need_bind=key + ".down"),
                        hud_icon("health", 844, y + 40, 22, **show),
                        hud_icon("mana", 1011, y + 40, 22, **show),
                        value(871, y + 42, 123, "HP ", key + ".hp", color=TEAL, text_scale=3,
                              need_bind=key + ".raw_show"),
                        value(871, y + 42, 123, "HP ", key + ".hp", color=TEAL, text_scale=3,
                              max_bind=key + ".max", max_sep="/", need_bind=key + ".max_show"),
                        value(1038, y + 42, 123, "MP ", key + ".mp", color="#FFB7C5FF", text_scale=3,
                              need_bind=key + ".mp_raw_show"),
                        value(1038, y + 42, 123, "MP ", key + ".mp", color="#FFB7C5FF", text_scale=3,
                              max_bind=key + ".mp_max", max_sep="/",
                              need_bind=key + ".mp_max_show"),
                        {"type": "bar", "rect": [844, y + 65, 149, 5], "bg": "#FF374B57",
                         "color": TEAL, "bind": key + ".hp", "max_bind": key + ".max",
                         "need_bind": key + ".max_show"},
                        {"type": "bar", "rect": [844, y + 65, 149, 5], "bg": "#FF5A4048",
                         "color": CORAL, "bind": key + ".hp", "max_bind": key + ".max",
                         "need_bind": key + ".low"},
                        {"type": "bar", "rect": [1011, y + 65, 148, 5], "bg": "#FF374B57",
                         "color": "#FFB7C5FF", "bind": key + ".mp", "max_bind": key + ".mp_max",
                         "need_bind": key + ".mp_max_show"}])

    chart = tab_gate(0)
    widgets += touch_button("battle_threats", "Threats", 888, 184, 111, 51,
                            need_bind="battle.threat_button", **chart)
    widgets += touch_button("battle_log", "HP Log", 1007, 184, 98, 51,
                            need_bind="battle.log_button", **chart)
    widgets.append(box(894, 229, 99, 3, GOLD, need_bind="battle.threats", **chart))
    widgets.append(box(1013, 229, 86, 3, TEAL, need_bind="battle.log", **chart))
    field = {"need_bind": "!battle.active", **chart}
    explored = {"need_bind": "chart.trail", **chart}
    widgets.extend([
        label(62, 189, 284, bind="chart.heading", color=GOLD, scale=5, **field),
        label(64, 225, 126, "Save point", scale=2, color=TEAL, need_bind="chart.local", **chart),
        label(196, 225, 84, "Exit", scale=2, color=GOLD, need_bind="chart.local", **chart),
        box(72, 251, 618, 590, "#FF13232D", EDGE, **field),
        label(96, 273, 530, "Waiting for field movement", color=MUTED,
              need_bind="chart.wait", **chart),
        {"type": "map", "id": "area_chart", "rect": [73, 252, 616, 588],
         "room_bind": "chart.area", "marker_x_bind": "chart.x", "marker_y_bind": "chart.z",
         "need_bind": "chart.browse", "pan_zoom": True, "on_map_tap": "waypoint_tap",
         "tap_enabled_bind": "chart.pin_armed", **chart},
        {"type": "map", "id": "follow_chart", "rect": [73, 252, 616, 588],
         "room_bind": "chart.area", "marker_x_bind": "chart.x", "marker_y_bind": "chart.z",
         "need_bind": "chart.follow", "on_map_tap": "waypoint_tap", "tap_enabled_bind": "chart.pin_armed",
         "view_rect_x0_bind": "follow.x0", "view_rect_y0_bind": "follow.z0",
         "view_rect_x1_bind": "follow.x1", "view_rect_y1_bind": "follow.z1", **chart},
        label(276, 861, 191, "Empty slot", color=MUTED, scale=3, need_bind="chart.pin_empty", **chart),
        label(276, 861, 191, "Tap chart", color=LAVENDER, scale=3, need_bind="chart.pin_armed", **chart),
        label(276, 861, 191, "Pin saved", color=LAVENDER, scale=3, need_bind="chart.pin_remote", **chart),
        label(276, 861, 60, bind="chart.bearing", color=TEAL, scale=3, need_bind="chart.guide", **chart),
        value(463, 861, 0, "", "chart.distance", suffix=" units", align="right", color=INK,
              text_scale=3, need_bind="chart.guide", **chart),
        label(42, 973, 128, "Activity", scale=3, color=GOLD, need_bind="chart.activity_show", **chart),
        label(172, 973, 550, bind="chart.activity", scale=3, need_bind="chart.activity_show", **chart),
        label(42, 1013, 128, "Destination", scale=3, color=GOLD, need_bind="chart.destination_show", **chart),
        label(172, 1013, 550, bind="chart.destination", scale=3, need_bind="chart.destination_show", **chart),
    ])
    for x in range(120, 680, 65):
        widgets.append(box(x, 268, 1, 558, "#FF203B47", **explored))
    for y in range(300, 830, 65):
        widgets.append(box(90, y, 579, 1, "#FF203B47", **explored))
    for i in range(96):
        key = f"route.{i}"
        widgets.append(box(377, 574, 8, 8, "#FF57B6B0", need_bind=key + ".trail",
                           x_bind=key + ".x", y_bind=key + ".y", **chart))
    widgets.extend([
        box(371, 568, 20, 20, GOLD, "#FFFFF1CF", x_bind="route.x", y_bind="route.y", **explored),
        box(54, 242, 654, 702, PANEL, need_bind="battle.active", **chart),
        label(62, 189, 185, "Battle", color=GOLD, scale=5, need_bind="battle.active", **chart),
        hud_icon("ultimate", 247, 185, 28, need_bind="battle.ultimate_show", **chart),
        value(452, 189, 0, "Ultimate ", "battle.ultimate_percent", color=LAVENDER, align="right",
              text_scale=3, suffix="%", need_bind="battle.ultimate_charging", **chart),
        label(452, 189, 0, "Ultimate ready", color=LAVENDER, align="right", scale=3,
              need_bind="battle.ultimate_full", **chart),
        {"type": "bar", "rect": [247, 218, 205, 6], "bg": "#FF374B57", "color": LAVENDER,
         "bind": "battle.ultimate_points", "max_bind": "battle.ultimate_max",
         "need_bind": "battle.ultimate_show", **chart},
        hud_icon("combo", 465, 185, 28, need_bind="battle.combo_show", **chart),
        value(690, 189, 0, "Combo ", "battle.combo", align="right", color=GOLD, text_scale=3,
              max_bind="battle.combo_max", max_sep=" / ", need_bind="battle.combo_show", **chart),
        {"type": "bar", "rect": [465, 218, 225, 6], "bg": "#FF374B57", "color": GOLD,
         "bind": "battle.combo_amount", "max_bind": "battle.combo_cap", "need_bind": "battle.combo_show", **chart},
        label(68, 245, 161, "Selected skill", scale=2, color=MUTED, need_bind="battle.move_show", **chart),
        portrait(181, 243, 26, "battle.move_art", "battle.move_art_show", **chart),
        label(215, 243, 343, bind="battle.move", scale=3, color=TEAL, need_bind="battle.move_show", **chart),
        value(686, 244, 0, "MP ", "battle.move_mp", color=TEAL, align="right", text_scale=3,
              need_bind="battle.move_mp_show", **chart),
        value(686, 244, 0, "Combo ", "battle.move_combo", color=GOLD, align="right", text_scale=3,
              need_bind="battle.move_combo_show", **chart),
        label(68, 245, 610, "Tap an enemy to inspect", scale=3, color=MUTED,
              need_bind="battle.inspect_hint", **chart),
        label(68, 245, 610, "Teal target / Gold area targets", scale=3, color=MUTED,
              need_bind="battle.target_hint", **chart),
        value(687, 244, 0, "Alive ", "battle.alive", text_scale=3, color=TEAL, align="right",
              need_bind="battle.alive_show", **chart),
    ])
    for i in range(8):
        y = 274 + 83 * i
        key = f"foe.{i}"
        show = {"need_bind": key + ".show", **chart}
        widgets.extend([box(58, y, 646, 76, "#FF273641", **show),
                        box(58, y, 646, 76, "#FF254753", TEAL, need_bind=key + ".target", **chart),
                        box(58, y, 646, 76, "#FF413E35", GOLD, need_bind=key + ".affected", **chart),
                        box(66, y + 5, 58, 66, "#FF152835", **show),
                        portrait(67, y + 7, 56, key + ".art", key + ".art_show", **chart),
                        value(72, y + 56, 25, "", key + ".index", text_scale=2, color=MUTED, **show),
                        label(137, y + 9, 184, bind=key + ".name", need_bind=key + ".short_name", **chart),
                        label(137, y + 9, 265, bind=key + ".name", need_bind=key + ".wide_name", **chart),
                        value(686, y + 12, 0, "HP ", key + ".hp", align="right", color=GOLD,
                              text_scale=3, need_bind=key + ".raw_show", **chart),
                        value(686, y + 12, 0, "HP ", key + ".hp", align="right", color=GOLD,
                              text_scale=3, max_bind=key + ".maximum", max_sep="/",
                              need_bind=key + ".max_show", **chart),
                        label(687, y + 49, 0, "Ready", align="right", scale=3, color=GOLD,
                              need_bind=key + ".ready", **chart),
                        label(687, y + 49, 0, "Defeated", align="right", scale=3, color=MUTED,
                              need_bind=key + ".defeated", **chart),
                        label(137, y + 49, 47, "Weak", color=GOLD, scale=2,
                              need_bind=key + ".weak_show", **chart),
                        label(185, y + 49, 99, bind=key + ".weakness", color=GOLD, scale=2,
                              need_bind=key + ".weak_show", **chart),
                        label(296, y + 49, 72, "Resists", color=TEAL, scale=2,
                              need_bind=key + ".resist_show", **chart),
                        label(296, y + 49, 72, "Immune", color=LAVENDER, scale=2,
                              need_bind=key + ".immune_show", **chart),
                        label(370, y + 49, 111, bind=key + ".resistance", color=TEAL, scale=2,
                              need_bind=key + ".resist_show", **chart),
                        label(370, y + 49, 111, bind=key + ".resistance", color=LAVENDER, scale=2,
                              need_bind=key + ".immune_show", **chart),
                        value(684, y + 49, 0, "", key + ".turns", align="right", color=GOLD,
                              need_bind=key + ".turn_show", **chart),
                        {"type": "bar", "rect": [137, y + 36, 546, 4], "bg": "#FF374B57",
                         "color": CORAL, "bind": key + ".hp", "max_bind": key + ".maximum",
                         "need_bind": key + ".max_show", **chart},
                        label(637, y + 53, 0, "TURNS", align="right", scale=2, color=MUTED,
                              need_bind=key + ".turn_show", **chart),
                        value(597, y + 49, 0, "+", key + ".more", align="right", color=MUTED, text_scale=2,
                              need_bind=key + ".more_show", **chart)])
        for kind, color in (("weak", GOLD), ("resist", LAVENDER), ("neutral", MUTED)):
            widgets.append(label(403, y + 13, 0, bind=key + ".factor", color=color, scale=3,
                                 align="right", wrap_width=80, fit_text=True, text_min_scale=2,
                                 need_bind=key + ".factor_" + kind, **chart))
        widgets.append(touch_row(f"inspect_foe_{i}", 58, y, 646, 76, **show))
        for j in range(8):
            lock = f"lock.{i * 8 + j}"
            x = 137 + 53 * j
            hit = touch_row(f"lock_chip_{i}_{j}", x, y + 43, 50, 32, need_bind=lock + ".show", **chart)
            hit["on_tap"] = f"inspect_locks_{i}"
            widgets.extend([
                box(x, y + 43, 50, 27, "#FF344956", need_bind=lock + ".show", **chart),
                box(x, y + 43, 50, 27, "#FF245848", frame=TEAL, need_bind=lock + ".match", **chart),
                portrait(x + 13, y + 45, 23, lock + ".name", lock + ".show", **chart),
                hit,
            ])
        shortcut = {"need_bind": key + ".shield_show", **chart}
        widgets += [
            box(412, y + 4, 92, 29, "#FF302747", LAVENDER, **shortcut),
            hud_icon("gear", 419, y + 7, 21, **shortcut),
            label(445, y + 12, 0, "Shield", color=LAVENDER, scale=2, **shortcut),
            touch_row(f"inspect_shield_{i}", 408, y, 100, 42, **shortcut),
        ]
    widgets += battle_inspector()
    widgets += battle_log_widgets(chart)
    widgets += threat_widgets(chart)

    lineup = tab_gate(5)
    widgets.append(label(62, 189, 625, "Current lineup", color=GOLD, scale=5, **lineup))
    for i in range(8):
        y = 244 + 49 * i
        key = f"party.{i}"
        show = {"need_bind": key + ".show", **lineup}
        widgets.extend([box(58, y, 646, 43, "#FF1B3250", **show),
                        label(79, y + 9, 49, str(i + 1), color=MUTED, scale=3, **show),
                        portrait(122, y + 2, 39, key + ".portrait", key + ".portrait_show", **lineup),
                        label(181, y + 9, 485, bind=key + ".name", scale=3, **show)])
    actions = {f"show_{i}": {"kind": "module", "action": "companion_tab", "argument": i} for i in range(len(TABS))}
    book_widgets, book_actions = bestiary_panel()
    widgets += book_widgets
    actions.update(book_actions)
    actions["toggle_gold"] = {"kind": "module", "action": "toggle_gold", "argument": 0}
    actions["recap_older"] = {"kind": "module", "action": "recap_page", "argument": 1}
    actions["recap_newer"] = {"kind": "module", "action": "recap_page", "argument": -1}
    actions["toggle_recap"] = {"kind": "module", "action": "toggle_recap", "argument": 0}
    actions["strip_inspect"] = {"kind": "module", "action": "strip_inspect", "argument": "$payload"}
    actions["battle_bestiary"] = {"kind": "module", "action": "battle_bestiary", "argument": "$payload"}
    actions["battle_back"] = {"kind": "module", "action": "battle_back", "argument": 0}
    actions["battle_prev"] = {"kind": "module", "action": "battle_page", "argument": -1}
    actions["battle_next"] = {"kind": "module", "action": "battle_page", "argument": 1}
    actions["battle_affinities"] = {"kind": "module", "action": "battle_details", "argument": 0}
    actions["battle_cast_hp"] = {"kind": "module", "action": "battle_details", "argument": 1}
    actions["battle_shields"] = {"kind": "module", "action": "battle_details", "argument": 2}
    actions["battle_log"] = {"kind": "module", "action": "battle_log", "argument": 0}
    actions["battle_log_close"] = actions["battle_back"]
    actions["battle_threats"] = {"kind": "module", "action": "battle_threats", "argument": 0}
    actions["battle_threats_close"] = actions["battle_back"]
    actions["sort_turn"] = {"kind": "module", "action": "threat_sort", "argument": 0}
    actions["sort_hp"] = {"kind": "module", "action": "threat_sort", "argument": 1}
    actions["threat_inspect"] = {"kind": "module", "action": "threat_inspect", "argument": "$payload"}
    for i in range(8):
        actions[f"inspect_foe_{i}"] = {"kind": "module", "action": "battle_inspect", "argument": i}
        actions[f"inspect_shield_{i}"] = {"kind": "module", "action": "battle_shield_shortcut", "argument": i}
        actions[f"inspect_locks_{i}"] = {"kind": "module", "action": "battle_lock_shortcut", "argument": i}
    skill_widgets, skill_actions = skills_panel()
    widgets += skill_widgets
    actions.update(skill_actions)
    inventory_widgets, inventory_actions = inventory_controls()
    widgets += inventory_widgets
    actions.update(inventory_actions)
    for mode in (1, 5):
        controls, menu_actions = menu_controls(mode)
        widgets += controls
        actions.update(menu_actions)
    touch_widgets, touch_actions = gear_controls()
    widgets += touch_widgets
    actions.update(touch_actions)
    for name, caption, x, width, factor in [
        ("map_fit", "Fit", 465, 68, None),
        ("map_zoom_out", "-", 543, 66, 1 / 1.35),
        ("map_zoom_in", "+", 619, 71, 1.35),
    ]:
        widgets += touch_button(name, caption, x, 190, width, 46, need_bind="chart.browse", **chart)
        actions[name] = {"kind": "view_reset", "view": "area_chart"} if factor is None else {
            "kind": "view_zoom_step", "view": "area_chart", "factor": factor,
        }
    for name, text, bind, value_ in (
        ("map_follow", "Follow", "chart.follow_button", 1), ("map_free", "Browse", "chart.follow", 0),
    ):
        widgets += touch_button(name, text, 351, 190, 103, 46, need_bind=bind, **chart)
        actions[name] = {"kind": "flag", "flag": "chart_follow", "value": value_}
    for i, letter in enumerate("ABC"):
        name, x = f"pin_{i}", 72 + 64 * i
        widgets += touch_button(name, letter, x, 848, 58, 45, need_bind="chart.active", **chart)
        widgets += [box(x + 4, 889, 50, 4, TEAL, need_bind=f"pin_slot.{i}.selected", **chart),
                    box(x + 45, 853, 7, 7, GOLD, need_bind=f"pin_slot.{i}.saved", **chart)]
        actions[name] = {"kind": "module", "action": "waypoint_slot", "argument": i}
    for name, text, x, bind, operation in (
        ("pin_here", "Here", 588, "chart.pin_here", "waypoint_here"),
        ("pin_add", "Pin", 477, "chart.pin_button", "waypoint_arm"),
        ("pin_cancel", "Cancel", 477, "chart.pin_armed", "waypoint_arm"),
        ("pin_clear", "Clear", 588, "chart.pin_clear", "waypoint_clear"),
    ):
        widgets += touch_button(name, text, x, 848, 102, 45, need_bind=bind, **chart)
        actions[name] = {"kind": "module", "action": operation, "argument": 0}
    actions["waypoint_tap"] = {"kind": "module", "action": "waypoint_tap", "argument": 0}
    for i, name in enumerate(("Local", "Home", "Second", "Nightmare")):
        action = f"chart_{i}"
        widgets += touch_button(action, name, 72 + 157 * i, 903, 147, 48, **field)
        widgets.append(box(77 + 157 * i, 946, 137, 3, TEAL,
                           need_bind=f"chart_tab.{i}.pick", **chart))
        actions[action] = {"kind": "flag", "flag": "chart", "value": i}
    return {"format": 1, "title_id": TITLE, "name": NAME, "version": VERSION,
            "min_runtime": MIN_RUNTIME, "canvas_w": 1240, "canvas_h": 1080,
            "background": "#FF080F24", "requires_module": True, "module": module,
            "nav": False, "flags": {"chart": 0, "chart_follow": 0}, "actions": actions,
            "sprite_map": sprite_map,
            "map": {"areas_src": "module:sea-of-stars:areas",
                    "atlas": "file:charts/navigation-icons.png", "cell": 24,
                    "icons": {"save": {"r": 0, "c": 0}, "exit": {"r": 0, "c": 1},
                              "waypoint": {"r": 0, "c": 2}}},
            "load_plan": "guest/<build>/load-plan.json",
            "pages": [{"id": "main", "title": "Sea of Stars", "widgets": widgets}]}


def asset_hash(name):
    result = 14695981039346656037
    for (unit,) in iter_unpack("<H", name.encode("utf-16-le")):
        result = ((result ^ unit) * 1099511628211) & ((1 << 64) - 1)
    return result


def header_art():
    """The user-folder art the module names, read from the committed lookup headers."""
    paths = set()
    for header in ("menu_icons.h", "enemy_portraits.h"):
        paths.update(re.findall(r'"file:((?:icons|enemies)/[0-9a-f]{20}\.png)"',
                                (SOURCE / header).read_text(encoding="utf-8")))
    paths.update(f"portraits/{key}.png" for key in (*PORTRAITS, *OPTIONAL_PORTRAITS))
    return sorted(paths)


def font_keys(font):
    return {} if font == "builtin" else {"font": f"user:fonts/{font}.mfnt",
                                         "font_atlas": f"user:fonts/{font}.png"}


def write_manifest(args):
    sprite_map = {f"file:{path}": f"user:{path}" for path in header_art()}
    sprite_map.update({kind: f"file:hud/{name}.png" for kind, name in TYPE_ART.items()})
    ui = manifest({"abi": 1, "build_ids": [BUILD]}, sprite_map)
    ui.update(font_keys(args.font))
    hud_art = hud_icon_pngs()
    if os.path.isdir(PACKAGE / "hud"):
        shutil.rmtree(PACKAGE / "hud")
    for path, contents in sorted({**hud_art, "charts/navigation-icons.png": navigation_atlas_png()}.items()):
        (PACKAGE / path).parent.mkdir(parents=True, exist_ok=True)
        (PACKAGE / path).write_bytes(contents)
    hud_sources = {widget["src"][5:] for page in ui["pages"] for widget in page["widgets"]
                   if widget.get("src", "").startswith("file:hud/")}
    hud_sources.update(path[5:] for path in sprite_map.values() if path.startswith("file:hud/"))
    if hud_sources != hud_art.keys():
        raise ValueError("The manifest and the generated HUD icons differ")
    (PACKAGE / "manifest.json").write_text(json.dumps(ui, indent=1, ensure_ascii=False) + "\n",
                                           encoding="utf-8")
    print(PACKAGE / "manifest.json")


def tool(directory, name):
    return str(directory / (name + (".exe" if os.name == "nt" else "")))


def build_module(args):
    toolchain = args.llvm_bin.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    so = args.out / f"{TITLE}.so"
    common = ["-O2", "-Wall", "-Wextra", "-Werror", f'-DCOMPANION_VERSION="{VERSION}"',
              f"-I{args.sdk.resolve()}", f"-ffile-prefix-map={REPO}=."]
    subprocess.run([tool(toolchain, "clang"), "--target=aarch64-linux-android24", *common,
                    "-ffreestanding", "-fno-builtin", "-fPIC", "-fvisibility=hidden",
                    "-mno-outline-atomics", "-nostdlib", "-fuse-ld=lld", "-shared",
                    str(SOURCE / "companion.c"),
                    f"-Wl,--no-undefined,-z,max-page-size=16384,-soname,{TITLE}.so", "-o", str(so)],
                   check=True)
    subprocess.run([tool(toolchain, "llvm-strip"), "--strip-all", str(so)], check=True)
    binary = so.read_bytes()
    if binary[:6] != b"\x7fELF\x02\x01" or binary[16:20] != b"\x03\x00\xb7\x00":
        raise ValueError("Companion must be an AArch64 shared library")
    test = args.out / ("test_companion" + (".exe" if os.name == "nt" else ""))
    subprocess.run([args.host_cc, *common, "-g0", str(SOURCE / "test_companion.c"), "-o", str(test)],
                   check=True)
    subprocess.run([str(test)], check=True)
    print(f"{so} sha256 {hashlib.sha256(binary).hexdigest()}")


def build_load_plan(args):
    from build_touch import MAILBOX_SIZE, compile_plan, nso_layout
    abi = (SOURCE / "touch_abi.h").read_text(encoding="utf-8")
    if not re.search(rf"TouchMailboxSize = {MAILBOX_SIZE}\b", abi):
        raise ValueError("touch_abi.h and build_touch.py disagree on the mailbox size")
    if args.layout:
        # The seven numbers of the NSO header, for a maintainer without the executable. The
        # runtime still checks the hooked instruction when it applies the plan.
        layout = json.loads(args.layout)
    else:
        layout = nso_layout(args.nso or Path(os.environ.get("SEA_OF_STARS_DUMP", ROOT)) / "update/exefs/main",
                            BUILD)
    plan = compile_plan(SOURCE, layout, args.llvm_bin.resolve(), TITLE, BUILD)
    output = PACKAGE / "guest" / BUILD / "load-plan.json"
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(plan + "\n", encoding="utf-8")
    print(output)


def generated_headers():
    areas = json.loads((ROOT / "charts" / "areas.json").read_text(encoding="utf-8"))
    icons = json.loads((ROOT / "icons" / "icons.json").read_bytes())
    portraits = json.loads((ROOT / "enemies" / "enemies.json").read_bytes())
    enemy_art = sorted((asset_hash(atlas), asset_hash(palette) if palette else 0, name)
                       for atlas, variants in portraits.items() for palette, name in variants.items())
    if len({(atlas, palette) for atlas, palette, _ in enemy_art}) != len(enemy_art):
        raise ValueError("Enemy portrait IDs collide")
    if not {"WorldMap1", "WorldMap2", "SeaOfNightmare", "TormentPeak"} <= areas.keys():
        raise ValueError("The world charts and Torment Peak must be present")
    return {
        "enemy_portraits.h":
            "typedef struct EnemyPortrait { uint64_t atlas, palette; const char *source; } EnemyPortrait;\n"
            "static const EnemyPortrait enemy_portraits[] = {\n"
            + "".join(f'    {{UINT64_C(0x{atlas:016x}), UINT64_C(0x{palette:016x}), "file:enemies/{name}"}},\n'
                      for atlas, palette, name in enemy_art) + "};\n",
        "charted_areas.h":
            "typedef struct ChartArea { const char *name; float left, bottom, right, top; } ChartArea;\n"
            "static const ChartArea charted_areas[] = {\n"
            + "".join(f"    {{{json.dumps(name)}, {', '.join(str(float(n)) + 'f' for n in area['min'] + area['max'])}}},\n"
                      for name, area in sorted(areas.items())) + "};\n",
        "menu_icons.h":
            "typedef struct MenuIcon { const char *id, *source; } MenuIcon;\n"
            + "".join(f"static const MenuIcon {category}_icons[] = {{\n"
                      + "".join(f"    {{{json.dumps(key)}, {json.dumps('file:icons/' + name)}}},\n"
                                for key, name in sorted(icons[group].items())) + "};\n"
                      for category, group in (("item", "items"), ("move", "moves"))),
    }


def write_headers(args):
    for name, text in generated_headers().items():
        (SOURCE / name).write_text(text, encoding="utf-8")
        print(SOURCE / name)


def write_user_folder(args):
    # The module was built against the committed headers: a dump that gives other ids or bounds
    # would show the wrong pictures, so refuse it instead of writing a mismatched folder.
    for name, text in generated_headers().items():
        if (SOURCE / name).read_text(encoding="utf-8") != text:
            raise ValueError(f"{name} made from these files differs from the committed one, so the "
                             "companion would not find its pictures: use game update v983040 "
                             "(3.0.60151a) and the extraction tools in this folder")
    areas = json.loads((ROOT / "charts" / "areas.json").read_text(encoding="utf-8"))
    markers = json.loads((ROOT / "charts" / "markers.json").read_bytes())
    party_art = {path.name for path in (ROOT / "portraits").glob("*.png")}
    if not {f"{key}.png" for key in PORTRAITS} <= party_art:
        raise ValueError("Extract the party portraits before building")
    user_data = args.out / "user" / TITLE
    from extract_fonts import export_fonts
    export_fonts(user_data / "fonts")
    art = [path for path in header_art() if (ROOT / path).is_file() or not path.startswith("portraits/")]
    for path in sorted({area["image"] for area in areas.values()} | set(art)):
        destination = user_data / path
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / path, destination)
    map_areas = {
        name: {**area, "image": "user:" + area["image"], "no_pin": False,
               "icons": [{"k": kind, "i": kind, "x": x, "y": z, "size": 30}
                         for kind, x, z in markers.get(name, [])],
               "dynamic_markers": [{"group": "waypoint", "count": 1, "x": "pin.x", "y": "pin.z",
                                    "icon": "waypoint", "show_bind": "chart.pin_set", "size": 34}]}
        for name, area in areas.items()
    }
    areas_json = json.dumps(map_areas, separators=(",", ":")).encode("utf-8")
    if len(areas_json) > 512 * 1024:
        raise ValueError("Chart data exceeds the native module's 512 KiB limit")
    (user_data / "charts" / "map-areas.json").write_bytes(areas_json)
    for path in [*art, *(area["image"] for area in areas.values())]:
        with (user_data / path).open("rb") as image:
            if image.read(8) != b"\x89PNG\r\n\x1a\n":
                raise ValueError(f"{path} is not a PNG")
    print(user_data)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    step = commands.add_parser("manifest")
    step.add_argument("--font", choices=("copy1056", "kroeger", "builtin"), default=DEFAULT_FONT)
    step.set_defaults(run=write_manifest)
    step = commands.add_parser("module")
    step.add_argument("--sdk", required=True, type=Path, help="Include root containing core/mods")
    step.add_argument("--llvm-bin", required=True, type=Path, help="LLVM toolchain bin directory")
    step.add_argument("--host-cc", default=os.environ.get("CC", "cc"), help="Compiler for the tests")
    step.add_argument("--out", type=Path, default=ROOT / "dist")
    step.set_defaults(run=build_module)
    step = commands.add_parser("load-plan")
    step.add_argument("--llvm-bin", required=True, type=Path, help="LLVM toolchain bin directory")
    step.add_argument("--nso", type=Path, help="The update's main NSO")
    step.add_argument("--layout", help='Instead of the NSO: {"segments": [{"location", "size"} x3], "bss_size"}')
    step.set_defaults(run=build_load_plan)
    step = commands.add_parser("user-folder")
    step.add_argument("--out", type=Path, default=ROOT / "dist")
    step.set_defaults(run=write_user_folder)
    step = commands.add_parser("headers")
    step.set_defaults(run=write_headers)
    args = parser.parse_args()
    args.run(args)


if __name__ == "__main__":
    main()
