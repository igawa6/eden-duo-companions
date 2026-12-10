// SPDX-FileCopyrightText: Copyright 2026 Sickops
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <string_view>

namespace Hades2 {

// Official Hades II RomFS language folders (Game/Text/<code/>).
inline constexpr const char* kSupportedLangs[15]{
    "en",    // 1
    "fr",    // 2
    "de",    // 3
    "es",    // 4
    "it",    // 5
    "pt-BR", // 6
    "pl",    // 7
    "ru",    // 8
    "uk",    // 9
    "el",    // 10
    "tr",    // 11
    "ja",    // 12
    "ko",    // 13
    "zh-CN", // 14
    "zh-TW", // 15
};

inline const char* LangCodeFromIndex(int idx1) {
    if (idx1 >= 1 && idx1 <= 15)
        return kSupportedLangs[idx1 - 1];
    return "en";
}

inline const char* MatchLangCode(std::string_view code) {
    for (int i = 0; i < 15; ++i) {
        if (code == kSupportedLangs[i])
            return kSupportedLangs[i];
    }
    if (code.starts_with("en")) return "en";
    if (code.starts_with("fr")) return "fr";
    if (code.starts_with("de")) return "de";
    if (code.starts_with("es")) return "es";
    if (code.starts_with("it")) return "it";
    if (code.starts_with("pt")) return "pt-BR";
    if (code.starts_with("pl")) return "pl";
    if (code.starts_with("ru")) return "ru";
    if (code.starts_with("uk")) return "uk";
    if (code.starts_with("el")) return "el";
    if (code.starts_with("tr")) return "tr";
    if (code.starts_with("ja")) return "ja";
    if (code.starts_with("ko")) return "ko";
    if (code == "zh-TW" || code == "zh_TW") return "zh-TW";
    if (code.starts_with("zh")) return "zh-CN";
    return nullptr;
}

inline int LangIndexFromCode(std::string_view code) {
    for (int i = 0; i < 15; ++i) {
        if (code == kSupportedLangs[i])
            return i + 1;
    }
    if (code.starts_with("fr")) return 2;
    if (code.starts_with("de")) return 3;
    if (code.starts_with("es")) return 4;
    if (code.starts_with("it")) return 5;
    if (code.starts_with("pt")) return 6;
    if (code.starts_with("pl")) return 7;
    if (code.starts_with("ru")) return 8;
    if (code.starts_with("uk")) return 9;
    if (code.starts_with("el")) return 10;
    if (code.starts_with("tr")) return 11;
    if (code.starts_with("ja")) return 12;
    if (code.starts_with("ko")) return 13;
    if (code == "zh-TW" || code == "zh_TW") return 15;
    if (code.starts_with("zh")) return 14;
    return 1; // en
}

struct UiStrings {
    // Bottom dock
    const char* dock_run;
    const char* dock_boons;
    const char* dock_altar;
    const char* dock_grimoire;

    // Section tabs
    const char* tab_boons;
    const char* tab_duos;
    const char* tab_vows;
    const char* tab_pins;
    const char* tab_records;
    const char* tab_arcana;
    const char* tab_weapons;
    const char* tab_familiars;
    const char* tab_cauldron;
    const char* tab_market;
    const char* tab_garden;
    const char* tab_codex;
    const char* tab_relations;
    const char* tab_fates;
    const char* tab_inv;

    // Page titles
    const char* title_run;
    const char* title_boons;
    const char* title_duos;
    const char* title_vows;
    const char* title_pins;
    const char* title_records;
    const char* title_choice;
    const char* title_hex;
    const char* title_boon_detail;
    const char* title_duo_detail;
    const char* title_arcana;
    const char* title_weapons;
    const char* title_weapon_detail;
    const char* title_familiars;
    const char* title_familiar_detail;
    const char* title_cauldron;
    const char* title_market;
    const char* title_garden;
    const char* title_codex;
    const char* title_codex_detail;
    const char* title_relations;
    const char* title_fates;
    const char* title_fates_detail;
    const char* title_inv;
    const char* title_keepsake;

    // Boot verification screen
    const char* boot_subtitle;
    const char* boot_build_lbl;
    const char* boot_mod_lbl;
    const char* boot_romfs_lbl;
    const char* boot_compat;
    const char* boot_open_btn;

    // Run page
    const char* life;
    const char* magic;
    const char* weapon_lbl;
    const char* hex_lbl;
    const char* keepsake_lbl;
    const char* familiar_lbl;
    const char* doors_lbl;
    const char* no_doors;
    const char* back;
    const char* detail;
    const char* in_room;
    const char* room_bonuses;
    const char* no_bonuses;
    const char* avail;
    const char* collected;
    const char* at_crossroads;
    const char* selene_talents;
    const char* room_word;
    const char* boss_imminent;
    const char* boss_near;
    const char* mid_biome;
    const char* in_progress;

    // Hex & Choice
    const char* hex_talents_lbl;
    const char* no_hex_talents;
    const char* choice_lbl;
    const char* no_choice;
    const char* back_run;
    const char* choice_duo;
    const char* choice_leg;
    const char* choice_unlocks_duo;
    const char* choice_infusion;
    const char* choice_duo_lead;
    const char* choice_new;
    const char* choice_replaces;

    // Boons, Duos, Vows, Pins, Records
    const char* boons_lbl;
    const char* inspect_large;
    const char* back_boons;
    const char* duos_ready;
    const char* duos_near;
    const char* duos_tap_hint;
    const char* duos_all_ready;
    const char* duos_prereqs_btn;
    const char* duos_prereqs_lbl;
    const char* back_duos;
    const char* duo_ready_status;
    const char* duo_missing_status;
    const char* infusion_active;
    const char* infusion_pending;
    const char* total_fear;
    const char* active_vows;
    const char* no_vows;
    const char* active_pins;
    const char* ready_to_craft;
    const char* no_pins;
    const char* nights_lbl;
    const char* clears_lbl;
    const char* best_time_lbl;
    const char* max_fear_lbl;
    const char* weapon_records;
    const char* recent_nights;
    const char* no_nights;

    // Arcana, Weapons, Familiars, Keepsakes
    const char* grasp_lbl;
    const char* equipped_lbl;
    const char* rank_lbl;
    const char* rank_colon;
    const char* detail_levels;
    const char* equip_hub;
    const char* back_weapons;
    const char* weapon_tiers_lbl;
    const char* back_familiars;
    const char* familiar_tiers_lbl;
    const char* unlocked_keepsakes;
    const char* no_keepsakes;
    const char* selected_keepsake;
    const char* currently_equipped;
    const char* next_tier_equipped;
    const char* equip_keepsake_hub;

    // Garden, Cauldron, Market
    const char* garden_plots;
    const char* no_plots;
    const char* seeds_avail;
    const char* no_seeds;
    const char* harvest_ready;
    const char* tap_seed_plant;
    const char* incant_avail;
    const char* no_incant;
    const char* resources_req;
    const char* cast_incant_hub;
    const char* ready_short;
    const char* broker_title;
    const char* charon_orders;
    const char* no_broker_items;
    const char* order_hub;
    const char* claim_btn;
    const char* cat_resources;
    const char* cat_offerings;
    const char* cat_sell;
    const char* cat_exchange;

    // Codex, Relations, Fates, Inventory
    const char* all_lbl;
    const char* olympians;
    const char* characters;
    const char* enemies;
    const char* total_lbl;
    const char* read_large;
    const char* back_codex;
    const char* bonds_lbl;
    const char* gifts_lbl;
    const char* empathy_req;
    const char* active_fates;
    const char* chaos_trial;
    const char* no_bounty;
    const char* claim_fates;
    const char* detail_conds;
    const char* back_fates;
    const char* conds_lbl;
    const char* items_lbl;
    const char* cat_currencies;
    const char* cat_mining;
    const char* cat_farming;

    // Rarities & Slots
    const char* rar_common;
    const char* rar_rare;
    const char* rar_epic;
    const char* rar_heroic;
    const char* rar_duo;
    const char* rar_legendary;
    const char* slot_attack;
    const char* slot_special;
    const char* slot_cast;
    const char* slot_sprint;
    const char* slot_magick;
    const char* slot_hex;
    const char* slot_keepsake;
};

inline const UiStrings& GetUiStrings(std::string_view lang) {
    static constexpr UiStrings kEn{
        // dock
        "Night", "Boons", "Altar", "Grimoire",
        // tabs
        "Boons", "Duos", "Vows", "Pins", "Records",
        "Arcana", "Arms", "Familiars", "Cauldron", "Market", "Garden",
        "Codex", "Bonds", "Fates", "Bag",
        // titles
        "Current Night", "Active Boons", "Duo Synergies", "Oath of the Unseen",
        "Pinned Recipes", "Night History", "Boon Choice Helper", "Selene Hex",
        "Boon Details", "Duo Boon Details",
        "Altar of Ashes", "Nocturnal Arms", "Aspect Details",
        "Animal Familiars", "Familiar Details",
        "Cauldron - Incantations", "Broker & Orders", "Crossroads Garden",
        "Book of Shadows", "Codex Entry", "Olympian Bonds",
        "Fated List", "Prophecy Details", "Inventory & Reagents", "Keepsake Display",
        // boot
        "Companion version and compatibility check",
        "Game Version (Build ID)", "Companion Module & ABI",
        "RomFS Extraction (Assets, Font & Text)",
        "COMPATIBLE", "Open Companion >",
        // run
        "Life", "Magick", "Nocturnal Arm", "Selene Hex",
        "Equipped Keepsake", "Familiar & Tool", "Exit Doors", "No active doors",
        "Back", "Detail >", "In room:", "Room bonuses:", "No bonus in this room",
        "Avail", "Collected", "At Crossroads", "Selene & Talents >",
        "Room", "Guardian imminent!", "Guardian near", "Mid-biome / Shop", "In progress",
        // hex & choice
        "Unlocked Talents / Upgrades:", "No Selene upgrades unlocked",
        "Choice:", "No boon choice screen open", "Back to Night",
        "DUO BOON!", "LEGENDARY BOON!", "Unlocks Duo:", "ELEMENTAL INFUSION",
        "Duo Lead (1/2):", "New Boon (Prophecy)", "Replaces:",
        // boons, duos, vows, pins, records
        "Boons:", "Inspect Full >", "Back to Boons",
        "Duos Ready", "1 Prereq Away", "Tap a Duo synergy to view its bonus details",
        "All prerequisites active!", "Prereqs >", "Synergy Prerequisites:", "Back to Duos",
        "Ready to appear!", "1 Prereq missing", "Active Infusion:", "Pending Infusion:",
        "Total Fear:", "Active Vows:", "No active Vows for this run",
        "Active Pins:", "Ready to craft:", "No pinned recipes in game",
        "Nights:", "Clears:", "Best:", "Max Fear:", "Records by Arm", "Recent Nights", "No nights recorded",
        // arcana, weapons, familiars, keepsakes
        "Grasp:", "Equipped:", "Rank", "Rank:", "Details & Ranks", "Equip (Hub)",
        "Back to Arms", "Upgrade Progression (Ranks 1-5):",
        "Back to Familiars", "Upgrade Tiers (Ranks 1-3):",
        "Unlocked Keepsakes", "No keepsake unlocked", "Selected Keepsake",
        "Currently equipped:", "Next tier (Equipped):", "Equip Keepsake (Hub)",
        // garden, cauldron, market
        "Garden Plots", "No plots unlocked", "Available Seeds", "No seeds in stock",
        "Harvest (Ready)", "Tap a seed to plant",
        "Incantations", "No incantations revealed", "Required reagents:",
        "Cast Incantation (Hub)", "READY",
        "Wretched Broker", "Charon's Orders", "No items in this category",
        "Place Order (Hub)", "Claim", "Resources", "Offerings", "Recycle", "Exchange",
        // codex, relations, fates, inventory
        "All", "Olympians", "Characters", "Enemies", "Total:", "Read Full >", "Back to Codex",
        "Bonds:", "Gifts:", "Empathic Intuition required",
        "Active:", "Active Chaos Trial", "No active trial", "Claim Prophecies",
        "Details & Conds", "Back to Fates", "Completion Requirements:",
        "Items:", "Currencies", "Mining", "Harvest",
        // rarities & slots
        "Common", "Rare", "Epic", "Heroic", "Duo", "Legendary",
        "Attack", "Special", "Cast", "Sprint", "Magick", "Hex", "Keepsake",
    };

    static constexpr UiStrings kFr{
        "Nuit", "Bienfaits", "Autel", "Grimoire",
        "Bienfaits", "Duos", "Serments", "Epingles", "Records",
        "Arcanes", "Armes", "Familiers", "Chaudron", "Marche", "Jardin",
        "Codex", "Affinites", "Propheties", "Sac",
        "Nuit en Cours", "Bienfaits Actifs", "Synergies Duo", "Serment des Invisibles",
        "Recettes Epinglees", "Historique & Records", "Aide au Choix de Bienfait", "Malefice de Selene",
        "Detail du Bienfait", "Detail du Bienfait Duo",
        "Autel des Cendres", "Armes Nocturnes", "Detail de l'Aspect",
        "Compagnons Nocturnes", "Detail du Compagnon",
        "Chaudron - Incantations", "Marchands & Commandes", "Jardin de la Croisee",
        "Livre des Ombres", "Entree du Codex", "Liens & Offrandes",
        "Liste Predestinee", "Detail de la Prophetie", "Sac & Recoltes", "Armoire a Souvenirs",
        "Verification de version et compatibilite du compagnon",
        "Version du Jeu (Build ID)", "Module Compagnon & ABI",
        "Extraction RomFS (Assets, Police & Textes)",
        "COMPATIBLE", "Ouvrir le Compagnon >",
        "Vita", "Magie", "Arme Nocturne", "Malefice de Selene",
        "Souvenir Equipe", "Familier & Outil", "Portes de Sortie", "Aucune porte active",
        "Retour", "Detail >", "En salle :", "Bonus de la salle :", "Aucun bonus dans cette salle",
        "Dispo", "Recupere", "A la Croisee", "Selene & Talents >",
        "Salle", "Gardien imminent !", "Gardien proche", "Mi-parcours / Boutique", "En progression",
        "Ameliorations / Talents debloques :", "Aucune amelioration de Selene debloquee",
        "Choix :", "Aucun ecran de choix de bienfait ouvert", "Retour a la Nuit",
        "BIENFAIT DUO !", "BIENFAIT LEGENDAIRE !", "Debloque Duo :", "INFUSION ELEMENTAIRE",
        "Piste Duo (1/2) :", "Nouveau Bienfait (Prophetie)", "Remplace :",
        "Bienfaits :", "Inspecter en Grand", "Retour aux Bienfaits",
        "Duos Prets", "A 1 Prerequis", "Touchez une synergie Duo pour voir son bonus detaille",
        "Tous prerequis actifs !", "Prerequis >", "Prerequis de la Synergie :", "Retour aux Duos",
        "Pret a apparaitre !", "1 Prerequis manquant", "Infusion active :", "Infusion en attente :",
        "Terreur Totale :", "Serments actifs :", "Aucun Serment actif pour cette traversee",
        "Epingles actives :", "Pretes a forger :", "Aucune recette epinglee en jeu",
        "Nuits :", "Victoires :", "Record :", "Terreur Max :", "Records par Arme", "Dernieres Nuits", "Aucune nuit enregistree",
        "Emprise :", "Equipees :", "Rang", "Rang :", "Detail & Niveaux", "Equiper (Croisee)",
        "Retour aux Armes", "Progression des Ameliorations (Rangs 1 a 5) :",
        "Retour aux Compagnons", "Niveaux d'Amelioration (Rangs 1 a 3) :",
        "Souvenirs Debloques", "Aucun souvenir debloque", "Souvenir Selectionne",
        "Equipe actuellement :", "Prochain palier (Equipe) :", "Equiper Souvenir (Croisee)",
        "Parcelles du Jardin", "Aucune parcelle debloquee", "Cultures Dispo", "Aucune graine en stock",
        "Recolter (Prets)", "Touchez une graine pour planter",
        "Incantations Dispo", "Aucune incantation revelee", "Ressources requises :",
        "Lancer Incantation (Croisee)", "PRET",
        "Courtier Miserable", "Commandes de Charon", "Aucun article dans cette categorie",
        "Passer Commande (Croisee)", "Recuperer", "Ressources", "Offrandes", "Vendre", "Echanges",
        "Tout", "Olympiens", "Personnages", "Ennemis", "Total :", "Lire en Grand", "Retour au Codex",
        "Liens :", "Offrandes :", "Intuition Empathique requise",
        "Actives :", "Epreuve du Chaos en Cours", "Aucun defi actif", "Valider Propheties",
        "Detail & Conditions", "Retour aux Propheties", "Conditions d'accomplissement :",
        "Objets :", "Monnaies", "Minage", "Culture",
        "Commun", "Rare", "Epique", "Heroique", "Duo", "Legendaire",
        "Attaque", "Technique", "Glyphe", "Sprint", "Magie", "Malefice", "Souvenir",
    };

    static constexpr UiStrings kDe{
        "Nacht", "Gaben", "Altar", "Grimoire",
        "Gaben", "Duos", "Schwuere", "Notizen", "Rekorde",
        "Arkana", "Waffen", "Begleiter", "Kessel", "Markt", "Garten",
        "Kodex", "Bande", "Schicksal", "Beutel",
        "Aktuelle Nacht", "Aktive Gaben", "Duo-Synergien", "Eid der Unsichtbaren",
        "Gemerkte Rezepte", "Verlauf & Rekorde", "Gaben-Auswahlhilfe", "Selenes Fluch",
        "Gabendetails", "Duo-Gabendetails",
        "Altar der Asche", "Nachtwaffen", "Aspektdetails",
        "Tierbegleiter", "Begleiterdetails",
        "Kessel - Beschwoerungen", "Haendler & Auftraege", "Garten",
        "Buch der Schatten", "Kodexeintrag", "Bande & Geschenke",
        "Schicksalsliste", "Prophezeiungsdetails", "Inventar & Rohstoffe", "Andenkenschrank",
        "Versions- und Kompatibilitaetspruefung",
        "Spielversion (Build-ID)", "Begleitermodul & ABI",
        "RomFS-Extraktion (Assets, Schrift & Text)",
        "KOMPATIBEL", "Begleiter oeffnen >",
        "Leben", "Magie", "Nachtwaffe", "Selenes Fluch",
        "Andenken", "Begleiter & Werkzeug", "Ausgaenge", "Keine aktiven Tueren",
        "Zurueck", "Details >", "Im Raum :", "Raumboni :", "Kein Bonus in diesem Raum",
        "Verf.", "Gesammelt", "In der Kreuzung", "Selene & Talente >",
        "Raum", "Waechter steht bevor!", "Waechter nah", "Mitte / Haendler", "Fortschritt",
        "Freigeschaltete Talente :", "Keine Selene-Talente freigeschaltet",
        "Auswahl :", "Kein Gaben-Auswahlfenster offen", "Zurueck zur Nacht",
        "DUO-GABE!", "LEGENDARE GABE!", "Schaltet Duo frei:", "ELEMENTAR-INFUSION",
        "Duo-Spur (1/2):", "Neue Gabe (Prophezeiung)", "Ersetzt:",
        "Gaben :", "Gross ansehen", "Zurueck zu Gaben",
        "Bereite Duos", "1 Bedingung fehlt", "Duo antippen fuer detaillierte Bonuswerte",
        "Alle Bedingungen aktiv!", "Bedingungen >", "Synergie-Bedingungen :", "Zurueck zu Duos",
        "Kann erscheinen!", "1 Bedingung fehlt", "Aktive Infusion:", "Wartende Infusion:",
        "Gesamtfurcht :", "Aktive Schwuere :", "Keine Schwuere fuer diese Nacht aktiv",
        "Aktive Notizen :", "Bereit :", "Keine gemerkten Rezepte",
        "Naechte :", "Siege :", "Rekord :", "Max Furcht :", "Waffenrekorde", "Letzte Naechte", "Keine Naechte erfasst",
        "Griff :", "Aktiv :", "Rang", "Rang :", "Details & Stufen", "Ausruesten (Kreuzung)",
        "Zurueck zu Waffen", "Verbesserungsstufen (Rang 1-5) :",
        "Zurueck zu Begleitern", "Verbesserungsstufen (Rang 1-3) :",
        "Freigeschaltete Andenken", "Kein Andenken freigeschaltet", "Gewaehltes Andenken",
        "Derzeit ausgeruestet :", "Naechste Stufe (Aktiv) :", "Andenken ausruesten",
        "Gartenbeete", "Keine Beete frei", "Verfuegbare Samen", "Keine Samen vorraetig",
        "Ernten (Bereit)", "Samen zum Pflanzen antippen",
        "Beschwoerungen", "Keine Beschwoerungen", "Benoetigte Zutaten :",
        "Beschwoerung starten", "BEREIT",
        "Elender Haendler", "Charons Auftraege", "Keine Artikel in dieser Kategorie",
        "Bestellen (Kreuzung)", "Abholen", "Rohstoffe", "Gaben", "Verkauf", "Tausch",
        "Alle", "Olympier", "Charaktere", "Feinde", "Gesamt :", "Gross lesen", "Zurueck zum Kodex",
        "Bande :", "Geschenke :", "Empathische Intuition noetig",
        "Aktiv :", "Aktive Chaos-Pruefung", "Keine aktive Pruefung", "Prophezeiungen einloesen",
        "Details & Ziele", "Zurueck zum Schicksal", "Bedingungen :",
        "Objekte :", "Waehrung", "Bergbau", "Ernte",
        "Gewoehnlich", "Selten", "Episch", "Heroisch", "Duo", "Legendaer",
        "Angriff", "Spezial", "Wurf", "Sprint", "Magie", "Fluch", "Andenken",
    };

    static constexpr UiStrings kEs{
        "Noche", "Dones", "Altar", "Grimorio",
        "Dones", "Duos", "Votos", "Fijados", "Registros",
        "Arcanos", "Armas", "Familiares", "Caldero", "Mercado", "Jardin",
        "Codex", "Afinidad", "Profecias", "Bolsa",
        "Noche Actual", "Dones Activos", "Sinergias Duo", "Juramento de los Ocultos",
        "Recetas Fijadas", "Historial y Registros", "Ayuda de Eleccion", "Embrujo de Selene",
        "Detalle del Don", "Detalle del Don Duo",
        "Altar de Cenizas", "Armas Nocturnas", "Detalle del Aspecto",
        "Familiares Nocturnos", "Detalle del Familiar",
        "Caldero - Encantamientos", "Mercader y Pedidos", "Jardin del Cruce",
        "Libro de las Sombras", "Entrada del Codex", "Lazos y Ofrendas",
        "Lista Predestinada", "Detalle de Profecia", "Bolsa y Recursos", "Vitrina de Recuerdos",
        "Verificacion de version y compatibilidad",
        "Version del Juego (Build ID)", "Modulo Companero y ABI",
        "Extraccion RomFS (Assets, Fuente y Textos)",
        "COMPATIBLE", "Abrir Companero >",
        "Vida", "Magia", "Arma Nocturna", "Embrujo de Selene",
        "Recuerdo Equipado", "Familiar y Herramienta", "Puertas de Salida", "Sin puertas activas",
        "Volver", "Detalle >", "En sala :", "Bonos de sala :", "Sin bonos en esta sala",
        "Disp.", "Recogido", "En el Cruce", "Selene y Talentos >",
        "Sala", "Guardian inminente!", "Guardian cerca", "Mitad / Tienda", "En progreso",
        "Talentos / Mejoras desbloqueadas :", "Sin mejoras de Selene",
        "Eleccion :", "Ninguna pantalla de dones abierta", "Volver a la Noche",
        "DON DUO!", "DON LEGENDARIO!", "Desbloquea Duo:", "INFUSION ELEMENTAL",
        "Ruta Duo (1/2):", "Nuevo Don (Profecia)", "Reemplaza:",
        "Dones :", "Ver en Grande", "Volver a Dones",
        "Duos Listos", "A 1 Requisito", "Toca una sinergia Duo para ver su bono",
        "Todos los requisitos activos!", "Requisitos >", "Requisitos de Sinergia :", "Volver a Duos",
        "Listo para salir!", "Falta 1 requisito", "Infusion activa:", "Infusion pendiente:",
        "Miedo Total :", "Votos activos :", "Ningun voto activo en esta noche",
        "Fijados :", "Listos :", "Ninguna receta fijada en juego",
        "Noches :", "Victorias :", "Mejor :", "Miedo Max :", "Registros por Arma", "Ultimas Noches", "Sin noches registradas",
        "Agar :", "Equip. :", "Rango", "Rango :", "Detalle y Niveles", "Equipar (Cruce)",
        "Volver a Armas", "Progresion de Mejoras (Rangos 1-5) :",
        "Volver a Familiares", "Niveles de Mejora (Rangos 1-3) :",
        "Recuerdos Desbloqueados", "Ningun recuerdo", "Recuerdo Seleccionado",
        "Equipado ahora :", "Siguiente nivel (Equipado) :", "Equipar Recuerdo (Cruce)",
        "Parcelas del Jardin", "Sin parcelas", "Semillas Disp.", "Sin semillas",
        "Cosechar (Listos)", "Toca una semilla para plantar",
        "Encantamientos", "Sin encantamientos", "Recursos requeridos :",
        "Lanzar Encantamiento", "LISTO",
        "Mercader Desdichado", "Pedidos de Caronte", "Sin articulos en esta categoria",
        "Hacer Pedido (Cruce)", "Recoger", "Recursos", "Ofrendas", "Vender", "Canjes",
        "Todo", "Olimpicos", "Personajes", "Enemigos", "Total :", "Leer en Grande", "Volver al Codex",
        "Lazos :", "Ofrendas :", "Intuicion Empatica requerida",
        "Activas :", "Prueba del Caos Activa", "Sin prueba activa", "Reclamar Profecias",
        "Detalle y Conds", "Volver a Profecias", "Condiciones de logro :",
        "Objetos :", "Monedas", "Mineria", "Cosecha",
        "Comun", "Raro", "Epico", "Heroico", "Duo", "Legendario",
        "Ataque", "Especial", "Conjuro", "Esprint", "Magia", "Embrujo", "Recuerdo",
    };

    static constexpr UiStrings kIt{
        "Notte", "Doni", "Altare", "Grimorio",
        "Doni", "Duo", "Giuramenti", "Fissati", "Record",
        "Arcani", "Armi", "Famigli", "Calderone", "Mercato", "Giardino",
        "Codex", "Legami", "Profezie", "Borsa",
        "Notte in Corso", "Doni Attivi", "Sinergie Duo", "Giuramento degli Occulti",
        "Ricette Fissate", "Storico e Record", "Aiuto Scelta Doni", "Sortilegio di Selene",
        "Dettagli Dono", "Dettagli Dono Duo",
        "Altare delle Ceneri", "Armi Notturne", "Dettagli Aspetto",
        "Famigli Notturni", "Dettagli Famiglio",
        "Calderone - Incantesimi", "Mercante e Ordini", "Giardino dell'Incrocio",
        "Libro delle Ombre", "Voce Codex", "Legami e Doni",
        "Lista Predestinata", "Dettagli Profezia", "Borsa e Risorse", "Armadio Ricordi",
        "Verifica versione e compatibilita",
        "Versione Gioco (Build ID)", "Modulo Companion e ABI",
        "Estrazione RomFS (Asset, Font e Testi)",
        "COMPATIBILE", "Apri Companion >",
        "Vita", "Magia", "Arma Notturna", "Sortilegio di Selene",
        "Ricordo Equipaggiato", "Famiglio e Strumento", "Porte d'Uscita", "Nessuna porta attiva",
        "Indietro", "Dettagli >", "In stanza :", "Bonus stanza :", "Nessun bonus in questa stanza",
        "Disp.", "Raccolto", "All'Incrocio", "Selene & Talenti >",
        "Stanza", "Guardiano imminente!", "Guardiano vicino", "Meta / Negozio", "In corso",
        "Talenti / Potenziamenti sbloccati :", "Nessun potenziamento Selene",
        "Scelta :", "Nessuna schermata di scelta aperta", "Torna alla Notte",
        "DONO DUO!", "DONO LEGGENDARIO!", "Sblocca Duo:", "INFUSIONE ELEMENTALE",
        "Pista Duo (1/2):", "Nuovo Dono (Profezia)", "Sostituisce:",
        "Doni :", "Vedi Grande", "Torna ai Doni",
        "Duo Pronti", "A 1 Requisito", "Tocca una sinergia Duo per vedere il bonus",
        "Tutti i requisiti attivi!", "Requisiti >", "Requisiti Sinergia :", "Torna ai Duo",
        "Pronto ad apparire!", "1 Requisito mancante", "Infusione attiva:", "Infusione in attesa:",
        "Paura Totale :", "Voti attivi :", "Nessun voto attivo per questa notte",
        "Fissati :", "Pronti :", "Nessuna ricetta fissata in gioco",
        "Notti :", "Vittorie :", "Record :", "Paura Max :", "Record per Arma", "Ultime Notti", "Nessuna notte salvata",
        "Presa :", "Attive :", "Rango", "Rango :", "Dettagli e Ranghi", "Equipaggia (Incrocio)",
        "Torna alle Armi", "Progressione Potenziamenti (Ranghi 1-5) :",
        "Torna ai Famigli", "Livelli Potenziamento (Ranghi 1-3) :",
        "Ricordi Sbloccati", "Nessun ricordo sbloccato", "Ricordo Selezionato",
        "Attualmente equip. :", "Prossimo grado (Attivo) :", "Equipaggia Ricordo",
        "Aiuole Giardino", "Nessuna aiuola", "Semi Disp.", "Nessun seme",
        "Raccogli (Pronti)", "Tocca un seme per piantare",
        "Incantesimi", "Nessun incantesimo", "Risorse richieste :",
        "Lancia Incantesimo", "PRONTO",
        "Mercante Miserabile", "Ordini di Caronte", "Nessun articolo in questa categoria",
        "Ordina (Incrocio)", "Ritira", "Risorse", "Offerte", "Vendi", "Scambi",
        "Tutto", "Olimpici", "Personaggi", "Nemici", "Totale :", "Leggi Grande", "Torna al Codex",
        "Legami :", "Doni :", "Intuizione Empatica richiesta",
        "Attive :", "Prova del Caos Attiva", "Nessuna prova attiva", "Riscatta Profezie",
        "Dettagli e Cond.", "Torna alle Profezie", "Condizioni :",
        "Oggetti :", "Valute", "Miniera", "Raccolto",
        "Comune", "Raro", "Epico", "Eroico", "Duo", "Leggendario",
        "Attacco", "Speciale", "Lancio", "Scatto", "Magia", "Sortilegio", "Ricordo",
    };

    static constexpr UiStrings kPt{
        "Noite", "Bencaos", "Altar", "Grimorio",
        "Bencaos", "Duos", "Juramentos", "Fixados", "Recordes",
        "Arcanos", "Armas", "Familiares", "Caldeirao", "Mercado", "Jardim",
        "Codex", "Lacos", "Profecias", "Bolsa",
        "Noite Atual", "Bencaos Ativas", "Sinergias Duo", "Juramento dos Ocultos",
        "Receitas Fixadas", "Historico e Recordes", "Ajuda de Escolha", "Feitico de Selene",
        "Detalhes da Bencao", "Detalhes do Duo",
        "Altar das Cinzas", "Armas Noturnas", "Detalhes do Aspecto",
        "Familiares Noturnos", "Detalhes do Familiar",
        "Caldeirao - Encantamentos", "Mercador e Pedidos", "Jardim da Encruzilhada",
        "Livro das Sombras", "Entrada do Codex", "Lacos e Oferendas",
        "Lista Predestinada", "Detalhes da Profecia", "Bolsa e Recursos", "Lembrancas",
        "Verificacao de versao e compatibilidade",
        "Versao do Jogo (Build ID)", "Modulo Companion e ABI",
        "Extracao RomFS (Assets, Fonte e Textos)",
        "COMPATIVEL", "Abrir Companion >",
        "Vida", "Magia", "Arma Noturna", "Feitico de Selene",
        "Lembranca Equipada", "Familiar e Ferramenta", "Portas de Saida", "Sem portas ativas",
        "Voltar", "Detalhes >", "Na sala :", "Bonus da sala :", "Nenhum bonus nesta sala",
        "Disp.", "Coletado", "Na Encruzilhada", "Selene & Talentos >",
        "Sala", "Guardiao iminente!", "Guardiao perto", "Meio / Loja", "Em progresso",
        "Talentos / Melhorias desbloqueados :", "Nenhuma melhoria de Selene",
        "Escolha :", "Nenhuma tela de bencao aberta", "Voltar a Noite",
        "BENCAO DUO!", "LENDARIA!", "Desbloqueia Duo:", "INFUSAO ELEMENTAL",
        "Rota Duo (1/2):", "Nova Bencao (Profecia)", "Substitui:",
        "Bencaos :", "Ver em Grande", "Voltar as Bencaos",
        "Duos Prontos", "Falta 1 Requisito", "Toque numa sinergia Duo para ver o bonus",
        "Todos os requisitos ativos!", "Requisitos >", "Requisitos da Sinergia :", "Voltar aos Duos",
        "Pronto para sair!", "Falta 1 requisito", "Infusao ativa:", "Infusao pendente:",
        "Medo Total :", "Votos ativos :", "Nenhum voto ativo nesta noite",
        "Fixados :", "Prontos :", "Nenhuma receita fixada",
        "Noites :", "Vitorias :", "Recorde :", "Medo Max :", "Recordes por Arma", "Ultimas Noites", "Nenhuma noite registrada",
        "Aperto :", "Equip. :", "Nivel", "Nivel :", "Detalhes e Niveis", "Equipar (Encruzilhada)",
        "Voltar as Armas", "Progresso de Melhorias (Niveis 1-5) :",
        "Voltar aos Familiares", "Niveis de Melhoria (Niveis 1-3) :",
        "Lembrancas Desbloqueadas", "Nenhuma lembranca", "Lembranca Selecionada",
        "Equipada agora :", "Proximo nivel (Equipada) :", "Equipar Lembranca",
        "Canteiros do Jardim", "Sem canteiros", "Sementes Disp.", "Sem sementes",
        "Colher (Prontos)", "Toque numa semente para plantar",
        "Encantamentos", "Sem encantamentos", "Recursos necessarios :",
        "Lancar Encantamento", "PRONTO",
        "Mercador Miseravel", "Pedidos de Caronte", "Sem itens nesta categoria",
        "Fazer Pedido", "Resgatar", "Recursos", "Oferendas", "Vender", "Trocas",
        "Tudo", "Olimpicos", "Personagens", "Inimigos", "Total :", "Ler em Grande", "Voltar ao Codex",
        "Lacos :", "Oferendas :", "Intuicao Empatica necessaria",
        "Ativas :", "Provas do Caos Ativas", "Sem prova ativa", "Resgatar Profecias",
        "Detalhes e Cond.", "Voltar as Profecias", "Condicoes de conclusao :",
        "Itens :", "Moedas", "Mineracao", "Colheita",
        "Comum", "Rara", "Epica", "Heroica", "Duo", "Lendaria",
        "Ataque", "Especial", "Conjuracao", "Corrida", "Magia", "Feitico", "Lembranca",
    };

    if (lang.starts_with("fr")) return kFr;
    if (lang.starts_with("de")) return kDe;
    if (lang.starts_with("es")) return kEs;
    if (lang.starts_with("it")) return kIt;
    if (lang.starts_with("pt")) return kPt;
    return kEn;
}

} // namespace Hades2
