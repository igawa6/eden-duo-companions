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


def map_overworld_widget(wid: str, x: int, y: int, mw: int, mh: int,
                         need_bind: str = "not_in_stage", interactive: bool = False):
    w = {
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
        "marker_src": "module:uo/icon/player",
        "marker_size": [44, 44],
        "marker_anchor": [0.5, 0.5],
        "need_bind": need_bind,
    }
    if interactive:
        w["on_marker_tap"] = "map_pin_tap"
        w["marker_tap_groups"] = ["ow_pins"]
        w["marker_hit_px"] = 44
        w["on_map_tap"] = "map_bg_tap"
        w["empty_tap_deselects"] = False
    return w


def map_battle_widget(wid: str, x: int, y: int, mw: int, mh: int, need_bind: str = "in_stage"):
    return {
        "type": "map",
        "id": wid,
        "rect": [x, y, mw, mh],
        "area": "battle",
        "area_label": False,
        "bg": "#FF182226",
        "color": COL_GOLD_D,
        "image_bind": "map.bat_img",
        "pan_zoom": True,
        "min_zoom": 0.85,
        "max_zoom": 5.0,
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
        map_overworld_widget("map_ow_full", 18, 256, 1204, 720, interactive=True),
        map_battle_widget("map_bat_full", 18, 256, 1204, 720),

        # Selected Pin Detail Card (bottom overlay when an Overworld pin is tapped)
        rect(28, 838, 1184, 128, bg="#F0141B29", color=COL_GOLD, frame=3, need_bind="map.sel_show", hide_bind="in_stage"),
        rect(42, 858, 88, 88, bg=BG_EMPTY, color=COL_GOLD_D, frame=2, need_bind="map.sel_show", hide_bind="in_stage"),
        image(48, 864, 76, 76, src_bind="map.sel_ic", need_bind="map.sel_show", hide_bind="in_stage"),
        label(146, 856, 614, 38, bind_text="map.sel_title", scale=5, color=COL_GOLD, min_scale=3, need_bind="map.sel_show", hide_bind="in_stage"),
        label(146, 902, 614, 46, bind_text="map.sel_sub", scale=4, color=COL_TEXT, min_scale=3, wrap=True, max_lines=2, fit=False, need_bind="map.sel_show", hide_bind="in_stage"),
        # Pin Quest button (shown when tapped pin is an Active Quest)
        btn(772, 860, 152, 84, "", "map_sel_pin_q", bg=BG_BTN, color=COL_AMBER, scale=4, border=2, need_bind="map.sel_can_pin", hide_bind="in_stage"),
        label(776, 860, 144, 84, bind_text="map.sel_pin_lbl", scale=4, color=COL_AMBER, align="center", min_scale=3, center_h=True, need_bind="map.sel_can_pin", hide_bind="in_stage"),
        # Fast Travel / Warp Near button (shown when target or nearest unlocked town is valid)
        btn(934, 860, 196, 84, "", "map_sel_ft", bg="#FF1B3A2A", color=COL_GREEN, scale=4, border=2, need_bind="map.sel_can_ft", hide_bind="in_stage"),
        label(938, 860, 188, 84, bind_text="map.sel_ft_lbl", scale=4, color=COL_GREEN, align="center", min_scale=3, center_h=True, need_bind="map.sel_can_ft", hide_bind="in_stage"),
        # Close button
        btn(1140, 860, 60, 84, "X", "map_sel_close", bg=BG_BTN, color=COL_MUTED, scale=5, border=2, need_bind="map.sel_show", hide_bind="in_stage"),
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

    # Squad Header + Optimize Grid / Optimize Squad / Counters Toggle (y = 194..274)
    w += [
        rect(18, 194, 716, 80, bg=BG_CARD, color=COL_GOLD_D, frame=2),
        label(34, 202, 684, 34, bind_text="sq.title", scale=5, color=COL_GOLD, min_scale=3),
        label(34, 240, 684, 28, bind_text="sq.meta", scale=4, color=COL_TEXT, min_scale=3),
        btn(744, 194, 150, 80, "Opt Grid",  "sq_opt_grid", bg="#FF1A3A2A", color=COL_GREEN, scale=4, border=2, need_bind="sq.can_edit"),
        btn(904, 194, 158, 80, "Opt Squad", "sq_opt_full", bg="#FF1A304A", color=COL_BLUE,  scale=4, border=2, need_bind="sq.can_edit"),
        btn(1072, 194, 150, 80, "Counters", "sq_view_toggle", bg=BG_BTN_ACT, color=COL_AMBER, scale=4, border=2),
    ]

    # View 0: Interactive 3x2 Formation Grid with Character Portraits (y = 282..638)
    w.append(label(22, 282, 1190, 24, "Front Row  ·  Tap any slot to select, swap, set leader, or add from bench", scale=4, color=COL_BLUE, need_bind="sq.v0"))
    for k in range(3):
        x = 18 + k * 406
        y = 312
        w += [
            btn(x, y, 392, 144, "", f"sq_slot_{k}", bg=BG_SLOT, color=COL_TEXT, scale=4, border=2, need_bind="sq.v0"),
            rect(x, y, 392, 144, bg=COL_NONE, color=COL_GOLD, frame=4, need_bind=f"sq.slot{k}.sel"),
            *portrait_box(x + 10, y + 22, 98, f"sq.slot{k}.img", f"sq.slot{k}.show_img", border=COL_GOLD_D),
            label(x + 118, y + 12, 188, 32, bind_text=f"sq.slot{k}.name", scale=5, color=COL_GOLD, need_bind="sq.v0", min_scale=3),
            label(x + 308, y + 14, 72, 26, bind_text=f"sq.slot{k}.role", scale=4, color=COL_GREEN, align="right", need_bind="sq.v0", min_scale=3),
            label(x + 118, y + 54, 262, 30, bind_text=f"sq.slot{k}.cls", scale=5, color=COL_TEXT, need_bind="sq.v0", min_scale=3),
            label(x + 118, y + 98, 262, 28, bind_text=f"sq.slot{k}.stat", scale=4, color=COL_MUTED, need_bind="sq.v0", min_scale=3),
        ]

    w.append(label(22, 464, 1190, 24, "Back Row  ·  Support, Magic & Ranged", scale=4, color=COL_GOLD, need_bind="sq.v0"))
    for k in range(3, 6):
        x = 18 + (k - 3) * 406
        y = 494
        w += [
            btn(x, y, 392, 144, "", f"sq_slot_{k}", bg=BG_SLOT, color=COL_TEXT, scale=4, border=2, need_bind="sq.v0"),
            rect(x, y, 392, 144, bg=COL_NONE, color=COL_GOLD, frame=4, need_bind=f"sq.slot{k}.sel"),
            *portrait_box(x + 10, y + 22, 98, f"sq.slot{k}.img", f"sq.slot{k}.show_img", border=COL_GOLD_D),
            label(x + 118, y + 12, 188, 32, bind_text=f"sq.slot{k}.name", scale=5, color=COL_GOLD, need_bind="sq.v0", min_scale=3),
            label(x + 308, y + 14, 72, 26, bind_text=f"sq.slot{k}.role", scale=4, color=COL_BLUE, align="right", need_bind="sq.v0", min_scale=3),
            label(x + 118, y + 54, 262, 30, bind_text=f"sq.slot{k}.cls", scale=5, color=COL_TEXT, need_bind="sq.v0", min_scale=3),
            label(x + 118, y + 98, 262, 28, bind_text=f"sq.slot{k}.stat", scale=4, color=COL_MUTED, need_bind="sq.v0", min_scale=3),
        ]

    # Interactive Slot Action Bar (y = 648..722)
    w += [
        rect(18, 648, 452, 74, bg=BG_CARD2, color=COL_BORDER, frame=2, need_bind="sq.v0"),
        label(32, 648, 424, 74, bind_text="sq.slot_info", scale=4, color=COL_GOLD, min_scale=3, center_h=True, need_bind="sq.v0"),
        # Occupied slot actions
        btn(480, 648, 178, 74, "", "sq_swap_toggle", bg=BG_BTN, color=COL_TEXT, scale=4, border=2, need_bind="sq.slot_occ"),
        rect(480, 648, 178, 74, bg="#FF3A3214", color=COL_GOLD, frame=3, need_bind="sq.swap_mode"),
        label(484, 648, 170, 74, bind_text="sq.swap_lbl", scale=4, color=COL_GOLD, align="center", center_h=True, min_scale=3, need_bind="sq.slot_occ"),
        btn(668, 648, 172, 74, "Leader",   "sq_make_leader", bg=BG_BTN, color=COL_AMBER, scale=4, border=2, need_bind="sq.slot_occ"),
        btn(850, 648, 182, 74, "Opt Gear", "sq_opt_gear",    bg="#FF1A3A2A", color=COL_GREEN, scale=4, border=2, need_bind="sq.slot_occ"),
        btn(1042, 648, 180, 74, "To Bench","sq_remove",      bg="#FF3A1A1A", color=COL_RED,   scale=4, border=2, need_bind="sq.slot_can_rem"),
        # Empty open slot actions
        btn(480, 648, 360, 74, "+ Add From Bench", "sq_bench_open", bg="#FF1A3A2A", color=COL_GREEN, scale=5, border=2, need_bind="sq.slot_can_add"),
        btn(850, 648, 372, 74, "Auto-Fill & Arrange", "sq_opt_full", bg="#FF1A304A", color=COL_BLUE, scale=5, border=2, need_bind="sq.slot_can_add"),
    ]

    # Live Battle Arrangement & Synergy Advisor (y = 732..978, shown when not picking bench)
    w += [
        rect(18, 732, 1204, 246, bg=BG_CARD, color=COL_GOLD_D, frame=2, need_bind="sq.show_adv"),
        label(36, 742, 1168, 30, "Live Battle Arrangement Advisor", scale=5, color=COL_GREEN, need_bind="sq.show_adv", fit=False),
        label(36, 780, 1168, 42, bind_text="sq.adv0", scale=4, color=COL_TEXT,  need_bind="sq.show_adv", min_scale=3),
        label(36, 826, 1168, 42, bind_text="sq.adv1", scale=4, color=COL_TEXT,  need_bind="sq.show_adv", min_scale=3),
        label(36, 872, 1168, 42, bind_text="sq.adv2", scale=4, color=COL_TEXT,  need_bind="sq.show_adv", min_scale=3),
        label(36, 918, 1168, 42, bind_text="sq.adv3", scale=4, color=COL_AMBER, need_bind="sq.show_adv", min_scale=3),
    ]

    # Inline Bench Picker Overlay (y = 732..978, 2x2 tappable hero cards)
    w += [
        rect(18, 732, 1204, 246, bg=BG_CARD, color=COL_GREEN, frame=2, need_bind="sq.show_bench"),
        label(32, 740, 810, 38, bind_text="sq.bench_hdr", scale=4, color=COL_GREEN, min_scale=3, center_h=True, need_bind="sq.show_bench"),
        btn(852, 738, 114, 42, "< Prev", "sq_bench_prev", bg=BG_BTN, color=COL_TEXT, scale=4, border=2, need_bind="sq.show_bench"),
        btn(976, 738, 114, 42, "Next >", "sq_bench_next", bg=BG_BTN, color=COL_TEXT, scale=4, border=2, need_bind="sq.show_bench"),
        btn(1100, 738, 110, 42, "Close", "sq_bench_open", bg="#FF3A1A1A", color=COL_RED, scale=4, border=2, need_bind="sq.show_bench"),
    ]
    for r in range(4):
        col = r % 2
        row = r // 2
        bx = 30 + col * 594
        by = 788 + row * 94
        w += [
            btn(bx, by, 582, 86, "", f"sq_bpick_{r}", bg=BG_SLOT, color=COL_TEXT, scale=4, border=2, need_bind="sq.show_bench"),
            *portrait_box(bx + 8, by + 11, 64, f"sq.b{r}.img", f"sq.b{r}.has_img", border=COL_GREEN),
            label(bx + 82, by + 10, 488, 32, bind_text=f"sq.b{r}.l", scale=4, color=COL_GOLD, min_scale=3, need_bind="sq.show_bench"),
            label(bx + 82, by + 46, 488, 28, bind_text=f"sq.b{r}.r", scale=4, color=COL_TEXT, min_scale=3, need_bind="sq.show_bench"),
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
        rect(18, 286, 1204, 692, bg=BG_CARD, color=COL_AMBER, frame=2, need_bind="sq.view"),
        label(38, 302, 1164, 38, "Class Counter Matrix  (Tap Counters to return)", scale=6, color=COL_AMBER, need_bind="sq.view"),
    ]
    for i, (cls_t, desc) in enumerate(counters):
        y = 360 + i * 86
        w += [
            rect(34, y, 1172, 76, bg=BG_CARD2, color=COL_BORDER, frame=1, need_bind="sq.view"),
            label(50, y + 10, 1140, 28, cls_t, scale=5, color=COL_GOLD, need_bind="sq.view", fit=False),
            label(50, y + 42, 1140, 26, desc, scale=4, color=COL_TEXT, need_bind="sq.view", min_scale=3),
        ]

    w += tabbar_widgets("squads")
    return {"id": "squads", "background": BG_MAIN, "widgets": w}


def build_allies_page():
    w = header_widgets()

    # Top 4-Mode Workbench Switcher (y = 126..182): Roster | Gear | Tactics | Inventory
    modes = [
        ("Roster",    "ally_m0", 0, COL_GOLD),
        ("Gear",      "ally_m1", 1, COL_GREEN),
        ("Tactics",   "ally_m2", 2, COL_BLUE),
        ("Inventory", "ally_m3", 3, COL_AMBER),
    ]
    for i, (title, act, mval, col) in enumerate(modes):
        x = 18 + i * 304
        w.append(btn(x, 126, 292, 56, title, act, bg=BG_BTN, color=COL_TEXT, scale=5, border=2))
        w.append(rect(x, 126, 292, 56, bg=COL_NONE, color=col, frame=3, need_bind=f"ally.m{mval}"))

    # ==================== MODE 0: ROSTER ====================
    filters = [
        ("Recruited",   "ally_f0", 0),
        ("Bench",       "ally_f1", 1),
        ("Promotable",  "ally_f2", 2),
        ("Unrecruited", "ally_f3", 3),
    ]
    for i, (title, act, fval) in enumerate(filters):
        x = 18 + i * 304
        w.append(btn(x, 192, 292, 50, title, act, bg=BG_BTN, color=COL_TEXT, scale=4, border=2, need_bind="ally.m0"))
        w.append(rect(x, 192, 292, 50, bg=COL_NONE, color=COL_GOLD, frame=3, need_bind=f"ally.f{fval}"))

    w += [
        rect(18, 250, 1204, 44, bg=BG_CARD, color=COL_BORDER, frame=2, need_bind="ally.m0"),
        label(36, 250, 840, 44, bind_text="ally.summary", scale=4, color=COL_GOLD, min_scale=3, center_h=True, need_bind="ally.m0"),
        label(890, 250, 314, 44, bind_text="ally.page_txt", scale=4, color=COL_BLUE, align="right", min_scale=3, center_h=True, need_bind="ally.m0"),
    ]

    for r in range(6):
        y = 302 + r * 74
        w += [
            btn(18, y, 1204, 68, "", f"ally_sel_{r}", bg=BG_SLOT, color=COL_TEXT, scale=4, border=1, need_bind="ally.m0"),
            *portrait_box(26, y + 7, 54, f"ally.r{r}.img", f"ally.r{r}.has_img", border=COL_BORDER),
            label(92, y, 708, 68, bind_text=f"ally.r{r}.l", scale=5, color=COL_TEXT, min_scale=3, center_h=True, need_bind="ally.m0"),
            label(810, y, 394, 68, bind_text=f"ally.r{r}.r", scale=4, color=COL_GOLD, align="right", min_scale=3, center_h=True, need_bind="ally.m0"),
        ]

    w += [
        rect(18, 752, 926, 226, bg=BG_CARD, color=COL_GOLD_D, frame=2, need_bind="ally.m0"),
        *portrait_box(34, 772, 186, "ally.detail_img", "ally.detail_has_img", border=COL_GOLD),
        label(238, 768, 690, 36, bind_text="ally.detail_title", scale=5, color=COL_GOLD, min_scale=3, need_bind="ally.m0"),
        label(238, 814, 690, 148, bind_text="ally.detail_body", scale=5, color=COL_TEXT, wrap=True, max_lines=3, fit=False, need_bind="ally.m0"),
        btn(960, 752, 262, 108, "< Prev Page", "ally_prev", bg=BG_BTN, color=COL_TEXT, scale=5, border=2, need_bind="ally.m0"),
        btn(960, 870, 262, 108, "Next Page >", "ally_next", bg=BG_BTN, color=COL_TEXT, scale=5, border=2, need_bind="ally.m0"),
    ]

    # ==================== MODE 1: LIVE GEAR WORKBENCH ====================
    w += [
        btn(18, 192, 72, 102, "<", "hero_prev", bg=BG_BTN, color=COL_GOLD, scale=6, border=2, need_bind="ally.m1"),
        rect(96, 192, 820, 102, bg=BG_CARD, color=COL_GOLD_D, frame=2, need_bind="ally.m1"),
        *portrait_box(106, 201, 84, "gear.img", "gear.has_img", border=COL_GOLD),
        label(202, 202, 700, 38, bind_text="gear.hero", scale=5, color=COL_GOLD, min_scale=3, need_bind="ally.m1"),
        label(202, 246, 700, 36, bind_text="gear.sub", scale=4, color=COL_TEXT, min_scale=3, need_bind="ally.m1"),
        btn(922, 192, 72, 102, ">", "hero_next", bg=BG_BTN, color=COL_GOLD, scale=6, border=2, need_bind="ally.m1"),
        btn(1004, 192, 218, 102, "Opt Gear", "gear_opt_hero", bg="#FF1A3A2A", color=COL_GREEN, scale=5, border=2, need_bind="ally.m1"),
    ]

    # 2x2 Equipment Slots (y = 304..544)
    for s in range(4):
        col = s % 2
        row = s // 2
        sx = 18 + col * 608
        sy = 304 + row * 126
        w += [
            btn(sx, sy, 596, 114, "", f"gear_slot_{s}", bg=BG_SLOT, color=COL_TEXT, scale=4, border=2, need_bind="ally.m1"),
            rect(sx, sy, 596, 114, bg=COL_NONE, color=COL_GOLD, frame=4, need_bind=f"gear.s{s}.sel"),
            label(sx + 16, sy + 10, 564, 26, bind_text=f"gear.s{s}.lbl", scale=4, color=COL_BLUE, min_scale=3, need_bind="ally.m1"),
            label(sx + 16, sy + 40, 564, 34, bind_text=f"gear.s{s}.name", scale=5, color=COL_GOLD, min_scale=3, need_bind="ally.m1"),
            label(sx + 16, sy + 78, 564, 26, bind_text=f"gear.s{s}.stat", scale=4, color=COL_TEXT, min_scale=3, need_bind="ally.m1"),
        ]

    # Compatible Bag Header + Unequip + Paging (y = 556..610)
    w += [
        rect(18, 556, 770, 54, bg=BG_CARD, color=COL_BORDER, frame=2, need_bind="ally.m1"),
        label(32, 556, 742, 54, bind_text="gear.bag_hdr", scale=4, color=COL_GREEN, min_scale=3, center_h=True, need_bind="ally.m1"),
        btn(798, 556, 186, 54, "Unequip", "gear_unequip", bg="#FF3A1A1A", color=COL_RED, scale=4, border=2, need_bind="gear.can_unequip"),
        btn(994, 556, 108, 54, "<", "gear_bag_prev", bg=BG_BTN, color=COL_TEXT, scale=5, border=2, need_bind="ally.m1"),
        btn(1112, 556, 110, 54, ">", "gear_bag_next", bg=BG_BTN, color=COL_TEXT, scale=5, border=2, need_bind="ally.m1"),
    ]

    # 4 Compatible Bag Item Rows (y = 620..978)
    for r in range(4):
        y = 620 + r * 90
        w += [
            btn(18, y, 1204, 82, "", f"gear_eq_{r}", bg=BG_SLOT, color=COL_TEXT, scale=4, border=1, need_bind="ally.m1"),
            label(36, y, 520, 82, bind_text=f"gear.b{r}.l", scale=5, color=COL_GOLD, min_scale=3, center_h=True, need_bind="ally.m1"),
            label(566, y, 636, 82, bind_text=f"gear.b{r}.r", scale=4, color=COL_TEXT, align="right", min_scale=3, center_h=True, need_bind="ally.m1"),
        ]

    # ==================== MODE 2: LIVE SKILLS & TACTICS WORKBENCH ====================
    w += [
        btn(18, 192, 72, 102, "<", "hero_prev", bg=BG_BTN, color=COL_GOLD, scale=6, border=2, need_bind="ally.m2"),
        rect(96, 192, 820, 102, bg=BG_CARD, color=COL_BLUE, frame=2, need_bind="ally.m2"),
        *portrait_box(106, 201, 84, "tac.img", "tac.has_img", border=COL_BLUE),
        label(202, 202, 700, 38, bind_text="tac.hero", scale=5, color=COL_GOLD, min_scale=3, need_bind="ally.m2"),
        label(202, 246, 700, 36, bind_text="tac.sub", scale=4, color=COL_TEXT, min_scale=3, need_bind="ally.m2"),
        btn(922, 192, 72, 102, ">", "hero_next", bg=BG_BTN, color=COL_GOLD, scale=6, border=2, need_bind="ally.m2"),
        btn(1004, 192, 218, 102, "Opt Tactics", "tac_opt_hero", bg="#FF1A3A2A", color=COL_GREEN, scale=5, border=2, need_bind="ally.m2"),

        # Learned Skills Summary Strip + Page 1/2 toggle (y = 304..354)
        rect(18, 304, 990, 50, bg=BG_CARD2, color=COL_BORDER, frame=2, need_bind="ally.m2"),
        label(32, 304, 962, 50, bind_text="tac.skills", scale=4, color=COL_BLUE, min_scale=3, center_h=True, need_bind="ally.m2"),
        btn(1018, 304, 204, 50, "", "tac_page_toggle", bg=BG_BTN, color=COL_TEXT, scale=4, border=2, need_bind="ally.m2"),
        label(1022, 304, 196, 50, bind_text="tac.pg_lbl", scale=4, color=COL_GOLD, align="center", center_h=True, min_scale=3, need_bind="ally.m2"),
    ]

    # 4 Visible Tactic Rows per page (y = 364..868)
    for r in range(4):
        y = 364 + r * 126
        w += [
            btn(18, y, 1204, 116, "", f"tac_sel_{r}", bg=BG_SLOT, color=COL_TEXT, scale=4, border=2, need_bind="ally.m2"),
            rect(18, y, 1204, 116, bg=COL_NONE, color=COL_GOLD, frame=4, need_bind=f"tac.r{r}.sel"),
            label(36, y + 14, 960, 40, bind_text=f"tac.r{r}.l", scale=5, color=COL_GOLD, min_scale=3, need_bind="ally.m2"),
            label(1010, y + 14, 192, 40, bind_text=f"tac.r{r}.st", scale=5, color=COL_GREEN, align="right", min_scale=3, need_bind="ally.m2"),
            label(36, y + 62, 1164, 40, bind_text=f"tac.r{r}.c", scale=4, color=COL_TEXT, min_scale=3, need_bind="ally.m2"),
        ]

    # Tactic Row Editor Action Bar (y = 880..978)
    w += [
        btn(18,   880, 120, 98, "Up",     "tac_up",     bg=BG_BTN, color=COL_TEXT,  scale=5, border=2, need_bind="ally.m2"),
        btn(148,  880, 134, 98, "Down",   "tac_down",   bg=BG_BTN, color=COL_TEXT,  scale=5, border=2, need_bind="ally.m2"),
        btn(292,  880, 148, 98, "On/Off", "tac_toggle", bg=BG_BTN, color=COL_AMBER, scale=5, border=2, need_bind="ally.m2"),
        btn(450,  880, 192, 98, "Skill",  "tac_skill",  bg="#FF1A304A", color=COL_BLUE,  scale=5, border=2, need_bind="ally.m2"),
        btn(652,  880, 212, 98, "Cond 1", "tac_c1",     bg="#FF1A3A2A", color=COL_GREEN, scale=5, border=2, need_bind="ally.m2"),
        btn(874,  880, 212, 98, "Cond 2", "tac_c2",     bg="#FF1A3A2A", color=COL_GREEN, scale=5, border=2, need_bind="ally.m2"),
        btn(1096, 880, 126, 98, "Clear",  "tac_clear",  bg="#FF3A1A1A", color=COL_RED,   scale=4, border=2, need_bind="ally.m2"),
    ]

    # ==================== MODE 3: FULL INVENTORY & BAG MANAGER ====================
    inv_cats = [
        ("Weapons", "inv_c0", 0),
        ("Shields", "inv_c1", 1),
        ("Accs",    "inv_c2", 2),
        ("Items",   "inv_c3", 3),
    ]
    for i, (title, act, cval) in enumerate(inv_cats):
        x = 18 + i * 238
        w.append(btn(x, 192, 228, 54, title, act, bg=BG_BTN, color=COL_TEXT, scale=4, border=2, need_bind="ally.m3"))
        w.append(rect(x, 192, 228, 54, bg=COL_NONE, color=COL_AMBER, frame=3, need_bind=f"inv.c{cval}"))

    w += [
        btn(974, 192, 248, 54, "Opt All Gear", "inv_opt_all", bg="#FF1A3A2A", color=COL_GREEN, scale=4, border=2, need_bind="ally.m3"),
        rect(18, 256, 1204, 48, bg=BG_CARD, color=COL_BORDER, frame=2, need_bind="ally.m3"),
        label(36, 256, 930, 48, bind_text="inv.summary", scale=4, color=COL_GOLD, min_scale=3, center_h=True, need_bind="ally.m3"),
        label(980, 256, 224, 48, bind_text="inv.page_txt", scale=4, color=COL_BLUE, align="right", min_scale=3, center_h=True, need_bind="ally.m3"),
    ]

    for r in range(6):
        y = 314 + r * 92
        w += [
            btn(18, y, 1204, 84, "", f"inv_sel_{r}", bg=BG_SLOT, color=COL_TEXT, scale=4, border=1, need_bind="ally.m3"),
            rect(18, y, 1204, 84, bg=COL_NONE, color=COL_AMBER, frame=3, need_bind=f"inv.r{r}.sel"),
            label(36, y, 580, 84, bind_text=f"inv.r{r}.l", scale=5, color=COL_TEXT, min_scale=3, center_h=True, need_bind="ally.m3"),
            label(626, y, 578, 84, bind_text=f"inv.r{r}.r", scale=4, color=COL_GOLD, align="right", min_scale=3, center_h=True, need_bind="ally.m3"),
        ]

    w += [
        rect(18, 870, 638, 108, bg=BG_CARD, color=COL_GOLD_D, frame=2, need_bind="ally.m3"),
        label(34, 870, 606, 108, bind_text="inv.detail", scale=4, color=COL_TEXT, wrap=True, max_lines=2, center_h=True, need_bind="ally.m3"),
        btn(666, 870, 264, 108, "", "inv_equip_sel", bg="#FF1A3A2A", color=COL_GREEN, scale=5, border=2, need_bind="inv.can_equip"),
        label(672, 870, 252, 108, bind_text="inv.eq_lbl", scale=5, color=COL_GREEN, align="center", center_h=True, min_scale=3, need_bind="inv.can_equip"),
        btn(940, 870, 136, 108, "< Prev", "inv_prev", bg=BG_BTN, color=COL_TEXT, scale=4, border=2, need_bind="ally.m3"),
        btn(1086, 870, 136, 108, "Next >", "inv_next", bg=BG_BTN, color=COL_TEXT, scale=4, border=2, need_bind="ally.m3"),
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

    # 6 Roomy Bond Rows with Dual Character Portraits + Warp to Ready Conv (y = 258..738)
    for r in range(6):
        y = 258 + r * 80
        w += [
            rect(18, y, 1044, 72, bg=BG_SLOT, color=COL_BORDER, frame=1),
            *portrait_box(26, y + 7, 58, f"rap.r{r}.img_a", f"rap.r{r}.has_a", border=COL_GREEN),
            *portrait_box(90, y + 7, 58, f"rap.r{r}.img_b", f"rap.r{r}.has_b", border=COL_GREEN),
            label(162, y, 520, 72, bind_text=f"rap.r{r}.l", scale=5, color=COL_TEXT, min_scale=3, center_h=True),
            label(692, y, 356, 72, bind_text=f"rap.r{r}.r", scale=4, color=COL_GREEN, align="right", min_scale=3, center_h=True),
            btn(1072, y, 150, 72, "Warp", f"rap_ft_{r}", bg="#FF1B3A2A", color=COL_GREEN, scale=4, border=2, need_bind=f"rap.r{r}.can_ft"),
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

    # 6 Roomy Tap-to-Pin Quest Rows + Warp Nearby Button (y = 290..830)
    for r in range(6):
        y = 290 + r * 92
        w += [
            btn(18, y, 1044, 82, "", f"q_pin_{r}", bg=BG_SLOT, color=COL_TEXT, scale=4, border=1),
            label(36, y, 660, 82, bind_text=f"q.r{r}.l", scale=5, color=COL_TEXT, min_scale=3, center_h=True),
            label(706, y, 342, 82, bind_text=f"q.r{r}.r", scale=4, color=COL_AMBER, align="right", min_scale=3, center_h=True),
            btn(1072, y, 150, 82, "Warp", f"q_ft_{r}", bg="#FF1B3A2A", color=COL_GREEN, scale=4, border=2, need_bind=f"q.r{r}.can_ft"),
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
        "map_pin_tap":    {"kind": "module", "action": "map_pin_tap", "argument": "$payload"},
        "map_bg_tap":     {"kind": "module", "action": "map_bg_tap", "argument": 0},
        "map_sel_close":  {"kind": "module", "action": "map_sel_close", "argument": 0},
        "map_sel_ft":     {"kind": "module", "action": "map_sel_ft", "argument": 0},
        "map_sel_pin_q":  {"kind": "module", "action": "map_sel_pin_q", "argument": 0},

        "battle_prev":    {"kind": "module", "action": "battle_page", "argument": -1},
        "battle_next":    {"kind": "module", "action": "battle_page", "argument": 1},
        "bat_view_0":     {"kind": "module", "action": "battle_view", "argument": 0},
        "bat_view_1":     {"kind": "module", "action": "battle_view", "argument": 1},

        "sq_view_toggle": {"kind": "module", "action": "squad_view_toggle", "argument": 1},
        "sq_swap_toggle": {"kind": "module", "action": "sq_swap_toggle", "argument": 1},
        "sq_make_leader": {"kind": "module", "action": "sq_make_leader", "argument": 1},
        "sq_remove":      {"kind": "module", "action": "sq_remove",      "argument": 1},
        "sq_bench_open":  {"kind": "module", "action": "sq_bench_open",  "argument": 1},
        "sq_bench_prev":  {"kind": "module", "action": "sq_bench_page",  "argument": -1},
        "sq_bench_next":  {"kind": "module", "action": "sq_bench_page",  "argument": 1},
        "sq_opt_grid":    {"kind": "module", "action": "sq_opt_grid",    "argument": 1},
        "sq_opt_full":    {"kind": "module", "action": "sq_opt_full",    "argument": 1},
        "sq_opt_gear":    {"kind": "module", "action": "sq_opt_gear",    "argument": 1},

        "ally_m0":   {"kind": "module", "action": "ally_mode", "argument": 0},
        "ally_m1":   {"kind": "module", "action": "ally_mode", "argument": 1},
        "ally_m2":   {"kind": "module", "action": "ally_mode", "argument": 2},
        "ally_m3":   {"kind": "module", "action": "ally_mode", "argument": 3},
        "hero_prev": {"kind": "module", "action": "hero_step", "argument": -1},
        "hero_next": {"kind": "module", "action": "hero_step", "argument": 1},

        "gear_opt_hero": {"kind": "module", "action": "gear_opt_hero", "argument": 1},
        "gear_unequip":  {"kind": "module", "action": "gear_unequip",  "argument": 1},
        "gear_bag_prev": {"kind": "module", "action": "gear_bag_page", "argument": -1},
        "gear_bag_next": {"kind": "module", "action": "gear_bag_page", "argument": 1},

        "tac_opt_hero":    {"kind": "module", "action": "tac_opt_hero",    "argument": 1},
        "tac_page_toggle": {"kind": "module", "action": "tac_page_toggle", "argument": 1},
        "tac_up":          {"kind": "module", "action": "tac_move",        "argument": -1},
        "tac_down":        {"kind": "module", "action": "tac_move",        "argument": 1},
        "tac_toggle":      {"kind": "module", "action": "tac_toggle",      "argument": 1},
        "tac_skill":       {"kind": "module", "action": "tac_skill",       "argument": 1},
        "tac_c1":          {"kind": "module", "action": "tac_cond",        "argument": 0},
        "tac_c2":          {"kind": "module", "action": "tac_cond",        "argument": 1},
        "tac_clear":       {"kind": "module", "action": "tac_clear",       "argument": 1},

        "inv_c0":        {"kind": "module", "action": "inv_cat",       "argument": 0},
        "inv_c1":        {"kind": "module", "action": "inv_cat",       "argument": 1},
        "inv_c2":        {"kind": "module", "action": "inv_cat",       "argument": 2},
        "inv_c3":        {"kind": "module", "action": "inv_cat",       "argument": 3},
        "inv_opt_all":   {"kind": "module", "action": "inv_opt_all",   "argument": 1},
        "inv_equip_sel": {"kind": "module", "action": "inv_equip_sel", "argument": 1},
        "inv_prev":      {"kind": "module", "action": "inv_page",      "argument": -1},
        "inv_next":      {"kind": "module", "action": "inv_page",      "argument": 1},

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
    for k in range(6):
        actions[f"sq_slot_{k}"] = {"kind": "module", "action": "sq_slot_tap", "argument": k}
    for r in range(4):
        actions[f"sq_bpick_{r}"] = {"kind": "module", "action": "sq_bench_pick", "argument": r}
        actions[f"gear_slot_{r}"] = {"kind": "module", "action": "gear_slot", "argument": r}
        actions[f"gear_eq_{r}"] = {"kind": "module", "action": "gear_equip_row", "argument": r}
        actions[f"tac_sel_{r}"] = {"kind": "module", "action": "tac_row_sel", "argument": r}
    for r in range(6):
        actions[f"ally_sel_{r}"] = {"kind": "module", "action": "ally_select", "argument": r}
        actions[f"inv_sel_{r}"] = {"kind": "module", "action": "inv_sel", "argument": r}
        actions[f"q_pin_{r}"] = {"kind": "module", "action": "quest_pin", "argument": r}
        actions[f"q_ft_{r}"] = {"kind": "module", "action": "quest_ft", "argument": r}
        actions[f"rap_ft_{r}"] = {"kind": "module", "action": "rapport_ft", "argument": r}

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
                    "image": "module:uo/ow_map_hd",
                    "min": [0, 0],
                    "max": [1920, 1080],
                    "clamp_view": True,
                    "labels": [],
                    "dynamic_markers": [
                        {
                            "group": "ow_pins",
                            "count": 112,
                            "x": "map.p{i}.x",
                            "y": "map.p{i}.y",
                            "kind": "map.p{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.p{i}.ic",
                            "dim_bind": "map.p{i}.dim",
                            "frame_color_bind": "map.p{i}.fr",
                            "size": 36,
                            "selected_size": 48,
                            "anchor": [0.5, 0.5],
                        },
                    ],
                },
                "battle": {
                    "image": "module:uo/minimap_bg",
                    "min": [0, 0],
                    "max": [1000, 600],
                    "clamp_view": True,
                    "dynamic_markers": [
                        {
                            "group": "bat_struct",
                            "count": 24,
                            "x": "map.bst{i}.x",
                            "y": "map.bst{i}.y",
                            "kind": "map.bst{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.bst{i}.ic",
                            "size": 30,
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
                            "size": 28,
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
                            "size": 36,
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
                            "size": 36,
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
                            "size": 44,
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
                            "size": 44,
                            "anchor": [0.5, 0.5],
                        },
                        {
                            "group": "enemies",
                            "count": 24,
                            "x": "map.eu{i}.x",
                            "y": "map.eu{i}.y",
                            "kind": "map.eu{i}.show",
                            "hide_when_kind": 0,
                            "icon_src_bind": "map.eu{i}.ic",
                            "size": 30,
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
                            "size": 32,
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
