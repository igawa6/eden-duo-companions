"""Generates the authentic Hades II Nocturnal Grimoire UI (1024x768 for 4.5" 4:3 touchscreens)."""
import hashlib
import json
import os

PKG_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "packages", "HadesII"))
MOD_DIR = os.path.join(PKG_ROOT, "dualscreen", "modules")


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest().upper()


SO_PATH = os.path.join(MOD_DIR, "android-arm64-v8a", "0100A00019DE0000.so")
DLL_PATH = os.path.join(MOD_DIR, "windows-x86_64", "0100A00019DE0000.dll")
ARM64_SHA256 = sha256_file(SO_PATH) if os.path.exists(SO_PATH) else None
WIN64_SHA256 = sha256_file(DLL_PATH) if os.path.exists(DLL_PATH) else None

# Authentic Hades II Crossroads Witchcraft Palette (zero generic neon/purple)
BG_OBSIDIAN = "#FF07090B"
CREAM       = "#FFF5E8C7"  # Primary Supergiant warm parchment ink
JADE        = "#FF7AF2A8"  # Melinoe witchfire emerald
MOON_TEAL   = "#FF8EEAE4"  # Lunar silver-teal (Magick / Selene)
BRONZE_GOLD = "#FFEBB85E"  # Burnished Olympian gold / slot activation
CRIMSON     = "#FFFF5E76"  # Lifeblood Vita / Hearts
SAGE_MUTED  = "#FFAEBDB6"  # Readable weathered stone secondary text
OUTLINE_INK = "#EE050709"  # Crisp dark stroke around game font glyphs
SCRIM_DARK  = "#BC080B0E"
SCRIM_DEEP  = "#D8090C10"
BAR_BG_HP   = "#CC2A0E16"
BAR_BG_MP   = "#CC0E222B"
NONE        = "#00000000"


def tex(name):
    return f"module:hades2:tex:{name}"


# Pre-verified 10-frame Hades II flipbook loops (steady bounding boxes, cached in VRAM)
SEL_FX_FRAMES = [
    tex(rf"GUI\Shell\MainMenuSelectorBacking\MainMenuSelectorBacking{k:04d}")
    for k in (1, 4, 7, 10, 13, 16, 19, 22, 25, 28)
]
SLOT_FX_FRAMES = [
    tex(rf"GUI\Screens\Inventory\InventoryScreenSlotLoop\InventoryScreen_Slot_Loop{k:04d}")
    for k in (1, 4, 7, 10, 13, 16, 19, 22, 25, 28)
]
MEL_FX_FRAMES = [
    tex(rf"GUI\Screens\BoonSelect\BoonSelectMelFxLoop\BoonSelectMelFxLoop{k:04d}")
    for k in (1, 4, 7, 10, 13, 16, 19, 22, 25, 28)
]
HEX_FX_FRAMES = [
    tex(rf"GUI\HUD\HexReadyLoop\HexReadyLoop{k:04d}")
    for k in (6, 11, 16, 21, 26, 31, 36, 41, 46, 51)
]
MOON_PHASES = [tex(rf"GUI\Screens\MoonPhases\MoonPhase{k}") for k in range(1, 9)]


def rect(x, y, w, h, bg, color=NONE, need=None, pill=False, frame=2, pulse=False, anim=None,
         swipe_l=None, swipe_r=None):
    r = {"type": "rect", "rect": [x, y, w, h], "bg": bg, "color": color, "frame": frame}
    if pill:
        r["pill"] = True
    if pulse:
        r["pulse"] = True
    if need:
        r["need_bind"] = need
    if anim:
        r["anim"] = anim
    if swipe_l:
        r["on_swipe_left"] = swipe_l
    if swipe_r:
        r["on_swipe_right"] = swipe_r
    return r


def img(x, y, w, h, src=None, bind=None, need=None, tint=None, spin=0.0,
        y_bind=None, y_scale=0.01, scale_bind=None, src_names=None, num_bind=None,
        flip_x=False, flip_y=False, pan_zoom=False, min_zoom=1.0, max_zoom=3.5, anim=None):
    w_ = {"type": "image", "rect": [x, y, w, h]}
    if src_names and num_bind:
        w_["bind"] = num_bind
        w_["src_names"] = src_names
    elif bind:
        w_["src_bind"] = bind
    elif src:
        w_["src"] = src
    if need:
        w_["need_bind"] = need
    if tint:
        w_["tint"] = tint
    if spin != 0.0:
        w_["spin"] = spin
    if y_bind:
        w_["y_bind"] = y_bind
        w_["y_scale"] = y_scale
    if scale_bind:
        w_["scale_bind"] = scale_bind
    if flip_x:
        w_["flip_x"] = True
    if flip_y:
        w_["flip_y"] = True
    if pan_zoom:
        w_["pan_zoom"] = True
        w_["min_zoom"] = min_zoom
        w_["max_zoom"] = max_zoom
    if anim:
        w_["anim"] = anim
    return w_


def label(x, y, text="", color=CREAM, scale=4, align="left", bind=None, need=None,
          wrap=0, max_lines=0, fit=False, min_scale=3, outline=2, anim=None):
    w = {
        "type": "label",
        "rect": [x, y, 0, 0],
        "color": color,
        "text_scale": scale,
        "text_outline": OUTLINE_INK,
        "text_outline_px": outline,
    }
    if align != "left":
        w["align"] = align
    if bind:
        w["bind_text"] = bind
    else:
        w["text"] = text
    if wrap > 0:
        w["wrap_width"] = wrap
    if max_lines > 0:
        w["max_lines"] = max_lines
    if fit:
        w["fit_text"] = True
        w["text_min_scale"] = min_scale
        if wrap <= 0:
            w["wrap_width"] = 360
    if need:
        w["need_bind"] = need
    if anim:
        w["anim"] = anim
    return w


def value(x, y, bind, color=CREAM, scale=5, align="left", suffix=None, max_bind=None,
          need=None, group=False, outline=2, anim=None):
    w = {
        "type": "value",
        "rect": [x, y, 0, 0],
        "bind": bind,
        "color": color,
        "text_scale": scale,
        "text_outline": OUTLINE_INK,
        "text_outline_px": outline,
    }
    if align != "left":
        w["align"] = align
    if suffix:
        w["suffix"] = suffix
    if max_bind:
        w["max_bind"] = max_bind
        w["max_sep"] = " / "
    if need:
        w["need_bind"] = need
    if group:
        w["group"] = True
    if anim:
        w["anim"] = anim
    return w


def tap_zone(x, y, w, h, action, need=None, swipe_l=None, swipe_r=None, haptic="light"):
    b = {
        "type": "button",
        "rect": [x, y, w, h],
        "text": "",
        "on_tap": action,
        "bg": NONE,
        "color": NONE,
        "border": 0,
        "text_scale": 1,
        "haptic": haptic,
    }
    if need:
        b["need_bind"] = need
    if swipe_l:
        b["on_swipe_left"] = swipe_l
    if swipe_r:
        b["on_swipe_right"] = swipe_r
    return b


def game_btn(x, y, w, h, text, action, active=False, icon_src=None, need=None, scale=4, label_bind=None):
    bg_tex = tex(r"GUI\Screens\Narration-In\ChoiceBox_MouseOver01") if active else tex(r"GUI\Screens\Narration-In\ChoiceBox_01")
    col = JADE if active else CREAM
    out = [img(x, y, w, h, src=bg_tex, need=need)]
    if active:
        out.append(img(x + 8, y + 6, w - 16, h - 12, src_names=SEL_FX_FRAMES, num_bind="anim.sel_fx",
                       tint="#887AF2A8", need=need))
    tx = x + w // 2
    wrap_w = w - 24
    align = "center"
    if icon_src:
        isz = min(36, h - 18)
        out.append(img(x + 16, y + (h - isz) // 2, isz, isz, src=icon_src, need=need))
        tx = x + 22 + isz + (w - 28 - isz) // 2
        wrap_w = w - 34 - isz
    ty = y + (h - scale * 5) // 2 - 1
    out.append(label(tx, ty, text, col, scale, align, bind=label_bind, need=need,
                     fit=bool(label_bind), min_scale=2, wrap=wrap_w if label_bind else None,
                     max_lines=1 if label_bind else None))
    out.append(tap_zone(x, y, w, h, action, need=need, haptic="click"))
    return out


def scroll_region(sid, x, y, w, h, count_bind, row_h, cols=1, pad=10, reset_bind=None):
    r = {
        "id": sid,
        "rect": [x, y, w, h],
        "count_bind": count_bind,
        "row_h": row_h,
        "cols": cols,
        "pad": pad,
        "fling": True,
        "bar": "#BB7AF2A8",
        "bar_track": "#28FFFFFF",
        "bar_w": 6,
    }
    if reset_bind:
        r["reset_bind"] = reset_bind
    return r


def repeat_widgets(widgets, sid, count_bind, max_n, row_h, cols=1, dx=0):
    out = []
    for w in widgets:
        wc = dict(w)
        wc["scroll"] = sid
        wc["repeat"] = max_n
        wc["repeat_bind"] = count_bind
        if cols > 1:
            wc["repeat_cols"] = cols
            wc["repeat_dx"] = dx
            wc["repeat_row_dy"] = row_h
        else:
            wc["repeat_dy"] = row_h
        out.append(wc)
    return out


def panel(x, y, w, h, border="#66EBB85E", need=None):
    """Clean Hades II dark obsidian panel with crisp 2px gilded border (zero thorny overflow)."""
    return rect(x, y, w, h, "#D2080C10", border, need=need, frame=2)


MAIN_DOCK = [
    ("run",      "Nuit",      "go_run",    tex(r"GUI\Screens\Codex\Icon-Unseen"),        "ui.dock_run"),
    ("boons",    "Bienfaits", "go_boons",  tex(r"GUI\Screens\Codex\Icon-Olympian"),      "ui.dock_boons"),
    ("altar",    "Autel",     "go_arcana", tex(r"GUI\Screens\Inventory\Icon-Inventory"), "ui.dock_altar"),
    ("grimoire", "Grimoire",  "go_codex",  tex(r"GUI\Screens\Inventory\Icon-Log"),       "ui.dock_grimoire"),
]


def hades_shell(active_dock, title, backdrop="shrine", spin_circle=True, title_bind=None):
    w = []
    # 1. Clean Box-Free Authentic Hades II Painted Backdrop
    w.append(img(0, 0, 1024, 704, src=tex(r"GUI\Screens\Codex\Codex_BoonInfoBack"), tint="#E6FFFFFF"))
    if backdrop == "spell":
        w.append(img(116, 44, 792, 650, src=tex(r"GUI\Screens\SpellScreen\SpellScreenBG"), tint="#75FFFFFF"))
    elif backdrop == "altar":
        w.append(img(0, 0, 1024, 704, src=tex(r"GUI\Screens\LevelUpBackgroundSplatter"), tint="#447AF2A8"))

    w.append(img(0, 0, 1024, 340, src=tex(r"GUI\Screens\BoonSelect\BoonBG_TopGradient"), tint="#CCFFFFFF"))

    # Slowly spinning Nocturnal Witchcraft Seal in background
    if spin_circle:
        w.append(img(192, 46, 640, 640, src=tex(r"GUI\Screens\BoonSelect\BoonBG_Circle_01"),
                     tint="#287AF2A8", spin=2.4))

    # 2. Top Ornate Hades II Header Banner (y = 0..64)
    w += [
        img(6, 2, 520, 62, src=tex(r"GUI\HUD\TraitTrayHeader")),
        img(76, 12, 310, 42, src_names=SEL_FX_FRAMES, num_bind="anim.sel_fx", tint="#B8FFFFFF"),
        img(18, 7, 48, 48, src_names=MOON_PHASES, num_bind="anim.moon_idx",
            y_bind="anim.bob_y", y_scale=0.006),
        label(86, 19, title, CREAM, 5, bind=title_bind, fit=True, min_scale=3, wrap=396, max_lines=1),

        # Live Mini-Status Strip: Vita + Refus de la Mort + Magie + Oboles (Ossements retired)
        img(534, 8, 478, 50, src=tex(r"GUI\HUD\ObjectiveBG")),
        img(544, 19, 24, 24, src=tex(r"GUI\Icons\Life"), scale_bind="anim.pulse"),
        value(572, 22, "run.health", CRIMSON, 3, max_bind="run.health_max", need="run.health_max"),
        img(668, 19, 24, 24, src=tex(r"GUI\HUD\HealthBar_1up")),
        value(696, 22, "run.last_stands", "#FFB84D", 3),
        img(734, 19, 24, 24, src=tex(r"GUI\Icons\Mana")),
        value(762, 22, "run.magic", MOON_TEAL, 3, max_bind="run.magic_max", need="run.magic_max"),
        img(884, 19, 24, 24, src=tex(r"GUI\Icons\Currency_Big")),
        value(912, 22, "run.obols", BRONZE_GOLD, 3, need="run.obols", group=True),
    ]

    # 3. Thumb-Friendly 4-Button Bottom Touchscreen Dock (y = 696..764, height 68px)
    w.append(rect(0, 692, 1024, 76, "#E806080A", "#55EBB85E", frame=1))
    for idx, (tid, tlabel, tact, ticon, tbind) in enumerate(MAIN_DOCK):
        bx = 16 + idx * 250
        by = 696
        bw = 242
        bh = 66
        is_act = (tid == active_dock)
        if is_act:
            w.append(img(bx, by - 2, bw, bh + 4, src=tex(r"GUI\Screens\Narration-In\ChoiceBox_MouseOver01")))
            w.append(img(bx + 10, by + 8, bw - 20, bh - 16, src_names=SEL_FX_FRAMES,
                         num_bind="anim.sel_fx", tint="#A07AF2A8"))
            w.append(img(bx + 18, by + 13, 38, 38, src=tex(r"GUI\Shell\MainMenuSelectorIcon"),
                         scale_bind="anim.pulse"))
            w.append(label(bx + 64, by + 22, tlabel, JADE, 4, bind=tbind, fit=True, min_scale=2, wrap=164, max_lines=1))
        else:
            w.append(img(bx, by, bw, bh, src=tex(r"GUI\Screens\Narration-In\ChoiceBox_01"), tint="#D8FFFFFF"))
            w.append(img(bx + 20, by + 14, 36, 36, src=ticon))
            w.append(label(bx + 66, by + 22, tlabel, CREAM, 4, bind=tbind, fit=True, min_scale=2, wrap=162, max_lines=1))
        w.append(tap_zone(bx, by, bw, bh, tact, haptic="click"))
    return w


def section_tabs(tabs, active_id, y=68, tab_w=172):
    out = []
    for idx, tab in enumerate(tabs):
        tid, tlabel, tact, ticon = tab[0], tab[1], tab[2], tab[3]
        tbind = tab[4] if len(tab) > 4 else None
        x = 14 + idx * (tab_w + 8)
        is_act = (tid == active_id)
        if is_act:
            out.append(img(x, y, tab_w, 58, src=tex(r"GUI\HUD\TraitTrayTabHighlight")))
            out.append(img(x + 10, y + 10, tab_w - 20, 38, src_names=SEL_FX_FRAMES,
                           num_bind="anim.sel_fx", tint="#807AF2A8"))
            if ticon:
                out.append(img(x + 14, y + 13, 32, 32, src=ticon))
                out.append(label(x + 50, y + 20, tlabel, JADE, 4, bind=tbind, fit=True, min_scale=2, wrap=tab_w - 64, max_lines=1))
            else:
                out.append(label(x + tab_w // 2, y + 20, tlabel, JADE, 4, "center", bind=tbind, fit=True, min_scale=2, wrap=tab_w - 24, max_lines=1))
        else:
            out.append(img(x, y + 3, tab_w, 54, src=tex(r"GUI\HUD\TraitTrayTab"), tint="#C8FFFFFF"))
            if ticon:
                out.append(img(x + 14, y + 15, 30, 30, src=ticon, tint="#CCFFFFFF"))
                out.append(label(x + 48, y + 21, tlabel, SAGE_MUTED, 4, bind=tbind, fit=True, min_scale=2, wrap=tab_w - 62, max_lines=1))
            else:
                out.append(label(x + tab_w // 2, y + 21, tlabel, SAGE_MUTED, 4, "center", bind=tbind, fit=True, min_scale=2, wrap=tab_w - 24, max_lines=1))
        out.append(tap_zone(x, y, tab_w, 58, tact, haptic="click"))
    return out


pages = []

# ==============================================================================
# 0. VERIFICATION DE VERSION & COMPATIBILITE (AFFICHEE AVANT CHARGEMENT PARTIE)
# ==============================================================================
w_boot = [
    img(0, 0, 1024, 768, src=tex(r"GUI\Screens\Codex\Codex_BoonInfoBack"), tint="#E6FFFFFF"),
    img(0, 0, 1024, 340, src=tex(r"GUI\Screens\BoonSelect\BoonBG_TopGradient"), tint="#CCFFFFFF"),
    img(192, 64, 640, 640, src=tex(r"GUI\Screens\BoonSelect\BoonBG_Circle_01"), tint="#307AF2A8", spin=2.2),

    # Top Title Banner
    panel(42, 34, 940, 118),
    img(68, 56, 72, 72, src_names=MOON_PHASES, num_bind="anim.moon_idx", y_bind="anim.bob_y", y_scale=0.008),
    label(158, 56, "Hades II - Nocturnal Grimoire", CREAM, 5, fit=True, min_scale=3, wrap=620, max_lines=1),
    label(158, 102, "Verification de version et compatibilite du compagnon", MOON_TEAL, 3,
          bind="ui.boot_subtitle", fit=True, min_scale=2, wrap=660, max_lines=1),
    label(956, 62, "OK", JADE, 5, "right", need="boot.lua_ok"),

    # Diagnostic Checklist Panel
    panel(42, 170, 940, 444),

    # Row 1: Game Build ID
    img(66, 192, 892, 74, src=tex(r"GUI\HUD\ObjectiveBG")),
    img(84, 211, 36, 36, src=tex(r"GUI\Screens\Codex\Icon-Unseen")),
    label(134, 202, "Version du Jeu (Build ID)", BRONZE_GOLD, 3, bind="ui.boot_build_lbl",
          fit=True, min_scale=2, wrap=600, max_lines=1),
    label(134, 232, "Verification...", CREAM, 4, bind="boot.build_label",
          fit=True, min_scale=2, wrap=640, max_lines=1),
    label(936, 218, "COMPATIBLE", JADE, 3, "right", bind="ui.boot_compat", need="boot.lua_ok",
          fit=True, min_scale=2, wrap=180, max_lines=1),

    # Row 2: Companion Version
    img(66, 276, 892, 74, src=tex(r"GUI\HUD\ObjectiveBG")),
    img(84, 295, 36, 36, src=tex(r"GUI\Screens\Codex\Icon-Olympian")),
    label(134, 286, "Module Compagnon & ABI", BRONZE_GOLD, 3, bind="ui.boot_mod_lbl",
          fit=True, min_scale=2, wrap=600, max_lines=1),
    label(134, 316, "v0.2.0  (ABI v1  -  Runtime 25)", CREAM, 4, bind="boot.mod_version",
          fit=True, min_scale=2, wrap=690, max_lines=1),
    label(936, 302, "OK", JADE, 3, "right"),

    # Row 3: Lua VM & RomFS Catalog
    img(66, 360, 892, 74, src=tex(r"GUI\HUD\ObjectiveBG")),
    img(84, 379, 36, 36, src=tex(r"GUI\Screens\Inventory\Icon-Log")),
    label(134, 370, "Extraction RomFS (Assets, Police & Textes)", BRONZE_GOLD, 3, bind="ui.boot_romfs_lbl",
          fit=True, min_scale=2, wrap=640, max_lines=1),
    label(134, 400, "Chargement des textes RomFS...", CREAM, 4, bind="boot.lang_status",
          fit=True, min_scale=2, wrap=690, max_lines=1),
    label(936, 386, "OK", JADE, 3, "right", need="boot.romfs_ok"),

    # Row 4: RomFS Lua Bridge
    img(66, 444, 892, 74, src=tex(r"GUI\HUD\ObjectiveBG")),
    img(84, 463, 36, 36, src=tex(r"GUI\Screens\CriticalItemShop\Icon-Incantations")),
    label(134, 454, "Pont Lua RomFS (HadesII-DSMod-Bridge)", BRONZE_GOLD, 3, bind="ui.boot_bridge_lbl",
          fit=True, min_scale=2, wrap=640, max_lines=1),
    label(134, 484, "Mode Lecture Seule (Pont optionnel)", CREAM, 4, bind="boot.bridge_status",
          fit=True, min_scale=2, wrap=690, max_lines=1),
    label(936, 470, "ACTIF", JADE, 3, "right", bind="ui.boot_active", need="boot.bridge_ok",
          fit=True, min_scale=2, wrap=160, max_lines=1),

    # Row 5: Live Save / Run Status
    img(66, 528, 892, 68, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Rare")),
    label(512, 550, "En attente du chargement de votre partie...", JADE, 4, "center",
          bind="boot.save_status", fit=True, min_scale=2, wrap=850, max_lines=1),

    # Manual open button
    *game_btn(312, 640, 400, 68, "Ouvrir le Compagnon >", "go_run", active=True,
              icon_src=tex(r"GUI\Shell\MainMenuSelectorIcon"), label_bind="ui.boot_open_btn"),
]
pages.append({"id": "boot", "title": "VERIFICATION", "widgets": w_boot})

# ==============================================================================
# 1. NUIT EN COURS (RUN DASHBOARD)
# ==============================================================================
w_run = hades_shell("run", "Nuit en Cours", title_bind="ui.title_run", backdrop="shrine", spin_circle=True)
w_run += [
    # Left Panel: x=14..526 (w=512), inner cards x=28..512 (w=484)
    panel(14, 72, 512, 610),

    # Vita Plaque + Magie Plaque
    img(28, 86, 484, 60, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Heroic")),
    img(46, 98, 32, 32, src=tex(r"GUI\Icons\Life"), scale_bind="anim.pulse"),
    label(88, 96, "Vita", CREAM, 4, bind="ui.life", fit=True, min_scale=2, wrap=180, max_lines=1),
    value(492, 94, "run.health", CRIMSON, 4, "right", max_bind="run.health_max", need="run.health_max"),
    {"type": "bar", "rect": [88, 124, 404, 11], "bind": "run.health", "max_bind": "run.health_max",
     "color": CRIMSON, "bg": BAR_BG_HP, "need_bind": "run.health_max"},

    img(28, 152, 484, 60, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Rare")),
    img(46, 164, 32, 32, src=tex(r"GUI\Icons\Mana")),
    label(88, 162, "Magie", CREAM, 4, bind="ui.magic", fit=True, min_scale=2, wrap=102, max_lines=1),
    label(196, 165, "", "#E898FF", 3, bind="run.magic_primed_txt", need="run.magic_primed",
          fit=True, min_scale=2, wrap=184, max_lines=1),
    value(492, 160, "run.magic", MOON_TEAL, 4, "right", max_bind="run.magic_max", need="run.magic_max"),
    {"type": "bar", "rect": [88, 190, 404, 11], "bind": "run.magic", "max_bind": "run.magic_max",
     "color": MOON_TEAL, "bg": BAR_BG_MP, "need_bind": "run.magic_max"},

    # Nocturnal Arms & Aspect Plaque (compact 96px)
    img(28, 216, 484, 96, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Duo")),
    img(42, 222, 66, 84, bind="run.weapon_icon", y_bind="anim.bob_y", y_scale=0.008),
    label(122, 224, "Arme Nocturne", BRONZE_GOLD, 3, bind="ui.weapon_lbl", fit=True, min_scale=2, wrap=372, max_lines=1),
    label(122, 248, "", CREAM, 4, bind="run.weapon", fit=True, min_scale=2, wrap=372, max_lines=1),
    label(122, 280, "", JADE, 3, bind="run.aspect", fit=True, min_scale=2, wrap=372, max_lines=1),

    # Biome / Chrono (left) + Compact Selene Hex Icon Pill (right -> opens Hex & Talents!)
    img(28, 318, 260, 62, src=tex(r"GUI\HUD\ObjectiveBG")),
    img(38, 330, 34, 34, src=tex(r"GUI\BiomeMap\BiomeMap_Moon_01"), y_bind="anim.bob_alt", y_scale=0.006),
    label(78, 326, "", JADE, 3, bind="run.biome", fit=True, min_scale=2, wrap=134, max_lines=1),
    label(78, 352, "", BRONZE_GOLD, 3, bind="run.time_text", fit=True, min_scale=2, wrap=110, max_lines=1),
    img(218, 324, 20, 20, src=tex(r"GUI\Icons\ShrinePoint_HUD")),
    value(244, 323, "run.warmth", BRONZE_GOLD, 3, need="run.warmth"),
    img(218, 350, 20, 20, src=tex(r"GUI\Icons\Elite_Badge_02")),
    value(244, 349, "run.enemies_left", CRIMSON, 3, need="run.enemies_left"),

    img(294, 318, 218, 62, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Epic")),
    img(302, 327, 44, 44, src_names=HEX_FX_FRAMES, num_bind="anim.hex_fx"),
    img(307, 332, 34, 34, src=tex(r"GUI\Screens\BoonIcons\Selene_27")),
    label(352, 324, "", CREAM, 3, bind="run.spell", fit=True, min_scale=2, wrap=148, max_lines=1),
    label(352, 350, "Selene & Talents >", MOON_TEAL, 3, bind="ui.selene_talents", fit=True, min_scale=2, wrap=148, max_lines=1),
    tap_zone(294, 318, 218, 62, "go_hex_detail", haptic="click"),

    # Current Room God / Character Strip (full width 484px)
    img(28, 386, 484, 58, src=tex(r"GUI\HUD\ObjectiveBG"), need="path.actor_on"),
    img(36, 388, 54, 54, bind="path.actor_icon", need="path.actor_on"),
    label(98, 390, "En salle :", SAGE_MUTED, 3, bind="ui.in_room", need="path.actor_on",
          fit=True, min_scale=2, wrap=126, max_lines=1),
    label(232, 390, "", MOON_TEAL, 3, bind="path.actor_sub", need="path.actor_on",
          fit=True, min_scale=2, wrap=268, max_lines=1),
    label(98, 414, "", CREAM, 4, bind="path.actor_name", need="path.actor_on",
          fit=True, min_scale=2, wrap=398, max_lines=1),

    # ALL Room Bonuses Grid (up to 4 bonuses showing Dispo vs Recupere!)
    img(28, 450, 484, 126, src="module:hades2:scrim"),
    label(40, 453, "Bonus de la salle :", BRONZE_GOLD, 3, bind="ui.room_bonuses",
          fit=True, min_scale=2, wrap=460, max_lines=1),
    label(270, 508, "Aucun bonus dans cette salle", SAGE_MUTED, 3, "center", bind="ui.no_bonuses",
          need="!path.bonuses.count", fit=True, min_scale=2, wrap=460, max_lines=1),
]
for bi in range(4):
    bc, br = bi % 2, bi // 2
    bx = 34 + bc * 238
    by = 478 + br * 48
    w_run += [
        # Available bonus (full brightness)
        img(bx, by, 232, 46, src=tex(r"GUI\HUD\ObjectiveBG"), need=f"path.bonuses.{bi}.avail"),
        img(bx + 6, by + 5, 36, 36, bind=f"path.bonuses.{bi}.icon", need=f"path.bonuses.{bi}.avail"),
        label(bx + 46, by + 3, "", CREAM, 3, bind=f"path.bonuses.{bi}.name", need=f"path.bonuses.{bi}.avail",
              fit=True, min_scale=2, wrap=178, max_lines=1),
        label(bx + 46, by + 24, "Dispo", BRONZE_GOLD, 3, bind="ui.avail", need=f"path.bonuses.{bi}.avail",
              fit=True, min_scale=2, wrap=178, max_lines=1),
        # Collected bonus (visibly greyed out / dimmed)
        img(bx, by, 232, 46, src=tex(r"GUI\HUD\ObjectiveBG"), tint="#48FFFFFF", need=f"path.bonuses.{bi}.done"),
        img(bx + 6, by + 5, 36, 36, bind=f"path.bonuses.{bi}.icon", tint="#48FFFFFF", need=f"path.bonuses.{bi}.done"),
        label(bx + 46, by + 3, "", SAGE_MUTED, 3, bind=f"path.bonuses.{bi}.name", need=f"path.bonuses.{bi}.done",
              fit=True, min_scale=2, wrap=178, max_lines=1),
        label(bx + 46, by + 24, "Recupere", SAGE_MUTED, 3, bind="ui.collected", need=f"path.bonuses.{bi}.done",
              fit=True, min_scale=2, wrap=178, max_lines=1),
    ]
w_run += [

    # Option 3: Live Biome Progress Bar + Last 6 Room Reward Icons (hidden during Boon Choice overlay)
    img(28, 582, 484, 58, src=tex(r"GUI\HUD\ObjectiveBG"), need="!choice.on"),
    label(42, 588, "Croisee", BRONZE_GOLD, 3, bind="path.biome_progress", need="path.biome_on",
          fit=True, min_scale=2, wrap=184, max_lines=1),
    label(42, 600, "A la Croisee", SAGE_MUTED, 3, bind="ui.at_crossroads", need="!path.biome_on",
          fit=True, min_scale=2, wrap=200, max_lines=1),
    {"type": "bar", "rect": [42, 616, 206, 14], "bind": "path.biome_cur", "max_bind": "path.biome_max",
     "color": JADE, "bg": BAR_BG_MP, "need_bind": "path.biome_on"},
    label(258, 588, "", JADE, 3, bind="path.boss_hint", need="path.biome_on",
          fit=True, min_scale=2, wrap=242, max_lines=1),
]
for hi in range(6):
    hx = 262 + hi * 40
    w_run += [
        img(hx, 608, 30, 30, bind=f"path.hist.{hi}.icon", need=f"path.hist.{hi}.on"),
    ]
w_run += [

    # Option 1: Live Boon Choice Helper Alert Banner (appears when UpgradeChoice screen is open)
    img(28, 582, 484, 58, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Duo"), need="choice.on"),
    img(40, 591, 40, 40, bind="choice.god_icon", need="choice.on"),
    label(90, 600, "", JADE, 3, bind="choice.banner", need="choice.on",
          fit=True, min_scale=2, wrap=410, max_lines=1),
    tap_zone(28, 582, 484, 58, "go_choice", need="choice.on", haptic="click"),

    # Right Panel: x=538..1010 (w=472), inner cards x=552..996 (w=444)
    panel(538, 72, 472, 610),
    img(666, 112, 216, 216, src=tex(r"Screens\UpgradeChoice\Medallion_01"), tint="#20EBB85E", spin=-3.5),

    # Keepsake Showcase (tappable -> Keepsake Evolution & Detail Screen)
    img(552, 86, 444, 112, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Heroic")),
    img(568, 98, 80, 86, src=tex(r"GUI\Screens\AwardMenu\Equipped")),
    img(578, 108, 60, 60, bind="stuff.keepsake_icon"),
    label(660, 100, "Souvenir Equipe", BRONZE_GOLD, 3, bind="ui.keepsake_lbl", fit=True, min_scale=2, wrap=314, max_lines=1),
    label(660, 126, "", CREAM, 4, bind="stuff.keepsake", fit=True, min_scale=2, wrap=314, max_lines=1),
    label(660, 162, "", JADE, 3, bind="stuff.keepsake_rank", fit=True, min_scale=2, wrap=204, max_lines=1),
    label(972, 162, "Detail >", MOON_TEAL, 3, "right", bind="ui.detail", fit=True, min_scale=2, wrap=100, max_lines=1),
    tap_zone(552, 86, 444, 112, "go_keepsake", haptic="click"),

    # Familiar & Linked Tool Showcase
    img(552, 204, 444, 112, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Rare")),
    img(572, 220, 74, 74, bind="stuff.familiar_icon", y_bind="anim.bob_alt", y_scale=0.007),
    label(660, 218, "Familier & Outil", MOON_TEAL, 3, bind="ui.familiar_lbl", fit=True, min_scale=2, wrap=314, max_lines=1),
    label(660, 246, "", CREAM, 4, bind="stuff.familiar", fit=True, min_scale=2, wrap=314, max_lines=1),
    img(660, 278, 26, 26, bind="stuff.tool_icon"),
    label(694, 282, "", JADE, 3, bind="stuff.tool", fit=True, min_scale=2, wrap=276, max_lines=1),

    # Live Exit Doors in remaining right-panel space
    img(552, 322, 444, 346, src="module:hades2:scrim"),
    img(552, 322, 444, 44, src=tex(r"GUI\HUD\Badges\NamePlate01"), need="!run.boss_on"),
    label(602, 333, "Portes de Sortie", BRONZE_GOLD, 4, bind="ui.doors_lbl", need="!run.boss_on",
          fit=True, min_scale=2, wrap=260, max_lines=1),
    value(934, 331, "path.doors.count", JADE, 4, "right", need="path.doors.count"),
    label(774, 504, "Aucune porte active", SAGE_MUTED, 3, "center", bind="ui.no_doors", need="!path.doors.count",
          fit=True, min_scale=2, wrap=410, max_lines=1),
]
w_run += repeat_widgets([
    img(560, 374, 428, 96, src=tex(r"GUI\Screens\SpellScreen\SpellScreenSlotHighlight"), need="path.doors.{i}.on"),
    img(560, 374, 96, 96, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx", need="path.doors.{i}.on"),
    img(560, 374, 96, 96, bind="path.doors.{i}.icon", need="path.doors.{i}.on"),
    label(664, 396, "", CREAM, 4, bind="path.doors.{i}.name", need="path.doors.{i}.on",
          fit=True, min_scale=2, wrap=230, max_lines=1),
    # Option 4: DUO! badge on God Exit Doors when a Duo is currently ready with this God
    img(902, 384, 78, 32, src=tex(r"GUI\HUD\PrimaryBoons\TraitLevelBacking_Alt01"), need="path.doors.{i}.duo_on"),
    label(941, 391, "", JADE, 3, "center", bind="path.doors.{i}.duo_badge", need="path.doors.{i}.duo_on"),
    label(664, 430, "", MOON_TEAL, 3, bind="path.doors.{i}.room", need="path.doors.{i}.on",
          fit=True, min_scale=2, wrap=310, max_lines=1),
], "doors_scroll", "path.doors.count", 8, 102)
w_run += [
    # Live Boss HP / Phase / Armor Plaque (appears over empty Exit Doors during Boss fights)
    img(548, 322, 452, 114, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Heroic"), need="run.boss_on"),
    img(560, 342, 62, 62, src=tex(r"GUI\Icons\Boss"), need="run.boss_on", scale_bind="anim.pulse"),
    label(632, 336, "", CRIMSON, 4, bind="run.boss_name", need="run.boss_on",
          fit=True, min_scale=2, wrap=210, max_lines=1),
    label(986, 338, "", BRONZE_GOLD, 3, "right", bind="run.boss_phase", need="run.boss_on",
          fit=True, min_scale=2, wrap=140, max_lines=1),
    value(986, 368, "run.boss_hp", CREAM, 3, "right", max_bind="run.boss_hp_max", need="run.boss_on"),
    {"type": "bar", "rect": [632, 396, 354, 16], "bind": "run.boss_hp", "max_bind": "run.boss_hp_max",
     "color": CRIMSON, "bg": BAR_BG_HP, "need_bind": "run.boss_on"},

    # Live Pinned Recipe Ready Alert (tappable -> Recettes Epinglees)
    img(28, 644, 484, 34, src=tex(r"GUI\HUD\ObjectiveBG"), need="pins.ready_count"),
    label(270, 651, "", JADE, 3, "center", bind="pins.ready_txt", need="pins.ready_count",
          fit=True, min_scale=2, wrap=450, max_lines=1),
    tap_zone(28, 644, 484, 34, "go_pins", need="pins.ready_count", haptic="click"),

    # Live Chaos Curse Banner (appears on Nuit whenever a Chaos Curse is active)
    img(548, 566, 452, 108, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Epic"), need="run.chaos_on"),
    img(560, 586, 68, 68, bind="run.chaos_icon", need="run.chaos_on", y_bind="anim.bob_y", y_scale=0.005),
    label(638, 578, "", "#E898FF", 3, bind="run.chaos_name", need="run.chaos_on",
          fit=True, min_scale=2, wrap=210, max_lines=1),
    label(986, 578, "", CRIMSON, 3, "right", bind="run.chaos_rem", need="run.chaos_on",
          fit=True, min_scale=2, wrap=136, max_lines=1),
    label(638, 602, "", CREAM, 3, bind="run.chaos_desc", need="run.chaos_on",
          fit=True, min_scale=2, wrap=346, max_lines=2),
    label(638, 646, "", JADE, 3, bind="run.chaos_reward", need="run.chaos_on",
          fit=True, min_scale=2, wrap=346, max_lines=1),
]
pages.append({
    "id": "run",
    "title": "NUIT",
    "scrolls": [scroll_region("doors_scroll", 558, 372, 432, 290, "path.doors.count", 102, cols=1)],
    "widgets": w_run,
})

# 1b. MALEFICE DE SELENE & AMELIORATIONS (TALENTS DEBLOQUES)
w_hex = hades_shell("run", "Malefice de Selene", title_bind="ui.title_hex", backdrop="spell", spin_circle=True)
w_hex += [
    panel(24, 78, 976, 530),
    img(48, 98, 928, 114, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Epic")),
    img(62, 108, 92, 92, src_names=HEX_FX_FRAMES, num_bind="anim.hex_fx"),
    img(78, 124, 60, 60, src=tex(r"GUI\Screens\BoonIcons\Selene_27")),
    label(168, 110, "Malefice de Selene", MOON_TEAL, 3, bind="ui.hex_lbl", fit=True, min_scale=2, wrap=660, max_lines=1),
    label(168, 138, "-", CREAM, 5, bind="hex.name", fit=True, min_scale=3, wrap=660, max_lines=1),
    img(874, 128, 80, 50, src=tex(r"GUI\HUD\PrimaryBoons\TraitLevelBacking_Alt01"), need="run.spell_charge"),
    value(914, 141, "run.spell_charge", BRONZE_GOLD, 4, "center", need="run.spell_charge"),

    img(48, 220, 928, 92, src="module:hades2:scrim", need="hex.on"),
    label(68, 234, "", CREAM, 3, bind="hex.desc", need="hex.on", wrap=888, max_lines=3),

    label(56, 322, "Ameliorations / Talents debloques :", BRONZE_GOLD, 4, bind="ui.hex_talents_lbl",
          fit=True, min_scale=2, wrap=800, max_lines=1),
    value(964, 320, "hex.talents.count", JADE, 4, "right", need="hex.talents.count"),
    label(512, 466, "Aucune amelioration de Selene debloquee", SAGE_MUTED, 3, "center",
          bind="ui.no_hex_talents", need="!hex.talents.count", fit=True, min_scale=2, wrap=860, max_lines=1),
]
w_hex += repeat_widgets([
    img(48, 358, 456, 80, src=tex(r"GUI\HUD\ObjectiveBG"), need="hex.talents.{i}.on"),
    img(60, 372, 52, 52, bind="hex.talents.{i}.icon", need="hex.talents.{i}.on"),
    label(122, 366, "", CREAM, 3, bind="hex.talents.{i}.name", need="hex.talents.{i}.on",
          fit=True, min_scale=2, wrap=368, max_lines=1),
    label(122, 394, "", MOON_TEAL, 3, bind="hex.talents.{i}.desc", need="hex.talents.{i}.on",
          fit=True, min_scale=2, wrap=368, max_lines=2),
], "hex_scroll", "hex.talents.count", 16, 88, cols=2, dx=472)
w_hex += [
    *game_btn(24, 622, 290, 62, "Retour a la Nuit", "go_run", active=True,
              icon_src=tex(r"GUI\Shell\settings_arrow_left_highlight"), label_bind="ui.back_run"),
]
pages.append({
    "id": "hex_detail",
    "title": "SELENE",
    "scrolls": [scroll_region("hex_scroll", 46, 356, 932, 240, "hex.talents.count", 88, cols=2)],
    "widgets": w_hex,
})

# 1c. AIDE AU CHOIX DE BIENFAIT EN TEMPS REEL (OPTION 1 - RARETE, ELEMENTS, REMPLACEMENT & SYNERGIES)
w_choice = hades_shell("run", "Aide au Choix de Bienfait", title_bind="ui.title_choice", backdrop="spell", spin_circle=True)
w_choice += [
    panel(24, 78, 976, 530),
    img(48, 92, 928, 66, src=tex(r"GUI\HUD\Badges\NamePlate01")),
    img(64, 98, 54, 54, bind="choice.god_icon", need="choice.on"),
    label(130, 111, "Choix :", BRONZE_GOLD, 4, bind="ui.choice_lbl", fit=True, min_scale=2, wrap=126, max_lines=1),
    label(264, 111, "", CREAM, 4, bind="choice.god", need="choice.on",
          fit=True, min_scale=2, wrap=296, max_lines=1),
    # Live 5-Element reminder right in the choice header
    img(574, 111, 26, 26, src=tex(r"GUI\Icons\Element_Earth")),
    value(604, 113, "elem.earth", "#B6E87A", 3),
    img(650, 111, 26, 26, src=tex(r"GUI\Icons\Element_Water")),
    value(680, 113, "elem.water", MOON_TEAL, 3),
    img(726, 111, 26, 26, src=tex(r"GUI\Icons\Element_Air")),
    value(756, 113, "elem.air", "#E8D4FF", 3),
    img(802, 111, 26, 26, src=tex(r"GUI\Icons\Element_Fire")),
    value(832, 113, "elem.fire", "#FF8C5A", 3),
    img(878, 111, 26, 26, src=tex(r"GUI\Icons\Element_Aether")),
    value(908, 113, "elem.aether", BRONZE_GOLD, 3),
    label(512, 340, "Aucun ecran de choix de bienfait ouvert", SAGE_MUTED, 4, "center",
          bind="ui.no_choice", need="!choice.on", fit=True, min_scale=2, wrap=860, max_lines=1),
]
for ci in range(3):
    cy = 168 + ci * 144
    w_choice += [
        img(48, cy, 928, 136, bind=f"choice.{ci}.slot_bg", need=f"choice.{ci}.on"),
        img(64, cy + 24, 86, 86, bind=f"choice.{ci}.icon", need=f"choice.{ci}.on"),
        label(166, cy + 12, "", CREAM, 4, bind=f"choice.{ci}.name", need=f"choice.{ci}.on",
              fit=True, min_scale=2, wrap=390, max_lines=1),
        label(570, cy + 16, "", MOON_TEAL, 3, bind=f"choice.{ci}.slot", need=f"choice.{ci}.on",
              fit=True, min_scale=2, wrap=140, max_lines=1),
        img(720, cy + 14, 24, 24, bind=f"choice.{ci}.elem_icon", need=f"choice.{ci}.elem_on"),
        label(748, cy + 16, "", BRONZE_GOLD, 3, bind=f"choice.{ci}.elem_txt", need=f"choice.{ci}.elem_on",
              fit=True, min_scale=2, wrap=86, max_lines=1),
        label(956, cy + 16, "", BRONZE_GOLD, 3, "right", bind=f"choice.{ci}.rarity", need=f"choice.{ci}.on",
              fit=True, min_scale=2, wrap=120, max_lines=1),
        label(166, cy + 46, "", JADE, 3, bind=f"choice.{ci}.badge", need=f"choice.{ci}.badge_on",
              fit=True, min_scale=2, wrap=470, max_lines=1),
        label(956, cy + 46, "", CRIMSON, 3, "right", bind=f"choice.{ci}.replace_txt", need=f"choice.{ci}.replace_on",
              fit=True, min_scale=2, wrap=300, max_lines=1),
        label(166, cy + 74, "", CREAM, 3, bind=f"choice.{ci}.desc", need=f"choice.{ci}.on",
              fit=True, min_scale=2, wrap=786, max_lines=2),
    ]
w_choice += [
    *game_btn(24, 622, 290, 62, "Retour a la Nuit", "go_run", active=True,
              icon_src=tex(r"GUI\Shell\settings_arrow_left_highlight"), label_bind="ui.back_run"),
]
pages.append({
    "id": "choice",
    "title": "CHOIX",
    "widgets": w_choice,
})

# ==============================================================================
# 2. BIENFAITS DE L'OLYMPE (4 AUTHENTIC RARITY PLAQUES + LIVE DETAIL + DUOS)
# ==============================================================================
BOON_TABS = [
    ("boons",   "Bienfaits", "go_boons",   tex(r"GUI\Screens\Codex\Icon-Olympian"), "ui.tab_boons"),
    ("duos",    "Duos",      "go_duos",    tex(r"GUI\Icons\TraitExchange"),         "ui.tab_duos"),
    ("vows",    "Serments",  "go_vows",    tex(r"GUI\Icons\ShrinePoint_HUD"),       "ui.tab_vows"),
    ("pins",    "Epingles",  "go_pins",    tex(r"GUI\Screens\CriticalItemShop\Icon-Incantations"), "ui.tab_pins"),
    ("records", "Records",   "go_records", tex(r"GUI\Screens\Inventory\Icon-Log"),  "ui.tab_records"),
]

w_boons = hades_shell("boons", "Bienfaits Actifs", title_bind="ui.title_boons", backdrop="shrine", spin_circle=True)
w_boons += section_tabs(BOON_TABS, "boons", y=68, tab_w=192)
w_boons += [
    # Option 2: Live 5-Element Affinities Bar + Active/Pending Infusion Status + Boons Count
    img(14, 130, 996, 46, src=tex(r"GUI\HUD\ObjectiveBG")),
    img(26, 138, 28, 28, src=tex(r"GUI\Icons\Element_Earth")),
    value(58, 141, "elem.earth", "#B6E87A", 4),
    img(106, 138, 28, 28, src=tex(r"GUI\Icons\Element_Water")),
    value(138, 141, "elem.water", MOON_TEAL, 4),
    img(186, 138, 28, 28, src=tex(r"GUI\Icons\Element_Air")),
    value(218, 141, "elem.air", "#E8D4FF", 4),
    img(266, 138, 28, 28, src=tex(r"GUI\Icons\Element_Fire")),
    value(298, 141, "elem.fire", "#FF8C5A", 4),
    img(346, 138, 28, 28, src=tex(r"GUI\Icons\Element_Aether")),
    value(378, 141, "elem.aether", BRONZE_GOLD, 4),
    label(434, 143, "", JADE, 3, bind="elem.infusion_status", need="elem.infusion_active",
          fit=True, min_scale=2, wrap=364, max_lines=1),
    label(434, 143, "", BRONZE_GOLD, 3, bind="elem.infusion_status", need="!elem.infusion_active",
          fit=True, min_scale=2, wrap=364, max_lines=1),
    label(814, 143, "Bienfaits :", SAGE_MUTED, 3, bind="ui.boons_lbl", fit=True, min_scale=2, wrap=120, max_lines=1),
    value(994, 141, "boons.count", JADE, 4, "right", need="boons.count"),
    img(10, 180, 566, 506, src=tex(r"GUI\HUD\TraitTrayBacking_NoHeader"), tint="#ECFFFFFF"),
]

# Smooth Smartphone Drag-to-Scroll Boon List (up to 24 Boons, zero page buttons)
w_boons += repeat_widgets([
    img(24, 190, 520, 124, bind="boons.{i}.slot_bg", need="boons.{i}.on"),
    img(22, 188, 524, 128, src=tex(r"GUI\Screens\BoonInfoSmall_Highlight"),
        tint="#887AF2A8", need="boons.{i}.sel"),
    img(28, 197, 106, 108, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx", need="boons.{i}.sel"),
    img(46, 216, 70, 70, bind="boons.{i}.icon", need="boons.{i}.on"),
    img(40, 210, 82, 82, bind="boons.{i}.frame", need="boons.{i}.on"),
    img(88, 256, 42, 42, bind="boons.{i}.god_icon", need="boons.{i}.on"),
    label(134, 206, "", CREAM, 4, bind="boons.{i}.name", need="boons.{i}.on", fit=True, min_scale=2, wrap=320, max_lines=1),
    img(468, 200, 50, 50, src=tex(r"GUI\HUD\PrimaryBoons\TraitLevelBacking"), need="boons.{i}.on"),
    value(493, 214, "boons.{i}.level", BRONZE_GOLD, 4, "center", need="boons.{i}.on"),
    img(134, 237, 28, 28, bind="boons.{i}.slot_icon", need="boons.{i}.on"),
    label(168, 241, "", BRONZE_GOLD, 3, bind="boons.{i}.slot", need="boons.{i}.on", fit=True, min_scale=2, wrap=292, max_lines=1),
    label(134, 274, "", MOON_TEAL, 3, bind="boons.{i}.god", need="boons.{i}.on", fit=True, min_scale=2, wrap=108, max_lines=1),
    label(246, 274, "", JADE, 3, bind="boons.{i}.stat", need="boons.{i}.on", fit=True, min_scale=2, wrap=266, max_lines=1),
    tap_zone(24, 190, 520, 124, "boons_sel_{i}", need="boons.{i}.on", haptic="light"),
], "boons_scroll", "boons.count", 24, 132)

# Right Selected Boon Inspector (clean gilded panel x=582..1010, y=180..686)
DET_ANIM = {"bind": "boons.sel.on", "from": "right", "ms": 180, "easing": "ease_out"}
w_boons += [
    panel(582, 180, 428, 506),
    img(752, 198, 212, 260, src_names=MEL_FX_FRAMES, num_bind="anim.mel_fx",
        tint="#487AF2A8", need="boons.sel.on", anim=DET_ANIM),

    img(606, 196, 74, 74, bind="boons.sel.icon", need="boons.sel.on", anim=DET_ANIM),
    img(598, 188, 90, 90, bind="boons.sel.frame", need="boons.sel.on", anim=DET_ANIM),
    img(652, 240, 46, 46, bind="boons.sel.god_icon", need="boons.sel.on", anim=DET_ANIM),

    label(702, 194, "", CREAM, 4, bind="boons.sel.name", need="boons.sel.on", fit=True, min_scale=2, wrap=286, max_lines=2, anim=DET_ANIM),
    label(702, 248, "", MOON_TEAL, 4, bind="boons.sel.god", need="boons.sel.on", fit=True, min_scale=2, wrap=136, max_lines=1, anim=DET_ANIM),
    label(986, 248, "", BRONZE_GOLD, 4, "right", bind="boons.sel.rarity", need="boons.sel.on", fit=True, min_scale=2, wrap=132, max_lines=1, anim=DET_ANIM),

    img(598, 290, 396, 44, src=tex(r"GUI\HUD\ObjectiveBG"), need="boons.sel.on", anim=DET_ANIM),
    img(612, 296, 30, 30, bind="boons.sel.slot_icon", need="boons.sel.on", anim=DET_ANIM),
    label(652, 303, "", BRONZE_GOLD, 3, bind="boons.sel.slot", need="boons.sel.on", fit=True, min_scale=2, wrap=322, max_lines=1, anim=DET_ANIM),

    img(598, 342, 396, 82, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Common"), need="boons.sel.on", anim=DET_ANIM),
    label(616, 356, "", JADE, 4, bind="boons.sel.stat", need="boons.sel.on", fit=True, min_scale=2, wrap=296, max_lines=1, anim=DET_ANIM),
    label(616, 388, "", BRONZE_GOLD, 3, bind="boons.sel.next", need="boons.sel.on", fit=True, min_scale=2, wrap=296, max_lines=1, anim=DET_ANIM),
    img(924, 358, 48, 48, src=tex(r"GUI\HUD\PrimaryBoons\TraitLevelBacking"), need="boons.sel.on", anim=DET_ANIM),
    value(948, 372, "boons.sel.level", CREAM, 4, "center", need="boons.sel.on", anim=DET_ANIM),

    img(598, 432, 396, 178, src="module:hades2:scrim", need="boons.sel.on", anim=DET_ANIM),
    label(614, 446, "", CREAM, 3, bind="boons.sel.desc", need="boons.sel.on", wrap=364, max_lines=6, anim=DET_ANIM),

    *game_btn(604, 620, 384, 52, "Inspecter en Grand", "go_boons_detail", active=True,
              icon_src=tex(r"GUI\Icons\Pom"), need="boons.sel.on", label_bind="ui.inspect_large"),
]
pages.append({
    "id": "boons",
    "title": "BIENFAITS",
    "scrolls": [scroll_region("boons_scroll", 20, 188, 544, 490, "boons.count", 132, cols=1, pad=10)],
    "widgets": w_boons,
})

# 2b. FULL-SCREEN BOON INSPECTOR SUB-PAGE (clean gilded panel x=24..1000, inner x=48..976)
w_bdet = hades_shell("boons", "Detail du Bienfait", title_bind="ui.title_boon_detail", backdrop="spell", spin_circle=True)
w_bdet += [
    panel(24, 78, 976, 530),
    img(734, 96, 218, 310, src_names=MEL_FX_FRAMES, num_bind="anim.mel_fx", tint="#557AF2A8", need="boons.sel.on"),
    img(48, 100, 928, 146, bind="boons.sel.slot_bg", need="boons.sel.on"),

    img(74, 118, 108, 108, bind="boons.sel.icon", need="boons.sel.on", y_bind="anim.bob_y", y_scale=0.006),
    img(64, 108, 128, 128, bind="boons.sel.frame", need="boons.sel.on", y_bind="anim.bob_y", y_scale=0.006),
    img(150, 188, 48, 48, bind="boons.sel.god_icon", need="boons.sel.on"),

    label(216, 116, "", CREAM, 6, bind="boons.sel.name", need="boons.sel.on", fit=True, min_scale=3, wrap=630, max_lines=1),
    label(216, 164, "", MOON_TEAL, 4, bind="boons.sel.god", need="boons.sel.on"),
    label(416, 164, "", BRONZE_GOLD, 4, bind="boons.sel.rarity", need="boons.sel.on"),
    img(216, 198, 32, 32, bind="boons.sel.slot_icon", need="boons.sel.on"),
    label(256, 203, "", JADE, 4, bind="boons.sel.slot", need="boons.sel.on", fit=True, min_scale=2, wrap=590, max_lines=1),

    img(876, 130, 72, 72, src=tex(r"GUI\HUD\PrimaryBoons\TraitLevelBacking"), need="boons.sel.on"),
    value(912, 150, "boons.sel.level", BRONZE_GOLD, 5, "center", need="boons.sel.on"),

    img(48, 258, 928, 84, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Common"), need="boons.sel.on"),
    label(74, 286, "", JADE, 4, bind="boons.sel.stat", need="boons.sel.on", fit=True, min_scale=2, wrap=460, max_lines=1),
    label(950, 286, "", BRONZE_GOLD, 4, "right", bind="boons.sel.next", need="boons.sel.on", fit=True, min_scale=2, wrap=390, max_lines=1),

    img(48, 354, 928, 232, src="module:hades2:scrim", need="boons.sel.on"),
    label(72, 378, "", CREAM, 4, bind="boons.sel.desc", need="boons.sel.on", wrap=880, max_lines=6),

    *game_btn(24, 622, 300, 62, "Retour aux Bienfaits", "go_boons", active=True,
              icon_src=tex(r"GUI\Shell\settings_arrow_left_highlight"), label_bind="ui.back_boons"),
]
pages.append({"id": "boons_detail", "title": "DETAIL", "widgets": w_bdet})

# 2c. SYNERGIES DUO (DOUBLE COLONNE DEFILANTE + DETAIL INSTANTANE AU CLIC)
w_duos = hades_shell("boons", "Synergies Duo", title_bind="ui.title_duos", backdrop="spell", spin_circle=True)
w_duos += section_tabs(BOON_TABS, "duos", y=68, tab_w=192)
w_duos += [
    panel(14, 134, 492, 336),
    img(28, 146, 464, 42, src=tex(r"GUI\HUD\Badges\NamePlate01")),
    label(76, 157, "Duos Prets", JADE, 4, bind="ui.duos_ready", fit=True, min_scale=2, wrap=290, max_lines=1),
    value(424, 155, "duos.ready_count", JADE, 4, "right", need="duos.ready_count"),

    panel(518, 134, 492, 336),
    img(532, 146, 464, 42, src=tex(r"GUI\HUD\Badges\NamePlate01")),
    label(580, 157, "A 1 Prerequis", BRONZE_GOLD, 4, bind="ui.duos_near", fit=True, min_scale=2, wrap=290, max_lines=1),
    value(928, 155, "duos.near_count", BRONZE_GOLD, 4, "right", need="duos.near_count"),

    # Live Instant Duo Bonus Detail Panel (updates immediately on tap of any Duo card!)
    panel(14, 476, 996, 206),
    label(512, 566, "Touchez une synergie Duo pour voir son bonus detaille", SAGE_MUTED, 3, "center",
          bind="ui.duos_tap_hint", need="!duos.sel.on", fit=True, min_scale=2, wrap=880, max_lines=1),
    img(28, 488, 968, 182, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Duo"), need="duos.sel.on"),
    img(46, 514, 72, 72, bind="duos.sel.icon", need="duos.sel.on"),
    label(132, 496, "", CREAM, 4, bind="duos.sel.name", need="duos.sel.on",
          fit=True, min_scale=2, wrap=360, max_lines=1),
    label(506, 499, "", MOON_TEAL, 3, bind="duos.sel.gods", need="duos.sel.on",
          fit=True, min_scale=2, wrap=240, max_lines=1),
    *game_btn(776, 494, 208, 44, "Prerequis >", "go_duo_detail", active=True, need="duos.sel.on",
              label_bind="ui.duos_prereqs_btn"),
    label(132, 532, "", JADE, 3, bind="duos.sel.status", need="duos.sel.on",
          fit=True, min_scale=2, wrap=400, max_lines=1),
    label(132, 560, "", CREAM, 3, bind="duos.sel.desc", need="duos.sel.on",
          fit=True, min_scale=2, wrap=848, max_lines=3),
]
w_duos += repeat_widgets([
    img(28, 196, 464, 92, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Duo"), need="duos.ready.{i}.on"),
    img(24, 192, 472, 100, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx", tint="#887AF2A8", need="duos.ready.{i}.sel"),
    img(46, 214, 54, 54, src=tex(r"GUI\Screens\BoonIconFrames\duo"), need="duos.ready.{i}.on"),
    img(57, 225, 32, 32, src=tex(r"GUI\Icons\TraitExchange"), need="duos.ready.{i}.on"),
    label(112, 214, "", JADE, 4, bind="duos.ready.{i}.name", need="duos.ready.{i}.on", fit=True, min_scale=2, wrap=360, max_lines=1),
    label(112, 248, "Tous prerequis actifs !", CREAM, 3, bind="ui.duos_all_ready", need="duos.ready.{i}.on",
          fit=True, min_scale=2, wrap=360, max_lines=1),
    tap_zone(28, 196, 464, 92, "duos_sel_r_{i}", need="duos.ready.{i}.on", haptic="light"),
], "duos_ready_scroll", "duos.ready_count", 12, 98)
w_duos += repeat_widgets([
    img(532, 196, 464, 92, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Legendary"), need="duos.near.{i}.on"),
    img(528, 192, 472, 100, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx", tint="#88EBB85E", need="duos.near.{i}.sel"),
    img(550, 214, 54, 54, src=tex(r"GUI\Screens\BoonIconFrames\legendary"), need="duos.near.{i}.on"),
    img(561, 225, 32, 32, src=tex(r"GUI\Icons\RandomLoot"), need="duos.near.{i}.on"),
    label(616, 214, "", CREAM, 4, bind="duos.near.{i}.name", need="duos.near.{i}.on", fit=True, min_scale=2, wrap=360, max_lines=1),
    label(616, 248, "", BRONZE_GOLD, 3, bind="duos.near.{i}.missing", need="duos.near.{i}.on", fit=True, min_scale=2, wrap=360, max_lines=1),
    tap_zone(532, 196, 464, 92, "duos_sel_n_{i}", need="duos.near.{i}.on", haptic="light"),
], "duos_near_scroll", "duos.near_count", 12, 98)
pages.append({
    "id": "duos",
    "title": "DUOS",
    "scrolls": [
        scroll_region("duos_ready_scroll", 26, 194, 470, 270, "duos.ready_count", 98, cols=1),
        scroll_region("duos_near_scroll", 530, 194, 470, 270, "duos.near_count", 98, cols=1),
    ],
    "widgets": w_duos,
})

# 2d. DETAIL D'UNE SYNERGIE DUO (DESCRIPTION + PREREQUIS ACTIFS / MANQUANTS)
w_ddet = hades_shell("boons", "Detail du Bienfait Duo", title_bind="ui.title_duo_detail", backdrop="spell", spin_circle=True)
w_ddet += [
    panel(24, 78, 976, 530),
    img(48, 98, 928, 108, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Duo"), need="duos.sel.on"),
    img(68, 114, 78, 78, bind="duos.sel.icon", need="duos.sel.on", y_bind="anim.bob_y", y_scale=0.006),
    label(162, 110, "", CREAM, 5, bind="duos.sel.name", need="duos.sel.on",
          fit=True, min_scale=3, wrap=520, max_lines=1),
    label(162, 158, "", MOON_TEAL, 3, bind="duos.sel.gods", need="duos.sel.on",
          fit=True, min_scale=2, wrap=520, max_lines=1),
    label(952, 126, "", JADE, 4, "right", bind="duos.sel.status", need="duos.sel.on",
          fit=True, min_scale=2, wrap=260, max_lines=1),

    img(48, 216, 928, 126, src="module:hades2:scrim", need="duos.sel.on"),
    label(70, 232, "", CREAM, 4, bind="duos.sel.desc", need="duos.sel.on", wrap=884, max_lines=4),

    label(56, 354, "Prerequis de la Synergie :", BRONZE_GOLD, 4, bind="ui.duos_prereqs_lbl", need="duos.sel.on",
          fit=True, min_scale=2, wrap=880, max_lines=1),
]
for r in range(4):
    ry = 378 + r * 56
    w_ddet += [
        img(48, ry, 928, 52, src=tex(r"GUI\HUD\ObjectiveBG"), need=f"duos.sel.req.{r}.on"),
        label(70, ry + 14, "OK", JADE, 3, need=f"duos.sel.req.{r}.done"),
        label(74, ry + 14, "-", BRONZE_GOLD, 3, need=f"duos.sel.req.{r}.pending"),
        label(116, ry + 8, "", CREAM, 3, bind=f"duos.sel.req.{r}.text", need=f"duos.sel.req.{r}.on",
              fit=True, min_scale=2, wrap=836, max_lines=2),
    ]
w_ddet += [
    *game_btn(24, 622, 290, 62, "Retour aux Duos", "go_duos", active=True,
              icon_src=tex(r"GUI\Shell\settings_arrow_left_highlight"), label_bind="ui.back_duos"),
]
pages.append({"id": "duo_detail", "title": "DUO", "widgets": w_ddet})

# 2e. SERMENT DES INVISIBLES (VOWS / TERREUR)
w_vows = hades_shell("boons", "Serment des Invisibles", title_bind="ui.title_vows", backdrop="shrine", spin_circle=False)
w_vows += section_tabs(BOON_TABS, "vows", y=68, tab_w=192)
w_vows += [
    img(14, 130, 996, 48, src=tex(r"GUI\HUD\ObjectiveBG")),
    img(30, 140, 28, 28, src=tex(r"GUI\Icons\ShrinePoint_HUD")),
    label(68, 144, "Terreur Totale :", BRONZE_GOLD, 4, bind="ui.total_fear", fit=True, min_scale=2, wrap=240, max_lines=1),
    value(332, 142, "vows.total_fear", CRIMSON, 5),
    label(430, 144, "Serments actifs :", SAGE_MUTED, 4, bind="ui.active_vows", fit=True, min_scale=2, wrap=250, max_lines=1),
    value(706, 142, "vows.count", JADE, 5),
    label(512, 410, "Aucun Serment actif pour cette traversee", SAGE_MUTED, 4, "center",
          bind="ui.no_vows", need="!vows.count", fit=True, min_scale=2, wrap=860, max_lines=1),
]
w_vows += repeat_widgets([
    img(16, 186, 488, 108, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Epic"), need="vows.{i}.on"),
    img(30, 206, 66, 66, bind="vows.{i}.icon", need="vows.{i}.on"),
    label(108, 198, "", CREAM, 4, bind="vows.{i}.name", need="vows.{i}.on",
          fit=True, min_scale=2, wrap=382, max_lines=1),
    label(108, 226, "", BRONZE_GOLD, 3, bind="vows.{i}.rank", need="vows.{i}.on",
          fit=True, min_scale=2, wrap=382, max_lines=1),
    label(108, 250, "", MOON_TEAL, 3, bind="vows.{i}.desc", need="vows.{i}.on",
          fit=True, min_scale=2, wrap=382, max_lines=2),
], "vows_scroll", "vows.count", 17, 116, cols=2, dx=500)
pages.append({
    "id": "vows",
    "title": "SERMENTS",
    "scrolls": [scroll_region("vows_scroll", 14, 184, 996, 500, "vows.count", 116, cols=2)],
    "widgets": w_vows,
})

# 2f. RECETTES EPINGLEES (PINS)
w_pins = hades_shell("boons", "Recettes Epinglees", title_bind="ui.title_pins", backdrop="altar", spin_circle=False)
w_pins += section_tabs(BOON_TABS, "pins", y=68, tab_w=192)
w_pins += [
    img(14, 130, 996, 48, src=tex(r"GUI\HUD\ObjectiveBG")),
    img(30, 140, 28, 28, src=tex(r"GUI\Screens\CriticalItemShop\Icon-Incantations")),
    label(68, 144, "Epingles actives :", BRONZE_GOLD, 4, bind="ui.active_pins", fit=True, min_scale=2, wrap=270, max_lines=1),
    value(362, 142, "pins.count", CREAM, 5),
    label(450, 144, "Pretes a forger :", SAGE_MUTED, 4, bind="ui.ready_to_craft", fit=True, min_scale=2, wrap=260, max_lines=1),
    value(730, 142, "pins.ready_count", JADE, 5),
    label(512, 410, "Aucune recette epinglee en jeu", SAGE_MUTED, 4, "center",
          bind="ui.no_pins", need="!pins.count", fit=True, min_scale=2, wrap=860, max_lines=1),
]
w_pins += repeat_widgets([
    img(16, 186, 488, 102, src=tex(r"GUI\Screens\ShopIcons\WellShopSlotIn"), need="pins.{i}.on"),
    img(16, 186, 488, 102, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Rare"), need="pins.{i}.ready"),
    img(32, 206, 62, 62, bind="pins.{i}.icon", need="pins.{i}.on"),
    label(106, 200, "", CREAM, 4, bind="pins.{i}.name", need="pins.{i}.on",
          fit=True, min_scale=2, wrap=296, max_lines=1),
    label(490, 202, "", JADE, 3, "right", bind="pins.{i}.status", need="pins.{i}.on",
          fit=True, min_scale=2, wrap=94, max_lines=1),
    label(106, 236, "", BRONZE_GOLD, 3, bind="pins.{i}.cost", need="pins.{i}.on",
          fit=True, min_scale=2, wrap=384, max_lines=2),
], "pins_scroll", "pins.count", 16, 110, cols=2, dx=500)
pages.append({
    "id": "pins",
    "title": "EPINGLES",
    "scrolls": [scroll_region("pins_scroll", 14, 184, 996, 500, "pins.count", 110, cols=2)],
    "widgets": w_pins,
})

# 2g. HISTORIQUE DES NUITS & RECORDS PAR ARME
w_rec = hades_shell("boons", "Historique & Records", title_bind="ui.title_records", backdrop="altar", spin_circle=False)
w_rec += section_tabs(BOON_TABS, "records", y=68, tab_w=192)
w_rec += [
    img(14, 130, 996, 48, src=tex(r"GUI\HUD\ObjectiveBG")),
    label(32, 144, "Nuits :", SAGE_MUTED, 3, bind="ui.nights_lbl", fit=True, min_scale=2, wrap=88, max_lines=1),
    value(124, 142, "rec.total_runs", CREAM, 4),
    label(232, 144, "Victoires :", SAGE_MUTED, 3, bind="ui.clears_lbl", fit=True, min_scale=2, wrap=126, max_lines=1),
    value(366, 142, "rec.total_clears", JADE, 4),
    label(480, 144, "Record :", SAGE_MUTED, 3, bind="ui.best_time_lbl", fit=True, min_scale=2, wrap=104, max_lines=1),
    label(592, 142, "--:--", BRONZE_GOLD, 4, bind="rec.best_time", fit=True, min_scale=2, wrap=120, max_lines=1),
    label(748, 144, "Terreur Max :", SAGE_MUTED, 3, bind="ui.max_fear_lbl", fit=True, min_scale=2, wrap=170, max_lines=1),
    value(930, 142, "rec.max_fear", CRIMSON, 4),

    # Left: Records per Nocturnal Arm
    panel(14, 184, 492, 502),
    img(26, 194, 468, 40, src=tex(r"GUI\HUD\Badges\NamePlate01")),
    label(68, 204, "Records par Arme", BRONZE_GOLD, 3, bind="ui.weapon_records", fit=True, min_scale=2, wrap=390, max_lines=1),

    # Right: Recent Nights History
    panel(516, 184, 494, 502),
    img(528, 194, 470, 40, src=tex(r"GUI\HUD\Badges\NamePlate01")),
    label(570, 204, "Dernieres Nuits", BRONZE_GOLD, 3, bind="ui.recent_nights", fit=True, min_scale=2, wrap=390, max_lines=1),
    label(762, 430, "Aucune nuit enregistree", SAGE_MUTED, 3, "center",
          bind="ui.no_nights", need="!rec.runs.count", fit=True, min_scale=2, wrap=440, max_lines=1),
]
for w in range(6):
    ry = 242 + w * 72
    w_rec += [
        img(26, ry, 468, 66, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Common"), need=f"rec.w.{w}.on"),
        img(38, ry + 6, 40, 54, bind=f"rec.w.{w}.icon", need=f"rec.w.{w}.on"),
        label(90, ry + 10, "", CREAM, 3, bind=f"rec.w.{w}.name", need=f"rec.w.{w}.on",
              fit=True, min_scale=2, wrap=386, max_lines=1),
        label(90, ry + 36, "", JADE, 3, bind=f"rec.w.{w}.stats", need=f"rec.w.{w}.on",
              fit=True, min_scale=2, wrap=386, max_lines=1),
    ]
w_rec += repeat_widgets([
    img(528, 242, 470, 68, src=tex(r"GUI\Screens\ShopIcons\WellShopSlotIn"), need="rec.runs.{i}.on"),
    img(528, 242, 470, 68, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Rare"), need="rec.runs.{i}.cleared"),
    img(540, 249, 40, 54, bind="rec.runs.{i}.icon", need="rec.runs.{i}.on"),
    label(592, 250, "", CREAM, 3, bind="rec.runs.{i}.result", need="rec.runs.{i}.on",
          fit=True, min_scale=2, wrap=220, max_lines=1),
    label(984, 252, "", BRONZE_GOLD, 3, "right", bind="rec.runs.{i}.time", need="rec.runs.{i}.on",
          fit=True, min_scale=2, wrap=120, max_lines=1),
    label(592, 276, "", MOON_TEAL, 3, bind="rec.runs.{i}.weapon", need="rec.runs.{i}.on",
          fit=True, min_scale=2, wrap=240, max_lines=1),
    label(984, 276, "", JADE, 3, "right", bind="rec.runs.{i}.fear", need="rec.runs.{i}.on",
          fit=True, min_scale=2, wrap=130, max_lines=1),
], "rec_scroll", "rec.runs.count", 12, 74)
pages.append({
    "id": "records",
    "title": "RECORDS",
    "scrolls": [scroll_region("rec_scroll", 524, 240, 478, 440, "rec.runs.count", 74, cols=1)],
    "widgets": w_rec,
})

# ==============================================================================
# 3. AUTEL DES CENDRES, ARMES & ASPECTS, COMPAGNONS, INVENTAIRE & JARDIN
# ==============================================================================
ALTAR_TABS = [
    ("arcana",    "Arcanes",   "go_arcana",    tex(r"GUI\Screens\Inventory\Icon-Log"),                   "ui.tab_arcana"),
    ("weapons",   "Armes",     "go_weapons",   tex(r"GUI\Screens\Codex\Icon-Weapons"),                   "ui.tab_weapons"),
    ("familiars", "Familiers", "go_familiars", tex(r"GUI\Screens\FamiliarIcons\familiars_frog_01"),      "ui.tab_familiars"),
    ("cauldron",  "Chaudron",  "go_cauldron",  tex(r"GUI\Screens\CriticalItemShop\Icon-Incantations"),   "ui.tab_cauldron"),
    ("market",    "Marche",    "go_market",    tex(r"GUI\Icons\Currency_Big"),                           "ui.tab_market"),
    ("garden",    "Jardin",    "go_garden",    tex(r"GUI\Screens\Inventory\Icon-Reagents"),              "ui.tab_garden"),
]

GRIMOIRE_TABS = [
    ("codex",     "Codex",      "go_codex",     tex(r"GUI\Screens\Inventory\Icon-Log"),                       "ui.tab_codex"),
    ("relations", "Affinites",  "go_relations", tex(r"GUI\Screens\Inventory\Icon-Gifts"),                     "ui.tab_relations"),
    ("fates",     "Propheties", "go_fates",     tex(r"GUI\Screens\CriticalItemShop\Icons\cauldron_fatescroll"), "ui.tab_fates"),
    ("inventory", "Sac",        "go_inv",       tex(r"GUI\Screens\Inventory\Icon-Resources"),                 "ui.tab_inv"),
]

# 3a. ARCANES (TAROT DE L'AUTEL DES CENDRES)
w_arc = hades_shell("altar", "Autel des Cendres", title_bind="ui.title_arcana", backdrop="altar", spin_circle=False)
w_arc += section_tabs(ALTAR_TABS, "arcana", y=68, tab_w=159)
w_arc += [
    img(14, 128, 604, 48, src=tex(r"GUI\HUD\ObjectiveBG")),
    img(28, 137, 30, 30, src=tex(r"Items\Resources\Common\MemPointsCommon")),
    label(66, 142, "Emprise :", SAGE_MUTED, 4, bind="ui.grasp_lbl", fit=True, min_scale=2, wrap=140, max_lines=1),
    value(218, 140, "arcana.grasp_used", JADE, 4, need="arcana.grasp_used"),
    label(292, 142, "Equipees :", SAGE_MUTED, 4, bind="ui.equipped_lbl", fit=True, min_scale=2, wrap=150, max_lines=1),
    value(456, 140, "arcana.count", BRONZE_GOLD, 4, max_bind="arcana.unlocked", need="arcana.unlocked"),
]

# Smooth Smartphone Drag-to-Scroll 3-Col Arcana Grid (up to 26 Cards, zero page buttons)
w_arc += repeat_widgets([
    img(16, 186, 190, 238, src=tex(r"GUI\Shell\Box_Settings"), need="arcana.{i}.on"),
    img(12, 182, 198, 246, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx", need="arcana.{i}.sel"),
    img(30, 200, 92, 147, bind="arcana.{i}.art", need="arcana.{i}.on"),
    img(132, 204, 56, 56, src=tex(r"GUI\HUD\PrimaryBoons\TraitLevelBacking"), need="arcana.{i}.on"),
    value(160, 220, "arcana.{i}.cost", BRONZE_GOLD, 4, "center", need="arcana.{i}.on"),
    label(160, 270, "Rang", SAGE_MUTED, 3, "center", bind="ui.rank_lbl", need="arcana.{i}.on",
          fit=True, min_scale=2, wrap=56, max_lines=1),
    value(160, 294, "arcana.{i}.rank", MOON_TEAL, 5, "center", need="arcana.{i}.on"),
    label(30, 354, "", CREAM, 3, bind="arcana.{i}.name", need="arcana.{i}.on",
          fit=True, min_scale=2, wrap=160, max_lines=2),
    label(30, 394, "", JADE, 3, bind="arcana.{i}.status", need="arcana.{i}.on",
          fit=True, min_scale=2, wrap=160, max_lines=1),
    tap_zone(16, 186, 190, 238, "arcana_sel_{i}", need="arcana.{i}.on", haptic="light"),
], "arcana_scroll", "arcana.unlocked", 26, 246, cols=3, dx=196)

# Right Selected Tarot Inspector (clean gilded panel x=624..1010, inner x=640..994)
ARC_ANIM = {"bind": "arcana.sel.on", "from": "right", "ms": 180, "easing": "ease_out"}
w_arc += [
    panel(624, 128, 386, 558),
    img(642, 152, 108, 172, bind="arcana.sel.art", need="arcana.sel.on",
        y_bind="anim.bob_y", y_scale=0.008, anim=ARC_ANIM),
    label(762, 152, "", CREAM, 4, bind="arcana.sel.name", need="arcana.sel.on",
          fit=True, min_scale=2, wrap=228, max_lines=2, anim=ARC_ANIM),
    label(762, 224, "", JADE, 3, bind="arcana.sel.status", need="arcana.sel.on",
          fit=True, min_scale=2, wrap=228, max_lines=1, anim=ARC_ANIM),

    label(762, 260, "Emprise :", SAGE_MUTED, 3, bind="ui.grasp_lbl", need="arcana.sel.on", anim=ARC_ANIM,
          fit=True, min_scale=2, wrap=104, max_lines=1),
    value(874, 256, "arcana.sel.cost", BRONZE_GOLD, 4, need="arcana.sel.on", anim=ARC_ANIM),
    label(762, 294, "Rang :", SAGE_MUTED, 3, bind="ui.rank_colon", need="arcana.sel.on", anim=ARC_ANIM,
          fit=True, min_scale=2, wrap=80, max_lines=1),
    value(850, 290, "arcana.sel.rank", MOON_TEAL, 4, max_bind="arcana.sel.max_rank", need="arcana.sel.on", anim=ARC_ANIM),

    img(640, 342, 354, 48, src=tex(r"GUI\HUD\ObjectiveBG"), need="arcana.sel.on", anim=ARC_ANIM),
    label(656, 356, "", BRONZE_GOLD, 3, bind="arcana.sel.next_cost", need="arcana.sel.on",
          fit=True, min_scale=2, wrap=322, max_lines=1, anim=ARC_ANIM),

    img(640, 396, 354, 46, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Rare"), need="arcana.sel.on", anim=ARC_ANIM),
    label(656, 409, "", JADE, 3, bind="arcana.sel.next_bonus", need="arcana.sel.on",
          fit=True, min_scale=2, wrap=322, max_lines=1, anim=ARC_ANIM),

    img(640, 448, 354, 222, src="module:hades2:scrim", need="arcana.sel.on", anim=ARC_ANIM),
    label(656, 464, "", CREAM, 3, bind="arcana.sel.desc", need="arcana.sel.on",
          wrap=322, max_lines=7, anim=ARC_ANIM),
]
pages.append({
    "id": "arcana",
    "title": "ARCANES",
    "scrolls": [scroll_region("arcana_scroll", 14, 184, 604, 502, "arcana.unlocked", 246, cols=3, pad=10)],
    "widgets": w_arc,
})

# 3b. ARMES NOCTURNES & ASPECTS (panneaux epures x=14..422 et x=432..1010)
w_weapons = hades_shell("altar", "Armes Nocturnes", title_bind="ui.title_weapons", backdrop="altar", spin_circle=False)
w_weapons += section_tabs(ALTAR_TABS, "weapons", y=68, tab_w=159)
w_weapons += [
    panel(14, 130, 408, 558),
    panel(432, 130, 578, 558),
    img(446, 144, 550, 50, src=tex(r"GUI\HUD\Badges\NamePlate01"), need="weapons.sel.on"),
    label(492, 156, "", CREAM, 5, bind="weapons.sel.name", need="weapons.sel.on",
          fit=True, min_scale=3, wrap=256, max_lines=1),
    label(930, 160, "", JADE, 3, "right", bind="weapons.sel.status", need="weapons.sel.on",
          fit=True, min_scale=2, wrap=184, max_lines=1),
]
for i in range(6):
    wy = 144 + i * 88
    w_weapons += [
        img(26, wy, 384, 80, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Common"), need=f"weapons.{i}.on"),
        img(22, wy - 4, 392, 88, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx",
            tint="#887AF2A8", need=f"weapons.{i}.sel"),
        img(38, wy + 8, 46, 64, bind=f"weapons.{i}.icon", need=f"weapons.{i}.on"),
        label(94, wy + 10, "", CREAM, 4, bind=f"weapons.{i}.name", need=f"weapons.{i}.on",
              fit=True, min_scale=3, wrap=252, max_lines=1),
        label(94, wy + 34, "", MOON_TEAL, 3, bind=f"weapons.{i}.aspect", need=f"weapons.{i}.on",
              fit=True, min_scale=2, wrap=252, max_lines=1),
        label(94, wy + 55, "", JADE, 3, bind=f"weapons.{i}.status", need=f"weapons.{i}.on",
              fit=True, min_scale=2, wrap=296, max_lines=1),
        img(368, wy + 10, 28, 28, src=tex(r"GUI\Shell\MainMenuSelectorIcon"), need=f"weapons.{i}.equipped"),
        tap_zone(26, wy, 384, 80, f"weapons_sel_{i}", need=f"weapons.{i}.on", haptic="light"),
    ]
for k in range(4):
    ay = 202 + k * 105
    w_weapons += [
        img(446, ay, 550, 99, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Common"), need=f"weapons.sel.aspects.{k}.on"),
        img(446, ay, 550, 99, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Heroic"), need=f"weapons.sel.aspects.{k}.equipped"),
        img(442, ay - 3, 558, 105, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx",
            tint="#887AF2A8", need=f"weapons.sel.aspects.{k}.sel"),
        img(460, ay + 18, 62, 62, bind=f"weapons.sel.aspects.{k}.icon", need=f"weapons.sel.aspects.{k}.on"),
        label(536, ay + 10, "", CREAM, 4, bind=f"weapons.sel.aspects.{k}.name", need=f"weapons.sel.aspects.{k}.on",
              fit=True, min_scale=3, wrap=262, max_lines=1),
        label(974, ay + 12, "", JADE, 3, "right", bind=f"weapons.sel.aspects.{k}.status",
              need=f"weapons.sel.aspects.{k}.on", fit=True, min_scale=2, wrap=166, max_lines=1),
        label(536, ay + 38, "", CREAM, 3, bind=f"weapons.sel.aspects.{k}.desc",
              need=f"weapons.sel.aspects.{k}.on", wrap=436, max_lines=2),
        tap_zone(446, ay, 550, 99, f"weapon_asp_sel_{k}", need=f"weapons.sel.aspects.{k}.on", haptic="light"),
    ]
w_weapons += [
    *game_btn(446, 626, 270, 50, "Detail & Niveaux", "go_weapon_detail", active=True,
              icon_src=tex(r"GUI\Screens\Codex\Icon-Weapons"), need="weapons.asp.on", label_bind="ui.detail_levels"),
    *game_btn(724, 626, 272, 50, "Equiper (Croisee)", "bridge_equip_weapon", active=True,
              icon_src=tex(r"GUI\Shell\MainMenuSelectorIcon"), need="bridge.in_hub", label_bind="ui.equip_hub"),
]
pages.append({"id": "weapons", "title": "ARMES", "widgets": w_weapons})

# 3b-bis-w. DETAIL D'UN ASPECT & SES 5 RANGS D'AMELIORATION
w_wdet = hades_shell("altar", "Detail de l'Aspect", title_bind="ui.title_weapon_detail", backdrop="altar", spin_circle=True)
w_wdet += [
    panel(24, 78, 976, 530),
    img(48, 98, 928, 106, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Heroic"), need="weapons.asp.on"),
    img(68, 112, 78, 78, bind="weapons.asp.icon", need="weapons.asp.on", y_bind="anim.bob_y", y_scale=0.006),
    label(162, 110, "", BRONZE_GOLD, 3, bind="weapons.asp.weapon", need="weapons.asp.on",
          fit=True, min_scale=2, wrap=540, max_lines=1),
    label(162, 134, "", CREAM, 5, bind="weapons.asp.name", need="weapons.asp.on",
          fit=True, min_scale=3, wrap=540, max_lines=1),
    label(952, 140, "", JADE, 4, "right", bind="weapons.asp.status", need="weapons.asp.on",
          fit=True, min_scale=2, wrap=240, max_lines=1),

    img(48, 214, 928, 108, src="module:hades2:scrim", need="weapons.asp.on"),
    label(70, 230, "", CREAM, 4, bind="weapons.asp.desc", need="weapons.asp.on", wrap=884, max_lines=3),

    label(56, 334, "Progression des Ameliorations (Rangs 1 a 5) :", BRONZE_GOLD, 4,
          bind="ui.weapon_tiers_lbl", need="weapons.asp.on", fit=True, min_scale=2, wrap=880, max_lines=1),
]
for r in range(5):
    ry = 368 + r * 46
    w_wdet += [
        img(48, ry, 928, 40, src=tex(r"GUI\HUD\ObjectiveBG"), need="weapons.asp.on"),
        img(48, ry, 928, 40, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Rare"), need=f"weapons.asp.tiers.{r}.cur"),
        label(72, ry + 10, "", CREAM, 3, bind=f"weapons.asp.tiers.{r}.text", need="weapons.asp.on",
              fit=True, min_scale=2, wrap=880, max_lines=1),
    ]
w_wdet += [
    *game_btn(24, 622, 290, 62, "Retour aux Armes", "go_weapons", active=True,
              icon_src=tex(r"GUI\Shell\settings_arrow_left_highlight"), label_bind="ui.back_weapons"),
    label(498, 644, "", JADE, 3, "center", bind="bridge.status", need="bridge.ready",
          fit=True, min_scale=2, wrap=320, max_lines=1),
    *game_btn(676, 622, 324, 62, "Equiper (Croisee)", "bridge_equip_weapon", active=True,
              icon_src=tex(r"GUI\Screens\Codex\Icon-Weapons"), need="bridge.in_hub", label_bind="ui.equip_hub"),
]
pages.append({"id": "weapon_detail", "title": "ASPECT", "widgets": w_wdet})

# 3b-ter. COMPAGNONS / FAMILIERS & AMELIORATIONS (panneaux epures x=14..422 et x=432..1010)
w_fam = hades_shell("altar", "Compagnons Nocturnes", title_bind="ui.title_familiars", backdrop="altar", spin_circle=False)
w_fam += section_tabs(ALTAR_TABS, "familiars", y=68, tab_w=159)
w_fam += [
    panel(14, 130, 408, 558),
    panel(432, 130, 578, 558),
    img(446, 146, 550, 108, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Rare"), need="familiars.sel.on"),
    img(464, 160, 80, 80, bind="familiars.sel.icon", need="familiars.sel.on", y_bind="anim.bob_y", y_scale=0.006),
    label(558, 160, "", CREAM, 5, bind="familiars.sel.name", need="familiars.sel.on",
          fit=True, min_scale=3, wrap=236, max_lines=1),
    label(974, 166, "", JADE, 4, "right", bind="familiars.sel.status", need="familiars.sel.on",
          fit=True, min_scale=3, wrap=166, max_lines=1),
    img(558, 206, 28, 28, bind="familiars.sel.tool_icon", need="familiars.sel.on"),
    label(594, 208, "", MOON_TEAL, 4, bind="familiars.sel.tool", need="familiars.sel.on",
          fit=True, min_scale=3, wrap=374, max_lines=1),
]
for i in range(5):
    fy = 144 + i * 106
    w_fam += [
        img(26, fy, 384, 96, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Common"), need=f"familiars.{i}.on"),
        img(22, fy - 4, 392, 104, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx",
            tint="#887AF2A8", need=f"familiars.{i}.sel"),
        img(40, fy + 14, 68, 68, bind=f"familiars.{i}.icon", need=f"familiars.{i}.on"),
        label(118, fy + 14, "", CREAM, 5, bind=f"familiars.{i}.name", need=f"familiars.{i}.on",
              fit=True, min_scale=3, wrap=236, max_lines=1),
        label(118, fy + 44, "", MOON_TEAL, 3, bind=f"familiars.{i}.tool", need=f"familiars.{i}.on",
              fit=True, min_scale=2, wrap=242, max_lines=1),
        label(118, fy + 66, "", JADE, 3, bind=f"familiars.{i}.status", need=f"familiars.{i}.on",
              fit=True, min_scale=2, wrap=276, max_lines=1),
        img(368, fy + 12, 28, 28, src=tex(r"GUI\Shell\MainMenuSelectorIcon"), need=f"familiars.{i}.equipped"),
        tap_zone(26, fy, 384, 96, f"familiars_sel_{i}", need=f"familiars.{i}.on", haptic="light"),
    ]
for k in range(3):
    uy = 264 + k * 120
    w_fam += [
        img(446, uy, 550, 112, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Common"), need=f"familiars.sel.upgs.{k}.on"),
        img(442, uy - 3, 558, 118, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx",
            tint="#887AF2A8", need=f"familiars.sel.upgs.{k}.sel"),
        img(462, uy + 20, 72, 72, bind=f"familiars.sel.upgs.{k}.icon", need=f"familiars.sel.upgs.{k}.on"),
        label(548, uy + 12, "", CREAM, 4, bind=f"familiars.sel.upgs.{k}.name",
              need=f"familiars.sel.upgs.{k}.on", fit=True, min_scale=3, wrap=266, max_lines=1),
        label(974, uy + 14, "", BRONZE_GOLD, 4, "right", bind=f"familiars.sel.upgs.{k}.status",
              need=f"familiars.sel.upgs.{k}.on", fit=True, min_scale=3, wrap=148, max_lines=1),
        label(548, uy + 44, "", CREAM, 3, bind=f"familiars.sel.upgs.{k}.desc",
              need=f"familiars.sel.upgs.{k}.on", wrap=426, max_lines=3),
        tap_zone(446, uy, 550, 112, f"fam_upg_sel_{k}", need=f"familiars.sel.upgs.{k}.on", haptic="light"),
    ]
w_fam += [
    *game_btn(446, 626, 270, 50, "Detail & Niveaux", "go_familiar_detail", active=True,
              icon_src=tex(r"GUI\Screens\FamiliarIcons\familiars_frog_01"), need="familiars.upg.on", label_bind="ui.detail_levels"),
    *game_btn(724, 626, 272, 50, "Equiper (Croisee)", "bridge_equip_familiar", active=True,
              icon_src=tex(r"GUI\Shell\MainMenuSelectorIcon"), need="bridge.in_hub", label_bind="ui.equip_hub"),
]
pages.append({"id": "familiars", "title": "COMPAGNONS", "widgets": w_fam})

# 3b-quat. DETAIL D'UNE AMELIORATION DE COMPAGNON (RANGS 1 A 3)
w_fmdet = hades_shell("altar", "Detail du Compagnon", title_bind="ui.title_familiar_detail", backdrop="altar", spin_circle=True)
w_fmdet += [
    panel(24, 78, 976, 530),
    img(48, 98, 928, 108, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Rare"), need="familiars.upg.on"),
    img(68, 112, 80, 80, bind="familiars.upg.icon", need="familiars.upg.on", y_bind="anim.bob_y", y_scale=0.006),
    label(164, 110, "", MOON_TEAL, 3, bind="familiars.upg.familiar", need="familiars.upg.on",
          fit=True, min_scale=2, wrap=540, max_lines=1),
    label(164, 134, "", CREAM, 5, bind="familiars.upg.name", need="familiars.upg.on",
          fit=True, min_scale=3, wrap=540, max_lines=1),
    label(952, 140, "", BRONZE_GOLD, 4, "right", bind="familiars.upg.status", need="familiars.upg.on",
          fit=True, min_scale=2, wrap=240, max_lines=1),

    img(48, 218, 928, 120, src="module:hades2:scrim", need="familiars.upg.on"),
    label(70, 236, "", CREAM, 4, bind="familiars.upg.desc", need="familiars.upg.on", wrap=884, max_lines=4),

    label(56, 356, "Niveaux d'Amelioration (Rangs 1 a 3) :", BRONZE_GOLD, 4,
          bind="ui.familiar_tiers_lbl", need="familiars.upg.on", fit=True, min_scale=2, wrap=880, max_lines=1),
]
for r in range(3):
    ry = 394 + r * 66
    w_fmdet += [
        img(48, ry, 928, 56, src=tex(r"GUI\HUD\ObjectiveBG"), need="familiars.upg.on"),
        img(48, ry, 928, 56, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Heroic"), need=f"familiars.upg.tiers.{r}.cur"),
        label(72, ry + 16, "", CREAM, 4, bind=f"familiars.upg.tiers.{r}.text", need="familiars.upg.on",
              fit=True, min_scale=2, wrap=880, max_lines=1),
    ]
w_fmdet += [
    *game_btn(24, 622, 320, 62, "Retour aux Compagnons", "go_familiars", active=True,
              icon_src=tex(r"GUI\Shell\settings_arrow_left_highlight"), label_bind="ui.back_familiars"),
    label(520, 644, "", JADE, 3, "center", bind="bridge.status", need="bridge.ready",
          fit=True, min_scale=2, wrap=260, max_lines=1),
    *game_btn(676, 622, 324, 62, "Equiper (Croisee)", "bridge_equip_familiar", active=True,
              icon_src=tex(r"GUI\Screens\FamiliarIcons\familiars_frog_01"), need="bridge.in_hub", label_bind="ui.equip_hub"),
]
pages.append({"id": "familiar_detail", "title": "COMPAGNON", "widgets": w_fmdet})

# 3b-bis. ARMOIRE A SOUVENIRS & EVOLUTION (textes agrandis pour lecture facile sur 4.5")
w_ks = hades_shell("run", "Armoire a Souvenirs", backdrop="altar", spin_circle=False, title_bind="ui.title_keepsake")
w_ks += [
    # Left Panel: Unlocked Keepsakes Rack (x=20..416, y=78..608)
    panel(20, 78, 396, 530),
    img(34, 90, 368, 42, src=tex(r"GUI\HUD\Badges\NamePlate01")),
    label(68, 100, "Souvenirs Debloques", BRONZE_GOLD, 4, bind="ui.unlocked_keepsakes", fit=True, min_scale=3, wrap=260, max_lines=1),
    value(376, 99, "ks.count", JADE, 4, "right", need="ks.count"),
    label(218, 340, "Aucun souvenir debloque", SAGE_MUTED, 3, "center",
          bind="ui.no_keepsakes", need="!ks.count", fit=True, min_scale=2, wrap=340, max_lines=1),

    # Right Panel: Selected Keepsake + Equipped Evolution (x=426..1004, y=78..608)
    panel(426, 78, 578, 530),
    img(444, 92, 542, 112, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Heroic"), need="ks.sel.on"),
    img(458, 102, 86, 92, src=tex(r"GUI\Screens\AwardMenu\Equipped"), need="ks.sel.on"),
    img(468, 112, 66, 66, bind="ks.sel.icon", need="ks.sel.on", y_bind="anim.bob_y", y_scale=0.005),
    label(558, 104, "Souvenir Selectionne", BRONZE_GOLD, 3, bind="ui.selected_keepsake", need="ks.sel.on",
          fit=True, min_scale=2, wrap=410, max_lines=1),
    label(558, 130, "", CREAM, 5, bind="ks.sel.name", need="ks.sel.on", fit=True, min_scale=3, wrap=410, max_lines=1),
    label(558, 166, "", JADE, 4, bind="ks.sel.rank", need="ks.sel.on", fit=True, min_scale=3, wrap=410, max_lines=1),

    img(444, 212, 542, 122, src="module:hades2:scrim", need="ks.sel.on"),
    label(460, 224, "", CREAM, 4, bind="ks.sel.desc", need="ks.sel.on", wrap=508, max_lines=3),

    # Equipped Keepsake Evolution & Progress Bar
    img(444, 342, 542, 122, src=tex(r"GUI\HUD\ObjectiveBG")),
    img(458, 370, 62, 62, bind="stuff.keepsake_icon"),
    label(532, 352, "Equipe actuellement :", SAGE_MUTED, 3, bind="ui.currently_equipped",
          fit=True, min_scale=2, wrap=436, max_lines=1),
    label(532, 378, "", CREAM, 4, bind="stuff.keepsake", fit=True, min_scale=3, wrap=274, max_lines=1),
    label(972, 380, "", JADE, 3, "right", bind="stuff.keepsake_rank", fit=True, min_scale=3, wrap=160, max_lines=1),
    label(532, 412, "", BRONZE_GOLD, 3, bind="stuff.keepsake_chambers", fit=True, min_scale=3, wrap=436, max_lines=1),
    {"type": "bar", "rect": [532, 444, 438, 10], "bind": "stuff.keepsake_prog",
     "max_bind": "stuff.keepsake_prog_max", "color": JADE, "bg": BAR_BG_MP,
     "need_bind": "stuff.keepsake_prog_max"},

    # Next Rank Bonus Plaque (large, readable scale 3-4)
    img(444, 472, 542, 124, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Rare")),
    label(460, 484, "Prochain palier (Equipe) :", BRONZE_GOLD, 3, bind="ui.next_tier_equipped",
          fit=True, min_scale=2, wrap=508, max_lines=1),
    label(460, 514, "", JADE, 3, bind="stuff.keepsake_next", wrap=508, max_lines=3),

    *game_btn(20, 620, 230, 62, "Retour", "go_back", active=True,
              icon_src=tex(r"GUI\Shell\settings_arrow_left_highlight"), label_bind="ui.back"),
    label(445, 642, "", MOON_TEAL, 3, "center", bind="bridge.status", need="bridge.ready",
          fit=True, min_scale=2, wrap=340, max_lines=1),
    *game_btn(640, 620, 364, 62, "Equiper Souvenir (Croisee)", "bridge_equip_keepsake", active=True,
              icon_src=tex(r"GUI\Shell\MainMenuSelectorIcon"), need="bridge.in_hub", label_bind="ui.equip_keepsake_hub"),
]
w_ks += repeat_widgets([
    img(34, 142, 368, 82, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Common"), need="ks.{i}.on"),
    img(30, 138, 376, 90, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx", tint="#887AF2A8", need="ks.{i}.sel"),
    img(44, 154, 56, 56, bind="ks.{i}.icon", need="ks.{i}.on"),
    label(108, 152, "", CREAM, 4, bind="ks.{i}.name", need="ks.{i}.on", fit=True, min_scale=3, wrap=248, max_lines=1),
    label(108, 186, "", JADE, 3, bind="ks.{i}.rank", need="ks.{i}.on", fit=True, min_scale=2, wrap=248, max_lines=1),
    img(364, 156, 28, 28, src=tex(r"GUI\Shell\MainMenuSelectorIcon"), need="ks.{i}.equipped"),
    tap_zone(34, 142, 368, 82, "keepsake_sel_{i}", need="ks.{i}.on", haptic="light"),
], "ks_scroll", "ks.count", 33, 88)
pages.append({
    "id": "keepsake",
    "title": "SOUVENIR",
    "scrolls": [scroll_region("ks_scroll", 30, 140, 376, 456, "ks.count", 88, cols=1)],
    "widgets": w_ks,
})

# 3c. INVENTAIRE COMPLET (DEFILEMENT TACTILE FLUIDE SUR FOND EPURE)
w_inv = hades_shell("grimoire", "Sac & Recoltes", title_bind="ui.title_inv", backdrop="altar", spin_circle=False)
w_inv += section_tabs(GRIMOIRE_TABS, "inventory", y=68, tab_w=166)

INV_CATS = [
    (0, "Tout",     tex(r"GUI\Screens\Inventory\Icon-Inventory"), "ui.all_lbl"),
    (1, "Minage",   tex(r"GUI\Icons\Pickaxe"),                    "ui.cat_mining"),
    (2, "Culture",  tex(r"GUI\Icons\Shovel"),                     "ui.cat_farming"),
    (3, "Monnaies", tex(r"GUI\Screens\Inventory\Icon-Resources"), "ui.cat_currencies"),
]
for idx, (cid, clabel, cicon, cbind) in enumerate(INV_CATS):
    cx = 16 + idx * 180
    cy = 132
    w_inv += [
        img(cx, cy + 6, 170, 50, src=tex(r"GUI\Screens\Inventory\CategoryTabInactive")),
        img(cx, cy, 170, 58, src=tex(r"GUI\Screens\Inventory\CategoryTabHighlight"), need=f"inv.cat_{cid}"),
        img(cx + 14, cy + 14, 30, 30, src=cicon),
        label(cx + 50, cy + 20, clabel, CREAM, 4, bind=cbind, fit=True, min_scale=2, wrap=110, max_lines=1),
        tap_zone(cx, cy, 170, 58, f"inv_cat_{cid}", haptic="click"),
    ]
w_inv += [
    img(748, 136, 260, 48, src=tex(r"GUI\HUD\ObjectiveBG")),
    label(766, 150, "Objets :", SAGE_MUTED, 4, bind="ui.items_lbl", fit=True, min_scale=2, wrap=120, max_lines=1),
    value(966, 148, "inv.count", JADE, 5, "right", need="inv.count"),
]
w_inv += repeat_widgets([
    img(16, 198, 482, 108, src=tex(r"GUI\Screens\ShopIcons\WellShopSlotIn"), need="inv.{i}.on"),
    img(38, 219, 64, 64, bind="inv.{i}.icon", need="inv.{i}.on"),
    label(116, 220, "", CREAM, 4, bind="inv.{i}.name", need="inv.{i}.on", fit=True, min_scale=2, wrap=254, max_lines=1),
    label(116, 258, "", BRONZE_GOLD, 3, bind="inv.{i}.cat", need="inv.{i}.on",
          fit=True, min_scale=2, wrap=254, max_lines=1),
    img(378, 224, 92, 54, src=tex(r"GUI\HUD\PrimaryBoons\TraitLevelBacking_Alt01"), need="inv.{i}.on"),
    value(424, 236, "inv.{i}.count", JADE, 5, "center", need="inv.{i}.on", group=True),
], "inv_scroll", "inv.count", 48, 118, cols=2, dx=492)
pages.append({
    "id": "inventory",
    "title": "INVENTAIRE",
    "scrolls": [scroll_region("inv_scroll", 14, 196, 996, 490, "inv.count", 118, cols=2, reset_bind="inv.category")],
    "widgets": w_inv,
})

# 3d. JARDIN DE LA CROISEE (PARCELLES + CULTURES DISPONIBLES + COMBATS RESTANTS)
w_gar = hades_shell("altar", "Jardin de la Croisee", title_bind="ui.title_garden", backdrop="altar", spin_circle=False)
w_gar += section_tabs(ALTAR_TABS, "garden", y=68, tab_w=159)
w_gar += [
    panel(14, 130, 600, 558),
    img(28, 144, 572, 44, src=tex(r"GUI\HUD\Badges\NamePlate01")),
    img(46, 152, 28, 28, src=tex(r"GUI\Screens\CriticalItemShop\Icons\cauldron_soil2")),
    label(84, 156, "Parcelles du Jardin", BRONZE_GOLD, 4, bind="ui.garden_plots", fit=True, min_scale=2, wrap=360, max_lines=1),
    value(534, 154, "garden.count", JADE, 4, "right", need="garden.count"),
    label(314, 420, "Aucune parcelle debloquee", SAGE_MUTED, 3, "center",
          bind="ui.no_plots", need="!garden.count", fit=True, min_scale=2, wrap=540, max_lines=1),

    panel(624, 130, 386, 558),
    img(638, 144, 358, 44, src=tex(r"GUI\HUD\Badges\NamePlate01")),
    label(680, 156, "Cultures Dispo", BRONZE_GOLD, 3, bind="ui.seeds_avail", fit=True, min_scale=2, wrap=200, max_lines=1),
    value(932, 154, "seeds.count", JADE, 4, "right", need="seeds.count"),
    label(818, 420, "Aucune graine en stock", SAGE_MUTED, 3, "center",
          bind="ui.no_seeds", need="!seeds.count", fit=True, min_scale=2, wrap=340, max_lines=1),
]
for i in range(6):
    col, row = i % 2, i // 2
    x = 28 + col * 290
    y = 194 + row * 142
    need = f"garden.{i}.on"
    w_gar += [
        img(x, y, 282, 136, src=tex(r"GUI\Screens\ShopIcons\WellShopSlotIn"), need=need),
        img(x + 12, y + 10, 68, 68, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx",
            need=f"garden.{i}.ready"),
        img(x + 18, y + 16, 54, 54, bind=f"garden.{i}.icon", need=need,
            y_bind="anim.bob_y", y_scale=0.005),
        label(x + 80, y + 16, "", CREAM, 3, bind=f"garden.{i}.name", need=need,
              fit=True, min_scale=2, wrap=186, max_lines=2),
        label(x + 80, y + 56, "", MOON_TEAL, 3, bind=f"garden.{i}.yield", need=need,
              fit=True, min_scale=2, wrap=186, max_lines=1),
        img(x + 14, y + 86, 254, 38, src=tex(r"GUI\HUD\ObjectiveBG"), need=need),
        label(x + 141, y + 97, "", JADE, 3, "center", bind=f"garden.{i}.status", need=need,
              fit=True, min_scale=2, wrap=232, max_lines=1),
    ]
w_gar += [
    *game_btn(28, 624, 290, 50, "Recolter (Prets)", "bridge_harvest", active=True,
              icon_src=tex(r"GUI\Screens\CriticalItemShop\Icons\cauldron_soil2"), need="bridge.ready", label_bind="ui.harvest_ready"),
    label(334, 641, "", JADE, 3, bind="bridge.status", need="bridge.ready",
          fit=True, min_scale=2, wrap=266, max_lines=1),
    label(818, 656, "Touchez une graine pour planter", MOON_TEAL, 3, "center",
          bind="ui.tap_seed_plant", need="bridge.ready", fit=True, min_scale=2, wrap=358, max_lines=1),
]
w_gar += repeat_widgets([
    img(638, 198, 358, 84, src=tex(r"GUI\Screens\ShopIcons\WellShopSlotIn"), need="seeds.{i}.on"),
    img(652, 214, 52, 52, bind="seeds.{i}.icon", need="seeds.{i}.on"),
    label(714, 210, "", CREAM, 3, bind="seeds.{i}.name", need="seeds.{i}.on",
          fit=True, min_scale=2, wrap=208, max_lines=1),
    label(714, 242, "", MOON_TEAL, 3, bind="seeds.{i}.time", need="seeds.{i}.on",
          fit=True, min_scale=2, wrap=212, max_lines=1),
    img(936, 218, 48, 46, src=tex(r"GUI\HUD\PrimaryBoons\TraitLevelBacking_Alt01"), need="seeds.{i}.on"),
    value(960, 230, "seeds.{i}.count", BRONZE_GOLD, 4, "center", need="seeds.{i}.on", group=True),
    tap_zone(638, 198, 358, 84, "bridge_plant_{i}", need="bridge.ready", haptic="medium"),
], "seeds_scroll", "seeds.count", 10, 92)
pages.append({
    "id": "garden",
    "title": "JARDIN",
    "scrolls": [scroll_region("seeds_scroll", 636, 196, 364, 456, "seeds.count", 92, cols=1)],
    "widgets": w_gar,
})

# 3e. CHAUDRON — INCANTATIONS (BONUS, COUT & DEBLOCAGE DIRECT A LA CROISEE)
w_caul = hades_shell("altar", "Chaudron - Incantations", title_bind="ui.title_cauldron", backdrop="altar", spin_circle=False)
w_caul += section_tabs(ALTAR_TABS, "cauldron", y=68, tab_w=159)
w_caul += [
    panel(14, 130, 514, 558),
    img(26, 142, 490, 42, src=tex(r"GUI\HUD\Badges\NamePlate01")),
    img(42, 150, 26, 26, src=tex(r"GUI\Screens\CriticalItemShop\Icon-Incantations")),
    label(78, 152, "Incantations Dispo", BRONZE_GOLD, 3, bind="ui.incant_avail", fit=True, min_scale=2, wrap=340, max_lines=1),
    value(478, 150, "incant.count", JADE, 4, "right", need="incant.count"),
    label(270, 400, "Aucune incantation revelee", SAGE_MUTED, 3, "center",
          bind="ui.no_incant", need="!incant.count", fit=True, min_scale=2, wrap=460, max_lines=1),

    panel(538, 130, 472, 558),
    img(554, 146, 440, 108, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Duo"), need="incant.sel.on"),
    img(568, 162, 74, 74, bind="incant.sel.icon", need="incant.sel.on", y_bind="anim.bob_y", y_scale=0.005),
    label(654, 160, "", CREAM, 4, bind="incant.sel.name", need="incant.sel.on",
          fit=True, min_scale=2, wrap=326, max_lines=2),
    label(654, 218, "", JADE, 3, bind="incant.sel.status", need="incant.sel.on",
          fit=True, min_scale=2, wrap=326, max_lines=1),

    img(554, 262, 440, 88, src=tex(r"GUI\HUD\ObjectiveBG"), need="incant.sel.on"),
    label(572, 270, "Ressources requises :", BRONZE_GOLD, 3, bind="ui.resources_req", need="incant.sel.on",
          fit=True, min_scale=2, wrap=404, max_lines=1),
    label(572, 296, "", CREAM, 3, bind="incant.sel.cost", need="incant.sel.on",
          fit=True, min_scale=2, wrap=404, max_lines=2),

    img(554, 358, 440, 224, src="module:hades2:scrim", need="incant.sel.on"),
    label(572, 374, "", CREAM, 3, bind="incant.sel.desc", need="incant.sel.on",
          wrap=404, max_lines=7),

    *game_btn(554, 594, 440, 54, "Lancer Incantation (Croisee)", "bridge_buy_incant", active=True,
              icon_src=tex(r"GUI\Screens\CriticalItemShop\Icon-Incantations"), need="bridge.in_hub", label_bind="ui.cast_incant_hub"),
    label(774, 654, "", MOON_TEAL, 3, "center", bind="bridge.status", need="bridge.ready",
          fit=True, min_scale=2, wrap=430, max_lines=1),
]
w_caul += repeat_widgets([
    img(26, 194, 490, 82, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Common"), need="incant.{i}.on"),
    img(26, 194, 490, 82, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Rare"), need="incant.{i}.can_buy"),
    img(22, 190, 498, 90, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx", tint="#887AF2A8", need="incant.{i}.sel"),
    img(38, 206, 56, 56, bind="incant.{i}.icon", need="incant.{i}.on"),
    label(104, 202, "", CREAM, 3, bind="incant.{i}.name", need="incant.{i}.on",
          fit=True, min_scale=2, wrap=290, max_lines=1),
    label(498, 204, "PRET", JADE, 3, "right", bind="ui.ready_short", need="incant.{i}.can_buy"),
    label(104, 232, "", BRONZE_GOLD, 3, bind="incant.{i}.cost", need="incant.{i}.on",
          fit=True, min_scale=2, wrap=396, max_lines=2),
    tap_zone(26, 194, 490, 82, "incant_sel_{i}", need="incant.{i}.on", haptic="light"),
], "incant_scroll", "incant.count", 40, 90)
pages.append({
    "id": "cauldron",
    "title": "CHAUDRON",
    "scrolls": [scroll_region("incant_scroll", 22, 192, 498, 486, "incant.count", 90, cols=1)],
    "widgets": w_caul,
})

# 3f. MARCHANDS & COMMANDES (COURTIER MISERABLE + COMMANDES DE CHARON)
w_mkt = hades_shell("altar", "Marchands & Commandes", title_bind="ui.title_market", backdrop="altar", spin_circle=False)
w_mkt += section_tabs(ALTAR_TABS, "market", y=68, tab_w=159)
w_mkt += [
    # Left Panel: Courtier Miserable (x=14..502, y=130..688)
    panel(14, 130, 488, 558),
    img(26, 142, 464, 42, src=tex(r"GUI\HUD\Badges\NamePlate01")),
    img(42, 149, 28, 28, src=tex(r"Items\Resources\Common\MetaCurrency")),
    label(78, 152, "Courtier Miserable", BRONZE_GOLD, 3, bind="ui.broker_title", fit=True, min_scale=2, wrap=310, max_lines=1),
    value(454, 150, "run.bones", CREAM, 4, "right", need="run.bones", group=True),
    label(258, 410, "Aucun article dans cette categorie", SAGE_MUTED, 3, "center",
          bind="ui.no_broker_items", need="!broker.count", fit=True, min_scale=2, wrap=440, max_lines=1),
    img(26, 622, 464, 52, src=tex(r"GUI\Screens\Narration-In\ChoiceBox_MouseOver01"), need="bridge.in_hub"),
    img(36, 630, 444, 36, src_names=SEL_FX_FRAMES, num_bind="anim.sel_fx", tint="#A07AF2A8", need="bridge.in_hub"),
    label(258, 639, "Acheter au Courtier (Croisee)", JADE, 4, "center", bind="broker.btn_label", need="bridge.in_hub",
          fit=True, min_scale=2, wrap=430, max_lines=1),
    tap_zone(26, 622, 464, 52, "bridge_buy_broker", need="bridge.in_hub", haptic="medium"),

    # Right Panel: Commandes de Charon (x=512..1010, y=130..688)
    panel(512, 130, 498, 558),
    img(524, 142, 474, 42, src=tex(r"GUI\HUD\Badges\NamePlate01")),
    img(540, 149, 28, 28, src=tex(r"Items\Resources\Common\CharonPoints")),
    label(576, 152, "Commandes de Charon", BRONZE_GOLD, 3, bind="ui.charon_orders", fit=True, min_scale=2, wrap=310, max_lines=1),
    value(962, 150, "mailbox.points", JADE, 4, "right", need="mailbox.points"),

    # Active Delivery Status Card
    img(524, 192, 474, 86, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Epic")),
    img(538, 206, 56, 56, bind="mailbox.active_icon"),
    label(604, 202, "", CREAM, 3, bind="mailbox.active_name", fit=True, min_scale=2, wrap=240, max_lines=1),
    label(604, 236, "", JADE, 3, bind="mailbox.active_status", fit=True, min_scale=2, wrap=240, max_lines=1),
    *game_btn(848, 210, 140, 48, "Recuperer", "bridge_claim_mailbox", active=True, need="mailbox.active_ready", label_bind="ui.claim_btn"),

    *game_btn(524, 622, 474, 52, "Passer Commande (Croisee)", "bridge_order_mailbox", active=True,
              icon_src=tex(r"Items\Resources\Common\CharonPoints"), need="bridge.in_hub", label_bind="ui.order_hub"),
    label(761, 674, "", MOON_TEAL, 3, "center", bind="bridge.status", need="bridge.ready",
          fit=True, min_scale=2, wrap=460, max_lines=1),
]
BROKER_CATS = [
    (0, "Ressources", "ui.cat_resources"),
    (1, "Offrandes",  "ui.cat_offerings"),
    (2, "Vendre",     "ui.cat_sell"),
    (3, "Echanges",   "ui.cat_exchange"),
]
for idx, (cid, clabel, cbind) in enumerate(BROKER_CATS):
    bx = 26 + idx * 117
    w_mkt += [
        img(bx, 192, 113, 38, src=tex(r"GUI\Screens\Inventory\CategoryTabInactive")),
        img(bx, 188, 113, 44, src=tex(r"GUI\Screens\Inventory\CategoryTabHighlight"), need=f"broker.cat_{cid}"),
        label(bx + 56, 200, clabel, CREAM, 3, "center", bind=cbind, fit=True, min_scale=2, wrap=104, max_lines=1),
        tap_zone(bx, 188, 113, 44, f"broker_cat_{cid}", haptic="click"),
    ]
w_mkt += repeat_widgets([
    img(26, 240, 464, 74, src=tex(r"GUI\Screens\ShopIcons\WellShopSlotIn"), need="broker.{i}.on"),
    img(22, 236, 472, 82, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx", tint="#887AF2A8", need="broker.{i}.sel"),
    img(38, 250, 52, 52, bind="broker.{i}.icon", need="broker.{i}.on"),
    label(100, 248, "", CREAM, 3, bind="broker.{i}.name", need="broker.{i}.on",
          fit=True, min_scale=2, wrap=290, max_lines=1),
    label(100, 278, "", BRONZE_GOLD, 3, bind="broker.{i}.cost", need="broker.{i}.on",
          fit=True, min_scale=2, wrap=290, max_lines=1),
    label(472, 265, "OK", JADE, 3, "right", need="broker.{i}.can_buy"),
    tap_zone(26, 240, 464, 74, "broker_sel_{i}", need="broker.{i}.on", haptic="light"),
], "broker_scroll", "broker.count", 20, 82)
w_mkt += repeat_widgets([
    img(524, 286, 474, 76, src=tex(r"GUI\Screens\ShopIcons\WellShopSlotIn"), need="mailbox.{i}.on"),
    img(520, 282, 482, 84, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx", tint="#887AF2A8", need="mailbox.{i}.sel"),
    img(536, 297, 52, 52, bind="mailbox.{i}.icon", need="mailbox.{i}.on"),
    label(598, 294, "", CREAM, 3, bind="mailbox.{i}.name", need="mailbox.{i}.on",
          fit=True, min_scale=2, wrap=244, max_lines=1),
    label(598, 326, "", MOON_TEAL, 3, bind="mailbox.{i}.time", need="mailbox.{i}.on",
          fit=True, min_scale=2, wrap=244, max_lines=1),
    label(982, 310, "", BRONZE_GOLD, 3, "right", bind="mailbox.{i}.cost", need="mailbox.{i}.on",
          fit=True, min_scale=2, wrap=130, max_lines=1),
    tap_zone(524, 286, 474, 76, "mailbox_sel_{i}", need="mailbox.{i}.on", haptic="light"),
], "mailbox_scroll", "mailbox.count", 10, 84)
pages.append({
    "id": "market",
    "title": "MARCHE",
    "scrolls": [
        scroll_region("broker_scroll", 22, 238, 472, 376, "broker.count", 82, cols=1, reset_bind="broker.category"),
        scroll_region("mailbox_scroll", 520, 284, 482, 330, "mailbox.count", 84, cols=1),
    ],
    "widgets": w_mkt,
})

# ==============================================================================
# 4. GRIMOIRE DES OMBRES (CODEX, AFFINITES AVEC VRAIS COEURS & PROPHETIES)
# ==============================================================================
GRIMOIRE_TABS = [
    ("codex",     "Codex",      "go_codex",     tex(r"GUI\Screens\Inventory\Icon-Log"),                       "ui.tab_codex"),
    ("relations", "Affinites",  "go_relations", tex(r"GUI\Screens\Inventory\Icon-Gifts"),                     "ui.tab_relations"),
    ("fates",     "Propheties", "go_fates",     tex(r"GUI\Screens\CriticalItemShop\Icons\cauldron_fatescroll"), "ui.tab_fates"),
    ("inventory", "Sac",        "go_inv",       tex(r"GUI\Screens\Inventory\Icon-Resources"),                 "ui.tab_inv"),
]

# 4a. CODEX (DEFILEMENT TACTILE FLUIDE + DETAIL PLEIN ECRAN)
w_codex = hades_shell("grimoire", "Livre des Ombres", title_bind="ui.title_codex", backdrop="codex", spin_circle=False)
w_codex += section_tabs(GRIMOIRE_TABS, "codex", y=68, tab_w=166)
w_codex += [
    *game_btn(744, 70, 266, 52, "Lire en Grand", "go_codex_detail", active=True,
              icon_src=tex(r"GUI\Screens\Inventory\Icon-Log"), need="codex.sel.on", label_bind="ui.read_large"),
]

CODEX_CATS = [
    (0, "Tout",        tex(r"GUI\Screens\Inventory\Icon-Log"),    "ui.all_lbl"),
    (1, "Olympiens",   tex(r"GUI\Screens\Codex\Icon-Olympian"),   "ui.olympians"),
    (2, "Personnages", tex(r"GUI\Screens\Codex\Icon-Unseen"),     "ui.characters"),
    (3, "Ennemis",     tex(r"GUI\Screens\Codex\Icon-EnemiesSF"),  "ui.enemies"),
]
for idx, (cid, clabel, cicon, cbind) in enumerate(CODEX_CATS):
    cx = 20 + idx * 196
    cy = 132
    w_codex += [
        img(cx, cy + 6, 186, 50, src=tex(r"GUI\Screens\Inventory\CategoryTabInactive")),
        img(cx, cy, 186, 58, src=tex(r"GUI\Screens\Inventory\CategoryTabHighlight"), need=f"codex.cat_{cid}"),
        img(cx + 14, cy + 14, 30, 30, src=cicon),
        label(cx + 48, cy + 20, clabel, CREAM, 4, bind=cbind, fit=True, min_scale=2, wrap=126, max_lines=1),
        tap_zone(cx, cy, 186, 58, f"codex_cat_{cid}", haptic="click"),
    ]
w_codex += [
    img(808, 136, 200, 48, src=tex(r"GUI\HUD\ObjectiveBG")),
    label(824, 150, "Total :", SAGE_MUTED, 3, bind="ui.total_lbl", fit=True, min_scale=2, wrap=96, max_lines=1),
    value(974, 148, "codex.count", BRONZE_GOLD, 5, "right", need="codex.count"),
]
w_codex += repeat_widgets([
    img(18, 198, 480, 226, src=tex(r"GUI\Shell\Box_Pause"), tint="#EEFFFFFF", need="codex.{i}.on"),
    img(14, 194, 488, 234, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx", tint="#887AF2A8", need="codex.{i}.sel"),
    img(48, 240, 110, 146, bind="codex.{i}.icon", need="codex.{i}.on"),
    img(82, 226, 40, 26, src=tex(r"GUI\Screens\Codex\PortraitPin01"), need="codex.{i}.on"),
    label(172, 242, "", BRONZE_GOLD, 4, bind="codex.{i}.name", need="codex.{i}.on",
          fit=True, min_scale=2, wrap=286, max_lines=1),
    img(170, 276, 290, 120, src="module:hades2:scrim", need="codex.{i}.on"),
    label(182, 286, "", CREAM, 3, bind="codex.{i}.desc", need="codex.{i}.on", wrap=266, max_lines=4),
    tap_zone(18, 198, 480, 226, "codex_sel_{i}", need="codex.{i}.on", haptic="light"),
], "codex_scroll", "codex.count", 160, 236, cols=2, dx=490)
pages.append({
    "id": "codex",
    "title": "CODEX",
    "scrolls": [scroll_region("codex_scroll", 16, 196, 994, 490, "codex.count", 236, cols=2, reset_bind="codex.category")],
    "widgets": w_codex,
})

# 4a-bis. DETAIL COMPLET D'UNE ENTREE DU CODEX
w_cdet = hades_shell("grimoire", "Entree du Codex", title_bind="ui.title_codex_detail", backdrop="codex", spin_circle=True)
w_cdet += [
    panel(24, 78, 976, 530),
    rect(48, 102, 224, 298, "#B806090C", "#66EBB85E", frame=2, need="codex.sel.on"),
    img(58, 112, 204, 278, bind="codex.sel.icon", need="codex.sel.on", y_bind="anim.bob_y", y_scale=0.005),
    label(296, 106, "", BRONZE_GOLD, 3, bind="codex.sel.cat", need="codex.sel.on"),
    label(296, 134, "", CREAM, 6, bind="codex.sel.name", need="codex.sel.on",
          fit=True, min_scale=3, wrap=664, max_lines=1),
    img(294, 188, 682, 396, src="module:hades2:scrim", need="codex.sel.on"),
    label(314, 208, "", CREAM, 4, bind="codex.sel.desc", need="codex.sel.on", wrap=642, max_lines=11),
    *game_btn(24, 622, 290, 62, "Retour au Codex", "go_codex", active=True,
              icon_src=tex(r"GUI\Shell\settings_arrow_left_highlight"), label_bind="ui.back_codex"),
]
pages.append({"id": "codex_detail", "title": "ENTREE", "widgets": w_cdet})

# 4b. AFFINITES & CADEAUX (CARTES EPUREES, PORTRAITS ET COEURS BIEN LISIBLES)
w_rel = hades_shell("grimoire", "Liens & Offrandes", title_bind="ui.title_relations", backdrop="codex", spin_circle=False)
w_rel += section_tabs(GRIMOIRE_TABS, "relations", y=68, tab_w=166)
w_rel += [
    img(744, 72, 266, 48, src=tex(r"GUI\HUD\ObjectiveBG")),
    label(762, 86, "Liens :", SAGE_MUTED, 4, bind="ui.bonds_lbl", fit=True, min_scale=2, wrap=130, max_lines=1),
    value(974, 84, "relations.count", BRONZE_GOLD, 5, "right", need="relations.count"),
]
rel_tpl = [
    panel(16, 140, 484, 210, border="#55EBB85E", need="relations.{i}.on"),
    rect(28, 154, 122, 182, "#B806090C", "#44EBB85E", frame=1, need="relations.{i}.on"),
    img(34, 168, 110, 154, bind="relations.{i}.portrait", need="relations.{i}.on"),
    label(166, 154, "", CREAM, 5, bind="relations.{i}.name", need="relations.{i}.on",
          fit=True, min_scale=3, wrap=318, max_lines=1),
    img(166, 198, 28, 28, src=tex(r"GUI\Icons\Gift"), need="relations.{i}.on"),
    label(200, 202, "Offrandes :", SAGE_MUTED, 3, bind="ui.gifts_lbl", need="relations.{i}.on",
          fit=True, min_scale=2, wrap=114, max_lines=1),
    value(318, 199, "relations.{i}.gifts", BRONZE_GOLD, 4, need="relations.{i}.on"),
    label(484, 202, "", MOON_TEAL, 4, "right", bind="relations.{i}.ratio", need="relations.{i}.on",
          fit=True, min_scale=3, wrap=112, max_lines=1),
    rect(164, 238, 322, 98, "#B806090C", "#33FFFFFF", frame=1, need="relations.{i}.on"),
    img(180, 270, 34, 34, src=tex(r"GUI\Screens\Codex\locked_heart_icon"), need="relations.{i}.locked"),
    label(224, 276, "Intuition Empathique requise", SAGE_MUTED, 3, bind="ui.empathy_req", need="relations.{i}.locked",
          fit=True, min_scale=2, wrap=248, max_lines=1),
]
for h in range(1, 15):
    col = (h - 1) % 7
    row = (h - 1) // 7
    hx = 176 + col * 43
    hy = 248 + row * 40
    rel_tpl.append(img(hx, hy, 36, 32, src=tex(r"GUI\Screens\Codex\empty_heart_icon"), need=f"relations.{{i}}.s{h}"))
    rel_tpl.append(img(hx, hy, 36, 32, src=tex(r"GUI\Screens\Codex\filled_heart_icon"),
                       need=f"relations.{{i}}.h{h}", scale_bind="anim.pulse" if h == 1 else None))
w_rel += repeat_widgets(rel_tpl, "rel_scroll", "relations.count", 32, 222, cols=2, dx=494)
pages.append({
    "id": "relations",
    "title": "AFFINITES",
    "scrolls": [scroll_region("rel_scroll", 14, 136, 996, 550, "relations.count", 222, cols=2)],
    "widgets": w_rel,
})

# 4c. LISTE PREDESTINEE DES MOIRES (strictement dans Box_HalfScreen x=606..968)
w_fates = hades_shell("grimoire", "Liste Predestinee", title_bind="ui.title_fates", backdrop="codex", spin_circle=True)
w_fates += section_tabs(GRIMOIRE_TABS, "fates", y=68, tab_w=166)
w_fates += [
    img(744, 72, 266, 48, src=tex(r"GUI\HUD\ObjectiveBG"), need="!bridge.ready"),
    label(764, 86, "Actives :", SAGE_MUTED, 4, bind="ui.active_fates", need="!bridge.ready",
          fit=True, min_scale=2, wrap=130, max_lines=1),
    value(974, 84, "fates.count", JADE, 5, "right", need="!bridge.ready"),

    img(20, 136, 984, 92, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Duo")),
    img(44, 152, 60, 60, src=tex(r"GUI\Screens\BoonSelectSymbols\Chaos"), spin=-6.0),
    label(122, 150, "Epreuve du Chaos en Cours", MOON_TEAL, 3, bind="ui.chaos_trial",
          fit=True, min_scale=2, wrap=540, max_lines=1),
    label(122, 180, "-", CREAM, 5, bind="fates.bounty",
          fit=True, min_scale=2, wrap=820, max_lines=1),
    *game_btn(710, 70, 300, 52, "Valider Propheties", "bridge_claim_fates", active=True,
              icon_src=tex(r"GUI\Screens\CriticalItemShop\Icons\cauldron_fatescroll"), need="bridge.ready", label_bind="ui.claim_fates"),
]
w_fates += repeat_widgets([
    img(20, 240, 542, 74, src=tex(r"GUI\Screens\ContractorSlotHighlight"), need="fates.{i}.on"),
    img(16, 236, 550, 82, src_names=SLOT_FX_FRAMES, num_bind="anim.slot_fx",
        tint="#887AF2A8", need="fates.{i}.sel"),
    img(38, 254, 36, 44, src=tex(r"GUI\Screens\CriticalItemShop\Icons\cauldron_fatescroll"), need="fates.{i}.on"),
    label(86, 252, "", CREAM, 4, bind="fates.{i}.name", need="fates.{i}.on",
          fit=True, min_scale=2, wrap=326, max_lines=1),
    label(86, 282, "", BRONZE_GOLD, 3, bind="fates.{i}.reward", need="fates.{i}.on",
          fit=True, min_scale=2, wrap=306, max_lines=1),
    label(524, 264, "", JADE, 3, "right", bind="fates.{i}.progress", need="fates.{i}.on",
          fit=True, min_scale=2, wrap=106, max_lines=1),
    tap_zone(20, 240, 542, 74, "fates_sel_{i}", need="fates.{i}.on", haptic="light"),
], "fates_scroll", "fates.count", 24, 82)

FATES_ANIM = {"bind": "fates.sel.on", "from": "right", "ms": 180, "easing": "ease_out"}
w_fates += [
    panel(576, 236, 434, 450),
    img(594, 256, 42, 52, src=tex(r"GUI\Screens\CriticalItemShop\Icons\cauldron_fatescroll"),
        need="fates.sel.on", anim=FATES_ANIM),
    label(648, 256, "", CREAM, 4, bind="fates.sel.name", need="fates.sel.on",
          fit=True, min_scale=2, wrap=340, max_lines=2, anim=FATES_ANIM),
    label(648, 314, "", JADE, 3, bind="fates.sel.status", need="fates.sel.on",
          fit=True, min_scale=2, wrap=180, max_lines=1, anim=FATES_ANIM),
    label(988, 314, "", MOON_TEAL, 3, "right", bind="fates.sel.progress", need="fates.sel.on",
          fit=True, min_scale=2, wrap=150, max_lines=1, anim=FATES_ANIM),

    img(592, 342, 402, 48, src=tex(r"GUI\HUD\ObjectiveBG"), need="fates.sel.on", anim=FATES_ANIM),
    img(606, 349, 34, 34, bind="fates.sel.reward_icon", need="fates.sel.on", anim=FATES_ANIM),
    label(650, 356, "", BRONZE_GOLD, 3, bind="fates.sel.reward", need="fates.sel.on",
          fit=True, min_scale=2, wrap=326, max_lines=1, anim=FATES_ANIM),

    img(592, 398, 402, 202, src="module:hades2:scrim", need="fates.sel.on", anim=FATES_ANIM),
    label(608, 414, "", CREAM, 3, bind="fates.sel.desc", need="fates.sel.on",
          wrap=370, max_lines=7, anim=FATES_ANIM),

    *game_btn(598, 614, 390, 56, "Detail & Conditions", "go_fates_detail", active=True,
              icon_src=tex(r"GUI\Screens\CriticalItemShop\Icons\cauldron_fatescroll"),
              need="fates.sel.on", label_bind="ui.detail_conds"),
]
pages.append({
    "id": "fates",
    "title": "DESTIN",
    "scrolls": [scroll_region("fates_scroll", 18, 238, 550, 448, "fates.count", 82, cols=1)],
    "widgets": w_fates,
})

# 4d. DETAIL D'UNE PROPHETIE (clean gilded panel x=24..1000, inner x=48..976)
w_fdet = hades_shell("grimoire", "Detail de la Prophetie", title_bind="ui.title_fates_detail", backdrop="codex", spin_circle=True)
w_fdet += [
    panel(24, 78, 976, 530),
    img(48, 98, 928, 96, src=tex(r"GUI\Screens\BoonSelect\BoonSlot_Duo"), need="fates.sel.on"),
    img(68, 116, 48, 58, src=tex(r"GUI\Screens\CriticalItemShop\Icons\cauldron_fatescroll"), need="fates.sel.on"),
    label(132, 112, "", CREAM, 5, bind="fates.sel.name", need="fates.sel.on",
          fit=True, min_scale=2, wrap=544, max_lines=1),
    label(132, 152, "", JADE, 4, bind="fates.sel.status", need="fates.sel.on"),
    label(276, 152, "", MOON_TEAL, 4, bind="fates.sel.progress", need="fates.sel.on"),

    img(696, 114, 260, 62, src=tex(r"GUI\HUD\ObjectiveBG"), need="fates.sel.on"),
    img(710, 126, 36, 36, bind="fates.sel.reward_icon", need="fates.sel.on"),
    label(754, 134, "", BRONZE_GOLD, 3, bind="fates.sel.reward", need="fates.sel.on",
          fit=True, min_scale=2, wrap=186, max_lines=1),

    img(48, 204, 928, 92, src="module:hades2:scrim", need="fates.sel.on"),
    label(68, 220, "", CREAM, 3, bind="fates.sel.desc", need="fates.sel.on", wrap=884, max_lines=3),

    label(56, 308, "Conditions d'accomplissement :", SAGE_MUTED, 4, bind="ui.conds_lbl", need="fates.sel.on",
          fit=True, min_scale=2, wrap=780, max_lines=1),
    value(964, 306, "fates.sel.req_count", BRONZE_GOLD, 4, "right", need="fates.sel.req_count"),
]
w_fdet += repeat_widgets([
    img(48, 342, 456, 44, src=tex(r"GUI\HUD\ObjectiveBG"), need="fates.sel.req.{i}.on"),
    label(66, 354, "OK", JADE, 3, need="fates.sel.req.{i}.done"),
    label(70, 354, "-", SAGE_MUTED, 3, need="fates.sel.req.{i}.pending"),
    label(104, 354, "", CREAM, 3, bind="fates.sel.req.{i}.text", need="fates.sel.req.{i}.on",
          fit=True, min_scale=2, wrap=366, max_lines=1),
], "fates_req_scroll", "fates.sel.req_count", 24, 52, cols=2, dx=472)
w_fdet += [
    *game_btn(24, 622, 320, 62, "Retour aux Propheties", "go_fates", active=True,
              icon_src=tex(r"GUI\Shell\settings_arrow_left_highlight"), label_bind="ui.back_fates"),
    label(520, 644, "", JADE, 3, "center", bind="bridge.status", need="bridge.ready",
          fit=True, min_scale=2, wrap=240, max_lines=1),
    *game_btn(656, 622, 344, 62, "Valider Propheties", "bridge_claim_fates", active=True,
              icon_src=tex(r"GUI\Screens\CriticalItemShop\Icons\cauldron_fatescroll"), need="bridge.ready", label_bind="ui.claim_fates"),
]
pages.append({
    "id": "fates_detail",
    "title": "PROPHETIE",
    "scrolls": [scroll_region("fates_req_scroll", 46, 340, 932, 254, "fates.sel.req_count", 52, cols=2)],
    "widgets": w_fdet,
})

# ==============================================================================
# ACTIONS (WITH SMOOTH TRANSITIONS & HAPTICS)
# ==============================================================================
actions = {
    "go_run":          {"kind": "page", "page": "run",          "transition": "fade",       "duration_ms": 160},
    "go_choice":       {"kind": "page", "page": "choice",       "transition": "slide_up",   "duration_ms": 180},
    "go_hex_detail":   {"kind": "page", "page": "hex_detail",   "transition": "slide_up",   "duration_ms": 180},
    "go_keepsake":     {"kind": "page", "page": "keepsake",     "transition": "slide_up",   "duration_ms": 180},
    "go_back":         {"kind": "page", "page": "@back",        "transition": "slide_down", "duration_ms": 160},
    "go_boons":        {"kind": "page", "page": "boons",        "transition": "fade",       "duration_ms": 160},
    "go_boons_detail": {"kind": "page", "page": "boons_detail", "transition": "slide_up",   "duration_ms": 200},
    "go_duos":            {"kind": "page", "page": "duos",            "transition": "fade",       "duration_ms": 160},
    "go_duo_detail":      {"kind": "page", "page": "duo_detail",      "transition": "slide_up",   "duration_ms": 180},
    "go_vows":            {"kind": "page", "page": "vows",            "transition": "fade",       "duration_ms": 160},
    "go_pins":            {"kind": "page", "page": "pins",            "transition": "fade",       "duration_ms": 160},
    "go_records":         {"kind": "page", "page": "records",         "transition": "fade",       "duration_ms": 160},
    "go_arcana":          {"kind": "page", "page": "arcana",          "transition": "fade",       "duration_ms": 160},
    "go_weapons":         {"kind": "page", "page": "weapons",         "transition": "fade",       "duration_ms": 160},
    "go_weapon_detail":   {"kind": "page", "page": "weapon_detail",   "transition": "slide_up",   "duration_ms": 180},
    "go_familiars":       {"kind": "page", "page": "familiars",       "transition": "fade",       "duration_ms": 160},
    "go_familiar_detail": {"kind": "page", "page": "familiar_detail", "transition": "slide_up",   "duration_ms": 180},
    "go_stuff":        {"kind": "page", "page": "weapons",      "transition": "fade",       "duration_ms": 160},
    "go_inv":          {"kind": "page", "page": "inventory",    "transition": "fade",       "duration_ms": 160},
    "go_garden":       {"kind": "page", "page": "garden",       "transition": "fade",       "duration_ms": 160},
    "go_cauldron":     {"kind": "page", "page": "cauldron",     "transition": "fade",       "duration_ms": 160},
    "go_market":       {"kind": "page", "page": "market",       "transition": "fade",       "duration_ms": 160},
    "go_codex":           {"kind": "page", "page": "codex",           "transition": "fade",       "duration_ms": 160},
    "go_codex_detail":    {"kind": "page", "page": "codex_detail",    "transition": "slide_up",   "duration_ms": 180},
    "go_relations":    {"kind": "page", "page": "relations",    "transition": "fade",       "duration_ms": 160},
    "go_fates":        {"kind": "page", "page": "fates",        "transition": "fade",       "duration_ms": 160},
    "go_fates_detail": {"kind": "page", "page": "fates_detail", "transition": "slide_up",   "duration_ms": 200},
    "boons_prev":      {"kind": "module", "action": "boons_prev"},
    "boons_next":      {"kind": "module", "action": "boons_next"},
    "rel_prev":        {"kind": "module", "action": "rel_prev"},
    "rel_next":        {"kind": "module", "action": "rel_next"},
    "inv_prev":        {"kind": "module", "action": "inv_prev"},
    "inv_next":        {"kind": "module", "action": "inv_next"},
    "inv_cat_0":       {"kind": "module", "action": "inv_cat", "argument": 0},
    "inv_cat_1":       {"kind": "module", "action": "inv_cat", "argument": 1},
    "inv_cat_2":       {"kind": "module", "action": "inv_cat", "argument": 2},
    "inv_cat_3":       {"kind": "module", "action": "inv_cat", "argument": 3},
    "arcana_prev":     {"kind": "module", "action": "arcana_prev"},
    "arcana_next":     {"kind": "module", "action": "arcana_next"},
    "codex_prev":      {"kind": "module", "action": "codex_prev"},
    "codex_next":      {"kind": "module", "action": "codex_next"},
    "codex_cat_0":     {"kind": "module", "action": "codex_cat", "argument": 0},
    "codex_cat_1":     {"kind": "module", "action": "codex_cat", "argument": 1},
    "codex_cat_2":     {"kind": "module", "action": "codex_cat", "argument": 2},
    "codex_cat_3":     {"kind": "module", "action": "codex_cat", "argument": 3},
}
for i in range(26):
    actions[f"boons_sel_{i}"] = {"kind": "module", "action": "boons_select", "argument": i}
    actions[f"arcana_sel_{i}"] = {"kind": "module", "action": "arcana_select", "argument": i}
    actions[f"fates_sel_{i}"] = {"kind": "module", "action": "fates_select", "argument": i}
for i in range(6):
    actions[f"weapons_sel_{i}"] = {"kind": "module", "action": "weapons_select", "argument": i}
for k in range(4):
    actions[f"weapon_asp_sel_{k}"] = {"kind": "module", "action": "weapon_aspect_select", "argument": k}
for i in range(5):
    actions[f"familiars_sel_{i}"] = {"kind": "module", "action": "familiars_select", "argument": i}
for k in range(3):
    actions[f"fam_upg_sel_{k}"] = {"kind": "module", "action": "familiar_upg_select", "argument": k}
for i in range(12):
    actions[f"duos_sel_r_{i}"] = {"kind": "module", "action": "duos_select_ready", "argument": i}
    actions[f"duos_sel_n_{i}"] = {"kind": "module", "action": "duos_select_near", "argument": i}
for i in range(160):
    actions[f"codex_sel_{i}"] = {"kind": "module", "action": "codex_select", "argument": i}
actions["bridge_harvest"]        = {"kind": "module", "action": "bridge_harvest"}
actions["bridge_claim_fates"]    = {"kind": "module", "action": "bridge_claim_fates"}
actions["bridge_equip_weapon"]   = {"kind": "module", "action": "bridge_equip_weapon"}
actions["bridge_equip_familiar"] = {"kind": "module", "action": "bridge_equip_familiar"}
actions["bridge_equip_keepsake"] = {"kind": "module", "action": "bridge_equip_keepsake"}
actions["bridge_buy_incant"]     = {"kind": "module", "action": "bridge_buy_incant"}
actions["bridge_buy_broker"]     = {"kind": "module", "action": "bridge_buy_broker"}
actions["bridge_order_mailbox"]  = {"kind": "module", "action": "bridge_order_mailbox"}
actions["bridge_claim_mailbox"]  = {"kind": "module", "action": "bridge_claim_mailbox"}
for i in range(10):
    actions[f"bridge_plant_{i}"] = {"kind": "module", "action": "bridge_plant", "argument": i}
    actions[f"mailbox_sel_{i}"]  = {"kind": "module", "action": "mailbox_select", "argument": i}
for i in range(4):
    actions[f"broker_cat_{i}"] = {"kind": "module", "action": "broker_cat", "argument": i}
for i in range(20):
    actions[f"broker_sel_{i}"] = {"kind": "module", "action": "broker_select", "argument": i}
for i in range(40):
    actions[f"incant_sel_{i}"] = {"kind": "module", "action": "incant_select", "argument": i}
for i in range(33):
    actions[f"keepsake_sel_{i}"] = {"kind": "module", "action": "keepsake_select", "argument": i}

libraries = {}
if ARM64_SHA256:
    libraries["android-arm64-v8a"] = {
        "path": "modules/android-arm64-v8a/0100A00019DE0000.so",
        "sha256": ARM64_SHA256,
    }
if WIN64_SHA256:
    libraries["windows-x86_64"] = {
        "path": "modules/windows-x86_64/0100A00019DE0000.dll",
        "sha256": WIN64_SHA256,
    }

module_block = {
    "abi": 1,
    "build_ids": ["A862861FA2EEEDEA", "5219053E5EB156BE"],
}
if libraries:
    module_block["libraries"] = libraries

manifest = {
    "format": 1,
    "name": "Hades II Nocturnal Grimoire",
    "title_id": "0100A00019DE0000",
    "min_runtime": 25,
    "requires_module": True,
    "module": module_block,
    "canvas_w": 1024,
    "canvas_h": 768,
    "background": BG_OBSIDIAN,
    "font": "file:hades2_font.txt",
    "font_atlas": "module:hades2:font",
    "haptics": {"enabled": True},
    "flags": {"auto_run_page": 1, "duos_show_near": 1},
    "persist_flags": ["auto_run_page", "duos_show_near"],
    "nav": {"color": JADE, "frame": 3},
    "debug_page": True,
    "page_binds": [
        {
            "point": "boot.game_ready",
            "equals": 1,
            "when_equal": {"page": "run", "transition": "fade", "duration_ms": 220},
            "when_not_equal": {"page": "boot", "transition": "fade", "duration_ms": 220},
        },
        {
            "point": "choice.on",
            "equals": 1,
            "when_equal": {"page": "choice", "transition": "slide_up", "duration_ms": 180},
            "when_not_equal": {"page": "run", "transition": "fade", "duration_ms": 180},
        },
    ],
    "actions": actions,
    "pages": pages,
}

out_path = os.path.join(PKG_ROOT, "dualscreen", "manifest.json")
with open(out_path, "w", encoding="utf-8") as f:
    json.dump(manifest, f, ensure_ascii=False, indent=2)

pkg_path = os.path.join(PKG_ROOT, "package.json")
pkg = {
    "format": 1,
    "type": "dual-screen-mod",
    "title_id": "0100A00019DE0000",
    "name": "Hades II Nocturnal Grimoire",
    "version": "1.0.0",
    "requires_module": True,
    "module": manifest["module"],
    "min_runtime": 25,
}
with open(pkg_path, "w", encoding="utf-8") as f:
    json.dump(pkg, f, ensure_ascii=False, indent=2)

print(f"Wrote {out_path} ({len(pages)} pages, {len(actions)} actions) and {pkg_path}")
