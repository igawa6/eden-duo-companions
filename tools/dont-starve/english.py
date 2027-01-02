# SPDX-FileCopyrightText: Copyright 2026 Shimirus
# SPDX-License-Identifier: GPL-3.0-or-later
# English texts. Names of things are the game's own; the sentences are ours. Keys are the French texts of data.py and gen.py.
import re

P = """
Hache=Axe|Pioche=Pickaxe|Pelle=Shovel|Marteau=Hammer|Fourche=Pitchfork|Rasoir=Razor|Hache de luxe=Luxury Axe|Pioche somptueuse=Opulent Pickaxe|Pelle royale=Regal Shovel|Plume d’oie=Feather Pencil|Chausse-selle=Saddlehorn|Selle=Saddle|Selle de guerre=War Saddle|Selle lépidoptère=Glossamer Saddle|Brosse=Brush|Pierre à lécher=Salt Lick
Torche=Torch|Feu de camp=Campfire|Foyer=Fire Pit|Lanterne=Lantern|Chapeau de mineur=Miner Hat|Lanterne citrouille=Pumpkin Lantern|Piège=Trap|Joli parasol=Pretty Parasol|Sac à dos=Backpack|Piège à oiseau=Bird Trap|Canne à pêche=Fishing Rod|Baume de soin=Healing Salve|Duvet de paille=Straw Roll|Filet=Net|Parapluie=Umbrella|Boussole=Compass|Pierre de chaleur=Thermal Stone|Tente=Tent|Bandage au miel=Honey Poultice|Sac en peau de cochon=Piggyback|Duvet fourré=Fur Roll|Papier ballot=Bundling Wrap
Marmite=Crock Pot|Ferme de base=Basic Farm|Étendoir=Drying Rack|Ruche en bois=Bee Box|Glacière=Ice Box|Ferme améliorée=Improved Farm|Machine scientifique=Science Machine|Engin d’alchimie=Alchemy Engine|Thermomètre=Thermal Measurer|Pluviomètre=Rainometer|Paratonnerre=Lightning Rod|Poudre à canon=Gunpowder|Bâton de divination=Divining Rod
Costume d’herbe=Grass Suit|Lance=Spear|Costume de bois=Log Suit|Casque ballon=Football Helmet|Batte-jambon=Ham Bat|Costume de marbre=Marble Suit|Boomerang=Boomerang|Piège dentelé=Tooth Trap|Mine-abeille=Bee Mine|Sarbacane=Blow Dart|Fléchette de feu=Fire Dart|Fléchette du sommeil=Sleep Dart
Coffre=Chest|Panneau=Sign|Mini panneau (x4)=Mini Sign (x4)|Clôture en bois (x6)=Wood Fence (x6)|Porte en bois=Wood Gate|Mur de paille (x4)=Hay Wall (x4)|Mur de bois (x8)=Wood Wall (x8)|Mur de pierre (x6)=Stone Wall (x6)|Cabane de cochon=Pig House|Clapier=Rabbit Hutch|Cage à oiseau=Birdcage|Pavés=Cobblestones|Sol en bois=Wooden Flooring|Sol à carreaux=Checkered Flooring|Tapis de sol=Carpeted Flooring|Fougère en pot=Potted Fern
Corde=Rope|Planches=Boards|Pierre taillée=Cut Stone|Papyrus=Papyrus|Cire d’abeille=Beeswax|Papier paraffiné=Wax Paper|Essence cauchemardesque=Nightmare Fuel|Gemme pourpre=Purple Gem
Prestidigichapeau=Prestihatitator|Manipulateur d’ombre=Shadow Manipulator|Effigie de viande=Meat Effigy|Amulette de vie=Life Giving Amulet|Amulette glaciale=Chilled Amulet|Bâton de glace=Ice Staff|Flûte de Pan=Pan Flute|Homme-orchestre=One-man Band|Lumière des ténèbres=Night Light|Armure de nuit=Night Armor|Épée noire=Dark Sword|Batte vampix=Bat Bat|Ceinture coupe-faim=Belt of Hunger|Amulette cauchemardesque=Nightmare Amulet|Bâton de feu=Fire Staff|Bâton de téléportation=Telelocator Staff|Concentrateur de téléportation=Telelocator Focus
Couronne de fleurs=Garland|Chapeau de paille=Straw Hat|Cache-oreilles de lapin=Rabbit Earmuffs|Haut-de-forme=Top Hat|Chapeau en bœufalo=Beefalo Hat|Chapeau d’hiver=Winter Hat|Masque d’apiculteur=Beekeeper Hat|Chapeau de plumes=Feather Hat|Chapeau buisson=Bush Hat|Kit de couture=Sewing Kit|Canne de marche=Walking Cane|Gilet élégant=Dapper Vest|Gilet coupe-vent=Breezy Vest|Gilet doudoune=Puffy Vest
Thulécite=Thulecite|Mur de thulécite (x6)=Thulecite Wall (x6)|Médaillon de thulécite=Thulecite Medallion|Couronne de thulécite=Thulecite Crown|Costume de thulécite=Thulecite Suit|Matraque de thulécite=Thulecite Club|Pioche/Hache=Pick/Axe|Magiluminescence=Magiluminescence|Amulette de construction=Construction Amulet|Le collecteur paresseux=The Lazy Forager|L’explorateur paresseux=The Lazy Explorer|Bâton d’invocation stellaire=Star Caller's Staff|Bâton de déconstruction=Deconstruction Staff|Tourelle de défense=Houndius Shootius
Herbe coupée=Cut Grass|Branches=Twigs|Bûche=Log|Pierres=Rocks|Silex=Flint|Pépite d’or=Gold Nugget|Charbon=Charcoal|Soie=Silk|Peau de cochon=Pig Skin|Roseaux=Cut Reeds|Bûche vivante=Living Log|Gemme rouge=Red Gem|Gemme bleue=Blue Gem|Laine de bœufalo=Beefalo Wool|Marbre=Marble|Engrais=Manure|Mécanismes=Gears|Plume jais=Jet Feather|Pétales=Petals|Dent de molosse=Hound's Tooth|Lucioles=Fireflies
Éclats d’os=Bone Shards|Lapin=Rabbit|Laine de fer=Steel Wool|Ailes de papillon=Butterfly Wings|Défense de morse=Walrus Tusk|Salpêtre=Nitre|Bulbe de lumière=Light Bulb|Citrouille=Pumpkin|Cendres=Ashes|Glandes d’araignée=Spider Gland|Miel=Honey|Queue de lapin=Bunny Puff|Rayon de miel=Honeycomb|Abeille=Bee|Œuf pourri=Rotten Egg|Viande=Meat|Plume azur=Azure Feather|Plume cramoisie=Crimson Feather|Dard=Stinger|Carotte=Carrot|Graines=Seeds|Tourbe de roche=Rocky Turf|Feuillage=Foliage|Coquille brisée=Broken Shell|Pétales sombres=Dark Petals|Viande cuite=Cooked Meat|Poils de barbe=Beard Hair|Mandragore=Mandrake|Aile de vampix=Batilisk Wing|Peau de lécheur=Slurper Pelt|Corne de bœufalo=Beefalo Horn|Cuir de tentacule=Tentacle Spots|Buisson de baies=Berry Bush|Trompe de koaléphant=Koalefant Trunk|Trompe d’hiver=Winter Koalefant Trunk|Fragments de thulécite=Thulecite Fragments|Gemme jaune=Yellow Gem|Gemme verte=Green Gem|Gemme orange=Orange Gem|Œil de cerf-clope=Deerclops Eyeball|Corne de gardien=Guardian's Horn
Outils=Tools|Lumière=Light|Survie=Survival|Nourriture=Food|Science=Science|Combat=Fight|Structures=Structures|Raffinage=Refine|Magie=Magic|Tenues=Dress|Ancien=Ancient
À la main=By hand|Station ancienne=Ancient Station|Recette à trouver=Blueprint needed
"""
# the 35 ingredient tiles (short names)
I_ = {
    "meat": "Meat",
    "smallmeat": "Morsel",
    "monstermeat": "Monster",
    "drumstick": "Drumstick",
    "froglegs": "Frog Legs",
    "fish": "Fish",
    "eel": "Eel",
    "egg": "Egg",
    "tallbirdegg": "Tall Egg",
    "berries": "Berries",
    "cave_banana": "Banana",
    "pomegranate": "Pomegr.",
    "dragonfruit": "D. Fruit",
    "durian": "Durian",
    "carrot": "Carrot",
    "corn": "Corn",
    "pumpkin": "Pumpkin",
    "eggplant": "Eggplant",
    "cutlichen": "Lichen",
    "red_cap": "Red Cap",
    "green_cap": "Green Cap",
    "blue_cap": "Blue Cap",
    "mandrake": "Mandrake",
    "honey": "Honey",
    "honeycomb": "Honeycomb",
    "butter": "Butter",
    "butterflywings": "Butterfly",
    "twigs": "Twigs",
    "ice": "Ice",
    "cactus_meat": "Cactus",
    "cactus_flower": "Cact. Flower",
    "watermelon": "Watermelon",
    "acorn_cooked": "Birchnut",
    "mole": "Moleworm",
    "goatmilk": "Milk",
}
D_ = {
    "meatballs": ("Meatballs", "Some meat, no twigs"),
    "bonestew": ("Meaty Stew", "3 meat, no twigs"),
    "perogies": ("Pierogi", "Egg + meat + vegetable, no twigs"),
    "honeyham": ("Honey Ham", "Honey + more than 1.5 meat, no twigs"),
    "honeynuggets": ("Honey Nuggets", "Honey + up to 1.5 meat, no twigs"),
    "baconeggs": ("Bacon and Eggs", "2 eggs + more than 1 meat, no vegetable"),
    "turkeydinner": ("Turkey Dinner", "2 raw drumsticks + meat + vegetable or fruit"),
    "kabobs": ("Kabobs", "Meat + 1 twigs, monster 1 at most"),
    "fishsticks": ("Fishsticks", "Fish + exactly 1 twigs"),
    "fishtacos": ("Fish Tacos", "Fish + corn"),
    "unagi": ("Unagi", "Eel + lichen"),
    "frogglebunwich": ("Froggle Bunwich", "Frog legs + vegetable"),
    "butterflymuffin": ("Butter Muffin", "Butterfly wings + vegetable, no meat"),
    "dragonpie": ("Dragonpie", "Dragon fruit, no meat"),
    "stuffedeggplant": ("Stuffed Eggplant", "Eggplant + another vegetable"),
    "ratatouille": ("Ratatouille", "Vegetable, no meat, no twigs"),
    "fruitmedley": ("Fruit Medley", "3 fruit, no meat, no vegetable"),
    "jammypreserves": ("Fist Full of Jam", "Fruit, no meat, no vegetable, no twigs"),
    "waffles": ("Waffles", "Butter + berries + egg"),
    "pumpkincookie": ("Pumpkin Cookies", "Pumpkin + 2 honey"),
    "taffy": ("Taffy", "3 honey, no meat"),
    "mandrakesoup": ("Mandrake Soup", "Raw mandrake"),
    "monsterlasagna": ("Monster Lasagna", "2 monster, no twigs: best avoided"),
    "powcake": ("Powdercake", "Twigs + honey + corn: good as bait"),
    "wetgoop": ("Wet Goop", "A failed mix"),
    "icecream": ("Ice Cream", "Ice + milk or butter + honey, nothing savory"),
    "hotchili": ("Spicy Chili", "1.5 meat + 1.5 vegetable"),
    "trailmix": ("Trail Mix", "Roasted birchnut + berries + 1 fruit"),
    "flowersalad": ("Flower Salad", "Cactus flower + 2 vegetable in total, nothing else"),
    "watermelonicle": ("Melonsicle", "Watermelon + ice + twigs"),
    "guacamole": ("Guacamole", "Moleworm + cactus, no fruit"),
}
M_ = [
    ("Spider", "Comes out at dusk. Lure one at a time, away from the den."),
    ("Spider Warrior", "Guards the den and leaps from afar. Dodge, then hit."),
    ("Spider Queen", "Born from a large den. Slow: run if you have no armor."),
    ("Hound", "Comes in packs. Tooth traps and beefalo help."),
    ("Red Hound", "Bursts into flames when it dies: keep it away from camp."),
    ("Blue Hound", "In winter. Freezes what is around it when it dies: step back."),
    ("Frog", "Knocks items out of your pockets. One at a time."),
    ("Tentacle", "Hidden in marshes. Stay near the edges and keep moving."),
    ("Merm", "Lives in marshes, in groups. Avoid it early on."),
    ("Tallbird", "Guards its nest in rocky land. Grab the egg and run."),
    ("Beefalo", "Peaceful, unless its rear is red: mating season."),
    ("Pig Man", "Give it meat: it follows you for up to 2.5 days."),
    ("Werepig", "Full moon, or 4 monster meats: keep your distance."),
    ("Bee", "Calm if you leave it alone. Use a net to catch it."),
    ("Mosquito", "Marshes. Bursts when it is full: 34 damage."),
    ("Batilisk", "Comes out of caves at dusk."),
    ("Clockwork Knight", "Hit, step back, repeat. Drops gears."),
    ("Clockwork Bishop", "Shoots from afar. Stay close to it or behind cover."),
    ("Clockwork Rook", "Charges in a straight line: sidestep."),
    ("MacTusk", "Winter hunter. Drops the walrus tusk."),
    ("Pengull", "Arrives in winter, attacks as a group if you hit one."),
    ("Krampus", "Comes if you kill too many innocent animals. Steals your items."),
    ("Treeguard", "Wakes when you chop trees. Plant pine cones to calm it."),
    ("Deerclops", "Winter giant. Lead it away from camp: it smashes everything."),
    ("Depths Worm", "Caves. The ground shakes first."),
    ("Ancient Guardian", "Ruins. Make it charge into the pillars."),
    ("Crawling Horror", "Attacks only when your sanity is very low."),
    ("Terrorbeak", "The same, but faster. Get your sanity back up."),
]
G_ = [
    "A Science Machine",
    "A Backpack",
    "A Spear and a Log Suit",
    "A Fire Pit",
    "A Chest at camp",
    "An Alchemy Engine",
    "A Crock Pot",
    "Two Drying Racks for meat",
    "An Ice Box",
    "20 Logs and 20 Cut Grass spare",
    "A Thermal Stone",
    "A warm hat or vest",
    "A Football Helmet",
    "Food for 5 days",
]
U = """
Lance ou charge une partie : cette page se remplira toute seule.=Start or load a game: this page fills in by itself.
Ce que tu portes, en direct=What you are carrying, live
Main=Hand|Corps=Body|Tête=Head|Sélection=Selected|Inventaire=Inventory|Sac=Backpack|Mes objets=My items|Objets=Items|Possible=Craftable|Carte=Map|Plats=Dishes|Recettes=Recipes|Créatures=Mobs|Fabriquer=Craft|Il manque=Missing
Rien de possible ici avec ce que tu portes.=Nothing to craft here with what you carry.
Rien ici : aucune recette connue ne manque d’ingrédients.=Nothing here: no known recipe is missing ingredients.
Tout=All
Artisanat=Crafting
Fabrication=Recipes
Touche un objet pour agir.=Tap an item to act.
Vide : choisis un plat.=Empty: pick a dish.
Elle n’est pas vide : vide-la sur l’écran du haut.=Not empty: clear it on the top screen.
Déjà payé, à poser=Already paid, ready to place
Nouveau, à la machine=New, at the station nearby
Pince pour zoomer, glisse pour te déplacer.=Pinch to zoom, drag to move.
La carte apparaîtra dès que tu auras exploré un peu.=The map appears once you have explored a little.
Monde : géants=World: Giants|Monde : classique=World: classic|Vider=Clear
Touche un ingrédient pour=Tap an ingredient|l’ajouter ou le retirer.=to add or remove it.
Encore =Pick | à choisir= more|Au hasard, =At random, | % chacun :=% each:
Touche un plat pour le voir dans la marmite.=Tap a dish to see it in the pot.
Viande 1 ; morceau, pilon, grenouille, poisson, champignon, baies 0,5 ; œuf d’échassier 4.=Meat 1; morsel, drumstick, frog legs, fish, mushroom, berries 0.5; tallbird egg 4.
 (géants)= (Giants)|Avant l’hiver=Before winter|Repères=Key facts
Coups : avec une lance (34 dégâts).=Hits: with a Spear (34 damage).
Coche ce qui est prêt. L’hiver commence vers le jour 21 (monde classique).=Tick what is ready. Winter starts around day 21 (classic world).
Le temps=Time|1 jour de jeu = 8 minutes réelles.=1 game day = 8 real minutes.
Été : jour 5 min, crépuscule 2 min, nuit 1 min.=Summer: day 5 min, dusk 2 min, night 1 min.
Plein hiver : jour 3 min, crépuscule 3 min, nuit 2 min.=Deep winter: day 3 min, dusk 3 min, night 2 min.
Classique : été 20 jours, hiver 15 jours.=Classic: summer 20 days, winter 15 days.
Géants : automne 20, hiver 15, printemps 20, été 15.=Giants: autumn 20, winter 15, spring 20, summer 15.
La nuit=Night|Sans lumière, Charlie frappe : 100 points de vie.=Without light, Charlie strikes: 100 health.
Garde toujours une torche (2 herbes, 2 branches).=Always keep a Torch (2 Cut Grass, 2 Twigs).
Vie, faim, moral=Health, hunger, sanity|Wilson : 150 de vie, 150 de faim.=Wilson: 150 health, 150 hunger.
Il perd 75 de faim par jour.=He loses 75 hunger a day.
Sous 15 % de moral, les ombres t’attaquent pour de vrai.=Below 15% sanity, shadows attack you for real.
Cueillir une fleur : +5 de moral.=Picking a flower: +5 sanity.
La glacière fait durer deux fois plus longtemps.=The Ice Box makes food last twice as long.
Aliment défraîchi : 2/3 de la faim, 1/3 de la vie.=Stale food: 2/3 of the hunger, 1/3 of the health.
Presque pourri : la moitié de la faim, 0 de vie.=Spoiled: half the hunger, no health.
Molosses=Hounds|Jours 1 à 10 : 2 molosses, tous les 6 à 13 jours.=Days 1 to 10: 2 hounds, every 6 to 13 days.
Jours 11 à 25 : 3 ou 4.   Jours 26 à 50 : 4 à 6.=Days 11 to 25: 3 or 4.   Days 26 to 50: 4 to 6.
Ensuite ils viennent tous les 4 à 11 jours, puis 3 à 8.=Later they come every 4 to 11 days, then 3 to 8.
Tu les entends grogner 30 secondes à 2 minutes avant.=You hear them growl 30 seconds to 2 minutes before.
Armures : dégâts arrêtés=Armor: damage blocked
Costume d’herbe 60 %, de bois 80 %, casque ballon 80 %.=Grass Suit 60%, Log Suit 80%, Football Helmet 80%.
Marbre 95 % mais lent, armure de nuit 95 %, thulécite 90 %.=Marble 95% but slow, Night Armor 95%, Thulecite 90%.
Armes : dégâts=Weapons: damage|Hache 27, lance 34, pique de tentacule 51.=Axe 27, Spear 34, Tentacle Spike 51.
Batte-jambon 60 quand elle est fraîche, épée noire 68.=Ham Bat 60 when fresh, Dark Sword 68.
Craftables=Craftable|Créables=Craftable|Possibles=Possible|Retour=Back|Vie=Health|Dégâts par coup=Damage per hit|Coups de lance pour la battre=Spear hits to kill|Objets craftables=Craftable items|Faisables=Ready|Guide=Guide|Essai marmite=Pot calculator|Cuisiner=Cook|Fermer=Close|Jeter=Drop|Jeter la pile=Drop the stack|Jeter un seul=Drop one|Récolter=Collect
Approche-toi d’une marmite : les plats possibles apparaîtront ici.=Stand next to a Crock Pot: the dishes you can make appear here.
Rien à cuisiner avec ce que tu portes.=Nothing to cook with what you carry.
Marmite vide. Il faut 4 ingrédients de ton inventaire.=The pot is empty. It takes 4 ingredients from your inventory.
Il y a déjà quelque chose dedans : vide-la sur l’écran du haut.=Something is already in it: empty it on the main screen.
C’est fait=Done|Ton personnage est occupé, réessaie=Your character is busy, try again|Impossible pendant la pause ou un menu=Not while paused or in a menu|Cet objet n’est plus là=That item is gone|Pas de marmite vide à côté de toi=No empty Crock Pot next to you|Impossible maintenant=Not possible right now|Pose-le sur l’écran du haut=Place it on the main screen
Le jeu cherche les actions possibles…=Asking the game what is possible…
Touche un objet, ou garde le doigt dessus.=Tap an item, or hold your finger on it.
"""


def pairs(t):
    d = {}
    for l in t.strip("\n").split("\n"):
        for p in l.split("|"):
            a, b = re.split(r"(?<! )=(?! )|(?<=(?:Encore|asard,) )=|(?<=[a-z.:])=(?= )|(?<=\))=(?= )", p, maxsplit=1)
            assert a not in d or d[a] == b, a
            d[a] = b
    return d


TR = {**pairs(P), **pairs(U), "Prêt dans ": "Ready in ", " s": " s"}
RX = [
    (r"Se garde : (.+?) jours   Cuisson : (\d+) s", r"Keeps: \1 days   Cooking: \2 s"),
    (r"Se garde : ne pourrit pas   Cuisson : (\d+) s", r"Never spoils   Cooking: \1 s"),
    (r"Frappe : (\d+)", r"Damage: \1"),
    (r"(\d+) coups", r"\1 hits"),
    (r"([-+]?\d+),(\d+)", r"\1.\2"),
]


def tr(s):
    if s in TR:
        return TR[s]
    if s.endswith(" : ") and s[:-3] in TR:
        return TR[s[:-3]] + ": "
    if s.endswith(" (géants)"):
        return s[:-9] + " (Giants)"
    if " ×" in s:
        return ",   ".join((lambda q: TR[q[0]] + " ×" + q[1])(p.rsplit(" ×", 1)) for p in s.split(",   "))
    for a, b in RX:
        if re.fullmatch(a, s):
            return re.sub(a, b, s)
    return None


def data(ns):
    ns["ING"][:] = [(g[0], I_[g[0]]) + tuple(g[2:]) for g in ns["ING"]]
    ns["DISH"][:] = [(d[0], D_[d[0]][0]) + tuple(d[2:9]) + (D_[d[0]][1],) + tuple(d[10:]) for d in ns["DISH"]]
    ns["MOBS"][:] = [(n,) + tuple(m[1:3]) + (t,) for m, (n, t) in zip(ns["MOBS"], M_, strict=True)]
    assert len(G_) == len(ns["GOALS"])
    ns["GOALS"][:] = G_


def manifest(m, ns):
    own = {x for v in list(D_.values()) + M_ for x in v} | set(I_.values()) | set(G_)
    bad = set()
    done = {}

    def one(s):
        if not re.search(r"[A-Za-zÀ-ÿ]", s) or s in own:
            return s
        r = tr(s)
        if r is None:
            bad.add(s)
            return s
        return r

    for p in m["pages"]:
        p["title"] = one(p["title"])
        for w in p["widgets"]:
            if id(w) in done:
                continue
            done[id(w)] = w
            for k in ("text", "suffix"):
                if w.get(k):
                    w[k] = one(w[k]) if k == "text" or w[k].strip() else w[k]
    for k, v in m["tables"].items():
        m["tables"][k] = [one(x) if x else x for x in v]
    assert not bad, sorted(bad)
