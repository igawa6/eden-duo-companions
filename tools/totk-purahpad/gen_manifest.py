import hashlib
import json
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2] / "packages" / "TearsOfTheKingdomPurahPad" / "dualscreen"
MF = ROOT / "manifest.json"
SO = ROOT / "modules" / "android-arm64-v8a" / "0100F2C0115B6000.so"

# TOTK Purah Pad / Zonai Color Palette
BG_DARK       = "#FF090F13"
PANEL_BG      = "#EE101A20"
PANEL_CARD    = "#F416242C"
PANEL_ACTIVE  = "#FF193C36"
GOLD_BORDER   = "#FFD4B872"
GOLD_DIM      = "#889A8450"
ZONAI_TEAL    = "#FF3CE8B5"
CREAM_TEXT    = "#FFF8F3E0"
SUB_TEXT      = "#FFC4D2CE"
EQUIP_BG      = "#FFD4B872"
EQUIP_TXT     = "#FF090F13"
CRIT_RED      = "#FFFF453A"
CRIT_BG       = "#553A1111"
OUTLINE_COL   = "#CC060B0E"


def nav_bar_widgets(active_page: str, header_bind: str = "", right_bind: str = "", show_lang: bool = False):
    w = [
        {"type": "rect", "rect": [0, 0, 1240, 1080], "bg": BG_DARK, "color": "#00000000"},
        # Top Passive Header (TotK Purah Pad bar - ZERO clickable widgets in top-center!)
        {"type": "rect", "rect": [12, 8, 1216, 52], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 1},
        {"type": "rect", "rect": [24, 27, 12, 12], "bg": GOLD_BORDER, "color": "#00000000"},
    ]
    if header_bind:
        w.append({"type": "label", "rect": [46, 20, 580, 0], "bind_text": header_bind, "text_scale": 4, "align": "left", "color": GOLD_BORDER, "outline": OUTLINE_COL, "outline_px": 2, "max_lines": 1})
    if right_bind:
        rx = 1030 if show_lang else 1212
        rw = 380 if show_lang else 520
        w.append({"type": "label", "rect": [rx, 22, rw, 0], "bind_text": right_bind, "text_scale": 3, "align": "right", "color": ZONAI_TEAL, "outline": OUTLINE_COL, "outline_px": 2, "max_lines": 1})
    if show_lang:
        w.extend([
            {"type": "rect", "rect": [1046, 13, 172, 42], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "on_tap": "cycle_lang"},
            {"type": "label", "rect": [1132, 23, 160, 0], "bind_text": "totk.ui.lang_btn", "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "max_lines": 1, "on_tap": "cycle_lang"},
        ])

    # Bottom Navigation Dock (thumb-friendly, clears top-center Pocket DS system zone)
    w.append({"type": "rect", "rect": [12, 992, 1216, 80], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2})
    tabs = [
        ("ready",      "totk.ui.nav.ready",  18,  "module:totk:icon/Obj_DRStone_Get"),
        ("map",        "totk.ui.nav.map",    260, "module:totk:ui/marker_tower"),
        ("inventory",  "totk.ui.nav.inv",    502, "module:totk:icon/Weapon_Sword_070"),
        ("compendium", "totk.ui.nav.comp",   744, "module:totk:ability/camera"),
        ("quests",     "totk.ui.nav.quests", 986, "module:totk:ui/marker_tear"),
    ]
    for pid, label, x, icon in tabs:
        is_act = (pid == active_page)
        bg = PANEL_ACTIVE if is_act else PANEL_CARD
        border = ZONAI_TEAL if is_act else GOLD_DIM
        txt_col = ZONAI_TEAL if is_act else CREAM_TEXT
        w.extend([
            {"type": "rect", "rect": [x, 998, 234, 68], "bg": bg, "color": border, "frame": 3 if is_act else 2, "on_tap": f"nav_{pid}"},
            {"type": "image", "rect": [x + 12, 1011, 42, 42], "src": icon, "on_tap": f"nav_{pid}"},
            {"type": "label", "rect": [x + 144, 1022, 164, 0], "bind_text": label, "text_scale": 3, "align": "center", "color": txt_col, "max_lines": 1, "outline": OUTLINE_COL, "outline_px": 2, "on_tap": f"nav_{pid}"},
        ])
        if is_act:
            w.append({"type": "rect", "rect": [x + 14, 994, 206, 4], "bg": ZONAI_TEAL, "color": "#00000000"})
    return w


def build_ready_page(orig_minimap: dict):
    w = nav_bar_widgets("ready", header_bind="totk.map.player_region_name", right_bind="totk.map.player_layer_short", show_lang=True)
    minimap = dict(orig_minimap)
    minimap.pop("follow_window", None)
    minimap.pop("pan_zoom", None)
    minimap.pop("min_zoom", None)
    minimap.pop("max_zoom", None)
    minimap.pop("on_tap", None)
    minimap["rect"] = [24, 76, 574, 632]
    minimap["view_rect_x0_bind"] = "totk.mini.view_x0"
    minimap["view_rect_y0_bind"] = "totk.mini.view_y0"
    minimap["view_rect_x1_bind"] = "totk.mini.view_x1"
    minimap["view_rect_y1_bind"] = "totk.mini.view_y1"
    minimap["groups"] = dict(minimap.get("groups") or {})
    minimap["groups"]["_zoom_sync"] = {"show_bind": "totk.mini.zoom", "opacity": 0.0}

    # LEFT COLUMN: GRANDE MINI-CARTE + CAPTEUR PRU'HA + ZOOM -/+ + GRANDE CARTE
    w.extend([
        {"type": "rect", "rect": [16, 68, 590, 742], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2},
        minimap,

        # Bottom Capteur Pru'ha status + Zoom -/+ + Grande Carte button
        {"type": "rect", "rect": [24, 716, 266, 86], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 2, "on_tap": "nav_map"},
        {"type": "rect", "rect": [24, 716, 266, 86], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.map.sensor_active", "on_tap": "nav_map"},
        {"type": "image", "rect": [32, 733, 52, 52], "src_bind": "totk.map.sensor_btn_icon", "on_tap": "nav_map"},
        {"type": "label", "rect": [92, 728, 190, 0], "bind_text": "totk.ui.ready.sensor", "max_lines": 1, "text_scale": 3, "align": "left", "color": GOLD_BORDER, "outline": OUTLINE_COL, "outline_px": 2, "on_tap": "nav_map"},
        {"type": "label", "rect": [92, 764, 190, 0], "bind_text": "totk.map.sensor_btn_sub", "text_scale": 3, "align": "left", "color": CREAM_TEXT, "max_lines": 1, "on_tap": "nav_map"},

        {"type": "rect", "rect": [296, 716, 72, 86], "bg": PANEL_CARD, "color": GOLD_BORDER, "frame": 2, "on_tap": "mini_zoom_out"},
        {"type": "label", "rect": [332, 741, 60, 0], "text": "-", "text_scale": 5, "align": "center", "color": GOLD_BORDER, "outline": OUTLINE_COL, "outline_px": 2, "on_tap": "mini_zoom_out"},
        {"type": "rect", "rect": [374, 716, 72, 86], "bg": PANEL_CARD, "color": GOLD_BORDER, "frame": 2, "on_tap": "mini_zoom_in"},
        {"type": "label", "rect": [410, 741, 60, 0], "text": "+", "text_scale": 5, "align": "center", "color": GOLD_BORDER, "outline": OUTLINE_COL, "outline_px": 2, "on_tap": "mini_zoom_in"},

        {"type": "rect", "rect": [452, 716, 146, 86], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "on_tap": "nav_map"},
        {"type": "image", "rect": [460, 740, 38, 38], "src": "module:totk:ui/marker_tower", "on_tap": "nav_map"},
        {"type": "label", "rect": [545, 748, 92, 0], "bind_text": "totk.ui.ready.map", "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "max_lines": 1, "outline": OUTLINE_COL, "outline_px": 2, "on_tap": "nav_map"},
    ])

    # RIGHT COLUMN TOP: HEARTS + WEATHER/TEMP/BUFF + STAMINA/STEALTH/BATTERY + RESOURCES
    w.append({"type": "rect", "rect": [618, 68, 606, 280], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2})

    for i in range(40):
        row = i // 20
        col = i % 20
        w.append({
            "type": "image",
            "rect": [632 + col * 29, 78 + row * 31, 28, 28],
            "src_bind": f"totk.heart.{i}.src",
            "need_bind": f"totk.heart.{i}.vis",
        })

    w.extend([
        # Weather card
        {"type": "rect", "rect": [628, 146, 166, 66], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
        {"type": "image", "rect": [634, 160, 38, 38], "src_bind": "totk.env.weather_icon"},
        {"type": "label", "rect": [674, 168, 14, 0], "text": ">", "text_scale": 3, "align": "center", "color": SUB_TEXT},
        {"type": "image", "rect": [684, 164, 30, 30], "src_bind": "totk.env.forecast_1"},
        {"type": "image", "rect": [718, 164, 30, 30], "src_bind": "totk.env.forecast_2"},
        {"type": "image", "rect": [752, 164, 30, 30], "src_bind": "totk.env.forecast_3"},

        # Time + Temperature card
        {"type": "rect", "rect": [800, 146, 190, 66], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
        {"type": "label", "rect": [810, 154, 84, 0], "bind_text": "totk.env.time_text", "text_scale": 3, "align": "left", "color": CREAM_TEXT, "outline": OUTLINE_COL, "outline_px": 2},
        {"type": "label", "rect": [982, 154, 92, 0], "bind_text": "totk.env.temp_text", "text_scale": 3, "align": "right", "color_bind": "totk.env.temp_color", "outline": OUTLINE_COL, "outline_px": 2},
        {"type": "rect", "rect": [810, 191, 170, 12], "bg": "#FF1A282D", "color": "#66FFFFFF", "frame": 1},
        {"type": "bar", "rect": [811, 192, 168, 10], "bind": "totk.env.cold_zone_pct", "max": 100, "fill_dir": "right", "frame": 0, "bg": "#00000000", "color": "#D02E9AFF"},
        {"type": "bar", "rect": [811, 192, 168, 10], "bind": "totk.env.hot_zone_pct",  "max": 100, "fill_dir": "left",  "frame": 0, "bg": "#00000000", "color": "#D0FF5238"},
    ])
    for tbin in range(20):
        tx = 811 + int((tbin * 162) / 19)
        w.append({
            "type": "rect",
            "rect": [tx, 187, 7, 20],
            "bg": "#FFFFFFFF",
            "color": "#FF090F13",
            "frame": 1,
            "need_bind": f"totk.env.tbin_{tbin}",
        })

    # Active Buff Box
    w.extend([
        {"type": "rect", "rect": [996, 146, 218, 66], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
        {"type": "rect", "rect": [996, 146, 218, 66], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.env.has_buff"},
        {"type": "image", "rect": [1004, 157, 44, 44], "src_bind": "totk.env.buff_icon", "need_bind": "totk.env.has_buff"},
        {"type": "label", "rect": [1054, 158, 152, 0], "bind_text": "totk.env.buff_text", "text_scale": 3, "align": "left", "color": ZONAI_TEAL, "outline": OUTLINE_COL, "outline_px": 2, "max_lines": 2, "need_bind": "totk.env.has_buff"},
        {"type": "label", "rect": [1105, 169, 204, 0], "bind_text": "totk.ui.ready.no_effect", "text_scale": 3, "align": "center", "color": SUB_TEXT, "max_lines": 1, "need_bind": "!totk.env.has_buff"},
    ])

    # Middle row: Stamina Wheel + Stealth Meter + Battery Cells
    w.extend([
        {"type": "rect", "rect": [628, 218, 140, 66], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
        {"type": "image", "rect": [633, 223, 56, 56], "src_bind": "totk.stamina.wheel_tex"},
        {"type": "label", "rect": [732, 240, 68, 0], "bind_text": "totk.stamina_pct_text", "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "outline": OUTLINE_COL, "outline_px": 2},

        {"type": "rect", "rect": [774, 218, 168, 66], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
        {"type": "label", "rect": [858, 226, 158, 0], "bind_text": "totk.env.noise_text", "max_lines": 1, "text_scale": 3, "align": "center", "color_bind": "totk.env.noise_color", "outline": OUTLINE_COL, "outline_px": 2},
        {"type": "bar", "rect": [786, 258, 144, 16], "bind": "totk.env.noise_pct", "max": 100, "fill_dir": "right", "frame": 0, "bg": "#FF16242A", "color": "#FF68B8FF", "need_bind": "totk.env.noise_low"},
        {"type": "bar", "rect": [786, 258, 144, 16], "bind": "totk.env.noise_pct", "max": 100, "fill_dir": "right", "frame": 0, "bg": "#FF16242A", "color": "#FFC98EFF", "need_bind": "totk.env.noise_mid"},
        {"type": "bar", "rect": [786, 258, 144, 16], "bind": "totk.env.noise_pct", "max": 100, "fill_dir": "right", "frame": 0, "bg": "#FF16242A", "color": "#FFFF5B5B", "need_bind": "totk.env.noise_high"},

        {"type": "rect", "rect": [948, 218, 266, 66], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "on_tap": "toggle_battery"},
        {"type": "label", "rect": [958, 223, 120, 0], "bind_text": "totk.ui.ready.battery", "max_lines": 1, "text_scale": 3, "align": "left", "color": GOLD_BORDER, "on_tap": "toggle_battery"},
        {"type": "label", "rect": [1204, 223, 110, 0], "bind_text": "totk.battery_text", "text_scale": 3, "align": "right", "color": ZONAI_TEAL, "outline": OUTLINE_COL, "outline_px": 2, "on_tap": "toggle_battery"},
    ])
    for b in range(8):
        w.append({
            "type": "image",
            "rect": [956 + b * 32, 246, 26, 36],
            "src_bind": f"totk.battery.cell.{b}.src",
            "need_bind": f"totk.battery.cell.{b}.vis",
            "on_tap": "toggle_battery",
        })

    # Resources Row (text_scale 4 counters)
    res_cards = [
        (628,  "module:totk:ui/icon_rupee",    "totk.rupees_text",  GOLD_BORDER),
        (826,  "module:totk:icon/NormalArrow", "totk.arrows_text",  CREAM_TEXT),
        (1024, "module:totk:icon/Item_Ore_L",  "totk.zonaite_text", ZONAI_TEAL),
    ]
    for rx, r_ico, r_bind, r_col in res_cards:
        w.extend([
            {"type": "rect", "rect": [rx, 290, 190, 52], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
            {"type": "image", "rect": [rx + 10, 294, 44, 44], "src": r_ico},
            {"type": "label", "rect": [rx + 178, 304, 120, 0], "bind_text": r_bind, "text_scale": 4, "align": "right", "color": r_col, "outline": OUTLINE_COL, "outline_px": 2},
        ])

    # RIGHT COLUMN MIDDLE: ÉQUIPEMENT ACTIF (enlarged! y = 356..630, rows 72px)
    w.extend([
        {"type": "rect", "rect": [618, 356, 606, 274], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2},
        {"type": "rect", "rect": [628, 362, 586, 34], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
        {"type": "label", "rect": [642, 369, 550, 0], "bind_text": "totk.ui.ready.equip_title", "text_scale": 3, "color": GOLD_BORDER, "outline": OUTLINE_COL, "outline_px": 2, "max_lines": 1},
    ])
    eq_rows = [
        ("weapon",  "open_inv_weapons", 402, True),
        ("bow",     "open_inv_bows",    478, False),
        ("shield",  "open_inv_shields", 554, True),
    ]
    for kind, tap, ry, has_fuse in eq_rows:
        w.extend([
            {"type": "rect", "rect": [628, ry, 586, 70], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "on_tap": tap},
            {"type": "image", "rect": [636, ry + 5, 60, 60], "src_bind": f"totk.eq.{kind}.icon", "on_tap": tap},
        ])
        if has_fuse:
            w.extend([
                {"type": "rect", "rect": [666, ry + 32, 36, 36], "bg": "#EE0A0F13", "color": ZONAI_TEAL, "frame": 1, "need_bind": f"totk.eq.{kind}.has_fuse", "on_tap": tap},
                {"type": "image", "rect": [668, ry + 34, 32, 32], "src_bind": f"totk.eq.{kind}.fuse_icon", "need_bind": f"totk.eq.{kind}.has_fuse", "on_tap": tap},
            ])
        w.extend([
            {"type": "label", "rect": [712, ry + 10, 300, 0], "wrap_width": 300, "bind_text": f"totk.eq.{kind}.name", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 1, "on_tap": tap},
            {"type": "label", "rect": [712, ry + 40, 290, 0], "wrap_width": 290, "bind_text": f"totk.eq.{kind}.stat", "text_scale": 3, "color": ZONAI_TEAL, "on_tap": tap},
            {"type": "label", "rect": [1202, ry + 10, 185, 0], "bind_text": f"totk.eq.{kind}.dur_text", "text_scale": 3, "align": "right", "color": SUB_TEXT, "on_tap": tap},
            {"type": "bar", "rect": [1016, ry + 44, 186, 12], "bind": f"totk.eq.{kind}.dur_pct", "max": 100, "direction": "ltr", "bg": "#FF1C272B", "color": ZONAI_TEAL, "need_bind": f"!totk.eq.{kind}.is_breaking", "on_tap": tap},
            {"type": "bar", "rect": [1016, ry + 44, 186, 12], "bind": f"totk.eq.{kind}.dur_pct", "max": 100, "direction": "ltr", "bg": "#FF2A1414", "color": CRIT_RED, "need_bind": f"totk.eq.{kind}.is_breaking", "on_tap": tap},
        ])

    # RIGHT COLUMN BOTTOM: SERMENTS DES SAGES (compact height y = 638..810)
    w.extend([
        {"type": "rect", "rect": [618, 638, 606, 172], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2},
        {"type": "rect", "rect": [628, 644, 586, 32], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
        {"type": "label", "rect": [642, 650, 360, 0], "bind_text": "totk.ui.ready.sages", "max_lines": 1, "text_scale": 3, "color": GOLD_BORDER, "outline": OUTLINE_COL, "outline_px": 2},
        {"type": "label", "rect": [1202, 650, 180, 0], "bind_text": "totk.sage.busy_text", "text_scale": 3, "align": "right", "color": "#FFFFD43F", "need_bind": "totk.sage.busy"},
    ])
    for s in range(5):
        sx = 629 + s * 118
        sy = 682
        w.extend([
            {"type": "rect", "rect": [sx, sy, 112, 122], "bg": "#EE0A0F13", "color": "#33607075", "frame": 1, "need_bind": f"!totk.sage.{s}.got"},
            {"type": "rect", "rect": [sx, sy, 112, 122], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 2, "need_bind": f"totk.sage.{s}.off", "on_tap": f"toggle_sage_{s}"},
            {"type": "rect", "rect": [sx, sy, 112, 122], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": f"totk.sage.{s}.on", "on_tap": f"toggle_sage_{s}"},
            {"type": "image", "rect": [sx + 28, sy + 8, 56, 56], "src_bind": f"totk.sage.{s}.icon", "need_bind": f"totk.sage.{s}.got", "on_tap": f"toggle_sage_{s}"},
            {"type": "label", "rect": [sx + 56, sy + 74, 106, 0], "bind_text": f"totk.sage.{s}.name", "text_scale": 3, "align": "center", "color": CREAM_TEXT, "outline": OUTLINE_COL, "outline_px": 2, "need_bind": f"totk.sage.{s}.got", "on_tap": f"toggle_sage_{s}"},
            {"type": "rect", "rect": [sx + 10, sy + 106, 92, 8], "bg": ZONAI_TEAL, "color": "#00000000", "need_bind": f"totk.sage.{s}.ready_bar"},
            {"type": "bar", "rect": [sx + 10, sy + 106, 92, 8], "bind": f"totk.sage.{s}.cd_pct", "max": 100, "fill_dir": "right", "frame": 0, "bg": "#FF1E262B", "color": "#FFFFB83F", "need_bind": f"totk.sage.{s}.cd_on"},
            {"type": "label", "rect": [sx + 106, sy + 4, 62, 0], "bind_text": f"totk.sage.{s}.cd_text", "text_scale": 3, "align": "right", "color": "#FFFFD43F", "outline": OUTLINE_COL, "outline_px": 2, "need_bind": f"totk.sage.{s}.cd_on"},
            {"type": "bar", "rect": [sx + 2, sy + 2, 108, 118], "bind": "totk.sage.busy_pct", "max": 100, "fill_dir": "up", "frame": 0, "bg": "#55091418", "color": "#66FFD43F", "need_bind": f"totk.sage.{s}.loading"},
            {"type": "bar", "rect": [sx + 10, sy + 106, 92, 8], "bind": "totk.sage.busy_pct", "max": 100, "fill_dir": "right", "frame": 0, "bg": "#AA242C30", "color": "#FFFFD43F", "need_bind": f"totk.sage.{s}.loading"},
            {"type": "rect", "rect": [sx, sy, 112, 122], "bg": "#33081014", "color": "#00000000", "need_bind": "totk.sage.busy", "on_tap": "sage_wait"},
        ])

    # BOTTOM: POUVOIRS DE RAURU (permanently above bottom nav dock)
    w.extend([
        {"type": "rect", "rect": [16, 818, 1208, 166], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2},
        {"type": "label", "rect": [32, 826, 500, 0], "bind_text": "totk.ui.ready.abilities", "max_lines": 1, "text_scale": 3, "color": GOLD_BORDER, "outline": OUTLINE_COL, "outline_px": 2},
        {"type": "label", "rect": [1206, 826, 480, 0], "bind_text": "totk.ability_name", "text_scale": 3, "align": "right", "color": ZONAI_TEAL, "outline": OUTLINE_COL, "outline_px": 2},
    ])
    abilities = [
        (0, "totk.ui.ability.0", "module:totk:ability/ultrahand"),
        (1, "totk.ui.ability.1", "module:totk:ability/fuse"),
        (2, "totk.ui.ability.2", "module:totk:ability/ascend"),
        (3, "totk.ui.ability.3", "module:totk:ability/recall"),
        (4, "totk.ui.ability.4", "module:totk:ability/autobuild"),
        (5, "totk.ui.ability.5", "module:totk:ability/camera"),
    ]
    for aidx, aname_bind, aicon in abilities:
        ax = 24 + aidx * 200
        w.extend([
            {"type": "rect", "rect": [ax, 858, 192, 118], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": f"totk.ability.{aidx}.vis", "on_tap": f"ability_{aidx}"},
            {"type": "rect", "rect": [ax, 858, 192, 118], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": f"totk.ability.{aidx}.sel", "on_tap": f"ability_{aidx}"},
            {"type": "image", "rect": [ax + 64, 866, 64, 64], "src": aicon, "need_bind": f"totk.ability.{aidx}.vis", "on_tap": f"ability_{aidx}"},
            {"type": "label", "rect": [ax + 96, 942, 184, 0], "bind_text": aname_bind, "max_lines": 1, "text_scale": 3, "align": "center", "color": CREAM_TEXT, "outline": OUTLINE_COL, "outline_px": 2, "need_bind": f"totk.ability.{aidx}.vis", "on_tap": f"ability_{aidx}"},
        ])

    # BOOT / WAITING OVERLAY (visible until save/world is loaded)
    w.extend([
        {"type": "rect", "rect": [0, 0, 1240, 1080], "bg": BG_DARK, "color": "#00000000", "need_bind": "totk.boot.waiting", "on_tap": "nav_ready"},
        {"type": "rect", "rect": [100, 110, 1040, 860], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 3, "need_bind": "totk.boot.waiting"},
        {"type": "rect", "rect": [124, 134, 992, 96], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 2, "need_bind": "totk.boot.waiting"},
        {"type": "image", "rect": [146, 148, 68, 68], "src": "module:totk:icon/Obj_DRStone_Get", "need_bind": "totk.boot.waiting"},
        {"type": "label", "rect": [232, 168, 670, 0], "bind_text": "totk.boot.title", "text_scale": 4, "color": GOLD_BORDER, "outline": OUTLINE_COL, "outline_px": 2, "max_lines": 1, "need_bind": "totk.boot.waiting"},
        {"type": "rect", "rect": [918, 152, 178, 60], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.boot.waiting", "on_tap": "cycle_lang"},
        {"type": "label", "rect": [1007, 170, 168, 0], "bind_text": "totk.ui.lang_btn", "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.boot.waiting", "on_tap": "cycle_lang"},
        {"type": "rect", "rect": [124, 258, 992, 260], "bg": PANEL_CARD, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.boot.waiting"},
        {"type": "rect", "rect": [124, 258, 992, 260], "bg": "#EE2A1111", "color": CRIT_RED, "frame": 3, "need_bind": "totk.boot.ver_bad"},
        {"type": "label", "rect": [620, 290, 940, 0], "bind_text": "totk.boot.ver_label", "text_scale": 3, "align": "center", "color": CREAM_TEXT, "outline": OUTLINE_COL, "outline_px": 2, "max_lines": 1, "need_bind": "totk.boot.waiting"},
        {"type": "label", "rect": [620, 355, 940, 0], "bind_text": "totk.boot.ver_status", "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "outline": OUTLINE_COL, "outline_px": 2, "max_lines": 1, "need_bind": "totk.boot.ver_ok"},
        {"type": "label", "rect": [620, 355, 940, 0], "bind_text": "totk.boot.ver_status", "text_scale": 3, "align": "center", "color": CRIT_RED, "outline": OUTLINE_COL, "outline_px": 2, "max_lines": 1, "need_bind": "totk.boot.ver_bad"},
        {"type": "label", "rect": [620, 442, 940, 0], "bind_text": "totk.boot.ver_sub", "text_scale": 3, "align": "center", "color": SUB_TEXT, "max_lines": 1, "need_bind": "totk.boot.waiting"},
        {"type": "rect", "rect": [124, 546, 992, 396], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 2, "need_bind": "totk.boot.waiting"},
        {"type": "image", "rect": [572, 578, 96, 96], "src": "module:totk:ability/camera", "need_bind": "totk.boot.waiting"},
        {"type": "label", "rect": [620, 696, 920, 0], "bind_text": "totk.boot.wait_status", "text_scale": 3, "align": "center", "color": GOLD_BORDER, "outline": OUTLINE_COL, "outline_px": 2, "max_lines": 1, "need_bind": "totk.boot.waiting"},
        {"type": "label", "rect": [620, 760, 900, 0], "wrap_width": 900, "bind_text": "totk.boot.wait_hint", "text_scale": 3, "align": "center", "color": CREAM_TEXT, "max_lines": 3, "need_bind": "totk.boot.waiting"},
        {"type": "label", "rect": [620, 882, 920, 0], "bind_text": "totk.boot.mem_status", "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.boot.waiting"},
    ])
    return w


def build_map_page(orig_full_map: dict):
    w = nav_bar_widgets("map", header_bind="totk.map.player_region_name", right_bind="totk.map.player_layer_short")
    full_map = dict(orig_full_map)
    full_map["rect"] = [24, 126, 798, 792]
    full_map["on_map_tap"] = "map_tap_pin"
    full_map["need_bind"] = "totk.map.canvas_vis"
    full_map["view_reset_bind"] = "totk.map.reset_seq"

    w.extend([
        {"type": "rect", "rect": [16, 68, 814, 916], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2},
        # Couches d'Hyrule en haut de la carte (Ciel / Surface / Profondeurs)
        {"type": "rect", "rect": [24, 74, 260, 44], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "on_tap": "layer_sky"},
        {"type": "rect", "rect": [24, 74, 260, 44], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.map.is_sky", "on_tap": "layer_sky"},
        {"type": "label", "rect": [154, 86, 248, 0], "bind_text": "totk.ui.map.sky", "max_lines": 1, "text_scale": 3, "align": "center", "color": CREAM_TEXT, "on_tap": "layer_sky"},
        {"type": "rect", "rect": [293, 74, 260, 44], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "on_tap": "layer_surface"},
        {"type": "rect", "rect": [293, 74, 260, 44], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.map.is_surface", "on_tap": "layer_surface"},
        {"type": "label", "rect": [423, 86, 248, 0], "bind_text": "totk.ui.map.surface", "max_lines": 1, "text_scale": 3, "align": "center", "color": CREAM_TEXT, "on_tap": "layer_surface"},
        {"type": "rect", "rect": [562, 74, 260, 44], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "on_tap": "layer_depths"},
        {"type": "rect", "rect": [562, 74, 260, 44], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.map.is_depths", "on_tap": "layer_depths"},
        {"type": "label", "rect": [692, 86, 248, 0], "bind_text": "totk.ui.map.depths", "max_lines": 1, "text_scale": 3, "align": "center", "color": CREAM_TEXT, "on_tap": "layer_depths"},

        full_map,
        {"type": "rect", "rect": [36, 134, 774, 44], "bg": "#EE12302A", "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.map.pin_mode"},
        {"type": "label", "rect": [423, 145, 750, 0], "bind_text": "totk.map.pin_hint", "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "outline": OUTLINE_COL, "outline_px": 2, "max_lines": 1, "need_bind": "totk.map.pin_mode"},
        {"type": "rect", "rect": [24, 924, 798, 52], "bg": "#E80B1318", "color": GOLD_DIM, "frame": 1},
    ])
    stat_pills = [
        (46,  "module:totk:ui/marker_shrine",    "totk.map.count_shrine",    ZONAI_TEAL),
        (240, "module:totk:ui/marker_lightroot", "totk.map.count_lightroot", "#FFFFC857"),
        (434, "module:totk:ui/marker_tower",     "totk.map.count_tower",     "#FF68D8FF"),
        (628, "module:totk:ui/marker_korok",     "totk.map.count_korok",     "#FF7CFF9B"),
    ]
    for sx, sico, sbind, scol in stat_pills:
        w.extend([
            {"type": "image", "rect": [sx, 932, 36, 36], "src": sico},
            {"type": "label", "rect": [sx + 42, 939, 114, 0], "bind_text": sbind, "text_scale": 3, "align": "left", "color": scol, "outline": OUTLINE_COL, "outline_px": 2},
        ])

    # RIGHT SIDEBAR: 3 SECTIONS ÉQUILIBRÉES SANS VIDE (1. Outils, 2. Point sélectionné, 3. Repères)
    w.extend([
        {"type": "rect", "rect": [840, 68, 384, 916], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2},

        # SECTION 1: OUTILS CARTE (y = 76..364)
        {"type": "rect", "rect": [850, 76, 364, 288], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
        {"type": "rect", "rect": [858, 86, 348, 56], "bg": PANEL_ACTIVE, "color": GOLD_BORDER, "frame": 2, "on_tap": "map_filters_open"},
        {"type": "image", "rect": [872, 96, 36, 36], "src": "module:totk:ui/marker_shrine", "on_tap": "map_filters_open"},
        {"type": "label", "rect": [1032, 102, 260, 0], "bind_text": "totk.ui.map.filters_btn", "max_lines": 1, "text_scale": 4, "align": "center", "color": GOLD_BORDER, "on_tap": "map_filters_open"},

        {"type": "rect", "rect": [858, 150, 348, 56], "bg": PANEL_BG, "color_bind": "totk.map.filter.todo.color", "frame": 2, "on_tap": "filter_todo"},
        {"type": "image", "rect": [872, 160, 36, 36], "src": "module:totk:ui/marker_korok_found", "on_tap": "filter_todo"},
        {"type": "label", "rect": [1032, 166, 260, 0], "bind_text": "totk.map.filter.todo.status", "max_lines": 1, "text_scale": 4, "align": "center", "color_bind": "totk.map.filter.todo.color", "on_tap": "filter_todo"},

        {"type": "rect", "rect": [858, 214, 348, 78], "bg": PANEL_ACTIVE, "color_bind": "totk.map.sensor_btn_color", "frame": 2, "on_tap": "map_sensor_open"},
        {"type": "image", "rect": [870, 227, 52, 52], "src_bind": "totk.map.sensor_btn_icon", "on_tap": "map_sensor_open"},
        {"type": "label", "rect": [932, 224, 264, 0], "bind_text": "totk.ui.ready.sensor", "max_lines": 1, "text_scale": 3, "align": "left", "color": GOLD_BORDER, "on_tap": "map_sensor_open"},
        {"type": "label", "rect": [932, 258, 264, 0], "bind_text": "totk.map.sensor_btn_sub", "text_scale": 3, "align": "left", "color": CREAM_TEXT, "max_lines": 1, "on_tap": "map_sensor_open"},

        {"type": "rect", "rect": [858, 300, 348, 54], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2, "on_tap": "map_reset_view"},
        {"type": "image", "rect": [872, 309, 36, 36], "src": "module:totk:ui/marker_player", "on_tap": "map_reset_view"},
        {"type": "label", "rect": [1032, 316, 260, 0], "bind_text": "totk.ui.map.center_link", "max_lines": 1, "text_scale": 3, "align": "center", "color": GOLD_BORDER, "on_tap": "map_reset_view"},

        # SECTION 2: POINT SÉLECTIONNÉ & TÉLÉPORTATION (y = 374..754)
        {"type": "rect", "rect": [850, 374, 364, 380], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
        {"type": "label", "rect": [1032, 388, 340, 0], "bind_text": "totk.ui.map.sel_point", "max_lines": 1, "text_scale": 3, "align": "center", "color": GOLD_BORDER},
        {"type": "image", "rect": [864, 426, 68, 68], "src_bind": "totk.map.sel.icon"},
        {"type": "label", "rect": [942, 426, 260, 0], "bind_text": "totk.map.sel.name", "text_scale": 4, "color": CREAM_TEXT, "max_lines": 2},
        {"type": "label", "rect": [864, 512, 338, 0], "bind_text": "totk.map.sel.sub", "text_scale": 3, "color": ZONAI_TEAL, "max_lines": 1},
        {"type": "label", "rect": [864, 548, 338, 0], "bind_text": "totk.map.sel.coords", "text_scale": 3, "color": SUB_TEXT, "max_lines": 1},

        {"type": "rect", "rect": [862, 594, 340, 82], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.map.sel.can_warp", "on_tap": "map_teleport"},
        {"type": "label", "rect": [1032, 623, 320, 0], "bind_text": "totk.ui.map.teleport", "max_lines": 1, "text_scale": 4, "align": "center", "color": ZONAI_TEAL, "outline": OUTLINE_COL, "outline_px": 2, "need_bind": "totk.map.sel.can_warp", "on_tap": "map_teleport"},
        {"type": "rect", "rect": [862, 688, 340, 50], "bg": PANEL_BG, "color": GOLD_DIM, "frame": 1},
        {"type": "label", "rect": [1032, 703, 324, 0], "bind_text": "totk.map.teleport_status", "text_scale": 3, "align": "center", "color": "#FFFFD43F", "max_lines": 1},

        # SECTION 3: REPÈRES PERSONNALISÉS (y = 764..974)
        {"type": "rect", "rect": [850, 764, 364, 210], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
        {"type": "label", "rect": [1032, 778, 340, 0], "bind_text": "totk.map.pins_count_text", "text_scale": 3, "align": "center", "color": GOLD_BORDER, "max_lines": 1},

        {"type": "rect", "rect": [862, 814, 340, 68], "bg": PANEL_BG, "color": GOLD_DIM, "frame": 2, "on_tap": "map_toggle_pin_mode"},
        {"type": "rect", "rect": [862, 814, 340, 68], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.map.pin_mode", "on_tap": "map_toggle_pin_mode"},
        {"type": "image", "rect": [876, 828, 40, 40], "src": "module:totk:ui/marker_pin", "on_tap": "map_toggle_pin_mode"},
        {"type": "label", "rect": [1048, 836, 260, 0], "bind_text": "totk.map.pin_btn_text", "text_scale": 4, "align": "center", "color": CREAM_TEXT, "max_lines": 1, "on_tap": "map_toggle_pin_mode"},

        {"type": "rect", "rect": [862, 892, 340, 68], "bg": PANEL_BG, "color": "#33607075", "frame": 1, "need_bind": "!totk.map.has_any_pins"},
        {"type": "label", "rect": [1032, 914, 320, 0], "bind_text": "totk.ui.map.clear", "text_scale": 4, "align": "center", "color": "#FF56666E", "max_lines": 1, "need_bind": "!totk.map.has_any_pins"},
        {"type": "rect", "rect": [862, 892, 340, 68], "bg": CRIT_BG, "color": "#FFFF6B6B", "frame": 2, "need_bind": "totk.map.has_any_pins", "on_tap": "map_clear_pins"},
        {"type": "label", "rect": [1032, 914, 320, 0], "bind_text": "totk.ui.map.clear", "text_scale": 4, "align": "center", "color": "#FFFF8A80", "max_lines": 1, "need_bind": "totk.map.has_any_pins", "on_tap": "map_clear_pins"},
    ])

    # MODAL OVERLAY 1: FILTRES DE LA CARTE & BOSS (y=68..984, Close at top-right)
    w.extend([
        {"type": "rect", "rect": [16, 68, 1208, 916], "bg": "#F7091015", "color": GOLD_BORDER, "frame": 3, "need_bind": "totk.map.filters_open", "input_block": True, "on_tap": "sage_wait"},
        {"type": "rect", "rect": [28, 78, 1184, 62], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.map.filters_open"},
        {"type": "label", "rect": [46, 94, 520, 0], "bind_text": "totk.ui.map.filters_title", "max_lines": 1, "text_scale": 4, "color": GOLD_BORDER, "need_bind": "totk.map.filters_open"},
        {"type": "rect", "rect": [602, 84, 198, 50], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.map.filters_open", "on_tap": "map_filter_all_on"},
        {"type": "label", "rect": [701, 98, 186, 0], "bind_text": "totk.ui.map.show_all", "max_lines": 1, "text_scale": 4, "align": "center", "color": ZONAI_TEAL, "need_bind": "totk.map.filters_open", "on_tap": "map_filter_all_on"},
        {"type": "rect", "rect": [810, 84, 198, 50], "bg": CRIT_BG, "color": "#FFFF6B6B", "frame": 2, "need_bind": "totk.map.filters_open", "on_tap": "map_filter_all_off"},
        {"type": "label", "rect": [909, 98, 186, 0], "bind_text": "totk.ui.map.hide_all", "max_lines": 1, "text_scale": 4, "align": "center", "color": "#FFFF8A80", "need_bind": "totk.map.filters_open", "on_tap": "map_filter_all_off"},
        {"type": "rect", "rect": [1020, 84, 180, 50], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.map.filters_open", "on_tap": "map_filters_close"},
        {"type": "label", "rect": [1110, 98, 166, 0], "bind_text": "totk.ui.inv.close", "max_lines": 1, "text_scale": 4, "align": "center", "color": GOLD_BORDER, "need_bind": "totk.map.filters_open", "on_tap": "map_filters_close"},

        {"type": "label", "rect": [36, 152, 560, 0], "bind_text": "totk.ui.map.categories", "max_lines": 1, "text_scale": 4, "color": ZONAI_TEAL, "need_bind": "totk.map.filters_open"},
        {"type": "label", "rect": [636, 152, 560, 0], "bind_text": "totk.ui.map.boss_species", "max_lines": 1, "text_scale": 4, "color": "#FFFF7B72", "need_bind": "totk.map.filters_open"},
    ])
    cat_filters = [
        (0, "filter_0", "module:totk:ui/marker_shrine", "totk.ui.map.cat.0", "totk.map.fcount.0"),
        (1, "filter_1", "module:totk:ui/marker_tower",  "totk.ui.map.cat.1", "totk.map.fcount.1"),
        (2, "filter_2", "module:totk:ui/marker_tear",   "totk.ui.map.cat.2", "totk.map.fcount.2"),
        (3, "filter_3", "module:totk:ui/marker_stable", "totk.ui.map.cat.3", "totk.map.fcount.3"),
        (4, "filter_4", "module:totk:ui/marker_korok",  "totk.ui.map.cat.4", "totk.map.fcount.4"),
        (5, "filter_5", "module:totk:ui/marker_boss",   "totk.ui.map.cat.5", "totk.map.fcount.5"),
    ]
    for idx, tap, ico, title_bind, cnt_bind in cat_filters:
        ry = 190 + idx * 110
        w.extend([
            {"type": "rect", "rect": [36, ry, 568, 98], "bg": PANEL_CARD, "color_bind": f"totk.map.filter.{idx}.color", "frame": 2, "need_bind": "totk.map.filters_open", "on_tap": tap},
            {"type": "image", "rect": [50, ry + 21, 56, 56], "src": ico, "need_bind": "totk.map.filters_open", "on_tap": tap},
            {"type": "label", "rect": [122, ry + 18, 320, 0], "bind_text": title_bind, "max_lines": 1, "text_scale": 4, "color": CREAM_TEXT, "need_bind": "totk.map.filters_open", "on_tap": tap},
            {"type": "label", "rect": [122, ry + 56, 340, 0], "bind_text": cnt_bind, "text_scale": 3, "color": SUB_TEXT, "max_lines": 1, "need_bind": "totk.map.filters_open", "on_tap": tap},
            {"type": "label", "rect": [586, ry + 36, 130, 0], "bind_text": f"totk.map.filter.{idx}.status", "text_scale": 4, "align": "right", "color_bind": f"totk.map.filter.{idx}.color", "need_bind": "totk.map.filters_open", "on_tap": tap},
        ])
    ry_todo = 190 + 6 * 110
    w.extend([
        {"type": "rect", "rect": [36, ry_todo, 568, 98], "bg": PANEL_CARD, "color_bind": "totk.map.filter.todo.color", "frame": 2, "need_bind": "totk.map.filters_open", "on_tap": "filter_todo"},
        {"type": "label", "rect": [56, ry_todo + 18, 390, 0], "bind_text": "totk.ui.map.todo_mode_title", "max_lines": 1, "text_scale": 4, "color": "#FFFFD43F", "need_bind": "totk.map.filters_open", "on_tap": "filter_todo"},
        {"type": "label", "rect": [56, ry_todo + 56, 410, 0], "bind_text": "totk.ui.map.todo_mode_sub", "max_lines": 1, "text_scale": 3, "color": SUB_TEXT, "need_bind": "totk.map.filters_open", "on_tap": "filter_todo"},
        {"type": "label", "rect": [586, ry_todo + 36, 120, 0], "bind_text": "totk.map.filter.todo.status", "text_scale": 4, "align": "right", "color_bind": "totk.map.filter.todo.color", "need_bind": "totk.map.filters_open", "on_tap": "filter_todo"},
    ])
    for bidx in range(7):
        ry = 190 + bidx * 110
        btap = f"map_boss_filter_{bidx}"
        w.extend([
            {"type": "rect", "rect": [636, ry, 568, 98], "bg": PANEL_CARD, "color_bind": f"totk.map.bfilter.{bidx}.color", "frame": 2, "need_bind": "totk.map.filters_open", "on_tap": btap},
            {"type": "image", "rect": [650, ry + 21, 56, 56], "src": f"module:totk:boss/{bidx}", "need_bind": "totk.map.filters_open", "on_tap": btap},
            {"type": "label", "rect": [722, ry + 18, 320, 0], "bind_text": f"totk.ui.map.boss_sp.{bidx}", "max_lines": 1, "text_scale": 4, "color": CREAM_TEXT, "need_bind": "totk.map.filters_open", "on_tap": btap},
            {"type": "label", "rect": [722, ry + 56, 320, 0], "bind_text": f"totk.map.bfilter.{bidx}.count", "text_scale": 3, "color": SUB_TEXT, "need_bind": "totk.map.filters_open", "on_tap": btap},
            {"type": "label", "rect": [1186, ry + 36, 120, 0], "bind_text": f"totk.map.bfilter.{bidx}.status", "text_scale": 4, "align": "right", "color_bind": f"totk.map.bfilter.{bidx}.color", "need_bind": "totk.map.filters_open", "on_tap": btap},
        ])

    # MODAL OVERLAY 2: CAPTEUR PRU'HA (y=68..984)
    w.extend([
        {"type": "rect", "rect": [16, 68, 1208, 916], "bg": "#F8091015", "color": ZONAI_TEAL, "frame": 3, "need_bind": "totk.map.sensor_open", "on_tap": "sage_wait", "on_swipe_left": "map_sensor_tab_next", "on_swipe_right": "map_sensor_tab_prev"},
        {"type": "rect", "rect": [28, 78, 1184, 60], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.map.sensor_open"},
        {"type": "label", "rect": [46, 94, 330, 0], "bind_text": "totk.ui.ready.sensor", "max_lines": 1, "text_scale": 4, "color": GOLD_BORDER, "need_bind": "totk.map.sensor_open"},
        {"type": "label", "rect": [390, 96, 620, 0], "bind_text": "totk.map.sensor_current_text", "text_scale": 4, "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.map.sensor_open"},
        {"type": "rect", "rect": [1036, 84, 166, 48], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.map.sensor_open", "on_tap": "map_sensor_close"},
        {"type": "label", "rect": [1119, 98, 150, 0], "bind_text": "totk.ui.inv.close", "max_lines": 1, "text_scale": 4, "align": "center", "color": GOLD_BORDER, "need_bind": "totk.map.sensor_open", "on_tap": "map_sensor_close"},
    ])
    quick_modes = [
        (28,  286, "map_sensor_off",    "module:totk:ui/marker_pin",    "totk.ui.map.sensor_mode.0", "totk.map.sensor_mode_off.color"),
        (326, 286, "map_sensor_shrine", "module:totk:ui/marker_shrine", "totk.ui.map.sensor_mode.1", "totk.map.sensor_mode_shrine.color"),
        (624, 286, "map_sensor_chest",  "module:totk:ui/marker_pin",    "totk.ui.map.sensor_mode.2", "totk.map.sensor_mode_chest.color"),
        (922, 290, "map_sensor_elusis", "module:totk:ui/marker_cave",   "totk.ui.map.sensor_mode.3", "totk.map.sensor_mode_elusis.color"),
    ]
    for qx, qw, qtap, qico, qlbl, qcol in quick_modes:
        w.extend([
            {"type": "rect", "rect": [qx, 148, qw, 64], "bg": PANEL_CARD, "color_bind": qcol, "frame": 2, "need_bind": "totk.map.sensor_open", "on_tap": qtap, "on_swipe_left": "map_sensor_tab_next", "on_swipe_right": "map_sensor_tab_prev"},
            {"type": "image", "rect": [qx + 14, 159, 42, 42], "src": qico, "need_bind": "totk.map.sensor_open", "on_tap": qtap, "on_swipe_left": "map_sensor_tab_next", "on_swipe_right": "map_sensor_tab_prev"},
            {"type": "label", "rect": [qx + 66, 169, qw - 76, 0], "bind_text": qlbl, "text_scale": 4, "max_lines": 1, "color": CREAM_TEXT, "need_bind": "totk.map.sensor_open", "on_tap": qtap, "on_swipe_left": "map_sensor_tab_next", "on_swipe_right": "map_sensor_tab_prev"},
        ])

    for t in range(5):
        tx = 28 + t * 238
        w.extend([
            {"type": "rect", "rect": [tx, 222, 232, 54], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.map.sensor_open", "on_tap": f"map_sensor_tab_{t}", "on_swipe_left": "map_sensor_tab_next", "on_swipe_right": "map_sensor_tab_prev"},
            {"type": "rect", "rect": [tx, 222, 232, 54], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.map.sensor_tab.{t}.sel", "on_tap": f"map_sensor_tab_{t}", "on_swipe_left": "map_sensor_tab_next", "on_swipe_right": "map_sensor_tab_prev"},
            {"type": "label", "rect": [tx + 116, 238, 220, 0], "bind_text": f"totk.ui.map.sensor_tab.{t}", "max_lines": 1, "text_scale": 4, "align": "center", "color": CREAM_TEXT, "need_bind": "totk.map.sensor_open", "on_tap": f"map_sensor_tab_{t}", "on_swipe_left": "map_sensor_tab_next", "on_swipe_right": "map_sensor_tab_prev"},
        ])

    w.extend([
        {"type": "rect", "rect": [28, 286, 578, 102], "scroll": "map_sensor_scroll", "repeat": 200, "repeat_bind": "totk.map.ms_count", "repeat_cols": 2, "repeat_dx": 592, "repeat_row_dy": 112, "bg": PANEL_CARD, "color_bind": "totk.map.ms.{i}.border", "frame": 2, "need_bind": "totk.map.ms.{i}.vis", "on_tap": "map_sensor_pick", "payload": "{i}", "on_swipe_left": "map_sensor_tab_next", "on_swipe_right": "map_sensor_tab_prev"},
        {"type": "rect", "rect": [28, 286, 578, 102], "scroll": "map_sensor_scroll", "repeat": 200, "repeat_bind": "totk.map.ms_count", "repeat_cols": 2, "repeat_dx": 592, "repeat_row_dy": 112, "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": "totk.map.ms.{i}.sel", "on_tap": "map_sensor_pick", "payload": "{i}", "on_swipe_left": "map_sensor_tab_next", "on_swipe_right": "map_sensor_tab_prev"},
        {"type": "image", "rect": [42, 299, 76, 76], "scroll": "map_sensor_scroll", "repeat": 200, "repeat_bind": "totk.map.ms_count", "repeat_cols": 2, "repeat_dx": 592, "repeat_row_dy": 112, "src_bind": "totk.map.ms.{i}.icon", "need_bind": "totk.map.ms.{i}.vis", "on_tap": "map_sensor_pick", "payload": "{i}", "on_swipe_left": "map_sensor_tab_next", "on_swipe_right": "map_sensor_tab_prev"},
        {"type": "label", "rect": [132, 300, 456, 0], "scroll": "map_sensor_scroll", "repeat": 200, "repeat_bind": "totk.map.ms_count", "repeat_cols": 2, "repeat_dx": 592, "repeat_row_dy": 112, "bind_text": "totk.map.ms.{i}.name", "text_scale": 4, "color": CREAM_TEXT, "max_lines": 1, "need_bind": "totk.map.ms.{i}.vis", "on_tap": "map_sensor_pick", "payload": "{i}", "on_swipe_left": "map_sensor_tab_next", "on_swipe_right": "map_sensor_tab_prev"},
        {"type": "label", "rect": [132, 342, 456, 0], "scroll": "map_sensor_scroll", "repeat": 200, "repeat_bind": "totk.map.ms_count", "repeat_cols": 2, "repeat_dx": 592, "repeat_row_dy": 112, "bind_text": "totk.map.ms.{i}.sub", "text_scale": 3, "color": SUB_TEXT, "max_lines": 1, "need_bind": "totk.map.ms.{i}.vis", "on_tap": "map_sensor_pick", "payload": "{i}", "on_swipe_left": "map_sensor_tab_next", "on_swipe_right": "map_sensor_tab_prev"},

        {"type": "rect", "rect": [28, 918, 1184, 56], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.map.sensor_open"},
        {"type": "label", "rect": [48, 935, 760, 0], "bind_text": "totk.map.sensor_feedback", "text_scale": 4, "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.map.sensor_open"},
        {"type": "label", "rect": [1192, 935, 360, 0], "bind_text": "totk.map.ms_page_text", "text_scale": 4, "align": "right", "color": SUB_TEXT, "need_bind": "totk.map.sensor_open"},
    ])
    return w


def build_inventory_page():
    w = nav_bar_widgets("inventory", header_bind="totk.ui.nav.inv")

    # Background horizontal swipe strip for SAC category tabs
    w.append({"type": "rect", "rect": [108, 68, 1116, 616], "bg": "#00000000", "color": "#00000000", "on_swipe_left": "inv_tab_next", "on_swipe_right": "inv_tab_prev"})

    # LEFT VERTICAL ICON RAIL (8 catégories TotK - zéro bouton en haut au centre!)
    w.append({"type": "rect", "rect": [12, 68, 88, 916], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2, "on_swipe_left": "inv_tab_next", "on_swipe_right": "inv_tab_prev"})
    cat_icons = [
        (0, "module:totk:ui/pouch_tab/0"),
        (1, "module:totk:ui/pouch_tab/1"),
        (2, "module:totk:ui/pouch_tab/2"),
        (3, "module:totk:ui/pouch_tab/3"),
        (4, "module:totk:ui/pouch_tab/4"),
        (5, "module:totk:ui/pouch_tab/5"),
        (6, "module:totk:ui/pouch_tab/6"),
        (7, "module:totk:ui/pouch_tab/7"),
    ]
    for tidx, tico in cat_icons:
        ty = 76 + tidx * 112
        w.extend([
            {"type": "rect", "rect": [18, ty, 76, 104], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": f"totk.inv.tab.{tidx}.vis", "on_tap": f"inv_tab_{tidx}", "on_swipe_left": "inv_tab_next", "on_swipe_right": "inv_tab_prev"},
            {"type": "rect", "rect": [18, ty, 76, 104], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": f"totk.inv.tab.{tidx}.sel", "on_tap": f"inv_tab_{tidx}", "on_swipe_left": "inv_tab_next", "on_swipe_right": "inv_tab_prev"},
            {"type": "rect", "rect": [12, ty + 14, 6, 76], "bg": ZONAI_TEAL, "color": "#00000000", "need_bind": f"totk.inv.tab.{tidx}.sel"},
            {"type": "image", "rect": [30, ty + 26, 52, 52], "src": tico, "need_bind": f"totk.inv.tab.{tidx}.vis", "on_tap": f"inv_tab_{tidx}", "on_swipe_left": "inv_tab_next", "on_swipe_right": "inv_tab_prev"},
        ])

    # GEAR 3-COLUMN GRID (ARMES / ARCS / BOUCLIERS / ARMURES: 3x3 = 9 items visible)
    w.extend([
        {"type": "rect", "rect": [112, 74, 364, 194], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.inv.item.{i}.gvis", "on_tap": "inv_select", "payload": "{i}", "on_swipe_left": "inv_tab_next", "on_swipe_right": "inv_tab_prev"},
        {"type": "rect", "rect": [112, 74, 364, 194], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": "totk.inv.item.{i}.gsel", "on_tap": "inv_select", "payload": "{i}", "on_swipe_left": "inv_tab_next", "on_swipe_right": "inv_tab_prev"},
        {"type": "image", "rect": [118, 90, 128, 128], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "src_bind": "totk.inv.item.{i}.icon", "need_bind": "totk.inv.item.{i}.gvis", "on_tap": "inv_select", "payload": "{i}", "on_swipe_left": "inv_tab_next", "on_swipe_right": "inv_tab_prev"},
        {"type": "rect", "rect": [116, 77, 98, 26], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "bg": EQUIP_BG, "color": "#00000000", "need_bind": "totk.inv.item.{i}.geq", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "label", "rect": [165, 81, 92, 0], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "bind_text": "totk.ui.inv.equipped", "text_scale": 3, "max_lines": 1, "align": "center", "color": EQUIP_TXT, "need_bind": "totk.inv.item.{i}.geq", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "rect", "rect": [184, 152, 64, 64], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "bg": "#EE0A0F14", "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.inv.item.{i}.gfuse", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "image", "rect": [189, 157, 54, 54], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "src_bind": "totk.inv.item.{i}.fuse_icon", "need_bind": "totk.inv.item.{i}.gfuse", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "label", "rect": [258, 86, 210, 0], "wrap_width": 210, "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "bind_text": "totk.inv.item.{i}.name", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 2, "line_gap": 4, "need_bind": "totk.inv.item.{i}.gvis", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "label", "rect": [258, 158, 160, 0], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "bind_text": "totk.inv.item.{i}.val", "text_scale": 3, "color": ZONAI_TEAL, "outline": OUTLINE_COL, "outline_px": 2, "max_lines": 1, "need_bind": "totk.inv.item.{i}.gvis", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "rect", "rect": [426, 150, 42, 42], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "bg": "#DD0A1014", "color": GOLD_DIM, "frame": 1, "need_bind": "totk.inv.item.{i}.gbonus", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "image", "rect": [429, 153, 36, 36], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "src_bind": "totk.inv.item.{i}.bonus_icon", "need_bind": "totk.inv.item.{i}.gbonus", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "label", "rect": [258, 200, 210, 0], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "bind_text": "totk.inv.item.{i}.dur_text", "text_scale": 3, "color": SUB_TEXT, "max_lines": 1, "need_bind": "totk.inv.item.{i}.gvis", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "bar", "rect": [120, 246, 348, 12], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "bind": "totk.inv.item.{i}.dur_pct", "max": 100, "direction": "ltr", "bg": "#FF162226", "color": ZONAI_TEAL, "need_bind": "totk.inv.item.{i}.dur_ok", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "bar", "rect": [120, 246, 348, 12], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "bind": "totk.inv.item.{i}.dur_pct", "max": 100, "direction": "ltr", "bg": "#FF2A1414", "color": CRIT_RED, "need_bind": "totk.inv.item.{i}.dur_crit", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "image", "rect": [258, 238, 20, 20], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "src_bind": "totk.inv.item.{i}.star.0.src", "need_bind": "totk.inv.item.{i}.stars_vis", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "image", "rect": [282, 238, 20, 20], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "src_bind": "totk.inv.item.{i}.star.1.src", "need_bind": "totk.inv.item.{i}.stars_vis", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "image", "rect": [306, 238, 20, 20], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "src_bind": "totk.inv.item.{i}.star.2.src", "need_bind": "totk.inv.item.{i}.stars_vis", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "image", "rect": [330, 238, 20, 20], "scroll": "inv_grid_gear_scroll", "repeat": 80, "repeat_bind": "totk.inv.count", "repeat_cols": 3, "repeat_dx": 372, "repeat_row_dy": 202, "src_bind": "totk.inv.item.{i}.star.3.src", "need_bind": "totk.inv.item.{i}.stars_vis", "on_tap": "inv_select", "payload": "{i}"},

        # BULK 4-COLUMN GRID (MATÉRIAUX / PLATS / SONEAU)
        {"type": "rect", "rect": [112, 74, 270, 154], "scroll": "inv_grid_bulk_scroll", "repeat": 200, "repeat_bind": "totk.inv.count", "repeat_cols": 4, "repeat_dx": 278, "repeat_row_dy": 162, "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.inv.item.{i}.bvis", "on_tap": "inv_select", "payload": "{i}", "on_swipe_left": "inv_tab_next", "on_swipe_right": "inv_tab_prev"},
        {"type": "rect", "rect": [112, 74, 270, 154], "scroll": "inv_grid_bulk_scroll", "repeat": 200, "repeat_bind": "totk.inv.count", "repeat_cols": 4, "repeat_dx": 278, "repeat_row_dy": 162, "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": "totk.inv.item.{i}.bsel", "on_tap": "inv_select", "payload": "{i}", "on_swipe_left": "inv_tab_next", "on_swipe_right": "inv_tab_prev"},
        {"type": "image", "rect": [116, 78, 96, 96], "scroll": "inv_grid_bulk_scroll", "repeat": 200, "repeat_bind": "totk.inv.count", "repeat_cols": 4, "repeat_dx": 278, "repeat_row_dy": 162, "src_bind": "totk.inv.item.{i}.icon", "need_bind": "totk.inv.item.{i}.bvis", "on_tap": "inv_select", "payload": "{i}", "on_swipe_left": "inv_tab_next", "on_swipe_right": "inv_tab_prev"},
        {"type": "label", "rect": [220, 82, 100, 0], "scroll": "inv_grid_bulk_scroll", "repeat": 200, "repeat_bind": "totk.inv.count", "repeat_cols": 4, "repeat_dx": 278, "repeat_row_dy": 162, "bind_text": "totk.inv.item.{i}.qty_short", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 1, "need_bind": "totk.inv.item.{i}.bvis", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "image", "rect": [340, 80, 34, 34], "scroll": "inv_grid_bulk_scroll", "repeat": 200, "repeat_bind": "totk.inv.count", "repeat_cols": 4, "repeat_dx": 278, "repeat_row_dy": 162, "src_bind": "totk.inv.item.{i}.bonus_icon", "need_bind": "totk.inv.item.{i}.bbonus", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "label", "rect": [220, 118, 152, 0], "scroll": "inv_grid_bulk_scroll", "repeat": 200, "repeat_bind": "totk.inv.count", "repeat_cols": 4, "repeat_dx": 278, "repeat_row_dy": 162, "bind_text": "totk.inv.item.{i}.sub_short", "text_scale": 3, "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.inv.item.{i}.bnoheart", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "image", "rect": [220, 115, 24, 24], "scroll": "inv_grid_bulk_scroll", "repeat": 200, "repeat_bind": "totk.inv.count", "repeat_cols": 4, "repeat_dx": 278, "repeat_row_dy": 162, "src_bind": "totk.inv.item.{i}.heart_icon", "need_bind": "totk.inv.item.{i}.bheart", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "label", "rect": [248, 118, 124, 0], "scroll": "inv_grid_bulk_scroll", "repeat": 200, "repeat_bind": "totk.inv.count", "repeat_cols": 4, "repeat_dx": 278, "repeat_row_dy": 162, "bind_text": "totk.inv.item.{i}.sub_short", "text_scale": 3, "color": "#FFFF9494", "max_lines": 1, "need_bind": "totk.inv.item.{i}.bheart", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "image", "rect": [220, 146, 24, 24], "scroll": "inv_grid_bulk_scroll", "repeat": 200, "repeat_bind": "totk.inv.count", "repeat_cols": 4, "repeat_dx": 278, "repeat_row_dy": 162, "src": "module:totk:ui/icon_rupee", "need_bind": "totk.inv.item.{i}.brupee", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "label", "rect": [248, 149, 124, 0], "scroll": "inv_grid_bulk_scroll", "repeat": 200, "repeat_bind": "totk.inv.count", "repeat_cols": 4, "repeat_dx": 278, "repeat_row_dy": 162, "bind_text": "totk.inv.item.{i}.price_short", "text_scale": 3, "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.item.{i}.brupee", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "image", "rect": [118, 148, 24, 24], "scroll": "inv_grid_bulk_scroll", "repeat": 200, "repeat_bind": "totk.inv.count", "repeat_cols": 4, "repeat_dx": 278, "repeat_row_dy": 162, "src": "module:totk:ui/icon_star_on", "need_bind": "totk.inv.item.{i}.bfav", "on_tap": "inv_select", "payload": "{i}"},
        {"type": "label", "rect": [120, 178, 254, 0], "wrap_width": 254, "scroll": "inv_grid_bulk_scroll", "repeat": 200, "repeat_bind": "totk.inv.count", "repeat_cols": 4, "repeat_dx": 278, "repeat_row_dy": 162, "bind_text": "totk.inv.item.{i}.name", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 2, "line_gap": 2, "need_bind": "totk.inv.item.{i}.bvis", "on_tap": "inv_select", "payload": "{i}"},
    ])

    # CONTEXTUAL FILTER / TOOLS BAR (y = 684..748)
    w.append({"type": "rect", "rect": [112, 684, 1112, 64], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 1, "need_bind": "totk.inv.is_gear"})
    gear_sorts = [(0, "totk.ui.inv.gsort.0"), (1, "totk.ui.inv.gsort.1"), (2, "totk.ui.inv.gsort.2")]
    for gidx, glbl in gear_sorts:
        gx = 118 + gidx * 278
        w.extend([
            {"type": "rect", "rect": [gx, 690, 270, 52], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.inv.is_gear", "on_tap": f"inv_gear_sort_{gidx}"},
            {"type": "rect", "rect": [gx, 690, 270, 52], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.inv.gsort.{gidx}.sel", "on_tap": f"inv_gear_sort_{gidx}"},
            {"type": "label", "rect": [gx + 135, 707, 260, 0], "bind_text": glbl, "text_scale": 3, "max_lines": 1, "align": "center", "color": CREAM_TEXT, "need_bind": "totk.inv.is_gear", "on_tap": f"inv_gear_sort_{gidx}"},
        ])
    w.extend([
        {"type": "rect", "rect": [954, 690, 264, 52], "bg": PANEL_ACTIVE, "color": "#FF68D8FF", "frame": 2, "need_bind": "totk.inv.is_gear", "on_tap": "inv_fsim_open"},
        {"type": "label", "rect": [1086, 707, 250, 0], "bind_text": "totk.ui.inv.fsim_btn", "text_scale": 3, "max_lines": 1, "align": "center", "color": "#FF68D8FF", "need_bind": "totk.inv.is_gear", "on_tap": "inv_fsim_open"},
    ])

    w.extend([
        {"type": "rect", "rect": [112, 684, 836, 64], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 1, "need_bind": "totk.inv.is_armor"},
        {"type": "rect", "rect": [112, 684, 836, 64], "bg": "#FF1E3228", "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.armor_set_bonus_active"},
        {"type": "label", "rect": [128, 707, 804, 0], "bind_text": "totk.inv.armor_def_total", "text_scale": 3, "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.is_armor"},
        {"type": "rect", "rect": [956, 684, 268, 64], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.inv.is_armor", "on_tap": "inv_armor_sets_open"},
        {"type": "label", "rect": [1090, 707, 250, 0], "bind_text": "totk.ui.inv.sets", "text_scale": 3, "max_lines": 1, "align": "center", "color": ZONAI_TEAL, "need_bind": "totk.inv.is_armor", "on_tap": "inv_armor_sets_open"},
    ])

    w.append({"type": "rect", "rect": [112, 684, 1112, 64], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 1, "need_bind": "totk.inv.is_materials"})
    mat_filters = [(0, "totk.ui.inv.mfilter.0"), (5, "totk.ui.inv.mfilter.5"), (1, "totk.ui.inv.mfilter.1"), (2, "totk.ui.inv.mfilter.2"), (3, "totk.ui.inv.mfilter.3"), (4, "totk.ui.inv.mfilter.4")]
    for pos_i, (midx, mlbl) in enumerate(mat_filters):
        mx = 118 + pos_i * 150
        w.extend([
            {"type": "rect", "rect": [mx, 690, 144, 52], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.inv.is_materials", "on_tap": f"inv_mat_filter_{midx}"},
            {"type": "rect", "rect": [mx, 690, 144, 52], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.inv.mfilter.{midx}.sel", "on_tap": f"inv_mat_filter_{midx}"},
            {"type": "label", "rect": [mx + 72, 707, 136, 0], "bind_text": mlbl, "text_scale": 3, "max_lines": 1, "align": "center", "color": CREAM_TEXT, "need_bind": "totk.inv.is_materials", "on_tap": f"inv_mat_filter_{midx}"},
        ])
    w.extend([
        {"type": "rect", "rect": [1020, 690, 198, 52], "bg": PANEL_ACTIVE, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.is_materials", "on_tap": "inv_toggle_recipes"},
        {"type": "label", "rect": [1119, 707, 186, 0], "bind_text": "totk.ui.inv.grimoire", "text_scale": 3, "align": "center", "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.is_materials", "on_tap": "inv_toggle_recipes"},
    ])

    w.append({"type": "rect", "rect": [112, 684, 1112, 64], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 1, "need_bind": "totk.inv.is_food_tab"})
    food_filters = [(0, "totk.ui.inv.ffilter.0"), (5, "totk.ui.inv.ffilter.5"), (1, "totk.ui.inv.ffilter.1"), (2, "totk.ui.inv.ffilter.2"), (3, "totk.ui.inv.ffilter.3"), (4, "totk.ui.inv.ffilter.4")]
    for pos_i, (fidx, flbl) in enumerate(food_filters):
        fx = 118 + pos_i * 150
        w.extend([
            {"type": "rect", "rect": [fx, 690, 144, 52], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.inv.is_food_tab", "on_tap": f"inv_food_filter_{fidx}"},
            {"type": "rect", "rect": [fx, 690, 144, 52], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.inv.ffilter.{fidx}.sel", "on_tap": f"inv_food_filter_{fidx}"},
            {"type": "label", "rect": [fx + 72, 707, 136, 0], "bind_text": flbl, "text_scale": 3, "align": "center", "color": CREAM_TEXT, "max_lines": 1, "need_bind": "totk.inv.is_food_tab", "on_tap": f"inv_food_filter_{fidx}"},
        ])
    w.extend([
        {"type": "rect", "rect": [1020, 690, 198, 52], "bg": PANEL_ACTIVE, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.is_food_tab", "on_tap": "inv_toggle_recipes"},
        {"type": "label", "rect": [1119, 707, 186, 0], "bind_text": "totk.ui.inv.grimoire", "text_scale": 3, "align": "center", "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.is_food_tab", "on_tap": "inv_toggle_recipes"},
    ])

    w.append({"type": "rect", "rect": [112, 684, 1112, 64], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 1, "need_bind": "totk.inv.is_zonai_tab"})
    zonai_filters = [(0, "totk.ui.inv.zfilter.0"), (4, "totk.ui.inv.zfilter.4"), (1, "totk.ui.inv.zfilter.1"), (2, "totk.ui.inv.zfilter.2"), (3, "totk.ui.inv.zfilter.3")]
    for pos_i, (zidx, zlbl) in enumerate(zonai_filters):
        zx = 118 + pos_i * 222
        w.extend([
            {"type": "rect", "rect": [zx, 690, 214, 52], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.inv.is_zonai_tab", "on_tap": f"inv_zonai_filter_{zidx}"},
            {"type": "rect", "rect": [zx, 690, 214, 52], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.inv.zfilter.{zidx}.sel", "on_tap": f"inv_zonai_filter_{zidx}"},
            {"type": "label", "rect": [zx + 107, 707, 204, 0], "bind_text": zlbl, "text_scale": 3, "max_lines": 1, "align": "center", "color": CREAM_TEXT, "need_bind": "totk.inv.is_zonai_tab", "on_tap": f"inv_zonai_filter_{zidx}"},
        ])

    w.extend([
        {"type": "rect", "rect": [112, 684, 1112, 64], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 1, "need_bind": "totk.inv.is_key_tab"},
        {"type": "label", "rect": [668, 706, 1080, 0], "bind_text": "totk.ui.inv.tab.7", "text_scale": 4, "max_lines": 1, "align": "center", "color": GOLD_BORDER, "need_bind": "totk.inv.is_key_tab"},
    ])

    # TENUES & SETS OVERLAY (y = 70..744, Close at top-right)
    w.extend([
        {"type": "rect", "rect": [110, 70, 1114, 676], "bg": "#F7091015", "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.armor_sets_open", "input_block": True, "on_tap": "sage_wait", "on_swipe_left": "inv_tab_next", "on_swipe_right": "inv_tab_prev"},
        {"type": "label", "rect": [126, 88, 300, 0], "bind_text": "totk.ui.inv.sets_quick", "max_lines": 1, "text_scale": 3, "color": GOLD_BORDER, "need_bind": "totk.inv.armor_sets_open"},
        {"type": "rect", "rect": [432, 78, 430, 48], "bg": PANEL_CARD, "color_bind": "totk.inv.set_save_mode_color", "frame": 2, "need_bind": "totk.inv.armor_sets_open", "on_tap": "inv_toggle_set_save_mode"},
        {"type": "label", "rect": [647, 93, 416, 0], "bind_text": "totk.inv.set_save_mode_text", "text_scale": 3, "align": "center", "color_bind": "totk.inv.set_save_mode_color", "max_lines": 1, "need_bind": "totk.inv.armor_sets_open", "on_tap": "inv_toggle_set_save_mode"},
        {"type": "rect", "rect": [870, 78, 166, 48], "bg": PANEL_CARD, "color": SUB_TEXT, "frame": 2, "need_bind": "totk.inv.armor_sets_open", "on_tap": "inv_reset_set_overrides"},
        {"type": "label", "rect": [953, 93, 156, 0], "bind_text": "totk.ui.inv.sets_auto", "max_lines": 1, "text_scale": 3, "align": "center", "color": SUB_TEXT, "need_bind": "totk.inv.armor_sets_open", "on_tap": "inv_reset_set_overrides"},
        {"type": "rect", "rect": [1044, 78, 168, 48], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.armor_sets_open", "on_tap": "inv_armor_sets_close"},
        {"type": "label", "rect": [1128, 93, 156, 0], "bind_text": "totk.ui.inv.close", "max_lines": 1, "text_scale": 3, "align": "center", "color": GOLD_BORDER, "need_bind": "totk.inv.armor_sets_open", "on_tap": "inv_armor_sets_close"},
    ])
    for pk in range(8):
        col = pk % 4
        row = pk // 4
        px = 122 + col * 274
        py = 138 + row * 184
        ptap = f"inv_armor_set_{pk}"
        w.extend([
            {"type": "rect", "rect": [px, py, 266, 174], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 2, "need_bind": "totk.inv.armor_sets_open", "on_tap": ptap},
            {"type": "image", "rect": [px + 10, py + 10, 38, 38], "src_bind": f"totk.inv.preset.{pk}.bicon", "need_bind": "totk.inv.armor_sets_open", "on_tap": ptap},
            {"type": "label", "rect": [px + 54, py + 16, 204, 0], "bind_text": f"totk.inv.preset.{pk}.title", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 1, "need_bind": "totk.inv.armor_sets_open", "on_tap": ptap},
        ])
        for p in range(3):
            ix = px + 14 + p * 82
            w.extend([
                {"type": "rect", "rect": [ix, py + 62, 74, 74], "bg": PANEL_BG, "color": "#449A8450", "frame": 1, "need_bind": "totk.inv.armor_sets_open", "on_tap": ptap},
                {"type": "image", "rect": [ix + 4, py + 66, 66, 66], "src_bind": f"totk.inv.preset.{pk}.icon.{p}", "need_bind": f"totk.inv.preset.{pk}.has.{p}", "on_tap": ptap},
            ])
    for cs in range(3):
        cx = 122 + cs * 366
        cy = 514
        w.extend([
            {"type": "rect", "rect": [cx, cy, 356, 222], "bg": PANEL_CARD, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.inv.armor_sets_open"},
            {"type": "label", "rect": [cx + 14, cy + 16, 186, 0], "bind_text": f"totk.inv.custom_set.{cs}.label", "text_scale": 3, "color": GOLD_BORDER, "need_bind": "totk.inv.armor_sets_open"},
            {"type": "rect", "rect": [cx + 204, cy + 10, 140, 42], "bg": PANEL_BG, "color": "#FFFFD43F", "frame": 1, "need_bind": "totk.inv.armor_sets_open", "on_tap": f"inv_save_custom_{cs}"},
            {"type": "label", "rect": [cx + 274, cy + 22, 132, 0], "bind_text": "totk.ui.inv.sets_save", "max_lines": 1, "text_scale": 3, "align": "center", "color": "#FFFFD43F", "need_bind": "totk.inv.armor_sets_open", "on_tap": f"inv_save_custom_{cs}"},
        ])
        for p in range(3):
            ix = cx + 14 + p * 82
            w.extend([
                {"type": "rect", "rect": [ix, cy + 66, 74, 74], "bg": PANEL_BG, "color": "#449A8450", "frame": 1, "need_bind": "totk.inv.armor_sets_open", "on_tap": f"inv_load_custom_{cs}"},
                {"type": "image", "rect": [ix + 4, cy + 70, 66, 66], "src_bind": f"totk.inv.custom_set.{cs}.icon.{p}", "need_bind": f"totk.inv.custom_set.{cs}.has.{p}", "on_tap": f"inv_load_custom_{cs}"},
            ])
        w.extend([
            {"type": "rect", "rect": [cx + 260, cy + 66, 84, 74], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.inv.armor_sets_open", "on_tap": f"inv_load_custom_{cs}"},
            {"type": "label", "rect": [cx + 302, cy + 94, 78, 0], "bind_text": "totk.ui.inv.ok", "max_lines": 1, "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "need_bind": "totk.inv.armor_sets_open", "on_tap": f"inv_load_custom_{cs}"},
            {"type": "rect", "rect": [cx + 14, cy + 154, 330, 54], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.inv.armor_sets_open", "on_tap": f"inv_load_custom_{cs}"},
            {"type": "label", "rect": [cx + 179, cy + 171, 316, 0], "bind_text": "totk.ui.inv.sets_equip", "max_lines": 1, "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "need_bind": "totk.inv.armor_sets_open", "on_tap": f"inv_load_custom_{cs}"},
        ])

    # FUSE MENU OVERLAY (y = 70..744)
    w.extend([
        {"type": "rect", "rect": [110, 70, 1114, 676], "bg": "#F7091015", "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.inv.fuse_menu_open", "input_block": True, "on_tap": "sage_wait"},
        {"type": "label", "rect": [130, 88, 890, 0], "bind_text": "totk.inv.fuse_header", "text_scale": 3, "color": ZONAI_TEAL, "need_bind": "totk.inv.fuse_menu_open"},
        {"type": "rect", "rect": [1036, 78, 174, 48], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.fuse_menu_open", "on_tap": "inv_close_fuse_menu"},
        {"type": "label", "rect": [1123, 93, 164, 0], "bind_text": "totk.ui.inv.close", "max_lines": 1, "text_scale": 3, "align": "center", "color": GOLD_BORDER, "need_bind": "totk.inv.fuse_menu_open", "on_tap": "inv_close_fuse_menu"},
    ])
    for ft in range(12):
        fc = ft % 3
        fr = ft // 3
        fx = 122 + fc * 366
        fy = 138 + fr * 148
        ftap = f"inv_fuse_target_{ft}"
        w.extend([
            {"type": "rect", "rect": [fx, fy, 356, 138], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 2, "need_bind": f"totk.inv.fuse_target.{ft}.vis", "on_tap": ftap},
            {"type": "rect", "rect": [fx, fy, 356, 138], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.inv.fuse_target.{ft}.eq", "on_tap": ftap},
            {"type": "image", "rect": [fx + 10, fy + 23, 92, 92], "src_bind": f"totk.inv.fuse_target.{ft}.icon", "need_bind": f"totk.inv.fuse_target.{ft}.vis", "on_tap": ftap},
            {"type": "rect", "rect": [fx + 64, fy + 74, 42, 42], "bg": "#EE0A0F13", "color": ZONAI_TEAL, "frame": 1, "need_bind": f"totk.inv.fuse_target.{ft}.has_fuse", "on_tap": ftap},
            {"type": "image", "rect": [fx + 67, fy + 77, 36, 36], "src_bind": f"totk.inv.fuse_target.{ft}.fuse_icon", "need_bind": f"totk.inv.fuse_target.{ft}.has_fuse", "on_tap": ftap},
            {"type": "label", "rect": [fx + 112, fy + 18, 234, 0], "bind_text": f"totk.inv.fuse_target.{ft}.name", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 2, "need_bind": f"totk.inv.fuse_target.{ft}.vis", "on_tap": ftap},
            {"type": "label", "rect": [fx + 112, fy + 92, 234, 0], "bind_text": f"totk.inv.fuse_target.{ft}.stat", "text_scale": 3, "color": ZONAI_TEAL, "need_bind": f"totk.inv.fuse_target.{ft}.free", "on_tap": ftap},
            {"type": "label", "rect": [fx + 112, fy + 92, 234, 0], "bind_text": f"totk.inv.fuse_target.{ft}.stat", "text_scale": 3, "color": "#FFFF8A7A", "need_bind": f"totk.inv.fuse_target.{ft}.locked", "on_tap": ftap},
        ])

    # GRIMOIRE RECETTES OVERLAY (y = 70..744, NO input_block so inv_recipe_scroll slides!)
    w.extend([
        {"type": "rect", "rect": [110, 70, 1114, 676], "bg": "#F8091015", "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.recipes_open", "on_tap": "sage_wait"},
        {"type": "label", "rect": [124, 88, 180, 0], "bind_text": "totk.inv.rec_header", "text_scale": 3, "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.recipes_open"},
        {"type": "rect", "rect": [310, 78, 120, 48], "bg": PANEL_ACTIVE, "color": "#FFFFD43F", "frame": 2, "need_bind": "totk.inv.recipes_open", "on_tap": "inv_custom_rec_toggle"},
        {"type": "label", "rect": [370, 93, 112, 0], "bind_text": "totk.inv.custom_rec_btn", "text_scale": 3, "align": "center", "color": "#FFFFD43F", "need_bind": "totk.inv.recipes_open", "on_tap": "inv_custom_rec_toggle"},
    ])
    rec_filters = [(0, "totk.ui.rec.filter.0", 436, 92), (1, "totk.ui.rec.filter.1", 534, 112), (2, "totk.ui.rec.filter.2", 652, 100), (3, "totk.ui.rec.filter.3", 758, 122)]
    for kf, klbl, kx, kw in rec_filters:
        w.extend([
            {"type": "rect", "rect": [kx, 78, kw, 48], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.inv.recipes_open", "on_tap": f"inv_recipe_filter_{kf}"},
            {"type": "rect", "rect": [kx, 78, kw, 48], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.inv.rec_kfilter.{kf}.sel", "on_tap": f"inv_recipe_filter_{kf}"},
            {"type": "label", "rect": [kx + kw // 2, 93, kw - 10, 0], "bind_text": klbl, "text_scale": 3, "max_lines": 1, "align": "center", "color": CREAM_TEXT, "need_bind": "totk.inv.recipes_open", "on_tap": f"inv_recipe_filter_{kf}"},
        ])
    w.extend([
        {"type": "rect", "rect": [886, 78, 184, 48], "bg": PANEL_CARD, "color": GOLD_BORDER, "frame": 1, "need_bind": "totk.inv.recipes_open", "on_tap": "inv_recipe_eff_next"},
        {"type": "label", "rect": [978, 93, 174, 0], "bind_text": "totk.inv.rec_eff_label", "text_scale": 3, "align": "center", "color": GOLD_BORDER, "need_bind": "totk.inv.recipes_open", "on_tap": "inv_recipe_eff_next"},
        {"type": "rect", "rect": [1078, 78, 136, 48], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.recipes_open", "on_tap": "inv_recipes_close"},
        {"type": "label", "rect": [1146, 93, 126, 0], "bind_text": "totk.ui.inv.close", "text_scale": 3, "align": "center", "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.recipes_open", "on_tap": "inv_recipes_close"},

        {"type": "rect", "rect": [122, 136, 512, 94], "scroll": "inv_recipe_scroll", "repeat": 360, "repeat_bind": "totk.inv.grec_count", "repeat_cols": 1, "repeat_row_dy": 102, "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.inv.grec.{i}.vis", "on_tap": "inv_recipe_sel", "payload": "{i}"},
        {"type": "rect", "rect": [122, 136, 512, 94], "scroll": "inv_recipe_scroll", "repeat": 360, "repeat_bind": "totk.inv.grec_count", "repeat_cols": 1, "repeat_row_dy": 102, "bg": "#FF16322A", "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.inv.grec.{i}.ready", "on_tap": "inv_recipe_sel", "payload": "{i}"},
        {"type": "rect", "rect": [122, 136, 512, 94], "scroll": "inv_recipe_scroll", "repeat": 360, "repeat_bind": "totk.inv.grec_count", "repeat_cols": 1, "repeat_row_dy": 102, "bg": "#FF242416", "color": "#FFFFD43F", "frame": 2, "need_bind": "totk.inv.grec.{i}.is_fav", "on_tap": "inv_recipe_sel", "payload": "{i}"},
        {"type": "rect", "rect": [122, 136, 512, 94], "scroll": "inv_recipe_scroll", "repeat": 360, "repeat_bind": "totk.inv.grec_count", "repeat_cols": 1, "repeat_row_dy": 102, "bg": "#FF20483E", "color": GOLD_BORDER, "frame": 3, "need_bind": "totk.inv.grec.{i}.sel", "on_tap": "inv_recipe_sel", "payload": "{i}"},
        {"type": "image", "rect": [130, 151, 64, 64], "scroll": "inv_recipe_scroll", "repeat": 360, "repeat_bind": "totk.inv.grec_count", "repeat_cols": 1, "repeat_row_dy": 102, "src_bind": "totk.inv.grec.{i}.icon", "need_bind": "totk.inv.grec.{i}.vis", "on_tap": "inv_recipe_sel", "payload": "{i}"},
        {"type": "image", "rect": [198, 165, 36, 36], "scroll": "inv_recipe_scroll", "repeat": 360, "repeat_bind": "totk.inv.grec_count", "repeat_cols": 1, "repeat_row_dy": 102, "src_bind": "totk.inv.grec.{i}.eff_icon", "need_bind": "totk.inv.grec.{i}.has_eff", "on_tap": "inv_recipe_sel", "payload": "{i}"},
        {"type": "label", "rect": [242, 148, 278, 0], "scroll": "inv_recipe_scroll", "repeat": 360, "repeat_bind": "totk.inv.grec_count", "repeat_cols": 1, "repeat_row_dy": 102, "bind_text": "totk.inv.grec.{i}.title", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 1, "need_bind": "totk.inv.grec.{i}.vis", "on_tap": "inv_recipe_sel", "payload": "{i}"},
        {"type": "label", "rect": [242, 188, 278, 0], "scroll": "inv_recipe_scroll", "repeat": 360, "repeat_bind": "totk.inv.grec_count", "repeat_cols": 1, "repeat_row_dy": 102, "bind_text": "totk.inv.grec.{i}.kind", "text_scale": 3, "color": SUB_TEXT, "max_lines": 1, "need_bind": "totk.inv.grec.{i}.vis", "on_tap": "inv_recipe_sel", "payload": "{i}"},
        {"type": "label", "rect": [624, 170, 108, 0], "scroll": "inv_recipe_scroll", "repeat": 360, "repeat_bind": "totk.inv.grec_count", "repeat_cols": 1, "repeat_row_dy": 102, "bind_text": "totk.inv.grec.{i}.status", "text_scale": 3, "align": "right", "color": GOLD_BORDER, "need_bind": "totk.inv.grec.{i}.vis", "on_tap": "inv_recipe_sel", "payload": "{i}"},

        {"type": "rect", "rect": [652, 136, 560, 598], "bg": PANEL_CARD, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.recipes_open"},
        {"type": "image", "rect": [664, 148, 84, 84], "src_bind": "totk.inv.rsel.icon", "need_bind": "totk.inv.recipes_open"},
        {"type": "image", "rect": [756, 148, 36, 36], "src_bind": "totk.inv.rsel.eff_icon", "need_bind": "totk.inv.recipes_open"},
        {"type": "label", "rect": [798, 150, 236, 0], "bind_text": "totk.inv.rsel.title", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 1, "need_bind": "totk.inv.recipes_open"},
        {"type": "rect", "rect": [1042, 144, 158, 42], "bg": PANEL_CARD, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.recipes_open", "on_tap": "inv_recipe_toggle_fav"},
        {"type": "rect", "rect": [1042, 144, 158, 42], "bg": "#FF2B2814", "color": "#FFFFD43F", "frame": 2, "need_bind": "totk.inv.rsel.is_fav", "on_tap": "inv_recipe_toggle_fav"},
        {"type": "label", "rect": [1121, 156, 148, 0], "bind_text": "totk.inv.rsel.fav_btn", "text_scale": 3, "align": "center", "color": "#FFFFD43F", "need_bind": "totk.inv.recipes_open", "on_tap": "inv_recipe_toggle_fav"},
        {"type": "label", "rect": [756, 192, 444, 0], "bind_text": "totk.inv.rsel.eff_label", "text_scale": 3, "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.inv.recipes_open"},
        {"type": "label", "rect": [756, 224, 444, 0], "bind_text": "totk.inv.rsel.sim_line", "text_scale": 3, "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.recipes_open"},
    ])
    for gi in range(5):
        gy = 266 + gi * 76
        gtap = f"inv_recipe_alt_{gi}"
        w.extend([
            {"type": "rect", "rect": [666, gy, 532, 68], "bg": "#FF1A2226", "color": GOLD_DIM, "frame": 1, "need_bind": f"totk.inv.rsel.ing.{gi}.vis", "on_tap": gtap},
            {"type": "rect", "rect": [666, gy, 532, 68], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.inv.rsel.ing.{gi}.ok", "on_tap": gtap},
            {"type": "image", "rect": [674, gy + 10, 48, 48], "src_bind": f"totk.inv.rsel.ing.{gi}.icon", "need_bind": f"totk.inv.rsel.ing.{gi}.vis", "on_tap": gtap},
            {"type": "label", "rect": [732, gy + 22, 290, 0], "bind_text": f"totk.inv.rsel.ing.{gi}.name", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 1, "need_bind": f"totk.inv.rsel.ing.{gi}.vis", "on_tap": gtap},
            {"type": "label", "rect": [1096, gy + 22, 86, 0], "bind_text": f"totk.inv.rsel.ing.{gi}.qty", "text_scale": 3, "align": "right", "color": ZONAI_TEAL, "need_bind": f"totk.inv.rsel.ing.{gi}.vis", "on_tap": gtap},
            {"type": "label", "rect": [1186, gy + 22, 82, 0], "bind_text": f"totk.inv.rsel.ing.{gi}.opts", "text_scale": 3, "align": "right", "color": GOLD_BORDER, "need_bind": f"totk.inv.rsel.ing.{gi}.vis", "on_tap": gtap},
        ])
    w.extend([
        {"type": "rect", "rect": [666, 654, 532, 68], "bg": PANEL_CARD, "color": "#558899A2", "frame": 2, "need_bind": "totk.inv.recipes_open"},
        {"type": "rect", "rect": [666, 654, 532, 68], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": "totk.inv.rsel.ready", "on_tap": "inv_hold_recipe"},
        {"type": "label", "rect": [932, 678, 512, 0], "bind_text": "totk.inv.rsel.btn", "text_scale": 3, "align": "center", "color": CREAM_TEXT, "outline": OUTLINE_COL, "outline_px": 2, "need_bind": "totk.inv.recipes_open", "on_tap": "inv_hold_recipe"},
    ])

    # COMPARATEUR & SIMULATEUR D'AMALGAMES OVERLAY (y = 70..744)
    w.extend([
        {"type": "rect", "rect": [110, 70, 1114, 676], "bg": "#F8091015", "color": "#FF68D8FF", "frame": 2, "need_bind": "totk.inv.fsim_open", "input_block": True, "on_tap": "sage_wait"},
        {"type": "rect", "rect": [122, 78, 668, 72], "bg": PANEL_CARD, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.fsim_open"},
        {"type": "label", "rect": [136, 86, 640, 0], "bind_text": "totk.inv.fsim.title", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 1, "need_bind": "totk.inv.fsim_open"},
        {"type": "label", "rect": [136, 120, 640, 0], "bind_text": "totk.inv.fsim.result", "text_scale": 3, "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.inv.fsim_open"},
        {"type": "rect", "rect": [800, 78, 224, 72], "bg": PANEL_ACTIVE, "color": "#FF68D8FF", "frame": 2, "need_bind": "totk.inv.fsim_open", "on_tap": "inv_fsim_apply"},
        {"type": "label", "rect": [912, 102, 212, 0], "bind_text": "totk.ui.inv.fuse", "text_scale": 3, "align": "center", "color": "#FF68D8FF", "need_bind": "totk.inv.fsim_open", "on_tap": "inv_fsim_apply"},
        {"type": "rect", "rect": [1034, 78, 180, 72], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.fsim_open", "on_tap": "inv_fsim_close"},
        {"type": "label", "rect": [1124, 102, 166, 0], "bind_text": "totk.ui.inv.close", "text_scale": 3, "align": "center", "color": GOLD_BORDER, "need_bind": "totk.inv.fsim_open", "on_tap": "inv_fsim_close"},
    ])
    for i in range(16):
        col = i % 2
        row = i // 2
        wx = 122 + col * 272
        mx = 674 + col * 272
        ry = 160 + row * 70
        w.extend([
            {"type": "rect", "rect": [wx, ry, 264, 62], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": f"totk.inv.fsim.w.{i}.vis", "on_tap": f"inv_fsim_wpn_{i}"},
            {"type": "rect", "rect": [wx, ry, 264, 62], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.inv.fsim.w.{i}.sel", "on_tap": f"inv_fsim_wpn_{i}"},
            {"type": "image", "rect": [wx + 6, ry + 9, 44, 44], "src_bind": f"totk.inv.fsim.w.{i}.icon", "need_bind": f"totk.inv.fsim.w.{i}.vis", "on_tap": f"inv_fsim_wpn_{i}"},
            {"type": "label", "rect": [wx + 56, ry + 20, 200, 0], "bind_text": f"totk.inv.fsim.w.{i}.name", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 1, "need_bind": f"totk.inv.fsim.w.{i}.vis", "on_tap": f"inv_fsim_wpn_{i}"},
            {"type": "rect", "rect": [mx, ry, 264, 62], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": f"totk.inv.fsim.m.{i}.vis", "on_tap": f"inv_fsim_mat_{i}"},
            {"type": "rect", "rect": [mx, ry, 264, 62], "bg": PANEL_ACTIVE, "color": "#FF68D8FF", "frame": 2, "need_bind": f"totk.inv.fsim.m.{i}.sel", "on_tap": f"inv_fsim_mat_{i}"},
            {"type": "image", "rect": [mx + 6, ry + 9, 44, 44], "src_bind": f"totk.inv.fsim.m.{i}.icon", "need_bind": f"totk.inv.fsim.m.{i}.vis", "on_tap": f"inv_fsim_mat_{i}"},
            {"type": "label", "rect": [mx + 56, ry + 20, 200, 0], "bind_text": f"totk.inv.fsim.m.{i}.name", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 1, "need_bind": f"totk.inv.fsim.m.{i}.vis", "on_tap": f"inv_fsim_mat_{i}"},
        ])

    # BOTTOM DETAIL & ACTION PANEL (y = 756..984, above bottom nav dock!)
    w.extend([
        {"type": "rect", "rect": [112, 756, 1112, 228], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2},
        {"type": "image", "rect": [124, 780, 132, 132], "src_bind": "totk.inv.detail.icon"},
        {"type": "rect", "rect": [198, 856, 60, 60], "bg": "#EE0A0F13", "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.inv.detail.has_fuse"},
        {"type": "image", "rect": [202, 860, 52, 52], "src_bind": "totk.inv.detail.fuse_icon", "need_bind": "totk.inv.detail.has_fuse"},
        {"type": "rect", "rect": [204, 774, 52, 52], "bg": "#EE0A0F13", "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.detail.has_bonus"},
        {"type": "image", "rect": [208, 778, 44, 44], "src_bind": "totk.inv.detail.bonus_icon", "need_bind": "totk.inv.detail.has_bonus"},
        {"type": "label", "rect": [270, 764, 504, 0], "wrap_width": 504, "bind_text": "totk.inv.detail.name", "text_scale": 4, "color": CREAM_TEXT, "max_lines": 1},
        {"type": "rect", "rect": [124, 922, 132, 46], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.inv.is_mat_or_zonai", "on_tap": "inv_toggle_mat_fav"},
        {"type": "rect", "rect": [124, 922, 132, 46], "bg": "#FF1E3228", "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.detail.is_mat_fav", "on_tap": "inv_toggle_mat_fav"},
        {"type": "label", "rect": [190, 935, 124, 0], "bind_text": "totk.inv.detail.mat_fav_btn", "text_scale": 3, "align": "center", "color": GOLD_BORDER, "need_bind": "totk.inv.is_mat_or_zonai", "on_tap": "inv_toggle_mat_fav"},

        {"type": "image", "rect": [270, 800, 30, 30], "src": "module:totk:ui/icon_rupee", "need_bind": "totk.inv.detail.sm_ph"},
        {"type": "image", "rect": [270, 800, 30, 30], "src": "module:totk:ui/icon_rupee", "need_bind": "totk.inv.detail.sm_p"},
        {"type": "image", "rect": [270, 800, 30, 30], "src": "module:totk:ui/icon_rupee", "need_bind": "totk.inv.detail.sm_ap"},
        {"type": "label", "rect": [304, 803, 70, 0], "bind_text": "totk.inv.detail.price_text", "text_scale": 3, "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.detail.sm_ph"},
        {"type": "label", "rect": [304, 803, 70, 0], "bind_text": "totk.inv.detail.price_text", "text_scale": 3, "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.detail.sm_p"},
        {"type": "label", "rect": [304, 803, 70, 0], "bind_text": "totk.inv.detail.price_text", "text_scale": 3, "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.detail.sm_ap"},
        {"type": "image", "rect": [378, 800, 30, 30], "src_bind": "totk.inv.detail.heart_icon", "need_bind": "totk.inv.detail.sm_ph"},
        {"type": "label", "rect": [414, 803, 360, 0], "wrap_width": 360, "bind_text": "totk.inv.detail.stat", "text_scale": 3, "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.inv.detail.sm_ph"},
        {"type": "label", "rect": [380, 803, 394, 0], "wrap_width": 394, "bind_text": "totk.inv.detail.stat", "text_scale": 3, "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.inv.detail.sm_p"},
        {"type": "image", "rect": [270, 800, 30, 30], "src_bind": "totk.inv.detail.heart_icon", "need_bind": "totk.inv.detail.sm_h"},
        {"type": "label", "rect": [308, 803, 466, 0], "wrap_width": 466, "bind_text": "totk.inv.detail.stat", "text_scale": 3, "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.inv.detail.sm_h"},
        {"type": "label", "rect": [270, 803, 504, 0], "wrap_width": 504, "bind_text": "totk.inv.detail.stat", "text_scale": 3, "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.inv.detail.sm_plain"},
        {"type": "label", "rect": [380, 803, 294, 0], "wrap_width": 294, "bind_text": "totk.inv.detail.stat", "text_scale": 3, "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.detail.sm_ap"},
        {"type": "label", "rect": [270, 803, 404, 0], "wrap_width": 404, "bind_text": "totk.inv.detail.stat", "text_scale": 3, "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.detail.sm_a"},

        {"type": "label", "rect": [270, 832, 504, 0], "wrap_width": 504, "bind_text": "totk.inv.wpn_calc.line", "text_scale": 3, "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.inv.wpn_calc.vis"},
        {"type": "label", "rect": [270, 832, 504, 0], "wrap_width": 504, "bind_text": "totk.inv.wpn_calc.line", "text_scale": 3, "color": "#FFFFD43F", "max_lines": 1, "need_bind": "totk.inv.wpn_calc.active"},

        {"type": "rect", "rect": [682, 796, 92, 36], "bg": PANEL_CARD, "color": GOLD_BORDER, "frame": 1, "need_bind": "totk.inv.armor_up.is_armor", "on_tap": "inv_toggle_armor_bio"},
        {"type": "label", "rect": [728, 805, 84, 0], "bind_text": "totk.inv.armor_up.bio_btn", "text_scale": 3, "align": "center", "color": GOLD_BORDER, "need_bind": "totk.inv.armor_up.is_armor", "on_tap": "inv_toggle_armor_bio"},

        {"type": "label", "rect": [270, 860, 490, 0], "wrap_width": 490, "bind_text": "totk.inv.detail.desc", "text_scale": 3, "color": SUB_TEXT, "scroll": "inv_desc_scroll", "line_gap": 8, "need_bind": "totk.inv.show_desc_wpn"},
        {"type": "label", "rect": [270, 838, 490, 0], "wrap_width": 490, "bind_text": "totk.inv.detail.desc", "text_scale": 3, "color": SUB_TEXT, "scroll": "inv_desc_scroll", "line_gap": 8, "need_bind": "totk.inv.show_desc_std"},
        {"type": "label", "rect": [270, 838, 490, 0], "wrap_width": 490, "bind_text": "totk.inv.detail.desc", "text_scale": 3, "color": SUB_TEXT, "scroll": "inv_desc_scroll", "line_gap": 8, "need_bind": "totk.inv.show_desc_bio"},
        {"type": "label", "rect": [270, 838, 930, 0], "wrap_width": 930, "bind_text": "totk.inv.detail.desc", "text_scale": 3, "color": SUB_TEXT, "scroll": "inv_desc_key_scroll", "line_gap": 8, "need_bind": "totk.inv.show_desc_key"},
        {"type": "label", "rect": [518, 890, 490, 0], "bind_text": "totk.inv.armor_up.no_mats_msg", "text_scale": 3, "align": "center", "color": GOLD_BORDER, "need_bind": "totk.inv.armor_up.no_mats"},
    ])
    for am in range(3):
        ay = 836 + am * 46
        atap = f"inv_armor_track_{am}"
        w.extend([
            {"type": "rect", "rect": [270, ay, 504, 42], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": f"totk.inv.armor_up.mat.{am}.vis"},
            {"type": "image", "rect": [276, ay + 4, 34, 34], "src_bind": f"totk.inv.armor_up.mat.{am}.icon", "need_bind": f"totk.inv.armor_up.mat.{am}.vis"},
            {"type": "label", "rect": [316, ay + 10, 200, 0], "bind_text": f"totk.inv.armor_up.mat.{am}.name", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 1, "need_bind": f"totk.inv.armor_up.mat.{am}.vis"},
            {"type": "label", "rect": [596, ay + 10, 74, 0], "bind_text": f"totk.inv.armor_up.mat.{am}.count", "text_scale": 3, "align": "right", "color": ZONAI_TEAL, "need_bind": f"totk.inv.armor_up.mat.{am}.ok"},
            {"type": "label", "rect": [596, ay + 10, 74, 0], "bind_text": f"totk.inv.armor_up.mat.{am}.count", "text_scale": 3, "align": "right", "color": "#FFFF786E", "need_bind": f"totk.inv.armor_up.mat.{am}.miss"},
            {"type": "rect", "rect": [606, ay + 3, 162, 36], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.inv.armor_up.mat.{am}.vis", "on_tap": atap},
            {"type": "label", "rect": [687, ay + 11, 152, 0], "bind_text": "totk.ui.inv.sensor", "max_lines": 1, "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "need_bind": f"totk.inv.armor_up.mat.{am}.vis", "on_tap": atap},
        ])
    w.extend([
        {"type": "rect", "rect": [786, 768, 426, 102], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": "totk.inv.detail.can_equip", "on_tap": "inv_equip_selected"},
        {"type": "rect", "rect": [786, 768, 426, 102], "bg": "#FF1E3228", "color": GOLD_BORDER, "frame": 3, "need_bind": "totk.inv.detail.is_equipped", "on_tap": "inv_equip_selected"},
        {"type": "label", "rect": [999, 808, 412, 0], "bind_text": "totk.inv.detail.equip_label", "text_scale": 4, "align": "center", "color": CREAM_TEXT, "need_bind": "totk.inv.can_equip_tab", "on_tap": "inv_equip_selected"},

        {"type": "rect", "rect": [786, 768, 426, 204], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": "totk.inv.is_food", "on_tap": "inv_eat_selected"},
        {"type": "label", "rect": [999, 858, 412, 0], "bind_text": "totk.inv.detail.eat_label", "text_scale": 4, "align": "center", "color": ZONAI_TEAL, "need_bind": "totk.inv.is_food", "on_tap": "inv_eat_selected"},
    ])
    for wf in range(4):
        wx = 786 + wf * 108
        w.extend([
            {"type": "rect", "rect": [wx, 882, 102, 90], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.inv.is_weapons", "on_tap": f"inv_weapon_filter_{wf}"},
            {"type": "rect", "rect": [wx, 882, 102, 90], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.inv.wfilter.{wf}.sel", "on_tap": f"inv_weapon_filter_{wf}"},
            {"type": "label", "rect": [wx + 51, 916, 94, 0], "bind_text": f"totk.ui.inv.wfilter.{wf}", "max_lines": 1, "text_scale": 3, "align": "center", "color": CREAM_TEXT, "need_bind": "totk.inv.is_weapons", "on_tap": f"inv_weapon_filter_{wf}"},
        ])
    for asidx, aslbl in [(0, "totk.ui.inv.asort.0"), (1, "totk.ui.inv.asort.1"), (2, "totk.ui.inv.asort.2")]:
        ax = 786 + asidx * 144
        w.extend([
            {"type": "rect", "rect": [ax, 882, 138, 90], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.inv.is_armor", "on_tap": f"inv_armor_sort_{asidx}"},
            {"type": "rect", "rect": [ax, 882, 138, 90], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.inv.asort.{asidx}.sel", "on_tap": f"inv_armor_sort_{asidx}"},
            {"type": "label", "rect": [ax + 69, 916, 130, 0], "bind_text": aslbl, "text_scale": 3, "max_lines": 1, "align": "center", "color": CREAM_TEXT, "need_bind": "totk.inv.is_armor", "on_tap": f"inv_armor_sort_{asidx}"},
        ])

    w.extend([
        {"type": "rect", "rect": [786, 768, 208, 96], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": "totk.inv.is_arrow_mat", "on_tap": "inv_hold_mat"},
        {"type": "label", "rect": [890, 796, 194, 0], "bind_text": "totk.ui.inv.hold", "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "need_bind": "totk.inv.is_arrow_mat", "on_tap": "inv_hold_mat"},
        {"type": "rect", "rect": [1004, 768, 208, 96], "bg": PANEL_CARD, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.inv.is_arrow_mat", "on_tap": "inv_put_away"},
        {"type": "label", "rect": [1108, 796, 194, 0], "bind_text": "totk.ui.inv.put_away", "text_scale": 3, "align": "center", "color": GOLD_BORDER, "need_bind": "totk.inv.is_arrow_mat", "on_tap": "inv_put_away"},
        {"type": "rect", "rect": [786, 874, 208, 96], "bg": PANEL_CARD, "color": "#FF68D8FF", "frame": 2, "need_bind": "totk.inv.is_arrow_mat", "on_tap": "inv_open_fuse_menu"},
        {"type": "label", "rect": [890, 910, 194, 0], "bind_text": "totk.ui.inv.fuse", "max_lines": 1, "text_scale": 3, "align": "center", "color": "#FF68D8FF", "need_bind": "totk.inv.is_arrow_mat", "on_tap": "inv_open_fuse_menu"},
        {"type": "rect", "rect": [1004, 874, 208, 96], "bg": PANEL_ACTIVE, "color": "#FFFFD43F", "frame": 2, "need_bind": "totk.inv.is_arrow_mat", "on_tap": "inv_arrow_shortcut"},
        {"type": "label", "rect": [1108, 902, 194, 0], "bind_text": "totk.ui.inv.arrow", "text_scale": 3, "align": "center", "color": "#FFFFD43F", "need_bind": "totk.inv.is_arrow_mat", "on_tap": "inv_arrow_shortcut"},

        {"type": "rect", "rect": [648, 764, 130, 40], "bg": PANEL_CARD, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.inv.is_arrow_mat", "on_tap": "inv_track_mat"},
        {"type": "label", "rect": [713, 774, 122, 0], "bind_text": "totk.ui.inv.sensor", "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.inv.is_arrow_mat", "on_tap": "inv_track_mat"},

        {"type": "rect", "rect": [786, 768, 426, 96], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": "totk.inv.is_zonai", "on_tap": "inv_extract_zonai"},
        {"type": "label", "rect": [999, 804, 412, 0], "bind_text": "totk.ui.inv.zonai_extract", "max_lines": 1, "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "need_bind": "totk.inv.is_zonai", "on_tap": "inv_extract_zonai"},
        {"type": "rect", "rect": [786, 874, 426, 96], "bg": PANEL_CARD, "color": "#FF68D8FF", "frame": 2, "need_bind": "totk.inv.is_zonai", "on_tap": "inv_open_fuse_menu"},
        {"type": "label", "rect": [999, 910, 412, 0], "bind_text": "totk.ui.inv.zonai_fuse", "max_lines": 1, "text_scale": 3, "align": "center", "color": "#FF68D8FF", "need_bind": "totk.inv.is_zonai", "on_tap": "inv_open_fuse_menu"},

        {"type": "rect", "rect": [270, 938, 504, 42], "bg": "#F20E1D23", "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.inv.has_feedback"},
        {"type": "label", "rect": [284, 948, 476, 0], "bind_text": "totk.inv.feedback", "text_scale": 3, "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.inv.has_feedback"},
    ])
    return w


def build_compendium_page():
    w = nav_bar_widgets("compendium", header_bind="totk.ui.nav.comp", right_bind="totk.comp.header")

    # Categories at TOP (below passive header, y = 68..120)
    w.append({"type": "rect", "rect": [12, 66, 1216, 56], "bg": "#00000000", "color": "#00000000", "on_swipe_left": "comp_cat_next", "on_swipe_right": "comp_cat_prev"})
    for cidx in range(5):
        cx = 16 + cidx * 244
        w.extend([
            {"type": "rect", "rect": [cx, 68, 236, 52], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "on_tap": f"comp_cat_{cidx}", "on_swipe_left": "comp_cat_next", "on_swipe_right": "comp_cat_prev"},
            {"type": "rect", "rect": [cx, 68, 236, 52], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": f"totk.comp.cat.{cidx}.sel", "on_tap": f"comp_cat_{cidx}", "on_swipe_left": "comp_cat_next", "on_swipe_right": "comp_cat_prev"},
            {"type": "label", "rect": [cx + 118, 85, 224, 0], "bind_text": f"totk.comp.cat.{cidx}.label", "text_scale": 3, "align": "center", "color": CREAM_TEXT, "max_lines": 1, "on_tap": f"comp_cat_{cidx}", "on_swipe_left": "comp_cat_next", "on_swipe_right": "comp_cat_prev"},
        ])

    # 2-column Compendium scroll grid (y = 128..762)
    w.extend([
        {"type": "rect", "rect": [16, 128, 598, 114], "scroll": "comp_scroll", "repeat": 180, "repeat_bind": "totk.comp.count", "repeat_cols": 2, "repeat_dx": 610, "repeat_row_dy": 122, "bg": "#CC091116", "color": "#4448545C", "frame": 1, "need_bind": "totk.comp.item.{i}.done", "on_tap": "comp_select", "payload": "{i}", "on_swipe_left": "comp_cat_next", "on_swipe_right": "comp_cat_prev"},
        {"type": "rect", "rect": [16, 128, 598, 114], "scroll": "comp_scroll", "repeat": 180, "repeat_bind": "totk.comp.count", "repeat_cols": 2, "repeat_dx": 610, "repeat_row_dy": 122, "bg": "#FF12232B", "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.comp.item.{i}.missing", "on_tap": "comp_select", "payload": "{i}", "on_swipe_left": "comp_cat_next", "on_swipe_right": "comp_cat_prev"},
        {"type": "rect", "rect": [16, 128, 598, 114], "scroll": "comp_scroll", "repeat": 180, "repeat_bind": "totk.comp.count", "repeat_cols": 2, "repeat_dx": 610, "repeat_row_dy": 122, "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": "totk.comp.item.{i}.sel", "on_tap": "comp_select", "payload": "{i}", "on_swipe_left": "comp_cat_next", "on_swipe_right": "comp_cat_prev"},
        {"type": "image", "rect": [26, 142, 86, 86], "scroll": "comp_scroll", "repeat": 180, "repeat_bind": "totk.comp.count", "repeat_cols": 2, "repeat_dx": 610, "repeat_row_dy": 122, "src_bind": "totk.comp.item.{i}.icon", "need_bind": "totk.comp.item.{i}.missing", "on_tap": "comp_select", "payload": "{i}"},
        {"type": "image", "rect": [26, 142, 86, 86], "scroll": "comp_scroll", "repeat": 180, "repeat_bind": "totk.comp.count", "repeat_cols": 2, "repeat_dx": 610, "repeat_row_dy": 122, "src_bind": "totk.comp.item.{i}.icon", "tint": "#66809098", "need_bind": "totk.comp.item.{i}.done", "on_tap": "comp_select", "payload": "{i}"},
        {"type": "label", "rect": [124, 142, 476, 0], "wrap_width": 476, "scroll": "comp_scroll", "repeat": 180, "repeat_bind": "totk.comp.count", "repeat_cols": 2, "repeat_dx": 610, "repeat_row_dy": 122, "bind_text": "totk.comp.item.{i}.name", "text_scale": 3, "color": CREAM_TEXT, "max_lines": 2, "line_gap": 4, "need_bind": "totk.comp.item.{i}.missing", "on_tap": "comp_select", "payload": "{i}"},
        {"type": "label", "rect": [124, 142, 476, 0], "wrap_width": 476, "scroll": "comp_scroll", "repeat": 180, "repeat_bind": "totk.comp.count", "repeat_cols": 2, "repeat_dx": 610, "repeat_row_dy": 122, "bind_text": "totk.comp.item.{i}.name", "text_scale": 3, "color": "#FF6A7880", "max_lines": 2, "line_gap": 4, "need_bind": "totk.comp.item.{i}.done", "on_tap": "comp_select", "payload": "{i}"},
        {"type": "label", "rect": [124, 204, 476, 0], "scroll": "comp_scroll", "repeat": 180, "repeat_bind": "totk.comp.count", "repeat_cols": 2, "repeat_dx": 610, "repeat_row_dy": 122, "bind_text": "totk.comp.item.{i}.status", "text_scale": 3, "color": "#FFFFD43F", "max_lines": 1, "need_bind": "totk.comp.item.{i}.missing", "on_tap": "comp_select", "payload": "{i}"},
        {"type": "label", "rect": [124, 204, 476, 0], "scroll": "comp_scroll", "repeat": 180, "repeat_bind": "totk.comp.count", "repeat_cols": 2, "repeat_dx": 610, "repeat_row_dy": 122, "bind_text": "totk.comp.item.{i}.status", "text_scale": 3, "color": "#FF56666E", "max_lines": 1, "need_bind": "totk.comp.item.{i}.done", "on_tap": "comp_select", "payload": "{i}"},
    ])

    w.append({"type": "rect", "rect": [12, 768, 1216, 50], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 1})
    for fidx, flbl, fx, fw in [(0, "totk.ui.comp.filter.0", 18, 200), (1, "totk.ui.comp.filter.1", 226, 280), (2, "totk.ui.comp.filter.2", 514, 220)]:
        w.extend([
            {"type": "rect", "rect": [fx, 773, fw, 40], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "on_tap": f"comp_filter_{fidx}"},
            {"type": "rect", "rect": [fx, 773, fw, 40], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.comp.filter.{fidx}.sel", "on_tap": f"comp_filter_{fidx}"},
            {"type": "label", "rect": [fx + fw // 2, 784, fw - 12, 0], "bind_text": flbl, "text_scale": 3, "align": "center", "color": CREAM_TEXT, "max_lines": 1, "on_tap": f"comp_filter_{fidx}"},
        ])

    # Bottom Compendium Detail + Capteur Pru'ha Targeting Bar (y = 824..984)
    w.extend([
        {"type": "rect", "rect": [12, 824, 1216, 160], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2},
        {"type": "image", "rect": [26, 840, 126, 126], "src_bind": "totk.comp.detail.icon"},
        {"type": "label", "rect": [168, 840, 576, 0], "wrap_width": 576, "bind_text": "totk.comp.detail.name", "text_scale": 4, "color": CREAM_TEXT, "max_lines": 1},
        {"type": "label", "rect": [168, 886, 576, 0], "wrap_width": 576, "bind_text": "totk.comp.detail.status", "text_scale": 3, "color": "#FFFFD43F", "max_lines": 1},
        {"type": "label", "rect": [168, 926, 576, 0], "wrap_width": 576, "bind_text": "totk.comp.detail.sub", "text_scale": 3, "color": SUB_TEXT, "max_lines": 1},

        {"type": "rect", "rect": [760, 836, 452, 80], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": "totk.comp.detail.can_track", "on_tap": "comp_track_sensor"},
        {"type": "image", "rect": [776, 852, 48, 48], "src": "module:totk:ui/marker_shrine", "need_bind": "totk.comp.detail.can_track", "on_tap": "comp_track_sensor"},
        {"type": "label", "rect": [1006, 866, 380, 0], "bind_text": "totk.ui.comp.track", "max_lines": 1, "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "need_bind": "totk.comp.detail.can_track", "on_tap": "comp_track_sensor"},
        {"type": "rect", "rect": [760, 924, 452, 48], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
        {"type": "label", "rect": [986, 938, 436, 0], "bind_text": "totk.map.sensor_btn_sub", "text_scale": 3, "align": "center", "color": CREAM_TEXT, "max_lines": 1},
    ])
    return w


def build_quests_page():
    w = nav_bar_widgets("quests", header_bind="totk.ui.nav.quests", right_bind="totk.quest.feedback_text")

    # Quest Categories at TOP (below passive header, y = 68..122)
    w.append({"type": "rect", "rect": [12, 66, 1216, 58], "bg": "#00000000", "color": "#00000000", "on_swipe_left": "quest_tab_next", "on_swipe_right": "quest_tab_prev"})
    qtabs = [
        (0, "totk.ui.quest.tab.0"),
        (1, "totk.ui.quest.tab.1"),
        (2, "totk.ui.quest.tab.2"),
        (3, "totk.ui.quest.tab.3"),
    ]
    for qidx, qlbl in qtabs:
        qx = 16 + qidx * 304
        w.extend([
            {"type": "rect", "rect": [qx, 68, 296, 54], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "on_tap": f"quest_tab_{qidx}", "on_swipe_left": "quest_tab_next", "on_swipe_right": "quest_tab_prev"},
            {"type": "rect", "rect": [qx, 68, 296, 54], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 3, "need_bind": f"totk.quest.tab.{qidx}.sel", "on_tap": f"quest_tab_{qidx}", "on_swipe_left": "quest_tab_next", "on_swipe_right": "quest_tab_prev"},
            {"type": "label", "rect": [qx + 148, 85, 284, 0], "bind_text": qlbl, "text_scale": 3, "max_lines": 1, "align": "center", "color": CREAM_TEXT, "on_tap": f"quest_tab_{qidx}", "on_swipe_left": "quest_tab_next", "on_swipe_right": "quest_tab_prev"},
        ])

    # Left Quest List (y = 130..918)
    w.extend([
        {"type": "rect", "rect": [22, 130, 566, 114], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "bg": "#E00A1318", "color": "#554A5862", "frame": 1, "need_bind": "totk.quest.item.{i}.is_ready", "on_tap": "quest_select", "payload": "{i}", "on_swipe_left": "quest_tab_next", "on_swipe_right": "quest_tab_prev"},
        {"type": "rect", "rect": [22, 130, 566, 114], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "bg": "#CC070B0F", "color": "#332B353C", "frame": 1, "need_bind": "totk.quest.item.{i}.is_done", "on_tap": "quest_select", "payload": "{i}", "on_swipe_left": "quest_tab_next", "on_swipe_right": "quest_tab_prev"},
        {"type": "rect", "rect": [22, 130, 566, 114], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "bg": "#FF13262E", "color": "#DDE0B85A", "frame": 2, "need_bind": "totk.quest.item.{i}.is_active", "on_tap": "quest_select", "payload": "{i}", "on_swipe_left": "quest_tab_next", "on_swipe_right": "quest_tab_prev"},
        {"type": "rect", "rect": [22, 130, 566, 114], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "bg": "#331D463D", "color": ZONAI_TEAL, "frame": 3, "need_bind": "totk.quest.item.{i}.sel", "on_tap": "quest_select", "payload": "{i}", "on_swipe_left": "quest_tab_next", "on_swipe_right": "quest_tab_prev"},
        {"type": "image", "rect": [36, 154, 66, 66], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "src": "module:totk:ui/marker_korok_found", "tint": "#4568747C", "need_bind": "totk.quest.item.{i}.is_done", "on_tap": "quest_select", "payload": "{i}"},
        {"type": "image", "rect": [36, 154, 66, 66], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "src": "module:totk:ui/marker_tear", "need_bind": "totk.quest.item.{i}.is_active", "on_tap": "quest_select", "payload": "{i}"},
        {"type": "image", "rect": [36, 154, 66, 66], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "src": "module:totk:ui/marker_cave", "tint": "#8898A4AE", "need_bind": "totk.quest.item.{i}.is_ready", "on_tap": "quest_select", "payload": "{i}"},
        {"type": "label", "rect": [116, 144, 458, 0], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "bind_text": "totk.quest.item.{i}.name", "text_scale": 4, "color": "#FFFFF6E4", "max_lines": 1, "need_bind": "totk.quest.item.{i}.is_active", "on_tap": "quest_select", "payload": "{i}"},
        {"type": "label", "rect": [116, 144, 458, 0], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "bind_text": "totk.quest.item.{i}.name", "text_scale": 4, "color": "#FFAEB8C0", "max_lines": 1, "need_bind": "totk.quest.item.{i}.is_ready", "on_tap": "quest_select", "payload": "{i}"},
        {"type": "label", "rect": [116, 144, 458, 0], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "bind_text": "totk.quest.item.{i}.name", "text_scale": 4, "color": "#FF56626A", "max_lines": 1, "need_bind": "totk.quest.item.{i}.is_done", "on_tap": "quest_select", "payload": "{i}"},
        {"type": "label", "rect": [116, 194, 458, 0], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "bind_text": "totk.ui.quest.done", "text_scale": 3, "max_lines": 1, "color": "#FF48535B", "need_bind": "totk.quest.item.{i}.is_done", "on_tap": "quest_select", "payload": "{i}"},
        {"type": "label", "rect": [116, 194, 458, 0], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "bind_text": "totk.ui.quest.active", "text_scale": 3, "max_lines": 1, "color": "#FFFFD43F", "need_bind": "totk.quest.item.{i}.is_active", "on_tap": "quest_select", "payload": "{i}"},
        {"type": "label", "rect": [116, 194, 458, 0], "scroll": "quest_list_scroll", "repeat": 230, "repeat_bind": "totk.quest.count", "repeat_cols": 1, "repeat_row_dy": 122, "bind_text": "totk.ui.quest.ready", "text_scale": 3, "max_lines": 1, "color": "#FF707E88", "need_bind": "totk.quest.item.{i}.is_ready", "on_tap": "quest_select", "payload": "{i}"},

        # Right Quest Detail Panel (y = 130..918)
        {"type": "rect", "rect": [610, 130, 614, 788], "bg": PANEL_BG, "color": GOLD_BORDER, "frame": 2},
        {"type": "rect", "rect": [626, 144, 582, 134], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1},
        {"type": "image", "rect": [642, 169, 84, 84], "src": "module:totk:ui/marker_tear"},
        {"type": "label", "rect": [742, 158, 450, 0], "bind_text": "totk.quest.detail.name", "text_scale": 4, "color": CREAM_TEXT, "max_lines": 2},
        {"type": "label", "rect": [742, 236, 450, 0], "bind_text": "totk.quest.detail.status", "text_scale": 3, "color": ZONAI_TEAL},
        {"type": "rect", "rect": [634, 286, 370, 50], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.quest.detail.has_coord", "on_tap": "quest_show_on_map"},
        {"type": "label", "rect": [819, 301, 354, 0], "bind_text": "totk.ui.quest.place_pin", "max_lines": 1, "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "need_bind": "totk.quest.detail.has_coord", "on_tap": "quest_show_on_map"},
        {"type": "rect", "rect": [1014, 286, 180, 50], "bg": PANEL_CARD, "color": GOLD_BORDER, "frame": 2, "need_bind": "totk.quest.detail.has_coord", "on_tap": "nav_map"},
        {"type": "label", "rect": [1104, 301, 168, 0], "bind_text": "totk.ui.quest.open_map", "text_scale": 3, "align": "center", "color": GOLD_BORDER, "max_lines": 1, "need_bind": "totk.quest.detail.has_coord", "on_tap": "nav_map"},
        {"type": "rect", "rect": [630, 340, 574, 40], "bg": "#F20E1D23", "color": ZONAI_TEAL, "frame": 2, "need_bind": "totk.quest.has_feedback"},
        {"type": "label", "rect": [917, 351, 554, 0], "bind_text": "totk.quest.feedback_text", "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "max_lines": 1, "need_bind": "totk.quest.has_feedback"},
        {"type": "label", "rect": [634, 300, 560, 0], "bind_text": "totk.ui.quest.journal_hdr", "max_lines": 1, "text_scale": 3, "color": GOLD_BORDER, "need_bind": "!totk.quest.detail.has_coord"},
        {"type": "rect", "rect": [630, 346, 574, 232], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "need_bind": "totk.quest.detail.has_coord"},
        {
            "type": "map", "id": "totk_quest_map", "area": "TotkWorld", "rect": [634, 350, 566, 224],
            "area_label": False, "pan_zoom": False,
            "image_bind": "totk.quest.map.tex",
            "marker_x_bind": "totk.quest.map.px", "marker_y_bind": "totk.quest.map.py",
            "marker_src": "module:totk:ui/pin_quest", "marker_size": [48, 48],
            "groups": {"poi": {"show_bind": "totk.map.never", "opacity": 0.0}, "minimap_poi": {"show_bind": "totk.map.never", "opacity": 0.0}, "labels": {"show_bind": "totk.map.never", "opacity": 0.0}},
            "view_rect_x0_bind": "totk.quest.map.x0", "view_rect_y0_bind": "totk.quest.map.y0",
            "view_rect_x1_bind": "totk.quest.map.x1", "view_rect_y1_bind": "totk.quest.map.y1",
            "need_bind": "totk.quest.detail.has_coord", "on_tap": "quest_show_on_map",
        },
        {"type": "label", "rect": [634, 592, 542, 0], "wrap_width": 542, "bind_text": "totk.quest.detail.desc", "text_scale": 3, "color": CREAM_TEXT, "scroll": "quest_desc_map_scroll", "line_gap": 10, "need_bind": "totk.quest.detail.has_coord"},
        {"type": "label", "rect": [634, 352, 542, 0], "wrap_width": 542, "bind_text": "totk.quest.detail.desc", "text_scale": 3, "color": CREAM_TEXT, "scroll": "quest_desc_scroll", "line_gap": 10, "need_bind": "!totk.quest.detail.has_coord"},
    ])

    # Status Filters ABOVE Bottom Nav Dock (y = 924..980)
    sfilters = [(0, "totk.ui.quest.filter.0"), (1, "totk.ui.quest.filter.1"), (2, "totk.ui.quest.filter.2"), (3, "totk.ui.quest.filter.3")]
    for sf, slbl in sfilters:
        sx = 16 + sf * 304
        w.extend([
            {"type": "rect", "rect": [sx, 926, 296, 52], "bg": PANEL_CARD, "color": GOLD_DIM, "frame": 1, "on_tap": f"quest_sfilter_{sf}"},
            {"type": "rect", "rect": [sx, 926, 296, 52], "bg": PANEL_ACTIVE, "color": ZONAI_TEAL, "frame": 2, "need_bind": f"totk.quest.sfilter.{sf}.sel", "on_tap": f"quest_sfilter_{sf}"},
            {"type": "label", "rect": [sx + 148, 942, 284, 0], "bind_text": slbl, "text_scale": 3, "max_lines": 1, "align": "center", "color": CREAM_TEXT, "on_tap": f"quest_sfilter_{sf}"},
        ])
    return w


def add_wide_layout(data):
    """Widen the shell and dock while keeping each page's layers aligned."""
    extra = 200
    tabs = ("nav_ready", "nav_map", "nav_inventory", "nav_compendium", "nav_quests")
    tab_growth = extra // len(tabs)
    if data.get("canvas_alt", {}).get("when") == "wide":
        data.pop("canvas_alt")
    data["canvas_wide"] = {"w": 1440, "h": 1080}
    for page in data["pages"]:
        for widget in page["widgets"]:
            x, y, width, height = widget["rect"]
            action = widget.get("on_tap")
            if (x, width) in {(0, 1240), (12, 1216)} and widget["type"] == "rect":
                wide_rect = [x, y, width + extra, height]
            elif action in tabs and y >= 998:
                shift = tabs.index(action) * tab_growth
                if widget["type"] == "rect":
                    wide_rect = [x + shift, y, width + tab_growth, height]
                else:
                    shift += tab_growth // 2 if widget["type"] == "label" else 0
                    wide_rect = [x + shift, y, width, height]
            else:
                wide_rect = [x + extra // 2, y, width, height]
            if wide_rect != widget["rect"]:
                widget["rect_alt"] = wide_rect
        for region in page.get("scrolls", []):
            x, y, width, height = region["rect"]
            region["rect_alt"] = [x + extra // 2, y, width, height]


def main():
    d = json.loads(MF.read_text(encoding="utf-8"))
    orig_minimap = next(w for w in d["pages"][0]["widgets"] if w.get("type") == "map")
    orig_full_map = next(w for w in d["pages"][1]["widgets"] if w.get("type") == "map")

    if SO.exists():
        d["module"]["libraries"]["android-arm64-v8a"]["sha256"] = hashlib.sha256(SO.read_bytes()).hexdigest()
    d["min_runtime"] = 22
    d["font"] = "file:totk_font.txt"
    d["font_atlas"] = "module:totk:font/ninP_RodinNTLG-B_DH_003_subset:16"

    actions = d.setdefault("actions", {})
    actions.update({
        "nav_compendium": {"kind": "page", "page": "compendium"},
        "layer_prev": {"kind": "module", "action": "layer_prev", "argument": 0},
        "layer_next": {"kind": "module", "action": "layer_next", "argument": 0},
        "map_sensor_tab_prev": {"kind": "module", "action": "map_sensor_tab_prev", "argument": 0},
        "map_sensor_tab_next": {"kind": "module", "action": "map_sensor_tab_next", "argument": 0},
        "map_center_link": {"kind": "module", "action": "map_center_link", "argument": 0},
        "inv_tab_prev": {"kind": "module", "action": "inv_tab_prev", "argument": 0},
        "inv_tab_next": {"kind": "module", "action": "inv_tab_next", "argument": 0},
        "inv_tab_7": {"kind": "module", "action": "inv_tab", "argument": 7},
        "quest_tab_prev": {"kind": "module", "action": "quest_tab_prev", "argument": 0},
        "quest_tab_next": {"kind": "module", "action": "quest_tab_next", "argument": 0},
        "inv_recipe_sel": {"kind": "module", "action": "inv_recipe_sel", "argument": "$payload"},
        "inv_recipe_toggle_fav": {"kind": "module", "action": "inv_recipe_toggle_fav", "argument": 0},
        "inv_custom_rec_toggle": {"kind": "module", "action": "inv_custom_rec_toggle", "argument": 0},
        "cycle_lang": {"kind": "module", "action": "cycle_lang", "argument": 0},
        "map_regions_open": {"kind": "module", "action": "map_regions_open", "argument": 0},
        "map_regions_close": {"kind": "module", "action": "map_regions_close", "argument": 0},
        "map_btrk_open": {"kind": "module", "action": "map_btrk_open", "argument": 0},
        "map_btrk_close": {"kind": "module", "action": "map_btrk_close", "argument": 0},
        "blood_moon_reset": {"kind": "module", "action": "blood_moon_reset", "argument": 0},
        "inv_fplan_open": {"kind": "module", "action": "inv_fplan_open", "argument": 0},
        "inv_fplan_close": {"kind": "module", "action": "inv_fplan_close", "argument": 0},
        "inv_fplan_filter_0": {"kind": "module", "action": "inv_fplan_filter", "argument": 0},
        "inv_fplan_filter_1": {"kind": "module", "action": "inv_fplan_filter", "argument": 1},
        "inv_fsim_open": {"kind": "module", "action": "inv_fsim_open", "argument": 0},
        "inv_fsim_close": {"kind": "module", "action": "inv_fsim_close", "argument": 0},
        "inv_fsim_apply": {"kind": "module", "action": "inv_fsim_apply", "argument": 0},
        **{f"map_btrk_locate_{k}": {"kind": "module", "action": f"map_btrk_locate_{k}", "argument": 0} for k in range(7)},
        **{f"inv_fplan_track_{i}": {"kind": "module", "action": f"inv_fplan_track_{i}", "argument": 0} for i in range(24)},
        **{f"inv_fsim_wpn_{i}": {"kind": "module", "action": f"inv_fsim_wpn_{i}", "argument": 0} for i in range(16)},
        **{f"inv_fsim_mat_{i}": {"kind": "module", "action": f"inv_fsim_mat_{i}", "argument": 0} for i in range(16)},
        "inv_toggle_armor_bio": {"kind": "module", "action": "inv_toggle_armor_bio", "argument": 0},
        "inv_armor_track_0": {"kind": "module", "action": "inv_armor_track_0", "argument": 0},
        "inv_armor_track_1": {"kind": "module", "action": "inv_armor_track_1", "argument": 0},
        "inv_armor_track_2": {"kind": "module", "action": "inv_armor_track_2", "argument": 0},
        "map_sensor_pick": {"kind": "module", "action": "map_sensor_pick", "argument": "$payload"},
        "comp_cat_prev": {"kind": "module", "action": "comp_cat_prev", "argument": 0},
        "comp_cat_next": {"kind": "module", "action": "comp_cat_next", "argument": 0},
        "comp_cat_0": {"kind": "module", "action": "comp_cat_0", "argument": 0},
        "comp_cat_1": {"kind": "module", "action": "comp_cat_1", "argument": 0},
        "comp_cat_2": {"kind": "module", "action": "comp_cat_2", "argument": 0},
        "comp_cat_3": {"kind": "module", "action": "comp_cat_3", "argument": 0},
        "comp_cat_4": {"kind": "module", "action": "comp_cat_4", "argument": 0},
        "comp_filter_0": {"kind": "module", "action": "comp_filter_0", "argument": 0},
        "comp_filter_1": {"kind": "module", "action": "comp_filter_1", "argument": 0},
        "comp_filter_2": {"kind": "module", "action": "comp_filter_2", "argument": 0},
        "comp_select": {"kind": "module", "action": "comp_select", "argument": "$payload"},
        "comp_track_sensor": {"kind": "module", "action": "comp_track_sensor", "argument": 0},
        "mini_zoom_in": {"kind": "module", "action": "mini_zoom_in", "argument": 0},
        "mini_zoom_out": {"kind": "module", "action": "mini_zoom_out", "argument": 0},
        "inv_mat_filter_5": {"kind": "module", "action": "inv_mat_filter", "argument": 5},
        "inv_food_filter_5": {"kind": "module", "action": "inv_food_filter", "argument": 5},
        "inv_zonai_filter_4": {"kind": "module", "action": "inv_zonai_filter", "argument": 4},
        "inv_toggle_mat_fav": {"kind": "module", "action": "inv_toggle_mat_fav", "argument": 0},
        "quest_show_on_map": {"kind": "module", "action": "quest_show_on_map", "argument": 0},
        "map_toggle_pin_mode": {"kind": "module", "action": "map_toggle_pin_mode", "argument": 0},
        "map_clear_pins": {"kind": "module", "action": "map_clear_pins", "argument": 0},
        "map_tap_pin": {"kind": "module", "action": "map_tap_pin", "argument": 0},
        **{f"mini_zoom_set_{zi}": {"kind": "module", "action": f"mini_zoom_set_{zi}", "argument": 0} for zi in range(6)},
    })

    area = d["map"]["areas"]["TotkWorld"]
    dm = area.setdefault("dynamic_markers", [])
    dm = [m for m in dm if m.get("x") not in ("totk.map.quest_pin.x", "totk.map.pin.{i}.x")]
    for grp, qsz, csz in [("poi", 56, 48), ("minimap_poi", 40, 36)]:
        dm.append({
            "group": grp,
            "count": 1,
            "x": "totk.map.quest_pin.x",
            "y": "totk.map.quest_pin.y",
            "show_bind": "totk.map.quest_pin.vis",
            "icon_src_bind": "totk.map.quest_pin.icon",
            "size": qsz,
            "anchor": [0.5, 0.9],
            "pulse": {"period_ms": 1200, "scale": [0.9, 1.15]},
        })
        dm.append({
            "group": grp,
            "count": 8,
            "x": "totk.map.pin.{i}.x",
            "y": "totk.map.pin.{i}.y",
            "kind": "totk.map.pin.{i}.vis",
            "hide_when_kind": 0,
            "show_bind": "totk.map.valid",
            "icon_src_bind": "totk.map.pin.{i}.icon",
            "size": csz,
            "anchor": [0.5, 0.9],
        })
    area["dynamic_markers"] = dm

    d["pages"] = [
        {"id": "ready", "widgets": build_ready_page(orig_minimap)},
        {
            "id": "map",
            "scrolls": [
                {
                    "id": "map_sensor_scroll",
                    "rect": [28, 282, 1184, 630],
                    "count_bind": "totk.map.ms_count",
                    "cols": 2,
                    "row_h": 112,
                    "fling": True,
                    "friction": 0.12,
                    "bar": ZONAI_TEAL,
                    "bar_track": "#33111A20",
                    "bar_w": 8,
                    "reset_bind": "totk.map.sensor_tab",
                    "show_bind": "totk.map.sensor_open",
                },
            ],
            "widgets": build_map_page(orig_full_map),
        },
        {
            "id": "inventory",
            "scrolls": [
                {
                    "id": "inv_grid_gear_scroll",
                    "rect": [108, 70, 1118, 608],
                    "count_bind": "totk.inv.count",
                    "cols": 3,
                    "row_h": 202,
                    "fling": True,
                    "friction": 0.12,
                    "bar": ZONAI_TEAL,
                    "bar_track": "#33111A20",
                    "bar_w": 8,
                    "reset_bind": "totk.inv.tab",
                    "follow_bind": "totk.inv.selected",
                    "show_bind": "totk.inv.gear_vis",
                },
                {
                    "id": "inv_grid_bulk_scroll",
                    "rect": [108, 70, 1118, 608],
                    "count_bind": "totk.inv.count",
                    "cols": 4,
                    "row_h": 162,
                    "fling": True,
                    "friction": 0.12,
                    "bar": ZONAI_TEAL,
                    "bar_track": "#33111A20",
                    "bar_w": 8,
                    "reset_bind": "totk.inv.tab",
                    "follow_bind": "totk.inv.selected",
                    "show_bind": "totk.inv.bulk_vis",
                },
                {
                    "id": "inv_recipe_scroll",
                    "rect": [120, 134, 520, 604],
                    "count_bind": "totk.inv.grec_count",
                    "cols": 1,
                    "row_h": 102,
                    "fling": True,
                    "friction": 0.12,
                    "bar": GOLD_BORDER,
                    "bar_track": "#33111A20",
                    "bar_w": 8,
                    "show_bind": "totk.inv.recipes_open",
                },
                {
                    "id": "inv_desc_scroll",
                    "rect": [270, 838, 490, 136],
                    "content_h_bind": "totk.inv.detail.desc_h",
                    "reset_bind": "totk.inv.selected",
                    "fling": True,
                    "bar": "#AA9A8450",
                    "bar_track": "#44152028",
                    "bar_w": 6,
                    "show_bind": "totk.inv.show_desc",
                },
                {
                    "id": "inv_desc_key_scroll",
                    "rect": [270, 838, 930, 136],
                    "content_h_bind": "totk.inv.detail.desc_h",
                    "reset_bind": "totk.inv.selected",
                    "fling": True,
                    "bar": "#AA9A8450",
                    "bar_track": "#44152028",
                    "bar_w": 6,
                    "show_bind": "totk.inv.show_desc_key",
                },
            ],
            "widgets": build_inventory_page(),
        },
        {
            "id": "compendium",
            "scrolls": [
                {
                    "id": "comp_scroll",
                    "rect": [12, 124, 1216, 638],
                    "count_bind": "totk.comp.count",
                    "cols": 2,
                    "row_h": 122,
                    "fling": True,
                    "friction": 0.12,
                    "bar": ZONAI_TEAL,
                    "bar_track": "#33111A20",
                    "bar_w": 8,
                    "reset_bind": "totk.comp.cat",
                },
            ],
            "widgets": build_compendium_page(),
        },
        {
            "id": "quests",
            "scrolls": [
                {
                    "id": "quest_list_scroll",
                    "rect": [16, 126, 584, 790],
                    "count_bind": "totk.quest.count",
                    "cols": 1,
                    "row_h": 122,
                    "fling": True,
                    "friction": 0.12,
                    "bar": ZONAI_TEAL,
                    "bar_track": "#33111A20",
                    "bar_w": 8,
                    "reset_bind": "totk.quest.tab",
                    "follow_bind": "totk.quest.selected",
                },
                {
                    "id": "quest_desc_map_scroll",
                    "rect": [634, 592, 542, 316],
                    "content_h_bind": "totk.quest.detail.desc_h",
                    "reset_bind": "totk.quest.detail.name",
                    "fling": True,
                    "bar": GOLD_BORDER,
                    "bar_track": "#44152028",
                    "bar_w": 8,
                    "show_bind": "totk.quest.detail.has_coord",
                },
                {
                    "id": "quest_desc_scroll",
                    "rect": [634, 352, 542, 556],
                    "content_h_bind": "totk.quest.detail.desc_h",
                    "reset_bind": "totk.quest.detail.name",
                    "fling": True,
                    "bar": GOLD_BORDER,
                    "bar_track": "#44152028",
                    "bar_w": 8,
                    "show_bind": "!totk.quest.detail.has_coord",
                },
            ],
            "widgets": build_quests_page(),
        },
    ]

    if "module" in d:
        d["module"]["build_ids"] = ["6F32C68DD3BC7D77", "277178B7DBA1B6D4"]

    unsupported_overlay = [
        {"type": "rect", "rect": [0, 0, 1240, 1080], "bg": "#F4090F13", "color": GOLD_BORDER, "frame": 2, "need_bind": "!module_ready"},
        {"type": "label", "rect": [620, 390, 1060, 0], "text": "Requires game version 1.2.0 or 1.4.3", "text_scale": 6, "align": "center", "color": GOLD_BORDER, "outline": OUTLINE_COL, "outline_px": 3, "wrap_width": 1060, "need_bind": "!module_ready"},
        {"type": "label", "rect": [620, 490, 1040, 0], "bind_text": "module_error", "text_scale": 3, "align": "center", "color": SUB_TEXT, "wrap_width": 1040, "need_bind": "!module_ready"},
        {"type": "label", "rect": [620, 580, 1040, 0], "text": "Supported: 1.2.0 (6F32C68DD3BC7D77), 1.4.3 (277178B7DBA1B6D4)", "text_scale": 3, "align": "center", "color": ZONAI_TEAL, "wrap_width": 1040, "need_bind": "!module_ready"},
    ]
    for p in d["pages"]:
        p["widgets"].extend(unsupported_overlay)

    # Automatically set wrap_width on bounded labels that use max_lines or scroll
    for p in d["pages"]:
        for w in p["widgets"]:
            if w.get("type") == "label" and ("max_lines" in w or "scroll" in w) and "wrap_width" not in w:
                rw = w.get("rect", [0, 0, 0, 0])[2]
                if rw > 0:
                    w["wrap_width"] = rw

    add_wide_layout(d)
    MF.write_text(json.dumps(d, indent=2, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")

    scales = Counter()
    missing_actions = set()
    for p in d["pages"]:
        for w in p["widgets"]:
            if "text_scale" in w:
                scales[w["text_scale"]] += 1
            for ak in ("on_tap", "on_swipe_left", "on_swipe_right", "on_swipe_up", "on_swipe_down"):
                act = w.get(ak)
                if act and act not in actions:
                    missing_actions.add(act)
    print("Manifest rebuilt! text_scale counts:", sorted(scales.items()))
    print("Total widgets per page:", {p["id"]: len(p["widgets"]) for p in d["pages"]})
    if missing_actions:
        raise RuntimeError(f"Missing actions in manifest.json: {sorted(missing_actions)}")
    print("All actions verified OK!")


if __name__ == "__main__":
    main()
