#!/usr/bin/env python3
"""Writes packages/Hades/dualscreen/manifest.json and packages/Hades/package.json (stdlib only).

Canvas 1240x1080 = the AYN Thor / Eden Duo Automatic 8:7 companion pane. Values come from the
native module (native/modules/hades1_reader.cpp); key names must match what it publishes. Every
picture is the game's own GUI art, decoded at runtime from the player's RomFS
("module:hades:tex:<texture path or GUIAnimations name>").
"""
import json
from pathlib import Path

PKG = Path(__file__).resolve().parents[2] / "packages" / "Hades"
BUILD_IDS = ["D41357A3DA356B09", "C7C02B758C0E1840"]  # update 1.0.38233, base
VERSION = "1.0.0"
W, H = 1240, 1080
TEX = "module:hades:tex:"
GOLD, TEXT, DIM, RED, GREEN = "#FFE8C26A", "#FFF3E6CF", "#FFA89878", "#FFE0483C", "#FF8CE08A"
OUTLINE = {"text_outline": "#EE050303", "text_outline_px": 2}
TOP, DOCK_Y = 120, 992  # content area between the header and the dock


def tex(path):
    return TEX + path


def label(x, y, scale=3, color=TEXT, text=None, bind=None, wrap=None, **kw):
    w = {"type": "label", "rect": [x, y, 0, 0], "color": color, "text_scale": scale, **OUTLINE}
    if text is not None:
        w["text"] = text
    if bind:
        w["bind_text"] = bind
    if wrap:
        w.update(wrap_width=wrap, max_lines=1, fit_text=True, text_min_scale=2)
    w.update(kw)
    return w


def value(x, y, bind, scale=4, color=TEXT, **kw):
    return {"type": "value", "rect": [x, y, 0, 0], "bind": bind, "color": color, "text_scale": scale,
            **OUTLINE, **kw}


def img(x, y, w, h, src=None, bind=None, **kw):
    out = {"type": "image", "rect": [x, y, w, h]}
    if src:
        out["src"] = tex(src)
    if bind:
        out["src_bind"] = bind
    out.update(kw)
    return out


def tap(x, y, w, h, action, **kw):
    """Invisible touch zone (drawn nothing; the module answers the action)."""
    return {"type": "button", "rect": [x, y, w, h], "text": "", "on_tap": action, "bg": "#00000000",
            "color": "#00000000", "border": 0, "text_scale": 1, "haptic": "light", **kw}


def gated(widgets, bind):
    return [{**w, "need_bind": bind} for w in widgets]


# Detail kinds: the module's Reader::Detail (action argument = kind * 100 + row).
DETAIL = {"boon": 1, "offer": 2, "duos": 3, "choice": 4, "weapon": 5, "keepsake": 6, "companion": 7,
          "door": 8, "res": 9, "pact": 10}
ROWS = {"boon": 40, "offer": 4, "duos": 40, "choice": 40, "door": 4, "res": 8}


def detail_actions():
    out = {"detail_close": {"kind": "module", "action": "detail_close"}}
    for k, kind in DETAIL.items():
        if k in ROWS:
            out.update({f"sel_{k}_{i}": {"kind": "module", "action": "detail", "argument": kind * 100 + i}
                        for i in range(ROWS[k])})
        else:
            out[f"sel_{k}"] = {"kind": "module", "action": "detail", "argument": kind * 100}
    return out


def detail_overlay(top, bottom):
    """The detail of the tapped item, over the page; a tap anywhere closes it."""
    x0, y0, w = 30, top + 20, 1180
    h = bottom - top - 80
    lx = x0 + PAD
    rx, rw = lx + 150, x0 + w - PAD - (lx + 150)
    on = "detail.on"
    wl = [{"type": "rect", "rect": [0, top, W, bottom - top], "bg": "#F7050303", "color": "#00000000", "frame": 0}]
    wl += panel(x0, y0, w, h)
    wl += [label(lx, y0 + BAND - 4, 5, GOLD, bind="detail.title", wrap=w - 2 * PAD),
           img(lx, y0 + BODY + 6, 120, 120, bind="detail.frame"),
           img(lx + 18, y0 + BODY + 24, 84, 84, bind="detail.icon"),
           img(lx + 34, y0 + BODY + 140, 52, 66, bind="detail.god_icon"),
           img(lx, y0 + BODY + 6, 120, 390, bind="detail.portrait"),
           label(rx, y0 + BODY + 8, 4, TEXT, bind="detail.sub", wrap=rw),
           label(rx, y0 + BODY + 56, 3, GREEN, bind="detail.extra", wrap=rw),
           label(rx, y0 + BODY + 100, 4, TEXT, bind="detail.text", wrap_width=rw, max_lines=8),
           label(W // 2, bottom - 34, 3, DIM, bind=u("close_hint"), align="center")]
    wl = gated(wl, on)
    # Duo / Legendary prerequisites, one row per set: green when owned
    req = {"repeat": 4, "repeat_bind": "detail.req.count", "repeat_dy": 64}
    ry = y0 + BODY + 400
    wl += [label(rx, ry - 40, 3, GOLD, bind=u("req"), need_bind="detail.req.count"),
           img(rx, ry, 44, 44, bind="detail.req.{i}.icon", **req),
           {**label(rx + 60, ry + 4, 3, GREEN, bind="detail.req.{i}.name", wrap_width=rw - 70, max_lines=2),
            "need_bind": "detail.req.{i}.ok", **req},
           {**label(rx + 60, ry + 4, 3, DIM, bind="detail.req.{i}.name", wrap_width=rw - 70, max_lines=2),
            "need_bind": "detail.req.{i}.no", **req}]
    # Pact conditions, two columns
    pact = {"repeat": 16, "repeat_bind": "detail.pact.count", "repeat_cols": 2, "repeat_dx": 452, "repeat_row_dy": 52}
    py = y0 + BODY + 100
    wl += [img(rx, py, 40, 40, bind="detail.pact.{i}.icon", **pact),
           {**label(rx + 50, py + 12, 3, TEXT, bind="detail.pact.{i}.name", wrap=250), **pact},
           {**label(rx + 440, py + 12, 3, GOLD, bind="detail.pact.{i}.value", align="right"), **pact}]
    wl.append(tap(0, top, W, bottom - top, "detail_close", need_bind=on))
    return wl


# background_confirm, measured: gold bar y 24-58, title band y 58-116, divider y 118, body from 120;
# pomegranate leaves hang down to y 200 within 56 px of each side.
BAND, BODY, PAD = 64, 128, 66


def panel(x, y, w, h, title=None, scale=4):
    """The game's own boxes (their interiors are opaque): background_confirm for big panels, with
    its title in the band, the plain Shell button for cards and rows."""
    if h >= 260:
        out = [img(x, y, w, h, "GUI\\Shell\\background_confirm", fill="slice", slice=[56, 206, 56, 24])]
        if title:
            out.append(label(x + PAD, y + BAND, scale, GOLD, bind=u(title), wrap=w - 2 * PAD))
        return out
    return [img(x, y, w, h, "GUI\\Shell\\button", fill="slice", slice=[22, 18, 22, 18])]


# UI strings, one source for the manifest (bind "ui.<key>") and the module (hades1_ui.inc).
# GAME: the game's own text id, used instead when the game's text table has it in that language.
LANGS = ["en", "fr", "de", "es", "it", "pt-BR"]  # Latin-1: what the companion font draws
UI = {
    "tab_run": ("Escape", "Évasion", "Flucht", "Huida", "Fuga", "Fuga"),
    "tab_boons": ("Boons", "Bienfaits", "Segen", "Bendiciones", "Doni", "Bênçãos"),
    "tab_duos": ("Duos", "Duos", "Duos", "Dúos", "Duetti", "Duos"),
    "tab_house": ("House", "Maison", "Haus", "Casa", "Casa", "Casa"),
    "title_boons": ("Active Boons", "Bienfaits actifs", "Aktive Segen", "Bendiciones activas", "Doni attivi", "Bênçãos ativas"),
    "title_duos": ("Duos & Legendaries", "Duos & Légendaires", "Duos & Legendäre", "Dúos y legendarias", "Duetti e leggendari", "Duos e lendárias"),
    "title_house": ("House of Hades", "Maison d'Hadès", "Das Haus des Hades", "La Casa de Hades", "La Casa di Ade", "A Casa de Hades"),
    "dd": ("Death Defiance", "Refus de la Mort", "Todesverachtung", "Desafío a la Muerte", "Sfida alla Morte", "Desafio à Morte"),
    "weapon": ("Weapon", "Arme", "Waffe", "Arma", "Arma", "Arma"),
    "keepsake": ("Keepsake", "Souvenir", "Andenken", "Recuerdo", "Ricordo", "Lembrança"),
    "companion": ("Companion", "Compagnon", "Begleiter", "Compañero", "Compagno", "Companheiro"),
    "heat": ("Heat", "Température", "Hitze", "Calor", "Calore", "Calor"),
    "doors": ("Exit Doors", "Portes de sortie", "Ausgänge", "Puertas de salida", "Porte d'uscita", "Portas de saída"),
    "boons": ("Boons", "Bienfaits", "Segen", "Bendiciones", "Doni", "Bênçãos"),
    "no_doors": ("No door open yet", "Aucune porte ouverte", "Noch keine Tür offen", "Ninguna puerta abierta", "Nessuna porta aperta", "Nenhuma porta aberta"),
    "no_boons": ("No boons yet", "Aucun bienfait", "Noch keine Segen", "Sin bendiciones", "Nessun dono", "Nenhuma bênção"),
    "none": ("None", "Aucun", "Keine", "Ninguno", "Nessuno", "Nenhum"),
    "next_run": ("Next escape", "Prochaine évasion", "Nächste Flucht", "Próxima huida", "Prossima fuga", "Próxima fuga"),
    "treasures": ("Riches of the realm", "Trésors du royaume", "Schätze des Reichs", "Tesoros del reino", "Tesori del regno", "Tesouros do reino"),
    "res_darkness": ("Darkness", "Ténèbres", "Dunkelheit", "Oscuridad", "Oscurità", "Escuridão"),
    "res_gems": ("Gemstones", "Gemmes", "Edelsteine", "Gemas", "Gemme", "Gemas"),
    "res_keys": ("Chthonic Keys", "Clés chthoniennes", "Chthonische Schlüssel", "Llaves ctónicas", "Chiavi ctonie", "Chaves ctônicas"),
    "res_nectar": ("Nectar", "Nectar", "Nektar", "Néctar", "Nettare", "Néctar"),
    "res_diamonds": ("Diamonds", "Diamants", "Diamanten", "Diamantes", "Diamanti", "Diamantes"),
    "res_ambrosia": ("Ambrosia", "Ambroisie", "Ambrosia", "Ambrosía", "Ambrosia", "Ambrosia"),
    "res_titan": ("Titan Blood", "Sang de Titan", "Titanenblut", "Sangre de titán", "Sangue di titano", "Sangue de Titã"),
    "res_obols": ("Obols", "Oboles", "Obolen", "Óbolos", "Oboli", "Óbolos"),
    "boons_empty": ("No boons yet this run", "Aucun bienfait pour l'instant", "Noch keine Segen in diesem Lauf", "Aún no hay bendiciones", "Ancora nessun dono", "Ainda nenhuma bênção"),
    "duos_empty": ("No Duo or Legendary in sight", "Aucun Duo ni Légendaire en vue", "Kein Duo oder Legendärer in Sicht", "Ningún dúo ni legendaria a la vista", "Nessun duetto o leggendario in vista", "Nenhum duo ou lendária à vista"),
    "choice_title": ("Choose a boon", "Choix de bienfait", "Segen wählen", "Elige una bendición", "Scegli un dono", "Escolha uma bênção"),
    "choice_hint": ("Green bar: brings a Duo or Legendary closer", "Barre verte : rapproche d'un Duo ou d'un Légendaire", "Grüner Balken: bringt ein Duo oder Legendären näher", "Barra verde: acerca un dúo o una legendaria", "Barra verde: avvicina un duetto o un leggendario", "Barra verde: aproxima um duo ou lendária"),
    "choice_linked": ("This god's Duos & Legendaries", "Duos & Légendaires de ce dieu", "Duos & Legendäre dieses Gottes", "Dúos y legendarias de este dios", "Duetti e leggendari di questo dio", "Duos e lendárias deste deus"),
    "choice_empty": ("Nothing to unlock with this god", "Rien à débloquer avec ce dieu", "Mit diesem Gott nichts freizuschalten", "Nada que desbloquear con este dios", "Niente da sbloccare con questo dio", "Nada a desbloquear com este deus"),
    "codex": ("From the Codex", "Extrait du Codex", "Aus dem Kodex", "Del Códice", "Dal Codice", "Do Códex"),
    "save_title": ("Your save", "Votre partie", "Dein Spielstand", "Tu partida", "La tua partita", "Seu jogo"),
    "save_runs": ("Escape attempts", "Tentatives", "Fluchtversuche", "Intentos", "Tentativi", "Tentativas"),
    "save_clears": ("Escapes", "Évasions réussies", "Fluchten", "Huidas logradas", "Fughe riuscite", "Fugas"),
    "save_heat": ("Best Heat", "Température max", "Höchste Hitze", "Calor máximo", "Calore massimo", "Calor máximo"),
    "save_weapon": ("Favorite weapon", "Arme préférée", "Lieblingswaffe", "Arma favorita", "Arma preferita", "Arma favorita"),
    "save_none": ("Your save's records show here once it is loaded", "Les records de votre partie s'afficheront ici une fois chargée", "Die Rekorde deines Spielstands erscheinen hier nach dem Laden", "Los récords de tu partida aparecerán aquí al cargarla", "I record della partita appariranno qui una volta caricata", "Os recordes do seu jogo aparecem aqui ao carregar"),
    "pact": ("Pact of Punishment", "Pacte de Châtiment", "Pakt der Strafe", "Pacto de Castigo", "Patto di Punizione", "Pacto de Punição"),
    "pact_none": ("No condition active", "Aucune condition active", "Keine Bedingung aktiv", "Ninguna condición activa", "Nessuna condizione attiva", "Nenhuma condição ativa"),
    "close_hint": ("Tap anywhere to close", "Touchez n'importe où pour fermer", "Zum Schließen irgendwo tippen", "Toca en cualquier sitio para cerrar", "Tocca ovunque per chiudere", "Toque em qualquer lugar para fechar"),
    "req": ("Requires one of each:", "Nécessite un de chaque :", "Benötigt je einen:", "Requiere uno de cada:", "Richiede uno per gruppo:", "Requer um de cada:"),
    # module-only texts
    "room": ("Chamber %d", "Salle %d", "Kammer %d", "Cámara %d", "Stanza %d", "Câmara %d"),
    "hall": ("Great Hall", "Grand Hall", "Große Halle", "Gran Salón", "Grande Sala", "Grande Salão"),
    "bedroom": ("Zagreus' Room", "Chambre de Zagreus", "Zagreus' Zimmer", "Cuarto de Zagreo", "Stanza di Zagreus", "Quarto de Zagreu"),
    "hades_room": ("Hades' Bedchamber", "Chambre d'Hadès", "Hades' Gemach", "Alcoba de Hades", "Camera di Ade", "Quarto de Hades"),
    "courtyard": ("Courtyard", "Cour", "Hof", "Patio", "Cortile", "Pátio"),
    "lvl": ("Lv.", "Niv.", "Stf.", "Nv.", "Liv.", "Nív."),
    "missing": ("Missing: ", "Manque : ", "Fehlt: ", "Falta: ", "Manca: ", "Falta: "),
    "or": (" or ", " ou ", " oder ", " o ", " o ", " ou "),
    "owned": ("Owned", "Obtenu", "Erhalten", "Obtenido", "Ottenuto", "Obtido"),
    "avail": ("Requirements met: can be offered", "Prérequis remplis : peut être proposé", "Voraussetzungen erfüllt: kann angeboten werden", "Requisitos cumplidos: puede aparecer", "Requisiti soddisfatti: può essere offerto", "Requisitos cumpridos: pode ser oferecido"),
    "duo": ("Duo", "Duo", "Duo", "Dúo", "Duetto", "Duo"),
    "legendary": ("Legendary", "Légendaire", "Legendär", "Legendaria", "Leggendario", "Lendária"),
    "duo_tag": ("DUO!", "DUO !", "DUO!", "¡DÚO!", "DUETTO!", "DUO!"),
    "legend_tag": ("LEGENDARY!", "LÉGENDAIRE !", "LEGENDÄR!", "¡LEGENDARIA!", "LEGGENDARIO!", "LENDÁRIA!"),
    "unlocks": ("Unlocks: ", "Débloque : ", "Schaltet frei: ", "Desbloquea: ", "Sblocca: ", "Desbloqueia: "),
    "upgrade": ("Upgrade", "Amélioration", "Verbesserung", "Mejora", "Potenziamento", "Melhoria"),
    "exchange": ("Exchange", "Échange", "Tausch", "Intercambio", "Scambio", "Troca"),
    "new": ("New", "Nouveau", "Neu", "Nuevo", "Nuovo", "Novo"),
    "mystery": ("Mystery", "Mystère", "Geheimnis", "Misterio", "Mistero", "Mistério"),
    "shop": ("Charon's Shop", "Boutique de Charon", "Charons Laden", "Tienda de Caronte", "Negozio di Caronte", "Loja de Caronte"),
    "devotion": ("Trial of the Gods", "Épreuve des dieux", "Prüfung der Götter", "Prueba de los dioses", "Prova degli dèi", "Prova dos deuses"),
    "heal": ("Healing", "Soin", "Heilung", "Curación", "Cura", "Cura"),
    "st_wait_game": ("Waiting for the game", "En attente du jeu", "Warte auf das Spiel", "Esperando el juego", "In attesa del gioco", "Aguardando o jogo"),
    "st_no_g": ("Lua found, _G missing", "Lua trouvé, _G introuvable", "Lua gefunden, _G fehlt", "Lua encontrado, falta _G", "Lua trovato, _G mancante", "Lua encontrado, _G ausente"),
    "st_wait_save": ("Load a save to begin", "Chargez une partie pour commencer", "Lade einen Spielstand, um zu beginnen", "Carga una partida para empezar", "Carica un salvataggio per iniziare", "Carregue um jogo para começar"),
    "err_texts": ("Game texts not found", "Textes du jeu introuvables", "Spieltexte nicht gefunden", "Textos del juego no encontrados", "Testi del gioco non trovati", "Textos do jogo não encontrados"),
    "st_ok": ("Connected", "Connecté", "Verbunden", "Conectado", "Connesso", "Conectado"),
}
GAME = {"title_house": "DeathArea", "dd": "ExtraChance", "weapon": "RunHistoryScreen_Weapon",
        "keepsake": "RunHistoryScreen_Keepsake", "companion": "RunHistoryScreen_Assist",
        "heat": "RunHistoryScreen_ShrinePoints", "res_darkness": "RoomRewardMetaPointDrop", "res_gems": "GemDrop",
        "res_keys": "LockKeyDrop", "res_nectar": "GiftDrop", "res_diamonds": "SuperGemDrop",
        "res_ambrosia": "SuperGiftDrop", "res_titan": "SuperLockKeyDrop", "duo": "Duo", "legendary": "Legendary"}


def u(key):
    """bind for a translated label"""
    return "ui." + key


def write_ui_inc():
    def cstr(s):
        return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'
    lines = ["// Generated by tools/hades/gen_manifest.py (UI strings): do not edit.",
             f"constexpr const char* kUiLangs[{len(LANGS)}]{{{', '.join(cstr(l) for l in LANGS)}}};",
             "struct UiString { const char* key; const char* game_id; const char* text[%d]; };" % len(LANGS),
             "constexpr UiString kUi[]{"]
    for k, texts in UI.items():
        assert len(texts) == len(LANGS), k
        gid = cstr(GAME[k]) if k in GAME else "nullptr"
        lines.append(f"    {{{cstr(k)}, {gid}, {{{', '.join(cstr(t) for t in texts)}}}}},")
    lines.append("};")
    (Path(__file__).resolve().parents[2] / "native" / "modules" / "hades1_ui.inc").write_text("\n".join(lines) + "\n")


TABS = [("run", "tab_run", "GUI\\Icons\\Life"), ("boons", "tab_boons", "GUI\\Screens\\BoonSelectSymbols\\Zeus2"),
        ("duos", "tab_duos", "GUI\\Screens\\BoonSelectSymbols\\Chaos2"), ("house", "tab_house", "GUI\\Icons\\Darkness")]


def chrome(title, active):
    """Header plate with the live stats, and the dock of page tabs (layout inspired by the Hades II companion)."""
    out = [img(0, 8, 790, 96, "GUI\\HUD\\ObjectiveBG", fill="slice", slice=[60, 0, 60, 0]),
           label(36, 32, 5, GOLD, bind=u(title), wrap=700)]
    stats = [("GUI\\Icons\\Life", "run.hp", "run.hp_max", RED), ("GUI\\Icons\\ExtraChance", "run.dd", None, GOLD),
             ("GUI\\Icons\\Currency", "run.obols", None, GOLD), ("GUI\\Icons\\ShrinePoint", "run.heat", None, RED)]
    for i, (icon, bind, max_bind, color) in enumerate(stats):
        x, y = 812 + (i % 2) * 214, 12 + (i // 2) * 50
        out.append(img(x, y, 42, 42, icon))
        kw = {"max_bind": max_bind, "max_sep": "/"} if max_bind else {}
        out.append(value(x + 52, y + 6, bind, 3, color, **kw))
    out.append(tap(1020, 60, 210, 50, "sel_pact"))
    for i, (page, name, icon) in enumerate(TABS):
        x = 8 + i * 308
        on = page == active
        out.append(img(x, DOCK_Y, 300, 80, "GUI\\Shell\\button_highlight" if on else "GUI\\Shell\\button",
                       fill="slice", slice=[24, 20, 24, 20], on_tap=f"go_{page}"))
        out.append(img(x + 22, DOCK_Y + 16, 48, 48, icon))
        out.append(label(x + 84, DOCK_Y + 24, 3, GOLD if on else DIM, bind=u(name)))
    return out


def boot_page():
    """Start page (before a save is loaded): title, a Codex character, the save's records, and the
    diagnostics squeezed into one line (red only when something is broken)."""
    wl = [img(W // 2 - 330, 34, 76, 76, "GUI\\Icons\\Hades_Symbol_01"),
          img(W // 2 + 254, 34, 76, 76, "GUI\\Icons\\Hades_Symbol_01"),
          label(W // 2, 40, 11, GOLD, "HADES", align="center"),
          label(W // 2, 136, 4, TEXT, bind="boot.status", align="center")]
    # Codex character: name and epithet in the band, portrait strip, quote
    x, y, w, h = 12, 196, 1216, 600
    wl += panel(x, y, w, h)
    wl += [label(x + PAD, y + BAND - 4, 5, GOLD, bind="codex.name", wrap=520),
           label(x + w - PAD, y + BAND + 4, 3, DIM, bind="codex.title", align="right", wrap=560),
           img(x + PAD, y + BODY, 136, 442, bind="codex.portrait"),
           label(x + PAD + 170, y + BODY + 8, 3, GOLD, bind=u("codex")),
           label(x + PAD + 170, y + BODY + 56, 5, TEXT, bind="codex.text",
                 wrap_width=w - 2 * PAD - 170, max_lines=9)]
    # The save's records (GameState can be there before the House loads)
    y = 806
    wl += panel(12, y, 1216, 226)
    wl += [label(12 + 40, y + 26, 3, GOLD, bind=u("save_title")),
           label(W // 2, y + 120, 3, DIM, bind=u("save_none"), align="center", need_bind="save.off")]
    stats = [("save_runs", "save.runs", "GUI\\Icons\\Hades_Symbol_01", TEXT),
             ("save_clears", "save.clears", "GUI\\Icons\\RunClearStar", GOLD),
             ("save_heat", "save.heat", "GUI\\Icons\\ShrinePoint", RED)]
    for i, (name, bind, icon, col) in enumerate(stats):
        sx = 40 + i * 300
        wl += [img(sx, y + 80, 64, 64, icon, need_bind="save.on"),
               value(sx + 80, y + 82, bind, 6, col, need_bind="save.on"),
               label(sx, y + 168, 3, DIM, bind=u(name), wrap=270, need_bind="save.on")]
    sx = 940
    wl += [img(sx, y + 62, 56, 88, bind="save.weapon_icon", src_rect=[0, 0.06, 1, 0.56], need_bind="save.on"),
           label(sx + 68, y + 86, 3, TEXT, bind="save.weapon", wrap=200, need_bind="save.on"),
           label(sx, y + 168, 3, DIM, bind=u("save_weapon"), wrap=270, need_bind="save.on")]
    # Diagnostics: one dim line, or the error in red
    wl += [label(W // 2, 1050, 3, DIM, bind="boot.footer", align="center", need_bind="boot.no_err"),
           label(W // 2, 1050, 3, RED, bind="boot.err", align="center", need_bind="boot.has_err")]
    return {"id": "boot", "title": "Hades", "widgets": wl}


def card(x, y, w, h, title, bind):
    """Keepsake / companion card: title, the game's icon, the name."""
    return panel(x, y, w, h) + [
        label(x + w // 2, y + 14, 3, DIM, bind=u(title), align="center"),
        img(x + w // 2 - 42, y + 48, 84, 84, bind=bind + "_icon"),
        label(x + w // 2, y + h - 40, 3, TEXT, bind=bind, wrap=w - 30, align="center")]


def run_page():
    wl = chrome("tab_run", "run")
    L, R, CW = 12, 624, 604
    # Biome (title band), room and life (body)
    y = TOP
    wl += panel(L, y, CW, 300)
    wl += [label(L + PAD, y + BAND - 4, 5, GOLD, bind="run.biome", wrap=CW - 2 * PAD),
           img(L + PAD, y + BODY + 2, 92, 140, bind="run.biome_icon", src_rect=[0, 0.12, 1, 0.66]),
           label(L + 178, y + BODY + 8, 4, TEXT, bind="run.room_label", wrap=360),
           img(L + 178, y + BODY + 66, 40, 40, "GUI\\Icons\\Life"),
           {"type": "bar", "rect": [L + 228, y + BODY + 74, 310, 26], "bind": "run.hp", "max_bind": "run.hp_max",
            "color": RED, "bg": "#FF2A0E0C", "frame": 0},
           value(L + 538, y + BODY + 110, "run.hp", 3, TEXT, max_bind="run.hp_max", max_sep=" / ", align="right")]
    # Death defiances as the HUD's own icons
    y = TOP + 306
    wl += panel(L, y, CW, 88)
    wl += [label(L + 26, y + 28, 3, DIM, bind=u("dd")),
           img(L + 290, y + 22, 44, 44, "GUI\\Icons\\ExtraChance", repeat=6, repeat_bind="run.dd", repeat_dx=52),
           label(L + 290, y + 28, 3, DIM, bind=u("none"), need_bind="run.dd_none")]
    # Weapon and aspect
    y = TOP + 400
    wl += panel(L, y, CW, 290, "weapon", 3)
    wl += [img(L + PAD, y + BODY + 2, 88, 134, bind="run.weapon_icon", src_rect=[0, 0.06, 1, 0.54]),
           label(L + 174, y + BODY + 14, 4, GOLD, bind="run.weapon", wrap=380),
           label(L + 174, y + BODY + 72, 3, TEXT, bind="run.aspect", wrap=380),
           tap(L, y, CW, 290, "sel_weapon")]
    # Keepsake and companion
    y = TOP + 696
    wl += card(L, y, 298, 172, "keepsake", "run.keepsake")
    wl += card(L + 306, y, 298, 172, "companion", "run.companion")
    wl += [tap(L, y, 298, 172, "sel_keepsake"), tap(L + 306, y, 298, 172, "sel_companion")]
    # Exit doors
    y = TOP
    wl += panel(R, y, CW, 420, "doors")
    door = {"repeat": 4, "repeat_bind": "doors.count", "repeat_dy": 64}
    wl += [img(R + PAD, y + BODY + 8, 58, 58, bind="doors.{i}.icon", **door),
           {**label(R + PAD + 74, y + BODY + 22, 4, TEXT, bind="doors.{i}.label", wrap=420), **door},
           tap(R + PAD - 10, y + BODY, CW - 2 * PAD + 20, 64, "sel_door_{i}", **door),
           label(R + CW // 2, y + BODY + 120, 3, DIM, bind=u("no_doors"), align="center", need_bind="doors.none")]
    # Boon icons at a glance
    y = TOP + 428
    wl += panel(R, y, CW, 440, "boons")
    wl += [value(R + CW - PAD, y + BAND - 2, "boons.count", 4, GOLD, align="right"),
           label(R + CW // 2, y + BODY + 130, 3, DIM, bind=u("no_boons"), align="center", need_bind="boons.none")]
    grid = {"repeat": 18, "repeat_bind": "boons.count", "repeat_cols": 6, "repeat_dx": 80, "repeat_row_dy": 90}
    wl += [img(R + 62, y + BODY + 6, 76, 76, bind="boons.{i}.frame", **grid),
           img(R + 73, y + BODY + 17, 54, 54, bind="boons.{i}.icon", **grid),
           tap(R + 62, y + BODY + 6, 76, 76, "sel_boon_{i}", **grid)]
    wl += detail_overlay(TOP, DOCK_Y)
    return {"id": "run", "title": "Évasion", "widgets": wl}


def house_page():
    wl = chrome("title_house", "house")
    y = TOP
    wl += panel(12, y, 1216, 340)
    wl += [label(12 + PAD, y + BAND - 4, 5, GOLD, bind="house.room", wrap=700),
           label(12 + PAD, y + BODY + 6, 3, DIM, bind=u("next_run")),
           img(12 + PAD, y + BODY + 44, 84, 140, bind="run.weapon_icon", src_rect=[0, 0.06, 1, 0.56]),
           label(178, y + BODY + 50, 4, GOLD, bind="run.weapon", wrap=420),
           label(178, y + BODY + 102, 3, TEXT, bind="run.aspect", wrap=420),
           img(178, y + BODY + 140, 40, 40, "GUI\\Icons\\ShrinePoint"),
           label(228, y + BODY + 148, 3, DIM, bind=u("heat")), value(332, y + BODY + 142, "run.heat", 4, RED),
           tap(12 + PAD, y + BODY + 40, 560, 96, "sel_weapon"), tap(170, y + BODY + 136, 300, 50, "sel_pact")]
    for i, (name, bind) in enumerate([("keepsake", "run.keepsake"), ("companion", "run.companion")]):
        x = 680 + i * 260
        wl += [label(x + 120, y + BODY + 6, 3, DIM, bind=u(name), align="center"),
               img(x + 72, y + BODY + 40, 96, 96, bind=bind + "_icon"),
               label(x + 120, y + BODY + 148, 3, TEXT, bind=bind, wrap=240, align="center"),
               tap(x, y + BODY, 240, 180, "sel_" + name)]
    y = TOP + 348
    wl += panel(12, y, 1216, 520, "treasures")
    res = [("res_darkness", "res.darkness", "GUI\\Icons\\Darkness"), ("res_gems", "res.gems", "GUI\\Icons\\Gems"),
           ("res_keys", "res.keys", "GUI\\Icons\\LockKey"), ("res_nectar", "res.nectar", "GUI\\Icons\\Gift"),
           ("res_diamonds", "res.diamonds", "GUI\\Icons\\SuperGems"), ("res_ambrosia", "res.ambrosia", "GUI\\Icons\\SuperGift"),
           ("res_titan", "res.titan", "GUI\\Icons\\Blood"), ("res_obols", "run.obols", "GUI\\Icons\\Currency")]
    for i, (name, bind, icon) in enumerate(res):
        x, yy = 12 + PAD + (i % 2) * 570, y + BODY + 14 + (i // 2) * 90
        wl += [img(x, yy, 60, 60, icon), label(x + 78, yy + 16, 3, DIM, bind=u(name)),
               value(x + 490, yy + 8, bind, 5, TEXT, align="right"), tap(x - 10, yy - 10, 520, 80, f"sel_res_{i}")]
    wl += detail_overlay(TOP, DOCK_Y)
    return {"id": "house", "title": "Maison", "widgets": wl}


def boons_page():
    sid = "boons_scroll"
    row = {"scroll": sid, "repeat": 40, "repeat_bind": "boons.count", "repeat_dy": 120}
    top = TOP
    wl = chrome("title_boons", "boons") + [
        img(12, top, 1196, 112, "GUI\\Shell\\button", fill="slice", slice=[22, 18, 22, 18], **row),
        img(26, top + 8, 96, 96, bind="boons.{i}.frame", **row),
        img(40, top + 22, 68, 68, bind="boons.{i}.icon", **row),
        {**label(142, top + 20, 4, TEXT, bind="boons.{i}.name", wrap=900), **row},
        {**label(142, top + 68, 3, DIM, bind="boons.{i}.info", wrap=900), **row},
        img(1116, top + 20, 54, 72, bind="boons.{i}.god_icon", **row),
        tap(12, top, 1196, 112, "sel_boon_{i}", **row),
        label(W // 2, (top + DOCK_Y - 8) // 2, 4, DIM, bind=u("boons_empty"), align="center", need_bind="boons.none"),
    ]
    scrolls = [{"id": sid, "rect": [12, top, 1216, DOCK_Y - top - 8], "count_bind": "boons.count", "row_h": 120,
                "bar": GOLD, "bar_track": "#33FFFFFF", "bar_w": 6}]
    wl += detail_overlay(TOP, DOCK_Y)
    return {"id": "boons", "title": "Bienfaits", "widgets": wl, "scrolls": scrolls}


def linked_rows(prefix, sid, top, bottom, empty_text):
    row = {"scroll": sid, "repeat": 40, "repeat_bind": f"{prefix}.count", "repeat_dy": 136}
    p = prefix + ".{i}"
    return [
        img(12, top, 1196, 128, "GUI\\Shell\\button", fill="slice", slice=[22, 18, 22, 18], **row),
        # can be offered now: a marker on the edge, not a frame (a frame reads as "selected")
        {"type": "rect", "rect": [14, top + 10, 8, 108], "bg": GREEN, "color": "#00000000", "frame": 0,
         "need_bind": f"{p}.avail", **row},
        {"type": "rect", "rect": [16, top + 4, 1188, 120], "bg": "#60000000", "color": "#00000000",
         "need_bind": f"{p}.owned", **row},
        img(24, top + 15, 98, 98, "GUI\\Screens\\BoonIconFrames\\duo", **row),
        img(39, top + 30, 68, 68, bind=f"{p}.icon", **row),
        {**label(142, top + 14, 4, TEXT, bind=f"{p}.name", wrap=760), **row},
        {**label(142, top + 58, 3, DIM, bind=f"{p}.kind", wrap=760), **row},
        {**label(142, top + 92, 3, GREEN, bind=f"{p}.need", wrap_width=1040, max_lines=1), **row},  # ellipsis, no shrink
        img(1000, top + 18, 52, 66, bind=f"{p}.g1", **row),
        img(1060, top + 18, 52, 66, bind=f"{p}.g2", **row),
        {**label(1186, top + 26, 4, GOLD, bind=f"{p}.progress", align="right", need_bind=f"{p}.wait"), **row},
        {**label(1186, top + 26, 4, GREEN, bind=f"{p}.progress", align="right", need_bind=f"{p}.avail"), **row},
        {**label(1186, top + 26, 4, DIM, bind=f"{p}.progress", align="right", need_bind=f"{p}.owned"), **row},
        tap(12, top, 1196, 128, f"sel_{prefix}_{{i}}", **row),
        label(W // 2, (top + bottom) // 2, 4, DIM, bind=u(empty_text), align="center", need_bind=f"{prefix}.none"),
    ], [{"id": sid, "rect": [12, top, 1216, bottom - top], "count_bind": f"{prefix}.count", "row_h": 136,
         "bar": GOLD, "bar_track": "#33FFFFFF", "bar_w": 6}]


def duos_page():
    rows, scrolls = linked_rows("duos", "duos_scroll", TOP, DOCK_Y - 8, "duos_empty")
    return {"id": "duos", "title": "Duos", "widgets": chrome("title_duos", "duos") + rows + detail_overlay(TOP, DOCK_Y),
            "scrolls": scrolls}


def choice_page():
    wl = panel(12, 8, 1216, 270) + [
        label(12 + PAD, 8 + BAND - 4, 5, GOLD, bind="choice.god", wrap=1000),
        img(12 + PAD, 8 + BODY + 4, 70, 110, bind="choice.god_icon"),
        label(12 + PAD + 92, 8 + BODY + 18, 4, TEXT, bind=u("choice_title")),
        label(12 + PAD + 92, 8 + BODY + 70, 3, DIM, bind=u("choice_hint"), wrap=1000),
    ]
    top = 286
    offer = {"repeat": 4, "repeat_bind": "offers.count", "repeat_dy": 146}
    wl += [
        img(12, top, 1216, 138, "GUI\\Shell\\button", fill="slice", slice=[22, 18, 22, 18], **offer),
        {"type": "rect", "rect": [14, top + 10, 8, 118], "bg": GREEN, "color": "#00000000", "frame": 0,
         "need_bind": "offers.{i}.hot", **offer},
        img(28, top + 9, 120, 120, bind="offers.{i}.frame", **offer),
        img(46, top + 27, 84, 84, bind="offers.{i}.icon", **offer),
        {**label(170, top + 20, 5, TEXT, bind="offers.{i}.name", wrap=1020), **offer},
        {**label(170, top + 88, 3, DIM, bind="offers.{i}.info", wrap=260), **offer},
        {**label(1200, top + 86, 4, GREEN, bind="offers.{i}.tag", align="right", wrap=740,
                 need_bind="offers.{i}.hot"), **offer},
        {**label(1200, top + 88, 3, DIM, bind="offers.{i}.tag", align="right", wrap=740,
                 need_bind="offers.{i}.cold"), **offer},
        tap(12, top, 1216, 138, "sel_offer_{i}", **offer),
    ]
    lt = top + 3 * 146 + 6
    wl += [label(24, lt, 3, GOLD, bind=u("choice_linked"))]
    rows, scrolls = linked_rows("choice", "choice_scroll", lt + 40, H - 6, "choice_empty")
    return {"id": "choice", "title": "Choix", "widgets": wl + rows + detail_overlay(0, H),
            "scrolls": scrolls}


def manifest():
    mode_pages = [(0, "boot"), (1, "house"), (2, "run"), (3, "choice")]
    return {
        "format": 1, "name": "Hades Companion", "title_id": "0100535012974000", "min_runtime": 25,
        "requires_module": True, "module": {"abi": 1, "build_ids": BUILD_IDS},
        "canvas_w": W, "canvas_h": H, "background": "#FF0A0605",
        # Hades1::ArtProvider (hades1_art.cpp) serves the system-font atlas under this key.
        "font": "file:hades_font.txt", "font_atlas": "module:hades:font",
        "haptics": {"enabled": True}, "nav": {"color": GREEN, "frame": 3},
        "preload": [tex(t) for t in ["GUI\\Shell\\background_confirm", "GUI\\HUD\\ObjectiveBG",
                                     "GUI\\Shell\\button", "GUI\\Shell\\button_highlight"]],
        # The module's "mode" follows the game: 0 loading, 1 House, 2 run, 3 boon menu.
        "page_binds": [{"point": "mode", "equals": v,
                        "when_equal": {"page": p, "transition": "slide_up" if p == "choice" else "fade",
                                       "duration_ms": 200}} for v, p in mode_pages],
        "actions": {**{f"go_{p}": {"kind": "page", "page": p, "transition": "fade", "duration_ms": 150}
                       for p, _, _ in TABS}, **detail_actions()},
        "pages": [boot_page(), run_page(), house_page(), boons_page(), duos_page(), choice_page()],
    }


def main():
    (PKG / "dualscreen").mkdir(parents=True, exist_ok=True)
    (PKG / "dualscreen" / "manifest.json").write_text(json.dumps(manifest(), ensure_ascii=False, indent=1) + "\n")
    (PKG / "dualscreen" / "hades_font.txt").write_text("HADES_FONT_V1")
    package = {"format": 1, "type": "dual-screen-mod", "title_id": "0100535012974000", "name": "Hades Companion",
               "version": VERSION, "requires_module": True, "module": {"abi": 1, "build_ids": BUILD_IDS},
               "min_runtime": 25}
    (PKG / "package.json").write_text(json.dumps(package, indent=2) + "\n")
    write_ui_inc()


if __name__ == "__main__":
    main()
