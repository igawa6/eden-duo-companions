// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>

namespace totk_i18n {

enum LangId : int {
    LANG_FR = 0,
    LANG_EN = 1,
    LANG_DE = 2,
    LANG_ES = 3,
    LANG_IT = 4,
    LANG_NL = 5,
    LANG_RU = 6,
    LANG_JA = 7,
    LANG_KO = 8,
    LANG_ZH_CN = 9,
    LANG_ZH_TW = 10,
    LANG_COUNT = 11
};

struct LangMeta {
    const char* code;      // Pref key ("FR", "EN", ...)
    const char* mals_code; // Primary RomFS Mals folder ("EUfr", "EUen", ...)
    const char* mals_alt;  // Fallback RomFS Mals folder ("USfr", "USen", ...)
    const char* btn_label; // Display label on language button
};

inline constexpr std::array<LangMeta, LANG_COUNT> kLangs = {{
    {"FR",    "EUfr", "USfr", "LANG: FR"},
    {"EN",    "EUen", "USen", "LANG: EN"},
    {"DE",    "EUde", "EUde", "LANG: DE"},
    {"ES",    "EUes", "USes", "LANG: ES"},
    {"IT",    "EUit", "EUit", "LANG: IT"},
    {"NL",    "EUnl", "EUnl", "LANG: NL"},
    {"RU",    "EUru", "EUru", "LANG: RU"},
    {"JA",    "JPja", "JPja", "LANG: JA"},
    {"KO",    "KRko", "KRko", "LANG: KO"},
    {"ZH-CN", "CNzh", "CNzh", "LANG: ZH"},
    {"ZH-TW", "TWzh", "TWzh", "LANG: TW"},
}};

inline int ParseLangCode(const char* s) {
    if (!s || !s[0]) return LANG_FR;
    for (int i = 0; i < LANG_COUNT; ++i) {
        if (std::strcmp(kLangs[i].code, s) == 0) return i;
    }
    return LANG_FR;
}

struct UiStrings {
    const char* nav_ready;
    const char* nav_map;
    const char* nav_inv;
    const char* nav_comp;
    const char* nav_quests;

    const char* ready_sensor;
    const char* ready_map;
    const char* ready_abilities;
    const char* ready_sages;
    const char* ready_sages_sub;
    const char* ready_equip_title;
    const char* ready_weapon;
    const char* ready_bow;
    const char* ready_shield;

    const char* map_layers;
    const char* map_sky;
    const char* map_surface;
    const char* map_depths;
    const char* map_filters_btn;
    const char* map_todo;
    const char* map_bosses;
    const char* map_sel_point;
    const char* map_teleport;
    const char* map_center_link;
    const char* map_clear;
    const char* map_pin_off;
    const char* map_pin_on;

    const char* inv_tabs[7];
    const char* inv_gear_sorts[3];
    const char* inv_armor_sorts[3];
    const char* inv_mat_filters[6];
    const char* inv_food_filters[6];
    const char* inv_zonai_filters[5];
    const char* inv_grimoire;
    const char* inv_sets;
    const char* inv_close;
    const char* inv_equipped;
    const char* inv_hold;
    const char* inv_put_away;
    const char* inv_fuse;
    const char* inv_arrow;
    const char* inv_sensor;
    const char* inv_zonai_extract;
    const char* inv_zonai_fuse;

    const char* rec_filters[4];
    const char* comp_cats[5];
    const char* comp_filters[3];
    const char* comp_track;
    const char* comp_missing;
    const char* comp_photo;
    const char* comp_bought;

    const char* quest_tabs[4];
    const char* quest_filters[4];
    const char* quest_done;
    const char* quest_active;
    const char* quest_ready;
    const char* quest_place_pin;
    const char* quest_open_map;
    const char* quest_journal_hdr;

    // Extended UI strings for full automatic localization (no hardcoded French in manifest/runtime)
    const char* ready_no_effect;
    const char* ready_endur;
    const char* ready_stealth;
    const char* ready_battery;
    const char* abilities[6];
    const char* sage_names[5];
    const char* stat_atk;
    const char* stat_guard;
    const char* stat_dur;
    const char* stat_crit;
    const char* stat_arrows_short;

    const char* map_regions_btn;
    const char* map_blood_moon_btn;
    const char* map_filters_title;
    const char* map_show_all;
    const char* map_hide_all;
    const char* map_categories;
    const char* map_boss_species;
    const char* map_cat_names[6];
    const char* map_todo_mode_title;
    const char* map_todo_mode_sub;
    const char* map_boss_species_names[7];
    const char* map_boss_short_names[7];
    const char* map_layer_names[3];
    const char* map_layer_short[3];

    const char* map_sensor_modes[4];   // Off, Shrines, Chests, Bubbulfrogs
    const char* map_sensor_tabs[5];    // Pouch, Ingredients, Monsters, Critters/Ore, Weapons/Bows
    const char* map_regions_title;
    const char* map_btrk_title;
    const char* map_btrk_locate;

    const char* status_active;
    const char* status_hidden;
    const char* status_ready;
    const char* status_todo;
    const char* status_all;
    const char* korok_status[4];       // Hidden, To find, Found, All

    const char* inv_wpn_filters[4];    // All, 1H, 2H, Spear
    const char* inv_fsim_btn;
    const char* inv_fplan_btn;
    const char* inv_fplan_all;
    const char* inv_fplan_eq;
    const char* inv_sets_quick;
    const char* inv_sets_auto;
    const char* inv_sets_equip;
    const char* inv_sets_save;
    const char* inv_ok;
};

inline const UiStrings& GetUiStrings(int lang) {
    static constexpr UiStrings kTable[6] = {
        // 0: FR
        {
            "TABLETTE", "CARTE", "SAC", "ENCYCL.", "JOURNAL",
            "CAPTEUR PRU'HA", "CARTE", "POUVOIRS", "SERMENTS", "SAGES", "ÉQUIPEMENT ACTIF", "ARME", "ARC", "BOUCLIER",
            "COUCHES D'HYRULE", "CIEL · ARCHIPELS", "SURFACE · HYRULE", "PROFONDEURS", "FILTRES & BOSS", "À FAIRE SEUL.", "BOSS MAJEURS",
            "POINT SÉLECTIONNÉ", "TÉLÉPORTATION", "CENTRER SUR LINK", "EFFACER", "+ REPÈRE", "REPÈRE : ON",
            {"ARMES", "ARCS", "BOUCLIERS", "ARMURES", "MATÉRIAUX", "PLATS", "SONEAU"},
            {"ORDRE DU SAC", "PUISSANCE MAX", "DURABILITÉ MAX"},
            {"PAR SET", "DÉFENSE", "SAC JEU"},
            {"TOUT", "FAVORIS", "MONSTR.", "ÉLÉM.", "GEMMES", "SOIN"},
            {"TOUT", "FAVORIS", "COEURS", "ENDUR.", "BONUS", "REMÈD."},
            {"TOUT", "FAVORIS", "MOBILITÉ", "COMBAT", "UTILITAIRE"},
            "GRIMOIRE", "TENUES", "FERMER", "ÉQUIPÉ",
            "PRENDRE\nEN MAIN", "TOUT\nRANGER", "AMALGAMER", "SUR\nFLÈCHE", "CAPTEUR",
            "SORTIR CAPSULE SONNEAU", "AMALGAMER ARME / BOUCLIER",
            {"TOUT", "PRÊTES", "PLATS", "REMÈDES"},
            {"FAUNE", "MONSTRES", "MATÉRIAUX", "ÉQUIP.", "TRÉSORS"},
            {"TOUTES", "À PHOTOGRAPHIER", "ACQUISES"},
            "CIBLER AU CAPTEUR", "À PHOTOGRAPHIER", "PHOTOGRAPHIÉ", "ACHETÉ (FARAS)",
            {"PRINCIPALES", "SANCTUAIRES", "SECONDAIRES", "MISSIONS"},
            {"TOUTES", "EN COURS", "À FAIRE", "TERMINÉES"},
            "TERMINÉE", "EN COURS", "NON DÉCOUVERTE", "PLACER SUR LA CARTE", "CARTE", "JOURNAL DE PRU'HA",
            // Extended UI
            "AUCUN EFFET", "ENDUR.", "DISCRET", "BATTERIE",
            {"EMPRISE", "AMALGAME", "INFILTRATION", "RÉTROSP.", "DUPLICATA", "APP. PHOTO"},
            {"Babil", "Yunobo", "Sidon", "Riju", "Mineru"},
            "ATQ", "GARDE", "DUR", "CRITIQUE", "fl.",
            "RÉGIONS", "LUNE DE SANG & BOSS", "FILTRES CARTE & BOSS", "TOUT ACTIVER", "TOUT MASQUER", "CATÉGORIES", "ESPÈCES DE BOSS",
            {"Sanctuaires & Racines", "Tours", "Larmes & Temples", "Villes, Relais & Grottes", "Noix Korogus", "Boss Majeurs"},
            "MODE : À FAIRE UNIQUEMENT", "Masque les éléments terminés",
            {"Lithoroks", "Hinox & Stalnox", "Moldarquors", "Gigatraciens", "Golems max", "Griotors", "Fantômes de Ganon"},
            {"Lithorok", "Hinox", "Moldarquor", "Frox", "Golemax", "Griock", "Fantôme Ganon"},
            {"SURFACE - ROYAUME D'HYRULE", "CIEL - ARCHIPELS CÉLESTES", "PROFONDEURS D'HYRULE"},
            {"SURFACE", "CIEL", "PROFONDEURS"},
            {"DÉSACTIVÉ", "SANCTUAIRES", "COFFRES", "ÉLUSIS"},
            {"SAC", "INGRÉDIENTS", "MONSTRES", "FAUNE / MIN.", "ARMES / ARCS"},
            "COMPLÉTION PAR RÉGION", "LUNE DE SANG & MÉDAILLES BOSS", "LOCALISER PROCHAIN",
            "ACTIF", "MASQUÉ", "PRÊT", "À FAIRE", "TOUS",
            {"MASQUÉ", "À TROUVER", "TROUVÉS", "TOUS"},
            {"TOUT", "1M", "2M", "LANCE"},
            "COMPARATEUR", "LISTE FÉES", "TOUTES TENUES", "ÉQUIPÉES",
            "TENUES RAPIDES", "AUTO 3/3", "ÉQUIPER CE SET", "MÉMORISER", "OK"
        },
        // 1: EN
        {
            "PAD", "MAP", "BAG", "COMPEND.", "LOG",
            "PURAH SENSOR", "MAP", "ABILITIES", "VOWS", "SAGES", "ACTIVE GEAR", "WEAPON", "BOW", "SHIELD",
            "HYRULE LAYERS", "SKY · ISLANDS", "SURFACE · HYRULE", "DEPTHS", "FILTERS & BOSSES", "TODO ONLY", "MAJOR BOSSES",
            "SELECTED POINT", "FAST TRAVEL", "CENTER ON LINK", "CLEAR", "+ PIN", "PIN : ON",
            {"WEAPONS", "BOWS", "SHIELDS", "ARMOR", "MATERIALS", "MEALS", "ZONAI"},
            {"BAG ORDER", "MAX POWER", "MAX DURAB."},
            {"BY SET", "DEFENSE", "BAG ORDER"},
            {"ALL", "FAV.", "MONSTER", "ELEM.", "GEMS", "HEAL"},
            {"ALL", "FAV.", "HEARTS", "STAM.", "BUFF", "ELIXIR"},
            {"ALL", "FAV.", "MOBILITY", "COMBAT", "UTILITY"},
            "RECIPES", "OUTFITS", "CLOSE", "EQUIPPED",
            "HOLD\nITEMS", "PUT\nAWAY", "FUSE", "ATTACH\nARROW", "SENSOR",
            "TAKE OUT ZONAI CAPSULE", "FUSE TO WEAPON / SHIELD",
            {"ALL", "READY", "MEALS", "ELIXIRS"},
            {"CREATURES", "MONSTERS", "MATERIALS", "EQUIP.", "TREASURE"},
            {"ALL", "MISSING PHOTO", "ACQUIRED"},
            "TRACK WITH SENSOR", "NEED PHOTO", "PHOTOGRAPHED", "BOUGHT (ROBBIE)",
            {"MAIN QUESTS", "SHRINE", "SIDE ADV.", "SIDE QUESTS"},
            {"ALL", "ACTIVE", "TODO", "DONE"},
            "COMPLETE", "ACTIVE", "UNDISCOVERED", "PIN ON MAP", "MAP", "PURAH PAD LOG",
            // Extended UI
            "NO EFFECT", "STAM.", "STEALTH", "BATTERY",
            {"ULTRAHAND", "FUSE", "ASCEND", "RECALL", "AUTOBUILD", "CAMERA"},
            {"Tulin", "Yunobo", "Sidon", "Riju", "Mineru"},
            "ATK", "GUARD", "DUR", "LOW DUR", "arr.",
            "REGIONS", "BLOOD MOON & BOSSES", "MAP & BOSS FILTERS", "SHOW ALL", "HIDE ALL", "CATEGORIES", "BOSS SPECIES",
            {"Shrines & Lightroots", "Towers", "Tears & Temples", "Towns, Stables & Caves", "Korok Seeds", "Major Bosses"},
            "MODE: TO-DO ONLY", "Hides completed markers",
            {"Stone Talus", "Hinox & Stalnox", "Molduga", "Frox", "Flux Construct", "Gleeok", "Phantom Ganon"},
            {"Talus", "Hinox", "Molduga", "Frox", "Flux Constr.", "Gleeok", "Phantom G."},
            {"SURFACE - KINGDOM OF HYRULE", "SKY - SKY ISLANDS", "HYRULE DEPTHS"},
            {"SURFACE", "SKY", "DEPTHS"},
            {"OFF", "SHRINES", "CHESTS", "BUBBULFROG"},
            {"POUCH", "INGREDIENTS", "MONSTERS", "CRITTERS / ORE", "WEAPONS / BOWS"},
            "REGION COMPLETION", "BLOOD MOON & BOSS MEDALS", "LOCATE NEXT",
            "ON", "HIDDEN", "READY", "TO-DO", "ALL",
            {"HIDDEN", "UNFOUND", "FOUND", "ALL"},
            {"ALL", "1H", "2H", "SPEAR"},
            "FUSE COMP.", "FAIRY LIST", "ALL ARMOR", "EQUIPPED",
            "QUICK OUTFITS", "AUTO 3/3", "EQUIP THIS SET", "SAVE SET", "OK"
        },
        // 2: DE
        {
            "PAD", "KARTE", "TASCHE", "HANDBUCH", "TAGEBUCH",
            "PURAH-SENSOR", "KARTE", "FÄHIGK.", "SCHWÜRE", "WEISE", "AKTIVE AUSRÜST.", "WAFFE", "BOGEN", "SCHILD",
            "EBENEN HYRULES", "HIMMEL", "OBERFLÄCHE", "UNTERGRUND", "FILTER & BOSSE", "NUR OFFENE", "HAUPTBOSSE",
            "AUSWAHL", "TELEPORT", "ZENTRIEREN", "LÖSCHEN", "+ PIN", "PIN : AN",
            {"WAFFEN", "BÖGEN", "SCHILDE", "RÜSTUNG", "MATER.", "GERICHTE", "SONAU"},
            {"TASCHE", "MAX STÄRKE", "MAX HALT."},
            {"NACH SET", "SCHUTZ", "TASCHE"},
            {"ALLE", "FAV.", "MONST.", "ELEM.", "EDELST.", "HEIL."},
            {"ALLE", "FAV.", "HERZEN", "AUSDAU.", "EFFEKT", "MEDIZ."},
            {"ALLE", "FAV.", "MOBIL", "KAMPF", "WERKZEUG"},
            "REZEPTE", "SETS", "SCHLIESS.", "ANGELEGT",
            "IN DIE\nHAND", "WEG-\nSTECKEN", "SYNTHESE", "AN\nPFEIL", "SENSOR",
            "SONAU-KAPSEL NEHMEN", "MIT WAFFE/SCHILD SYNTH.",
            {"ALLE", "BEREIT", "ESSEN", "MEDIZIN"},
            {"TIERE", "MONSTER", "MATERIAL", "AUSRÜST.", "SCHÄTZE"},
            {"ALLE", "OHNE FOTO", "ERFASST"},
            "MIT SENSOR SUCHEN", "FOTO FEHLT", "FOTOGRAFIERT", "GEKAUFT",
            {"HAUPTZIELE", "SCHREINE", "EPISODEN", "NEBENAUF."},
            {"ALLE", "AKTIV", "OFFEN", "FERTIG"},
            "ERLEDIGT", "AKTIV", "UNENTDECKT", "AUF KARTE ZEIGEN", "KARTE", "PURAH-TAGEBUCH",
            // Extended UI
            "KEIN EFFEKT", "AUSDAU.", "SCHLEICH.", "BATTERIE",
            {"ULTRAHAND", "SYNTHESE", "DECKENSPR.", "ZEITUMK.", "BAU-AUTO.", "FOTOMODUL"},
            {"Tulin", "Yunobo", "Sidon", "Riju", "Mineru"},
            "ANG", "SCHUTZ", "HALT", "KRITISCH", "Pf.",
            "REGIONEN", "BLUTMOND & BOSSE", "KARTEN- & BOSSFILTER", "ALLE AN", "ALLE AUS", "KATEGORIEN", "BOSSARTEN",
            {"Schreine & Wurzeln", "Türme", "Tränen & Tempel", "Orte, Ställe & Höhlen", "Krog-Samen", "Hauptbosse"},
            "MODUS: NUR OFFENE", "Blendet erledigte Ziele aus",
            {"Iwaroks", "Hinox & Stalnox", "Moldoras", "Frox", "Konstrukt-Golems", "Griocks", "Phantom-Ganon"},
            {"Iwarok", "Hinox", "Moldora", "Frox", "Konstrukt", "Griock", "Phantom-G."},
            {"OBERFLÄCHE - HYRULE", "HIMMEL - HIMMELSINSELN", "UNTERGRUND"},
            {"OBERFLÄCHE", "HIMMEL", "UNTERGRUND"},
            {"AUS", "SCHREINE", "TRUHEN", "MAYAI"},
            {"TASCHE", "ZUTATEN", "MONSTER", "TIERE / ERZE", "WAFFEN / BÖGEN"},
            "REGIONSFORTSCHRITT", "BLUTMOND & BOSSMEDAILLEN", "NÄCHSTEN ORTEN",
            "AN", "AUS", "BEREIT", "OFFEN", "ALLE",
            {"AUS", "OFFEN", "GEFUNDEN", "ALLE"},
            {"ALLE", "1H", "2H", "LANZE"},
            "VERGLEICH", "FEENLISTE", "ALLE RÜST.", "ANGELEGT",
            "SCHNELL-SETS", "AUTO 3/3", "SET ANLEGEN", "MERKEN", "OK"
        },
        // 3: ES
        {
            "TABLETA", "MAPA", "ALFORJA", "ENCICL.", "DIARIO",
            "SENSOR PRUNIA", "MAPA", "PODERES", "PACTOS", "SABIOS", "EQUIPO ACTIVO", "ARMA", "ARCO", "ESCUDO",
            "CAPAS DE HYRULE", "CIELO · ISLAS", "SUPERFICIE", "SUBSUELO", "FILTROS Y JEFES", "SOLO PEND.", "JEFES",
            "PUNTO ELEGIDO", "VIAJE RÁPIDO", "CENTRAR LINK", "BORRAR", "+ MARCA", "MARCA : ON",
            {"ARMAS", "ARCOS", "ESCUDOS", "ARMADURA", "MATER.", "PLATOS", "ZONNAN"},
            {"ORDEN", "MÁS ATAQUE", "DURABILIDAD"},
            {"POR SET", "DEFENSA", "ORDEN"},
            {"TODO", "FAV.", "MONSTR.", "ELEM.", "GEMAS", "CURA"},
            {"TODO", "FAV.", "CORAZ.", "RESIST.", "EXTRA", "ELIXIR"},
            {"TODO", "FAV.", "MOVILID.", "COMBATE", "UTILID."},
            "RECETAS", "CONJUNT.", "CERRAR", "EQUIPADO",
            "TOMAR EN\nMANO", "GUARDAR\nTODO", "COMBINAR", "EN\nFLECHA", "SENSOR",
            "SACAR CÁPSULA ZONNAN", "COMBINAR ARMA / ESCUDO",
            {"TODO", "LISTAS", "PLATOS", "ELIXIRES"},
            {"FAUNA", "MONSTR.", "MATERIAL", "EQUIPO", "TESOROS"},
            {"TODAS", "SIN FOTO", "OBTENIDAS"},
            "BUSCAR CON SENSOR", "FALTA FOTO", "FOTOGRAFIADO", "COMPRADO",
            {"PRINCIPALES", "SANTUARIOS", "SECUNDARIAS", "MISIONES"},
            {"TODAS", "ACTIVAS", "PEND.", "HECHAS"},
            "COMPLETADA", "EN CURSO", "NO DESCUBIERTA", "MARCAR EN EL MAPA", "MAPA", "DIARIO DE PRUNIA",
            // Extended UI
            "SIN EFECTO", "RESIST.", "SIGILO", "BATERÍA",
            {"ULTRAMANO", "COMBINAR", "INFILTRAR", "RETROCESO", "GENERADOR", "CÁMARA"},
            {"Tureli", "Yunobo", "Sidon", "Riju", "Mineru"},
            "ATQ", "DEF.", "DUR", "CRÍTICO", "fl.",
            "REGIONES", "LUNA CARMESÍ Y JEFES", "FILTROS MAPA Y JEFES", "VER TODO", "OCULTAR", "CATEGORÍAS", "ESPECIES DE JEFES",
            {"Santuarios y Raíces", "Torres", "Lágrimas y Templos", "Pueblos, Postas y Cuevas", "Kologs", "Jefes"},
            "MODO: SOLO PENDIENTES", "Oculta elementos completados",
            {"Petrarok", "Hinox y Stalnox", "Moldora", "Anfibok", "Gólem cúbico", "Gleeok", "Ganon fantasma"},
            {"Petrarok", "Hinox", "Moldora", "Anfibok", "Gólem", "Gleeok", "Ganon f."},
            {"SUPERFICIE - HYRULE", "CIELO - ISLAS CELESTES", "SUBSUELO"},
            {"SUPERFICIE", "CIELO", "SUBSUELO"},
            {"APAGADO", "SANTUARIOS", "COFRES", "FANTASMO"},
            {"ALFORJA", "INGREDIENTES", "MONSTRUOS", "FAUNA / MIN.", "ARMAS / ARCOS"},
            "PROGRESO POR REGIÓN", "LUNA CARMESÍ Y MEDALLAS", "UBICAR SIGUIENTE",
            "ON", "OCULTO", "LISTO", "PEND.", "TODO",
            {"OCULTO", "SIN HALLAR", "HALLADOS", "TODO"},
            {"TODO", "1M", "2M", "LANZA"},
            "COMPARADOR", "LISTA HADAS", "TODA ARMAD.", "EQUIPADA",
            "CONJUNTOS RÁP.", "AUTO 3/3", "EQUIPAR SET", "GUARDAR", "OK"
        },
        // 4: IT
        {
            "TAVOLETTA", "MAPPA", "BORSA", "COMPEND.", "DIARIO",
            "SENSORE PRUNA", "MAPPA", "POTERI", "PATTI", "SAGGI", "EQUIP. ATTIVO", "ARMA", "ARCO", "SCUDO",
            "STRATI HYRULE", "CIELO · ISOLE", "SUPERFICIE", "SOTTOSUOLO", "FILTRI E BOSS", "SOLO DA FARE", "BOSS",
            "PUNTO SCELTO", "TELETRASP.", "CENTRA LINK", "CANCELLA", "+ SEGNO", "SEGNO : ON",
            {"ARMI", "ARCHI", "SCUDI", "ARMATURE", "MATER.", "PIATTI", "ZONAU"},
            {"ORDINE", "ATTACCO MAX", "DURATA MAX"},
            {"PER SET", "DIFESA", "ORDINE"},
            {"TUTTI", "FAV.", "MOSTRI", "ELEM.", "GEMME", "CURA"},
            {"TUTTI", "FAV.", "CUORI", "VIGORE", "BONUS", "ELISIR"},
            {"TUTTI", "FAV.", "MOBILITÀ", "COMBATT.", "UTILITÀ"},
            "RICETTE", "COMPLETI", "CHIUDI", "EQUIP.",
            "PRENDI\nIN MANO", "RIPO-\nNI", "FONDI", "SU\nFRECCIA", "SENSORE",
            "ESTRAI CAPSULA ZONAU", "FONDI CON ARMA / SCUDO",
            {"TUTTE", "PRONTE", "PIATTI", "ELISIR"},
            {"FAUNA", "MOSTRI", "MATERIALI", "EQUIP.", "TESORI"},
            {"TUTTE", "DA FOTOGRAF.", "ACQUISITE"},
            "CERCA COL SENSORE", "FOTO MANCANTE", "FOTOGRAFATO", "ACQUISTATO",
            {"PRINCIPALI", "SACRARI", "SECONDARIE", "SFIDE"},
            {"TUTTE", "IN CORSO", "DA FARE", "FINITE"},
            "COMPLETATA", "IN CORSO", "NON SCOPERTA", "SEGNA SULLA MAPPA", "MAPPA", "DIARIO DI PRUNA",
            // Extended UI
            "NESSUN EFF.", "VIGORE", "FURTIV.", "BATTERIA",
            {"ULTRAMANO", "COMPOSIZ.", "ASCENSUS", "REVERTO", "SCHEMAUTOM.", "SCATTA"},
            {"Tulin", "Yunobo", "Sidon", "Riju", "Mineru"},
            "ATT", "DIF.", "DUR", "CRITICO", "fr.",
            "REGIONI", "LUNA ROSSA E BOSS", "FILTRI MAPPA E BOSS", "MOSTRA TUTTI", "NASCONDI", "CATEGORIE", "SPECIE DI BOSS",
            {"Sacrari e Radici", "Torri", "Lacrime e Templi", "Città, Stallaggi e Grotte", "Semi Korogu", "Boss principali"},
            "MODO: SOLO DA FARE", "Nasconde elementi completati",
            {"Sassorok", "Hinox e Stalnox", "Moldenottera", "Grangranchio", "Golem cubico", "Griock", "Ganon fantasma"},
            {"Sassorok", "Hinox", "Moldenot.", "Frox", "Golem", "Griock", "Ganon f."},
            {"SUPERFICIE - HYRULE", "CIELO - ISOLE CELESTI", "SOTTOSUOLO"},
            {"SUPERFICIE", "CIELO", "SOTTOSUOLO"},
            {"SPENTO", "SACRARI", "FORZIERI", "ROSPETTO"},
            {"BORSA", "INGREDIENTI", "MOSTRI", "FAUNA / MIN.", "ARMI / ARCHI"},
            "COMPLETAMENTO REGIONI", "LUNA ROSSA E MEDAGLIE BOSS", "TROVA PROSSIMO",
            "ON", "NASCOSTO", "PRONTO", "DA FARE", "TUTTI",
            {"NASCOSTO", "DA TROVARE", "TROVATI", "TUTTI"},
            {"TUTTE", "1M", "2M", "LANCIA"},
            "CONFRONTA", "LISTA FATE", "TUTTE", "EQUIP.",
            "COMPLETI RAP.", "AUTO 3/3", "EQUIPAGGIA SET", "SALVA", "OK"
        },
        // 5: NL
        {
            "TABLET", "KAART", "TAS", "HYRULEPED.", "DAGBOEK",
            "PURAH-SENSOR", "KAART", "KRACHTEN", "EDEN", "WIJZEN", "ACTIEVE UITR.", "WAPEN", "BOOG", "SCHILD",
            "LAGEN HYRULE", "HEMEL", "OPPERVLAKTE", "DIEPTEN", "FILTERS & BAZEN", "ALLEEN OPEN", "GROTE BAZEN",
            "GEKOZEN PUNT", "TELEPORT", "CENTREER", "WISSEN", "+ PIN", "PIN : AAN",
            {"WAPENS", "BOGEN", "SCHILDEN", "PANTSER", "MATER.", "ETEN", "ZONAI"},
            {"TASVOLG.", "MAX KRACHT", "MAX DUUR"},
            {"OP SET", "VERDED.", "TASVOLG."},
            {"ALLES", "FAV.", "MONST.", "ELEM.", "EDELST.", "HERST."},
            {"ALLES", "FAV.", "HARTEN", "UITHOUD.", "BONUS", "DRANK"},
            {"ALLES", "FAV.", "MOBIL.", "GEVECHT", "HULP"},
            "RECEPTEN", "SETS", "SLUIT", "AAN",
            "VAST-\nHOUDEN", "OP-\nBERGEN", "HECHT", "OP\nPIJL", "SENSOR",
            "ZONAI-CAPSULE PAKKEN", "HECHT AAN WAPEN / SCHILD",
            {"ALLES", "KLAAR", "ETEN", "DRANKEN"},
            {"DIEREN", "MONSTERS", "MATER.", "UITRUST.", "SCHATTEN"},
            {"ALLES", "FOTO NODIG", "VERKREGEN"},
            "ZOEK MET SENSOR", "FOTO NODIG", "GEFOTOGRAFEERD", "GEKOCHT",
            {"HOOFDMISS.", "TEMPELS", "ZIJMISS.", "OPDRACHT."},
            {"ALLES", "ACTIEF", "OPEN", "KLAAR"},
            "VOLTOOID", "ACTIEF", "ONONTDEKT", "OP KAART TONEN", "KAART", "PURAH-DAGBOEK",
            // Extended UI
            "GEEN EFFECT", "UITHOUD.", "SLUIP", "BATTERIJ",
            {"ULTRAHAND", "HECHTEN", "PLAFOND", "TERUGSPOEL.", "AUTOBOUW", "CAMERA"},
            {"Tulin", "Yunobo", "Sidon", "Riju", "Mineru"},
            "AANV", "SCHILD", "DUUR", "KRITIEK", "pj.",
            "REGIO'S", "BLOEDMAAN & BAZEN", "KAART- & BAASFILTERS", "ALLES AAN", "ALLES UIT", "CATEGORIEËN", "BAASSOORTEN",
            {"Tempels & Lichtwortels", "Torens", "Tranen & Tempels", "Dorpen, Stallen & Grotten", "Korok-zaden", "Grote Bazen"},
            "MODUS: ALLEEN OPEN", "Verbergt voltooide punten",
            {"Steenkolos", "Hinox & Stalnox", "Molduga", "Frox", "Flux-construct", "Gleeok", "Fantoom-Ganon"},
            {"Kolos", "Hinox", "Molduga", "Frox", "Construct", "Gleeok", "Fantoom-G."},
            {"OPPERVLAKTE - HYRULE", "HEMEL - HEMELEILANDEN", "DIEPTEN VAN HYRULE"},
            {"OPPERVL.", "HEMEL", "DIEPTEN"},
            {"UIT", "TEMPELS", "KISTEN", "GROTKIKKER"},
            {"TAS", "INGREDIËNTEN", "MONSTERS", "DIEREN / ERTS", "WAPENS / BOGEN"},
            "REGIOVOORTGANG", "BLOEDMAAN & BAASMEDAILLES", "ZOEK VOLGENDE",
            "AAN", "UIT", "KLAAR", "OPEN", "ALLES",
            {"UIT", "OPEN", "GEVONDEN", "ALLES"},
            {"ALLES", "1H", "2H", "SPEER"},
            "VERGELIJK", "FEEËNLIJST", "ALLES", "AAN",
            "SNEL-SETS", "AUTO 3/3", "SET AANDOEN", "OPSLAAN", "OK"
        },
    };
    if (lang >= 0 && lang <= LANG_NL) return kTable[lang];
    return kTable[LANG_EN]; // RU/JA/KO/ZH fallback to EN for ASCII/Latin UI
}

} // namespace totk_i18n
