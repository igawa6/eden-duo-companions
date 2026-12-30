#!/usr/bin/env python3
"""Generate the Unicorn Overlord (010069401ADB8000, Western v1.05) companion package."""

from __future__ import annotations

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PKG = ROOT / "packages" / "UnicornOverlord"
DS = PKG / "dualscreen"

TITLE_ID = "010069401ADB8000"
BUILD_FULL = "C841FFE2717FF03A13990480C51DA73F091C04FA000000000000000000000000"
BUILD_SHORT = "C841FFE2717FF03A"

# Palette — Royal Cornia Navy & Antique Gold (high contrast for AYN Thor bottom OLED)
BG_MAIN    = "#FF0B101D"
BG_HEADER  = "#FF10182B"
BG_CARD    = "#FF141E36"
BG_CARD2   = "#FF1A2744"
BG_BTN     = "#FF1D2C4D"
BG_BTN_ACT = "#FF2E497C"
BG_TABBAR  = "#FF0E1526"
BG_SLOT    = "#FF18243E"
BG_EMPTY   = "#FF101728"
BG_BATTLE  = "#FF1E1730"

COL_GOLD   = "#FFE8C068"
COL_GOLD_D = "#FF8A6F36"
COL_TEXT   = "#FFF4F7FC"
COL_MUTED  = "#FFA5B7D4"
COL_BLUE   = "#FF5CC0FF"
COL_GREEN  = "#FF5CE094"
COL_RED    = "#FFFF6B6B"
COL_AMBER  = "#FFFFBD52"
COL_BORDER = "#FF2D4066"
COL_NONE   = "#00000000"


def rect(x, y, w, h, bg=BG_CARD, color=COL_BORDER, frame=2, **kw):
    d = {"type": "rect", "rect": [x, y, w, h], "bg": bg, "color": color, "frame": frame}
    d.update(kw)
    return d


def label(x, y, w, h, text="", bind_text=None, scale=5, color=COL_TEXT, align="left",
          fit=True, min_scale=3, wrap=True, max_lines=1, center_h=False, **kw):
    # Note: Eden Duo draws label align="center" and "right" anchored at rect[0], not rect[0]+w!
    ax = x
    if align == "center":
        ax = x + w // 2
    elif align == "right":
        ax = x + w
    d = {
        "type": "label",
        "rect": [ax, y, w, h],
        "text_scale": scale,
        "color": color,
        "align": align,
    }
    if bind_text is not None:
        d["bind_text"] = bind_text
    else:
        d["text"] = text
    if wrap and w > 0:
        d["wrap_width"] = w
        d["max_lines"] = max_lines
    if fit and max_lines == 1 and w > 0:
        d["fit_text"] = True
        d["text_min_scale"] = min(min_scale, scale)
    if center_h and h > 0:
        d["text_center_h"] = h
    d.update(kw)
    return d


def btn(x, y, w, h, text, on_tap, bg=BG_BTN, color=COL_TEXT, scale=4, border=2, align="center", **kw):
    d = {
        "type": "button",
        "rect": [x, y, w, h],
        "text": text,
        "on_tap": on_tap,
        "bg": bg,
        "color": color,
        "text_scale": scale,
        "border": border,
        "align": align,
    }
    d.update(kw)
    return d


def bar(x, y, w, h, bind, max_val=100, color=COL_GOLD, bg=BG_EMPTY, frame=2, **kw):
    d = {
        "type": "bar",
        "rect": [x, y, w, h],
        "bind": bind,
        "max": max_val,
        "color": color,
        "bg": bg,
        "frame": frame,
    }
    d.update(kw)
    return d


def image(x, y, w, h, src_bind, need_bind=None, **kw):
    d = {
        "type": "image",
        "rect": [x, y, w, h],
        "src_bind": src_bind,
    }
    if need_bind:
        d["need_bind"] = need_bind
    d.update(kw)
    return d


def portrait_box(x, y, size, src_bind, need_bind, border=COL_GOLD_D):
    """Gold-framed character portrait widget pair (background frame + live image)."""
    return [
        rect(x, y, size, size, bg=BG_EMPTY, color=border, frame=2, need_bind=need_bind),
        image(x + 2, y + 2, size - 4, size - 4, src_bind=src_bind, need_bind=need_bind),
    ]


def header_widgets():
    """Persistent top telemetry bar (y = 0..118) — big readable Inter typography."""
    return [
        rect(0, 0, 1240, 118, bg=BG_HEADER, color=COL_BORDER, frame=0),
        rect(0, 116, 1240, 2, bg=COL_GOLD_D, color=COL_NONE, frame=0),

        # Gold
        rect(14, 10, 240, 66, bg=BG_CARD2, color=COL_BORDER, frame=2),
        label(26, 15, 216, 18, "GOLD", scale=3, color=COL_GOLD, fit=False),
        label(26, 38, 216, 32, bind_text="hdr.gold", scale=6, color=COL_TEXT, min_scale=4),

        # Honors
        rect(264, 10, 146, 66, bg=BG_CARD2, color=COL_BORDER, frame=2),
        label(276, 15, 122, 18, "HONORS", scale=3, color=COL_GOLD, fit=False),
        label(276, 38, 122, 32, bind_text="hdr.honors", scale=6, color=COL_TEXT, min_scale=4),

        # Renown
        rect(420, 10, 206, 66, bg=BG_CARD2, color=COL_BORDER, frame=2),
        label(432, 15, 182, 18, "RENOWN", scale=3, color=COL_GOLD, fit=False),
        label(432, 38, 182, 32, bind_text="hdr.renown", scale=6, color=COL_TEXT, min_scale=4),

        # Shards
        rect(636, 10, 134, 66, bg=BG_CARD2, color=COL_BORDER, frame=2),
        label(648, 15, 110, 18, "SHARDS", scale=3, color=COL_BLUE, fit=False),
        label(648, 38, 110, 32, bind_text="hdr.shards", scale=6, color=COL_TEXT, min_scale=4),

        # Quick Spoiler Shield toggle pill
        btn(782, 10, 268, 66, "", "toggle_spoilers", bg=BG_BTN, color=COL_GOLD, scale=4, border=2),
        label(790, 10, 252, 66, bind_text="hdr.spoiler_pill", scale=5, color=COL_GOLD, align="center", center_h=True),

        # Built-in @settings button
        btn(1060, 10, 166, 66, "Settings", "open_settings", bg=BG_BTN, color=COL_TEXT, scale=5, border=2),

        # Status line (region / clock / coords OR live stage battle banner)
        label(20, 84, 1200, 28, bind_text="hdr.status", scale=4, color=COL_BLUE, min_scale=3),
    ]


def tabbar_widgets(active_id: str):
    """Persistent bottom navigation bar (y = 990..1080) with 8 crisp tabs."""
    tabs = [
        ("overview", "Home",    "go_overview"),
        ("map",      "Map",     "go_map"),
        ("battle",   "Battle",  "go_battle"),
        ("squads",   "Squads",  "go_squads"),
        ("allies",   "Allies",  "go_allies"),
        ("rapport",  "Rapport", "go_rapport"),
        ("quests",   "Quests",  "go_quests"),
        ("guide",    "Guide",   "go_guide"),
    ]
    w = [
        rect(0, 990, 1240, 90, bg=BG_TABBAR, color=COL_NONE, frame=0),
        rect(0, 990, 1240, 2, bg=COL_GOLD_D, color=COL_NONE, frame=0),
    ]
    n = len(tabs)
    gap = 6
    margin = 10
    tw = (1240 - 2 * margin - gap * (n - 1)) // n
    for i, (tid, title, act) in enumerate(tabs):
        x = margin + i * (tw + gap)
        is_act = (tid == active_id)
        w.append(btn(
            x, 1002, tw, 76, title, act,
            bg=BG_BTN_ACT if is_act else BG_BTN,
            color=COL_GOLD if is_act else COL_TEXT,
            scale=4, border=3 if is_act else 1,
        ))
        if is_act:
            w.append(rect(x + 10, 1072, tw - 20, 5, bg=COL_GOLD, color=COL_NONE, frame=0))
    return w


def build_waiting_page():
    return {
        "id": "waiting",
        "background": BG_MAIN,
        "widgets": [
            rect(80, 170, 1080, 680, bg=BG_CARD, color=COL_GOLD_D, frame=3),
            label(120, 250, 1000, 64, "Unicorn Overlord", scale=10, color=COL_GOLD, align="center"),
            label(120, 355, 1000, 44, "Tactician Companion  ·  Western v1.05", scale=6, color=COL_BLUE, align="center"),
            label(120, 460, 1000, 44, "Load a save file to start live tracking.", scale=6, color=COL_TEXT, align="center"),
            label(120, 530, 1000, 36, "Battle HUD  ·  Squad Synergy  ·  Rapport  ·  Allies  ·  Quests", scale=4, color=COL_MUTED, align="center"),
            btn(410, 635, 420, 90, "Open Settings", "open_settings", bg=BG_BTN, color=COL_GOLD, scale=6, border=2),
        ],
    }


def build_overview_page():
    w = header_widgets()
    w += [
        # Top Mode / Overworld / Stage Card with Protagonist Portrait
        rect(18, 130, 1204, 154, bg=BG_CARD, color=COL_GOLD_D, frame=2),
        *portrait_box(32, 145, 124, "ov.img", "ov.has_img", border=COL_GOLD),
        label(172, 146, 1030, 38, bind_text="ov.mode_title", scale=6, color=COL_GOLD, min_scale=4),
        label(172, 196, 1030, 30, bind_text="ov.mode_sub", scale=5, color=COL_TEXT, min_scale=3),
        label(172, 240, 136, 30, "Valor:", scale=5, color=COL_BLUE, need_bind="in_stage", fit=False),
        bar(310, 242, 410, 28, bind="valor", max_val=10, color=COL_BLUE, bg=BG_EMPTY, frame=2, need_bind="in_stage"),
        btn(740, 232, 460, 44, "Open Live Battle HUD ->", "go_battle", bg=BG_BTN_ACT, color=COL_GOLD, scale=4, border=2, need_bind="in_stage"),

        # Renown Progress Card
        rect(18, 298, 1204, 130, bg=BG_CARD, color=COL_BORDER, frame=2),
        label(38, 312, 1164, 30, "Renown & Promotion Progress", scale=5, color=COL_GOLD, fit=False),
        bar(38, 352, 1164, 24, bind="ov.renown_pct", max_val=100, color=COL_GOLD, bg=BG_EMPTY, frame=2),
        label(38, 386, 1164, 32, bind_text="ov.renown_txt", scale=5, color=COL_TEXT, min_scale=3),

        # Live Commander Next Steps
        rect(18, 442, 1204, 358, bg=BG_CARD, color=COL_BORDER, frame=2),
        label(38, 456, 1164, 34, "Commander Next Steps", scale=6, color=COL_GREEN, fit=False),
        rect(36, 502, 1168, 64, bg=BG_CARD2, color=COL_BORDER, frame=1),
        label(52, 502, 1136, 64, bind_text="ov.next0", scale=5, color=COL_GREEN, min_scale=3, center_h=True),
        rect(36, 574, 1168, 64, bg=BG_CARD2, color=COL_BORDER, frame=1),
        label(52, 574, 1136, 64, bind_text="ov.next1", scale=5, color=COL_GOLD, min_scale=3, center_h=True),
        rect(36, 646, 1168, 64, bg=BG_CARD2, color=COL_BORDER, frame=1),
        label(52, 646, 1136, 64, bind_text="ov.next2", scale=5, color=COL_TEXT, min_scale=3, center_h=True),
        rect(36, 718, 1168, 64, bg=BG_CARD2, color=COL_BORDER, frame=1),
        label(52, 718, 1136, 64, bind_text="ov.next3", scale=5, color=COL_MUTED, min_scale=3, center_h=True),

        # 4 Large Quick Action Jump Cards
        btn(18,  814, 290, 162, "Live Map",      "go_map",     bg=BG_BTN, color=COL_BLUE,  scale=5, border=2),
        btn(322, 814, 290, 162, "Battle HUD",    "go_battle",  bg=BG_BTN, color=COL_RED,   scale=5, border=2),
        btn(626, 814, 290, 162, "Squad Synergy", "go_squads",  bg=BG_BTN, color=COL_GOLD,  scale=5, border=2),
        btn(930, 814, 292, 162, "Rapport Steps", "go_rapport", bg=BG_BTN, color=COL_GREEN, scale=5, border=2),
    ]
    w += tabbar_widgets("overview")
    return {"id": "overview", "background": BG_MAIN, "widgets": w}


def map_overworld_widget(wid: str, x: int, y: int, mw: int, mh: int, need_bind: str = "not_in_stage"):
    return {
        "type": "map",
        "id": wid,
        "rect": [x, y, mw, mh],
        "area": "overworld",
        "area_label": False,
        "bg": "#FF182226",
        "color": COL_GOLD_D,
        "pan_zoom": True,
        "min_zoom": 0.45,
        "max_zoom": 8.0,
        "view_rect_x0_bind": "map.ow_x0",
        "view_rect_y0_bind": "map.ow_y0",
        "view_rect_x1_bind": "map.ow_x1",
        "view_rect_y1_bind": "map.ow_y1",
        "view_rect_pad": 0,
        # Hash map.zoom_gen into the map widget's dependency signature so +/- zoom taps
        # redraw map_ow_full immediately even while standing still (mod_redraw.cpp hashes groups).
        "groups": {"_zoom": {"show_bind": "map.zoom_gen"}},
        "marker_x_bind": "map.px",
        "marker_y_bind": "map.py",
        "marker_src": "file:pin_player.png",
        "marker_size": [48, 48],
        "marker_anchor": [0.5, 0.5],
        "need_bind": need_bind,
    }


def map_battle_widget(wid: str, x: int, y: int, mw: int, mh: int, need_bind: str = "in_stage"):
    return {
        "type": "map",
        "id": wid,
        "rect": [x, y, mw, mh],
        "area": "battle",
        "area_label": False,
        "bg": "#FF182226",
        "color": COL_GOLD_D,
        "pan_zoom": True,
        "min_zoom": 0.65,
        "max_zoom": 18.0,
        "view_rect_x0_bind": "map.bx0",
        "view_rect_y0_bind": "map.by0",
        "view_rect_x1_bind": "map.bx1",
        "view_rect_y1_bind": "map.by1",
        "view_rect_pad": 18,
        "need_bind": need_bind,
    }


def build_map_page():
    """Full-screen live interactive map with auto-follow, zoom presets & layer filters."""
    w = header_widgets()
    mfilters = [
        ("All",     "map_f0", 0),
        ("Deliver", "map_f1", 1),
        ("Towns",   "map_f2", 2),
        ("Quests",  "map_f3", 3),
        ("Tasks",   "map_f4", 4),
        ("Rapport", "map_f5", 5),
    ]
    for i, (title, act, fval) in enumerate(mfilters):
        x = 18 + i * 202
        w.append(btn(x, 124, 194, 52, title, act, bg=BG_BTN, color=COL_TEXT, scale=4, border=2))
        w.append(rect(x, 124, 194, 52, bg=COL_NONE, color=COL_GOLD, frame=3, need_bind=f"map.f{fval}"))

    w += [
        # Map Header & Auto-Follow / Zoom Controls Strip (y = 184..248)
        rect(18, 184, 856, 64, bg=BG_CARD, color=COL_GOLD_D, frame=2, need_bind="not_in_stage"),
        label(34, 189, 824, 28, bind_text="map.title", scale=4, color=COL_GOLD, min_scale=3, need_bind="not_in_stage"),
        label(34, 220, 824, 22, bind_text="map.sub", scale=3, color=COL_MUTED, min_scale=3, need_bind="not_in_stage"),
        btn(884, 184, 74, 64, "-", "map_zoom_out", bg=BG_BTN, color=COL_TEXT, scale=6, border=2, need_bind="not_in_stage"),
        btn(966, 184, 74, 64, "+", "map_zoom_in",  bg=BG_BTN, color=COL_TEXT, scale=6, border=2, need_bind="not_in_stage"),
        btn(1048, 184, 174, 64, "Follow", "map_reset_ow", bg=BG_BTN_ACT, color=COL_GOLD, scale=4, border=2, need_bind="not_in_stage"),
        rect(1048, 184, 174, 64, bg=COL_NONE, color=COL_AMBER, frame=3, need_bind="view_custom:map_ow_full", hide_bind="in_stage"),

        rect(18, 184, 1020, 64, bg=BG_CARD, color=COL_GOLD_D, frame=2, need_bind="in_stage"),
        label(34, 189, 988, 28, bind_text="map.title", scale=4, color=COL_GOLD, min_scale=3, need_bind="in_stage"),
        label(34, 220, 988, 22, bind_text="map.sub", scale=3, color=COL_MUTED, min_scale=3, need_bind="in_stage"),
        btn(1050, 184, 172, 64, "Recenter", "map_reset_bat", bg=BG_BTN_ACT, color=COL_GOLD, scale=4, border=2, need_bind="in_stage"),

        # Map viewport frame (y = 256..978)
        rect(16, 254, 1208, 724, bg=BG_EMPTY, color=COL_GOLD_D, frame=2),
        map_overworld_widget("map_ow_full", 18, 256, 1204, 720),
        map_battle_widget("map_bat_full", 18, 256, 1204, 720),
    ]
    w += tabbar_widgets("map")
    return {"id": "map", "background": BG_MAIN, "widgets": w}


def build_battle_page():
    """Dedicated Live Stage Battle HUD — Tactical Map/Units + Deploy Matchup Advisor."""
    w = header_widgets()
    w += [
        # Top Stage Telemetry Card (y = 126..264)
        rect(18, 126, 1204, 138, bg=BG_BATTLE, color=COL_GOLD_D, frame=2),
        label(36, 136, 760, 32, bind_text="bat.banner", scale=5, color=COL_GOLD, min_scale=4),
        label(820, 136, 384, 32, bind_text="bat.units_txt", scale=5, color=COL_AMBER, align="right", min_scale=3),

        label(36, 180, 130, 22, "VALOR", scale=3, color=COL_BLUE, fit=False),
        label(36, 206, 170, 44, bind_text="bat.valor_txt", scale=7, color=COL_TEXT, min_scale=5),

        bar(216, 186, 510, 32, bind="valor", max_val=10, color=COL_BLUE, bg=BG_EMPTY, frame=2),
        bar(216, 226, 510, 18, bind="valor_gauge", max_val=100, color=COL_GOLD, bg=BG_EMPTY, frame=1),
        label(742, 194, 190, 36, bind_text="bat.gauge_txt", scale=5, color=COL_GOLD, min_scale=3),

        label(960, 178, 244, 22, "STAGE CLOCK", scale=3, color=COL_MUTED, align="right", fit=False),
        label(960, 204, 244, 44, bind_text="bat.timer_txt", scale=7, color=COL_TEXT, align="right", min_scale=5),

        # Mode Switcher Strip (y = 272..320): Live Map & Units  |  Deploy Matchup
        btn(18, 272, 296, 48, "Live Map & Units", "bat_view_0", bg=BG_BTN, color=COL_TEXT, scale=4, border=2),
        rect(18, 272, 296, 48, bg=COL_NONE, color=COL_GOLD, frame=3, need_bind="bat.v0"),
        btn(324, 272, 292, 48, "Deploy Matchup", "bat_view_1", bg=BG_BTN, color=COL_TEXT, scale=4, border=2),
        rect(324, 272, 292, 48, bg=COL_NONE, color=COL_GOLD, frame=3, need_bind="bat.v1"),

        # View 0 Controls (right side of mode strip)
        btn(630, 272, 152, 48, "Full Map", "go_map", bg=BG_BTN_ACT, color=COL_GOLD, scale=4, border=2, need_bind="bat.v0"),
        label(792, 272, 220, 48, bind_text="bat.page_txt", scale=4, color=COL_TEXT, min_scale=3, center_h=True, need_bind="bat.v0"),
        btn(1022, 272, 95, 48, "<", "battle_prev", bg=BG_BTN, color=COL_TEXT, scale=5, border=2, need_bind="bat.v0"),
        btn(1127, 272, 95, 48, ">", "battle_next", bg=BG_BTN, color=COL_TEXT, scale=5, border=2, need_bind="bat.v0"),

        # View 1 Summary (right side of mode strip)
        label(630, 272, 592, 48, bind_text="bat.en_summary", scale=4, color=COL_AMBER, align="right", min_scale=3, center_h=True, need_bind="bat.v1"),

        # View 0 Left Pane: Live Minimap (y = 328..840)
        rect(18, 328, 598, 512, bg=BG_EMPTY, color=COL_GOLD_D, frame=2, need_bind="bat.v0"),
        map_overworld_widget("map_ow_mini", 20, 330, 594, 508, need_bind="bat.show_ow_mini"),
        map_battle_widget("map_bat_mini", 20, 330, 594, 508, need_bind="bat.show_bat_mini"),
    ]

    # View 0 Right Pane: 4 Live Deployed Squad Cards with Leader Portraits (y = 328..840)
    for r in range(4):
        y = 328 + r * 130
        w += [
            rect(630, y, 592, 120, bg=BG_SLOT, color=COL_BORDER, frame=2, need_bind="bat.v0"),
            *portrait_box(640, y + 12, 96, f"bat.u{r}.img", f"bat.u{r}.has_img", border=COL_GOLD_D),
            label(748, y + 10, 274, 34, bind_text=f"bat.u{r}.name", scale=5, color=COL_GOLD, min_scale=3, need_bind="bat.v0"),
            label(1026, y + 12, 178, 30, bind_text=f"bat.u{r}.stam", scale=4, color=COL_AMBER, align="right", min_scale=3, need_bind="bat.v0"),
            bar(748, y + 52, 456, 24, bind=f"bat.u{r}.hp", max_val=100, max_bind=f"bat.u{r}.hp_max",
                color=COL_GREEN, bg=BG_EMPTY, frame=2, need_bind=f"bat.u{r}.show"),
            label(748, y + 84, 456, 28, bind_text=f"bat.u{r}.hp_txt", scale=4, color=COL_TEXT, min_scale=3, need_bind="bat.v0"),
        ]

    # View 0 Bottom Battle Quick-Reference Strip (y = 852..978)
    w += [
        rect(18, 852, 1204, 126, bg=BG_CARD, color=COL_GOLD_D, frame=2, need_bind="bat.v0"),
        label(36, 868, 1168, 40, bind_text="bat.tip0", scale=4, color=COL_BLUE, min_scale=3, need_bind="bat.v0"),
        label(36, 922, 1168, 40, bind_text="bat.tip1", scale=4, color=COL_MUTED, min_scale=3, need_bind="bat.v0"),
    ]

    # View 1: Deploy & Stage Enemy Matchup Advisor (y = 328..978)
    for s in range(10):
        x = 18 + s * 121
        w.append(btn(x, 328, 115, 56, "", f"sq_sel_{s}", bg=BG_BTN, color=COL_TEXT, scale=4, border=2, need_bind="bat.v1"))
        w.append(rect(x, 328, 115, 56, bg=BG_BTN_ACT, color=COL_GOLD, frame=3, need_bind=f"sq.sel{s}", hide_bind="bat.v0"))
        w.append(label(x + 4, 328, 107, 56, bind_text=f"sq.tab{s}", scale=5, color=COL_TEXT, align="center", center_h=True, min_scale=3, need_bind="bat.v1"))

    w += [
        # Stage Enemy Composition Card (y = 394..486)
        rect(18, 394, 1204, 92, bg=BG_CARD, color=COL_AMBER, frame=2, need_bind="bat.v1"),
        label(36, 404, 1168, 34, bind_text="bat.en_line0", scale=5, color=COL_GOLD, min_scale=3, need_bind="bat.v1"),
        label(36, 444, 1168, 32, bind_text="bat.en_line1", scale=4, color=COL_TEXT, min_scale=3, need_bind="bat.v1"),

        # Picked Squad Matchup Verdict Card (y = 496..636)
        rect(18, 496, 1204, 140, bg=BG_SLOT, color=COL_GOLD_D, frame=2, need_bind="bat.v1"),
        *portrait_box(30, 518, 96, "bat.m_img", "bat.m_has_img", border=COL_GOLD_D),
        label(140, 506, 736, 36, bind_text="bat.m_title", scale=6, color=COL_GOLD, min_scale=3, need_bind="bat.v1"),
        rect(888, 506, 318, 46, bg="#FF133622", color=COL_GREEN, frame=2, need_bind="bat.m_v_good", hide_bind="bat.v0"),
        rect(888, 506, 318, 46, bg="#FF122C42", color=COL_BLUE,  frame=2, need_bind="bat.m_v_ok",   hide_bind="bat.v0"),
        rect(888, 506, 318, 46, bg="#FF362C14", color=COL_GOLD,  frame=2, need_bind="bat.m_v_even", hide_bind="bat.v0"),
        rect(888, 506, 318, 46, bg="#FF3E1818", color=COL_RED,   frame=2, need_bind="bat.m_v_risk", hide_bind="bat.v0"),
        label(892, 506, 310, 46, bind_text="bat.m_verdict_txt", scale=5, color=COL_TEXT, align="center", center_h=True, min_scale=3, need_bind="bat.v1"),
        label(140, 550, 736, 34, bind_text="bat.m_roles", scale=4, color=COL_BLUE, min_scale=3, need_bind="bat.v1"),
        label(140, 590, 1066, 34, bind_text="bat.m_meta", scale=4, color=COL_MUTED, min_scale=3, need_bind="bat.v1"),

        # 4 Concrete Arrangement & Bench Soldier Suggestions (y = 646..978)
        rect(18, 646, 1204, 332, bg=BG_CARD, color=COL_GOLD_D, frame=2, need_bind="bat.v1"),
        label(36, 658, 1168, 34, "Live Matchup, Arrangement & Bench Suggestions", scale=5, color=COL_GREEN, fit=False, need_bind="bat.v1"),
        label(36, 704, 1168, 56, bind_text="bat.m_sug0", scale=5, color=COL_GREEN, min_scale=3, center_h=True, need_bind="bat.v1"),
        label(36, 770, 1168, 56, bind_text="bat.m_sug1", scale=5, color=COL_AMBER, min_scale=3, center_h=True, need_bind="bat.v1"),
        label(36, 836, 1168, 56, bind_text="bat.m_sug2", scale=5, color=COL_BLUE,  min_scale=3, center_h=True, need_bind="bat.v1"),
        label(36, 902, 1168, 56, bind_text="bat.m_sug3", scale=5, color=COL_GOLD,  min_scale=3, center_h=True, need_bind="bat.v1"),
    ]
    w += tabbar_widgets("battle")
    return {"id": "battle", "background": BG_MAIN, "widgets": w}


def build_squads_page():
    w = header_widgets()

    # 10 Squad selector buttons (y = 126..184)
    for s in range(10):
        x = 18 + s * 121
        w.append(btn(x, 126, 115, 58, "", f"sq_sel_{s}", bg=BG_BTN, color=COL_TEXT, scale=4, border=2))
        w.append(rect(x, 126, 115, 58, bg=BG_BTN_ACT, color=COL_GOLD, frame=3, need_bind=f"sq.sel{s}"))
        w.append(label(x + 4, 126, 107, 58, bind_text=f"sq.tab{s}", scale=5, color=COL_TEXT, align="center", center_h=True, min_scale=3))

    # Squad Header + Counters Toggle (y = 194..280)
    w += [
        rect(18, 194, 916, 86, bg=BG_CARD, color=COL_GOLD_D, frame=2),
        label(36, 204, 880, 34, bind_text="sq.title", scale=6, color=COL_GOLD, min_scale=4),
        label(36, 244, 880, 28, bind_text="sq.meta", scale=4, color=COL_TEXT, min_scale=3),
        btn(948, 194, 274, 86, "Counters", "sq_view_toggle", bg=BG_BTN_ACT, color=COL_AMBER, scale=5, border=2),
    ]

    # View 0: 3x2 Formation Grid with Character Portraits (y = 290..692)
    w.append(label(22, 290, 900, 26, "Front Row  ·  Takes melee & shields the back", scale=4, color=COL_BLUE, hide_bind="sq.view", hide_eq=1))
    for k in range(3):
        x = 18 + k * 406
        y = 324
        w += [
            rect(x, y, 392, 152, bg=BG_SLOT, color=COL_BORDER, frame=2, hide_bind="sq.view", hide_eq=1),
            *portrait_box(x + 10, y + 20, 108, f"sq.slot{k}.img", f"sq.slot{k}.show_img", border=COL_GOLD_D),
            label(x + 128, y + 14, 178, 34, bind_text=f"sq.slot{k}.name", scale=5, color=COL_GOLD, hide_bind="sq.view", hide_eq=1, min_scale=3),
            label(x + 308, y + 16, 72, 28, bind_text=f"sq.slot{k}.role", scale=4, color=COL_GREEN, align="right", hide_bind="sq.view", hide_eq=1, min_scale=3),
            label(x + 128, y + 58, 252, 32, bind_text=f"sq.slot{k}.cls", scale=5, color=COL_TEXT, hide_bind="sq.view", hide_eq=1, min_scale=3),
            label(x + 128, y + 104, 252, 28, bind_text=f"sq.slot{k}.stat", scale=4, color=COL_MUTED, hide_bind="sq.view", hide_eq=1, min_scale=3),
        ]

    w.append(label(22, 488, 900, 26, "Back Row  ·  Support, Magic & Ranged", scale=4, color=COL_GOLD, hide_bind="sq.view", hide_eq=1))
    for k in range(3, 6):
        x = 18 + (k - 3) * 406
        y = 522
        w += [
            rect(x, y, 392, 152, bg=BG_SLOT, color=COL_BORDER, frame=2, hide_bind="sq.view", hide_eq=1),
            *portrait_box(x + 10, y + 20, 108, f"sq.slot{k}.img", f"sq.slot{k}.show_img", border=COL_GOLD_D),
            label(x + 128, y + 14, 178, 34, bind_text=f"sq.slot{k}.name", scale=5, color=COL_GOLD, hide_bind="sq.view", hide_eq=1, min_scale=3),
            label(x + 308, y + 16, 72, 28, bind_text=f"sq.slot{k}.role", scale=4, color=COL_BLUE, align="right", hide_bind="sq.view", hide_eq=1, min_scale=3),
            label(x + 128, y + 58, 252, 32, bind_text=f"sq.slot{k}.cls", scale=5, color=COL_TEXT, hide_bind="sq.view", hide_eq=1, min_scale=3),
            label(x + 128, y + 104, 252, 28, bind_text=f"sq.slot{k}.stat", scale=4, color=COL_MUTED, hide_bind="sq.view", hide_eq=1, min_scale=3),
        ]

    # Live Battle Arrangement & Synergy Advisor (y = 690..978)
    w += [
        rect(18, 690, 1204, 288, bg=BG_CARD, color=COL_GOLD_D, frame=2, hide_bind="sq.view", hide_eq=1),
        label(36, 704, 1168, 34, "Live Battle Arrangement Advisor", scale=5, color=COL_GREEN, hide_bind="sq.view", hide_eq=1, fit=False),
        label(36, 750, 1168, 44, bind_text="sq.adv0", scale=5, color=COL_TEXT, hide_bind="sq.view", hide_eq=1, min_scale=3),
        label(36, 804, 1168, 44, bind_text="sq.adv1", scale=5, color=COL_TEXT, hide_bind="sq.view", hide_eq=1, min_scale=3),
        label(36, 858, 1168, 44, bind_text="sq.adv2", scale=5, color=COL_TEXT, hide_bind="sq.view", hide_eq=1, min_scale=3),
        label(36, 912, 1168, 44, bind_text="sq.adv3", scale=5, color=COL_AMBER, hide_bind="sq.view", hide_eq=1, min_scale=3),
    ]

    # View 1: Class Counter Matrix overlay (when sq.view == 1)
    counters = [
        ("Cavalry",          "2x vs Infantry · High road speed · Weak to Fliers (2x) & Soldiers"),
        ("Fliers",           "2x vs Cavalry · 50% ground evade · Weak to Archers (2x)"),
        ("Archers",          "2x vs Fliers · Truestrike vs Scouts · Weak to Armored"),
        ("Armored",          "Walls physical & archers · Weak to Magic & Warrior/Breaker"),
        ("Magic & Breakers", "Shreds Armored tanks · Weak to Radiant Knights & Scouts"),
        ("Scouts & Thieves", "High evade & PP steal · Countered by Truestrike & Swords"),
        ("Healers & Support","Clears debuffs & sustains squads · Always protect in Back Row"),
    ]
    w += [
        rect(18, 294, 1204, 684, bg=BG_CARD, color=COL_AMBER, frame=2, need_bind="sq.view"),
        label(38, 310, 1164, 38, "Class Counter Matrix  (Tap Counters to return)", scale=6, color=COL_AMBER, need_bind="sq.view"),
    ]
    for i, (cls_t, desc) in enumerate(counters):
        y = 368 + i * 84
        w += [
            rect(34, y, 1172, 74, bg=BG_CARD2, color=COL_BORDER, frame=1, need_bind="sq.view"),
            label(50, y + 10, 1140, 28, cls_t, scale=5, color=COL_GOLD, need_bind="sq.view", fit=False),
            label(50, y + 42, 1140, 26, desc, scale=4, color=COL_TEXT, need_bind="sq.view", min_scale=3),
        ]

    w += tabbar_widgets("squads")
    return {"id": "squads", "background": BG_MAIN, "widgets": w}


def build_allies_page():
    w = header_widgets()
    filters = [
        ("Recruited",   "ally_f0", 0),
        ("Bench",       "ally_f1", 1),
        ("Promotable",  "ally_f2", 2),
        ("Unrecruited", "ally_f3", 3),
    ]
    for i, (title, act, fval) in enumerate(filters):
        x = 18 + i * 304
        w.append(btn(x, 126, 292, 60, title, act, bg=BG_BTN, color=COL_TEXT, scale=5, border=2))
        w.append(rect(x, 126, 292, 60, bg=COL_NONE, color=COL_GOLD, frame=3, need_bind=f"ally.f{fval}"))

    w += [
        rect(18, 196, 1204, 52, bg=BG_CARD, color=COL_BORDER, frame=2),
        label(36, 196, 840, 52, bind_text="ally.summary", scale=4, color=COL_GOLD, min_scale=3, center_h=True),
        label(890, 196, 314, 52, bind_text="ally.page_txt", scale=4, color=COL_BLUE, align="right", min_scale=3, center_h=True),
    ]

    # 6 Roomy Tap-to-Select Rows with Mini Portraits (y = 258..738)
    for r in range(6):
        y = 258 + r * 80
        w += [
            btn(18, y, 1204, 72, "", f"ally_sel_{r}", bg=BG_SLOT, color=COL_TEXT, scale=4, border=1),
            *portrait_box(26, y + 7, 58, f"ally.r{r}.img", f"ally.r{r}.has_img", border=COL_BORDER),
            label(96, y, 704, 72, bind_text=f"ally.r{r}.l", scale=5, color=COL_TEXT, min_scale=3, center_h=True),
            label(810, y, 394, 72, bind_text=f"ally.r{r}.r", scale=4, color=COL_GOLD, align="right", min_scale=3, center_h=True),
        ]

    # Selected Ally Detail Card with Large Framed Bust Portrait + Paging (y = 750..978)
    w += [
        rect(18, 750, 926, 228, bg=BG_CARD, color=COL_GOLD_D, frame=2),
        *portrait_box(34, 770, 188, "ally.detail_img", "ally.detail_has_img", border=COL_GOLD),
        label(238, 766, 690, 36, bind_text="ally.detail_title", scale=5, color=COL_GOLD, min_scale=3),
        label(238, 814, 690, 148, bind_text="ally.detail_body", scale=5, color=COL_TEXT, wrap=True, max_lines=3, fit=False),

        btn(960, 750, 262, 108, "< Prev Page", "ally_prev", bg=BG_BTN, color=COL_TEXT, scale=5, border=2),
        btn(960, 870, 262, 108, "Next Page >", "ally_next", bg=BG_BTN, color=COL_TEXT, scale=5, border=2),
    ]
    w += tabbar_widgets("allies")
    return {"id": "allies", "background": BG_MAIN, "widgets": w}


def build_rapport_page():
    w = header_widgets()
    filters = [
        ("Ready Now",    "rap_f0", 0),
        ("Near Next Lv", "rap_f1", 1),
        ("All Bonds",    "rap_f2", 2),
    ]
    for i, (title, act, fval) in enumerate(filters):
        x = 18 + i * 405
        w.append(btn(x, 126, 394, 60, title, act, bg=BG_BTN, color=COL_TEXT, scale=5, border=2))
        w.append(rect(x, 126, 394, 60, bg=COL_NONE, color=COL_GREEN, frame=3, need_bind=f"rap.f{fval}"))

    w += [
        rect(18, 196, 1204, 52, bg=BG_CARD, color=COL_BORDER, frame=2),
        label(36, 196, 870, 52, bind_text="rap.summary", scale=4, color=COL_GREEN, min_scale=3, center_h=True),
        label(916, 196, 288, 52, bind_text="rap.page_txt", scale=4, color=COL_BLUE, align="right", min_scale=3, center_h=True),
    ]

    # 6 Roomy Bond Rows with Dual Character Portraits (y = 258..738)
    for r in range(6):
        y = 258 + r * 80
        w += [
            rect(18, y, 1204, 72, bg=BG_SLOT, color=COL_BORDER, frame=1),
            *portrait_box(26, y + 7, 58, f"rap.r{r}.img_a", f"rap.r{r}.has_a", border=COL_GREEN),
            *portrait_box(90, y + 7, 58, f"rap.r{r}.img_b", f"rap.r{r}.has_b", border=COL_GREEN),
            label(162, y, 554, 72, bind_text=f"rap.r{r}.l", scale=5, color=COL_TEXT, min_scale=3, center_h=True),
            label(726, y, 478, 72, bind_text=f"rap.r{r}.r", scale=5, color=COL_GREEN, align="right", min_scale=3, center_h=True),
        ]

    # Rapport Tip Card + Paging (y = 750..978)
    w += [
        rect(18, 750, 926, 228, bg=BG_CARD, color=COL_GOLD_D, frame=2),
        label(36, 766, 890, 34, "Relationship Next-Step Guide", scale=5, color=COL_GOLD, fit=False),
        label(36, 814, 890, 148, bind_text="rap.tip", scale=5, color=COL_TEXT, wrap=True, max_lines=3, fit=False),

        btn(960, 750, 262, 108, "< Prev Page", "rap_prev", bg=BG_BTN, color=COL_TEXT, scale=5, border=2),
        btn(960, 870, 262, 108, "Next Page >", "rap_next", bg=BG_BTN, color=COL_TEXT, scale=5, border=2),
    ]
    w += tabbar_widgets("rapport")
    return {"id": "rapport", "background": BG_MAIN, "widgets": w}


def build_quests_page():
    w = header_widgets()
    filters = [
        ("Active",    "q_f0", 0),
        ("Completed", "q_f1", 1),
        ("By Region", "q_f2", 2),
        ("Missables", "q_f3", 3),
    ]
    for i, (title, act, fval) in enumerate(filters):
        x = 18 + i * 304
        w.append(btn(x, 126, 292, 60, title, act, bg=BG_BTN, color=COL_TEXT, scale=5, border=2))
        w.append(rect(x, 126, 292, 60, bg=COL_NONE, color=COL_AMBER, frame=3, need_bind=f"q.f{fval}"))

    w += [
        rect(18, 196, 1044, 82, bg=BG_CARD, color=COL_GOLD_D, frame=2),
        label(36, 204, 680, 32, bind_text="q.summary", scale=5, color=COL_GOLD, min_scale=3),
        label(724, 204, 322, 32, bind_text="q.page_txt", scale=4, color=COL_BLUE, align="right", min_scale=3),
        label(36, 242, 1010, 30, bind_text="q.pinned", scale=4, color=COL_AMBER, min_scale=3),
        btn(1074, 196, 148, 82, "Unpin", "q_unpin", bg=BG_BTN, color=COL_AMBER, scale=4, border=2),
    ]

    # 6 Roomy Tap-to-Pin Quest Rows (y = 290..830)
    for r in range(6):
        y = 290 + r * 92
        w += [
            btn(18, y, 1204, 82, "", f"q_pin_{r}", bg=BG_SLOT, color=COL_TEXT, scale=4, border=1),
            label(36, y, 740, 82, bind_text=f"q.r{r}.l", scale=5, color=COL_TEXT, min_scale=3, center_h=True),
            label(786, y, 418, 82, bind_text=f"q.r{r}.r", scale=4, color=COL_AMBER, align="right", min_scale=3, center_h=True),
        ]

    # Paging Controls (y = 856..976)
    w += [
        btn(18,  856, 590, 120, "< Previous Page", "q_prev", bg=BG_BTN, color=COL_TEXT, scale=5, border=2),
        btn(632, 856, 590, 120, "Next Page >",     "q_next", bg=BG_BTN, color=COL_TEXT, scale=5, border=2),
    ]
    w += tabbar_widgets("quests")
    return {"id": "quests", "background": BG_MAIN, "widgets": w}


def build_guide_page():
    w = header_widgets()
    tabs = [
        ("Economy",  "g_t0", 0),
        ("Counters", "g_t1", 1),
        ("Tactics",  "g_t2", 2),
        ("Valor",    "g_t3", 3),
    ]
    for i, (title, act, gval) in enumerate(tabs):
        x = 18 + i * 304
        w.append(btn(x, 126, 292, 60, title, act, bg=BG_BTN, color=COL_TEXT, scale=5, border=2))
        w.append(rect(x, 126, 292, 60, bg=COL_NONE, color=COL_GOLD, frame=3, need_bind=f"g.t{gval}"))

    w += [
        rect(18, 198, 1204, 780, bg=BG_CARD, color=COL_GOLD_D, frame=2),
        label(38, 216, 1164, 40, bind_text="g.title", scale=6, color=COL_GOLD, min_scale=4),
    ]
    for r in range(6):
        y = 276 + r * 114
        w += [
            rect(34, y, 1172, 100, bg=BG_CARD2, color=COL_BORDER, frame=1),
            label(52, y + 16, 1136, 72, bind_text=f"g.r{r}", scale=5, color=COL_TEXT, wrap=True, max_lines=2, fit=False),
        ]

    w += tabbar_widgets("guide")
    return {"id": "guide", "background": BG_MAIN, "widgets": w}


def build_manifest():
    actions = {
        "go_overview":    {"kind": "page", "page": "overview", "transition": "fade", "duration_ms": 120},
        "go_map":         {"kind": "page", "page": "map",      "transition": "fade", "duration_ms": 120},
        "go_battle":      {"kind": "page", "page": "battle",   "transition": "fade", "duration_ms": 120},
        "go_squads":      {"kind": "page", "page": "squads",   "transition": "fade", "duration_ms": 120},
        "go_allies":      {"kind": "page", "page": "allies",   "transition": "fade", "duration_ms": 120},
        "go_rapport":     {"kind": "page", "page": "rapport",  "transition": "fade", "duration_ms": 120},
        "go_quests":      {"kind": "page", "page": "quests",   "transition": "fade", "duration_ms": 120},
        "go_guide":       {"kind": "page", "page": "guide",    "transition": "fade", "duration_ms": 120},
        "open_settings":  {"kind": "page", "page": "@settings", "transition": "fade", "duration_ms": 150},
        "toggle_spoilers": {"kind": "flag", "flag": "hide_spoilers"},
        "map_reset_ow":   {"kind": "view_reset", "view": "map_ow_full"},
        "map_reset_bat":  {"kind": "view_reset", "view": "map_bat_full"},
        "map_zoom_out":   {"kind": "module", "action": "map_zoom", "argument": -1},
        "map_zoom_in":    {"kind": "module", "action": "map_zoom", "argument": 1},

        "battle_prev":    {"kind": "module", "action": "battle_page", "argument": -1},
        "battle_next":    {"kind": "module", "action": "battle_page", "argument": 1},
        "bat_view_0":     {"kind": "module", "action": "battle_view", "argument": 0},
        "bat_view_1":     {"kind": "module", "action": "battle_view", "argument": 1},

        "sq_view_toggle": {"kind": "module", "action": "squad_view_toggle", "argument": 1},

        "ally_f0":   {"kind": "module", "action": "ally_filter", "argument": 0},
        "ally_f1":   {"kind": "module", "action": "ally_filter", "argument": 1},
        "ally_f2":   {"kind": "module", "action": "ally_filter", "argument": 2},
        "ally_f3":   {"kind": "module", "action": "ally_filter", "argument": 3},
        "ally_prev": {"kind": "module", "action": "ally_page",   "argument": -1},
        "ally_next": {"kind": "module", "action": "ally_page",   "argument": 1},

        "rap_f0":   {"kind": "module", "action": "rapport_filter", "argument": 0},
        "rap_f1":   {"kind": "module", "action": "rapport_filter", "argument": 1},
        "rap_f2":   {"kind": "module", "action": "rapport_filter", "argument": 2},
        "rap_prev": {"kind": "module", "action": "rapport_page",   "argument": -1},
        "rap_next": {"kind": "module", "action": "rapport_page",   "argument": 1},

        "q_f0":   {"kind": "module", "action": "quest_filter", "argument": 0},
        "q_f1":   {"kind": "module", "action": "quest_filter", "argument": 1},
        "q_f2":   {"kind": "module", "action": "quest_filter", "argument": 2},
        "q_f3":   {"kind": "module", "action": "quest_filter", "argument": 3},
        "q_prev": {"kind": "module", "action": "quest_page",   "argument": -1},
        "q_next": {"kind": "module", "action": "quest_page",   "argument": 1},
        "q_unpin": {"kind": "module", "action": "quest_pin",   "argument": -1},

        "map_f0": {"kind": "module", "action": "map_filter", "argument": 0},
        "map_f1": {"kind": "module", "action": "map_filter", "argument": 1},
        "map_f2": {"kind": "module", "action": "map_filter", "argument": 2},
        "map_f3": {"kind": "module", "action": "map_filter", "argument": 3},
        "map_f4": {"kind": "module", "action": "map_filter", "argument": 4},
        "map_f5": {"kind": "module", "action": "map_filter", "argument": 5},

        "g_t0": {"kind": "module", "action": "guide_tab", "argument": 0},
        "g_t1": {"kind": "module", "action": "guide_tab", "argument": 1},
        "g_t2": {"kind": "module", "action": "guide_tab", "argument": 2},
        "g_t3": {"kind": "module", "action": "guide_tab", "argument": 3},
    }
    for s in range(10):
        actions[f"sq_sel_{s}"] = {"kind": "module", "action": "squad_select", "argument": s}
    for r in range(6):
        actions[f"ally_sel_{r}"] = {"kind": "module", "action": "ally_select", "argument": r}
        actions[f"q_pin_{r}"] = {"kind": "module", "action": "quest_pin", "argument": r}

    return {
        "version": 1,
        "min_runtime": 18,
        "title_id": TITLE_ID,
        "title": "Unicorn Overlord",
        "canvas": [1240, 1080],
        "background": BG_MAIN,
        "font": "file:font.mfnt",
        "font_atlas": "file:font.png",
        "map": {
            "areas": {
                "overworld": {
                    "image": "module:uo/minimap_bg",
                    "min": [0, 0],
                    "max": [1920, 1080],
                    "clamp_view": True,
                    "labels": [],
                    "dynamic_markers": [
                        {
                            "group": "forts",
                            "count": 32,
                            "x": "map.fort{i}.x",
                            "y": "map.fort{i}.y",
                            "kind": "map.fort{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_fort",
                            "size": 26,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "towns",
                            "count": 48,
                            "x": "map.town{i}.x",
                            "y": "map.town{i}.y",
                            "kind": "map.town{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_town",
                            "size": 28,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "collect",
                            "count": 32,
                            "x": "map.col{i}.x",
                            "y": "map.col{i}.y",
                            "kind": "map.col{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_col",
                            "size": 24,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "tasks",
                            "count": 32,
                            "x": "map.task{i}.x",
                            "y": "map.task{i}.y",
                            "kind": "map.task{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_task",
                            "size": 30,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "deliveries",
                            "count": 32,
                            "x": "map.del{i}.x",
                            "y": "map.del{i}.y",
                            "kind": "map.del{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_del",
                            "size": 34,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "rapport",
                            "count": 16,
                            "x": "map.rap{i}.x",
                            "y": "map.rap{i}.y",
                            "kind": "map.rap{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_rapport",
                            "size": 32,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "quests",
                            "count": 24,
                            "x": "map.q{i}.x",
                            "y": "map.q{i}.y",
                            "kind": "map.q{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_q",
                            "size": 36,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "pinned_quest",
                            "count": 4,
                            "x": "map.pq{i}.x",
                            "y": "map.pq{i}.y",
                            "kind": "map.pq{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_pq",
                            "size": 44,
                            "anchor": [0.5, 0.5],
                        },
                    ],
                },
                "battle": {
                    "image": "module:uo/minimap_bg",
                    "min": [0, 0],
                    "max": [1920, 1080],
                    "clamp_view": True,
                    "dynamic_markers": [
                        {
                            "group": "bat_struct",
                            "count": 24,
                            "x": "map.bst{i}.x",
                            "y": "map.bst{i}.y",
                            "kind": "map.bst{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_bst",
                            "size": 24,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "bat_collect",
                            "count": 24,
                            "x": "map.bcol{i}.x",
                            "y": "map.bcol{i}.y",
                            "kind": "map.bcol{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_col",
                            "size": 26,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "bat_base_e",
                            "count": 24,
                            "x": "map.bbe{i}.x",
                            "y": "map.bbe{i}.y",
                            "kind": "map.bbe{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_bbe",
                            "size": 32,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "bat_base_a",
                            "count": 24,
                            "x": "map.bba{i}.x",
                            "y": "map.bba{i}.y",
                            "kind": "map.bba{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_bba",
                            "size": 32,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "bat_hq_e",
                            "count": 4,
                            "x": "map.bhqe{i}.x",
                            "y": "map.bhqe{i}.y",
                            "kind": "map.bhqe{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_bhqe",
                            "size": 38,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "bat_hq_a",
                            "count": 4,
                            "x": "map.bhqa{i}.x",
                            "y": "map.bhqa{i}.y",
                            "kind": "map.bhqa{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_bhqa",
                            "size": 38,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "enemies",
                            "count": 24,
                            "x": "map.eu{i}.x",
                            "y": "map.eu{i}.y",
                            "kind": "map.eu{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_enemy",
                            "size": 24,
                            "anchor": [0.5, 0.5],
                            "bar_bind": "map.eu{i}.hp",
                            "bar_max_bind": "map.eu{i}.hp_max",
                            "bar_color": "#FFFF5A64",
                            "bar_bg": "#C0000000",
                            "bar_h": 5,
                        },
                        {
                            "group": "allies",
                            "count": 12,
                            "x": "map.au{i}.x",
                            "y": "map.au{i}.y",
                            "kind": "map.au{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.pin_ally",
                            "size": 28,
                            "anchor": [0.5, 0.5],
                            "bar_bind": "map.au{i}.hp",
                            "bar_max_bind": "map.au{i}.hp_max",
                            "bar_color": "#FF5CE094",
                            "bar_bg": "#C0000000",
                            "bar_h": 6,
                        },
                    ],
                },
            }
        },
        "module": {"abi": 1, "build_ids": [BUILD_FULL], "required": True},
        "data_files": {BUILD_SHORT: f"{BUILD_SHORT}.json"},
        "flags": {
            "hide_spoilers": True,
            "show_tips": True,
            "show_rapport_locs": False,
            "auto_battle": True,
            "hide_top_minimap": 0,
        },
        "persist_flags": ["hide_spoilers", "show_tips", "show_rapport_locs", "auto_battle", "hide_top_minimap"],
        "settings": [
            {
                "flag": "auto_battle",
                "label": "Auto-Switch to Battle HUD",
                "type": "toggle",
                "choices": ["Off", "On"],
                "default": True,
            },
            {
                "flag": "hide_top_minimap",
                "label": "Hide Top-Screen Minimap",
                "type": "choice",
                "choices": ["Off", "Map Tab", "Map + Battle"],
                "default": 0,
            },
            {
                "flag": "hide_spoilers",
                "label": "Spoiler Shield (Hide Names & Hints)",
                "type": "toggle",
                "choices": ["Off", "On"],
                "default": True,
            },
            {
                "flag": "show_tips",
                "label": "Show Synergy & Guide Tips",
                "type": "toggle",
                "choices": ["Off", "On"],
                "default": True,
            },
            {
                "flag": "show_rapport_locs",
                "label": "Show Rapport Map Distances",
                "type": "toggle",
                "choices": ["Off", "On"],
                "default": False,
            },
        ],
        "actions": actions,
        "page_binds": [
            {
                "point": "in_game",
                "equals": 1,
                "when_equal": {"page": "overview", "transition": "fade", "duration_ms": 200},
                "when_not_equal": {"page": "waiting", "transition": "fade", "duration_ms": 200},
            },
            {
                "point": "battle_auto",
                "equals": 1,
                "when_equal": {"page": "battle", "transition": "fade", "duration_ms": 200},
                "when_not_equal": {"page": "overview", "transition": "fade", "duration_ms": 200},
            },
        ],
        "pages": [
            build_waiting_page(),
            build_overview_page(),
            build_map_page(),
            build_battle_page(),
            build_squads_page(),
            build_allies_page(),
            build_rapport_page(),
            build_quests_page(),
            build_guide_page(),
        ],
    }


def build_data_file():
    """Verified static pointer chains for Unicorn Overlord Western v1.05 (C841FFE2717FF03A).
    Chain semantics: addr = ptr[0]; for hop in ptr[1:]: addr = [addr] + hop; final = addr + offset.
    """
    return {
        "build_id": BUILD_FULL,
        "points": {
            "pt_gold":         {"type": "u32", "ptr": ["main+0x28FE100", "0xF8", "0x0"], "offset": "0x20"},
            "pt_fame":         {"type": "u32", "ptr": ["main+0x28FE100", "0xF8", "0x0"], "offset": "0x24"},
            "pt_honors_sl11":  {"type": "u16", "ptr": ["main+0x28FE100", "0xF8", "0x0"], "offset": "0x184"},
            "pt_chara_count":  {"type": "u32", "ptr": ["main+0x28FE100", "0xF8", "0x0"], "offset": "0x63984"},
            "pt_pinned_quest": {"type": "s32", "ptr": ["main+0x28FE100", "0xF8", "0x0"], "offset": "0x4231A0"},
            "pt_clock_frames": {"type": "u64", "ptr": ["main+0x2904348", "0x0"], "offset": "0xAD78"},
            "pt_in_stage":     {"type": "u64", "ptr": ["main+0x2904348", "0x0"], "offset": "0xAEC8"},
            "pt_player_x":     {"type": "f32", "ptr": ["main+0x2904348", "0xAE40", "0x3F8", "0x0"], "offset": "0xB0"},
            "pt_player_y":     {"type": "f32", "ptr": ["main+0x2904348", "0xAE40", "0x3F8", "0x0"], "offset": "0xB8"},
            "pt_valor_gauge":  {"type": "u32", "ptr": ["main+0x2904948", "0x0"], "offset": "0x9E4"},
            "pt_valor":        {"type": "u32", "ptr": ["main+0x2904948", "0x0"], "offset": "0x9E8"},
            "pt_stage_timer":  {"type": "u64", "ptr": ["main+0x2904948", "0x0"], "offset": "0x9B8"},
        },
    }


def main():
    import sys
    check = "--check" in sys.argv[1:]
    manifest_text = json.dumps(build_manifest(), indent=1) + "\n"
    data_text = json.dumps(build_data_file(), indent=1) + "\n"
    mpath = DS / "manifest.json"
    dpath = DS / f"{BUILD_SHORT}.json"
    if check:
        ok = (mpath.exists() and mpath.read_text(encoding="utf-8") == manifest_text and
              dpath.exists() and dpath.read_text(encoding="utf-8") == data_text)
        if not ok:
            print("UnicornOverlord manifest or data file is out of date; run tools/unicorn-overlord/gen_manifest.py", file=sys.stderr)
            sys.exit(1)
        print("UnicornOverlord manifest and data file are up to date.")
        return
    DS.mkdir(parents=True, exist_ok=True)
    mpath.write_text(manifest_text, encoding="utf-8")
    dpath.write_text(data_text, encoding="utf-8")
    print(f"Wrote {mpath} ({mpath.stat().st_size} bytes)")
    print(f"Wrote {dpath} ({dpath.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
