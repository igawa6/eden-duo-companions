# Atlas sources and limits

The atlas covers the two main adventures. The region names, short labels,
schematic coordinates and route diagrams in [places.cpp](places.cpp) were
written for Spira. They use no map images, dialogue, extracted resources,
guest addresses or copied navigation code. The links show how areas relate
along a route. Some links cross water, use lifts, or depend on an event.
They do not imply a walkable straight line or an open exit.

| Game | Regions | Places | Extra room IDs for the same places | Total IDs |
| --- | ---: | ---: | ---: | ---: |
| X | 26 | 209 | 56 | 265 |
| X-2 | 19 | 167 | 47 | 214 |

Coordinates run from 0 to 1000, with north at the top of the world chart.
Regional diagrams prioritize readable spacing. A pair of negative coordinates
places a scene in the margin. The opening of X and the early ruins use this
treatment to avoid giving away their geographic context. The chart only
labels visited places and checks both ends of a link before revealing it.

The gold trace uses the fewest known links from the current room to the
selected stop in its region. The count measures connections, not travel
time or distance. **Next service** cycles through visible rooms with a save
sphere, shop, inn or transport, starting with the nearest connections.
Rooms with no known route come last. When the current room is unknown or
in another region, the arrows and service button still browse known places
in chart order. The trace and link count return once a route is known.

## Room identity

Both existing readers use the current room at the start of the live record.
Fahrenheit documents the separate [X](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/savedata.cs#L248-L278)
and [X-2](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/savedata.cs#L172-L180)
fields. The room IDs in the tables are decimal. A room identifies the
current scene. The Local map separately checks the active field workers
to place the player and interactive markers within the room.

### X

The [HD area log](https://github.com/BitPatty/LiveSplit.FFX/blob/1754d4638054d1331f5f493e4009f0edce1612c1/.docs/Area_IDs.txt)
gives the order of visits. The [save editor location list](https://github.com/RyudoSynbios/game-tools-collection/blob/40a7dbc6b3b34c05e06141f5312acacc8efbf434/src/lib/templates/final-fantasy-x/saveEditor/utils/resource.ts#L1708-L2016)
covers additional interiors and side areas. The [noclip.website scene catalog](https://github.com/magcius/noclip.website/blob/6825ebad9f1b44fa4f404f15cc15307269b1c863/src/FinalFantasyX/scenes.ts#L1489-L1833)
corroborates shared scenes. In that catalog the hexadecimal IDs inside the
scene's list identify rooms. Its first numeric argument is a separate level index.

- The opening uses 368, 376, 371 or 370, 389 or 366, then 367. The title
  sequence, room zero and room 132 cannot safely establish a visit.
- Rooms 143 and 165 have conflicting contexts in the area log. The scene
  catalog also questions the use of room 269. All three are excluded.
  Several views of the same wharf share a marker.
- The two road branches share IDs 115 and 116, so the chart labels the fork
  instead of guessing which branch the player took.

### X-2

The primary numeric reference is the [PC room survey](https://github.com/Sonicshadowsilver2/Final-Fantasy-X-2-Coding/wiki/Room-Modifier)
by Sonicshadowsilver2, revised August 6, 2021. Its numbers are hexadecimal.
The opening stadium is 0x137 (311). The gate and first three docks use
0x0B8 through 0x0BB (184–187), with ordinary versions 156–159. The ship's
bridge is 0x0B6 (182). The [opening route](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/01-Luca.html)
independently supports this sequence. The guides confirm places, routes and
facilities, without independently confirming the numeric room IDs.

The two games never borrow IDs from each other. For example, 311 in X is a
mountain area. In X-2, rooms 37 and 38 can refer to either fork of the highroad.
Room 179 includes the base and spire. Room 100 covers the open plain, and the
different layouts 269–274 share a single dungeon marker. No floor number is
inferred from a layout. The dataset excludes Last Mission, minigame and debug
screens, rooms identified as broken on HD and the separate creature vignette
series. A missing room gives no location and no markers.

## Landmarks and facilities

On the regional diagram a marker describes a documented facility within
a room. It gives no live information about stock, service hours, vehicle
departure or quest prerequisites. The same evidence applies to all aliases
of one place. The progress checks in `services()` are reevaluated after a
reload. They never create a new visit.

### X

- The [TAS save-sphere observations](https://github.com/coderwilson/FFX_TAS_Python/blob/f31d2371611cbc720ea69f44d016715de55de49c/json_ai_files/save_sphere_details.json)
  are keyed by [map and story progress](https://github.com/coderwilson/FFX_TAS_Python/blob/f31d2371611cbc720ea69f44d016715de55de49c/save_sphere.py#L290-L322).
  The regional markers use only the room and progress facts.
  On [arrival in Luca](https://www.gamerguides.com/final-fantasy-x-hd/guide/walkthrough/kilika/the-ss-winno/)
  the Dock 2 save is shown only at the recorded progress value 425 in room
  267 or its equivalent 86. The [route guide](https://jegged.com/Games/Final-Fantasy-X/Walkthrough/)
  corroborates the order of stops, including the [opening](https://jegged.com/Games/Final-Fantasy-X/Walkthrough/02-Zanarkand.html),
  [Liki](https://www.truetrophies.com/game/final-fantasy-x-hd-remaster/walkthrough/5),
  [Winno](https://jegged.com/Games/Final-Fantasy-X/Walkthrough/08-SS-Winno.html),
  [Luca](https://jegged.com/Games/Final-Fantasy-X/Walkthrough/09-Luca.html),
  the [south wharf](https://jegged.com/Games/Final-Fantasy-X/Walkthrough/14-Moonflow.html)
  and [Bevelle temple passage](https://jegged.com/Games/Final-Fantasy-X/Walkthrough/22-Bevelle.html).
- The [shop index](https://www.drslice.com/games/ffx/shop) and local guides
  identify permanent shops and lodging in [Kilika](https://jegged.com/Games/Final-Fantasy-X/Walkthrough/07-Kilika.html),
  [the highroad agency](https://jegged.com/Games/Final-Fantasy-X/Walkthrough/11-Miihen-Highroad-Agency-Newroad.html),
  [Djose](https://jegged.com/Games/Final-Fantasy-X/Walkthrough/13-Djose-Highroad-and-Temple.html)
  and [Guadosalam](https://jegged.com/Games/Final-Fantasy-X/Walkthrough/15-Guadosalam.html).
  Traveling merchants do not establish permanent shops.
- The [story counter log](https://github.com/BitPatty/LiveSplit.FFX/blob/1754d4638054d1331f5f493e4009f0edce1612c1/.docs/Story_Progression_IDs.txt)
  supports the conservative gates for the first roadway save (16), the return
  to Besaid beach (218), the return to Kilika's pier (360) and the
  [airship return](https://jegged.com/Games/Final-Fantasy-X/Walkthrough/29-Airship-Highbridge.html)
  (2900). These checks wait until the corresponding documented events.

### X-2

- The [shop index](https://www.drslice.com/games/ffx2/shop) and [ship tour](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/01-Luca.html)
  place the save sphere by the bridge and the shop and beds in the cabin.
  The cabin is the one marked rest stop. An agency that sells supplies
  does not automatically qualify as an inn.
- The [floating ruins](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/02-Mt-Gagazet-Floating-Ruins.html),
  [Besaid](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/03-Besaid-Island.html),
  [Kilika port](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/04-Kilika-Island.html),
  [highroad](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/05-Luca-and-Miihen-Highroad.html),
  [Mushroom Rock](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/06-Mushroom-Rock-Road.html),
  [Djose](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/07-Djose-Temple.html)
  and [Moonflow](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/08-Moonflow.html)
  routes locate early saves. The room survey explicitly identifies the
  south wharf save in 0x03C (60).
- Further stops follow the [Guadosalam and Thunder Plains](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/09-Guadosalam-and-Thunder-Plains.html),
  [woods](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/10-Macalania-Woods.html),
  [Calm Lands](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/12-Bevelle-and-the-Calm-Lands.html),
  [mountain gate](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/13-Mt-Gagazet.html),
  [northern ruins](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/14-Zanarkand-Ruins.html)
  and [Kilika Woods](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/15-Kilika-Awesome-Sphere.html)
  guides. The [chateau](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-3/34-Various-Locations.html)
  and [lake agency](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-3/35-Thunder-Plains-and-Lake-Macalania.html)
  have documented indoor saves.
- The [Luca outskirts](https://jegged.com/Games/Final-Fantasy-X-2/Maps/Luca.html)
  save appears in chapters 1, 2, 3 and 5. The [Besaid beach](https://jegged.com/Games/Final-Fantasy-X-2/Maps/Besaid-Island.html)
  and [mountain trail](https://jegged.com/Games/Final-Fantasy-X-2/Maps/Mt-Gagazet.html)
  saves appear in chapters 2, 3 and 5. Spira limits the [highroad forecourt](https://gamefaqs.gamespot.com/pc/190170-final-fantasy-x-x-2-hd-remaster/faqs/81757/miihen-highroad-ch-2)
  to chapter 2 and [Kilika hall](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-3/31-Kilika-Island.html)
  to chapter 3. These rules may hide stops that are available at other times.
- The [Kilika port shop](https://strategywiki.org/wiki/Final_Fantasy_X-2/Chapter_1/Kilika_Island)
  shares a marker with the port save. [Bevelle](https://jegged.com/Games/Final-Fantasy-X-2/Maps/Bevelle.html)
  has saves on the highbridge, in the antechamber and in the maze. Shops at
  [the bridge](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-2/28-Bevelle.html),
  [the antechamber](https://gamefaqs.gamespot.com/pc/190170-final-fantasy-x-x-2-hd-remaster/faqs/81757/bevelle-ch-2-finale)
  and [the lake agency](https://gamefaqs.gamespot.com/ps3/643146-final-fantasy-x-x-2-hd-remaster/faqs/82362/chp-2-macalania)
  are marked only in chapter 2.
- The [desert camp](https://jegged.com/Games/Final-Fantasy-X-2/Walkthrough/Chapter-1/11-Bikanel-Desert.html)
  and western digging area are separate stops. The room survey does not
  resolve the camp reliably, so the western marker omits its services.

## Current room

Spira reads the active game's mounted archive when the player requests a
local floor. It indexes the short event keys and matching directory entries
once, then verifies the full member path each time it changes rooms. The
[event index](https://github.com/yutamago/ffx-mods/blob/e0ae1e7ab95dddcaa92ebc4c72138fe577d59ef4/docs/mods/debug-revival/field.md#L616-L627)
and [event-to-map lookup](https://github.com/yutamago/ffx-mods/blob/e0ae1e7ab95dddcaa92ebc4c72138fe577d59ef4/tools/dev/debug-revival/gen-map-table.cs#L84-L159)
explain how a visit and a scene can have different IDs. An explicit set
of audited visits limits where the short-key rule is used. Several visits
can use the same floor but different event scripts. Their door and service
lookups always use the original visit.

- The [field loader](https://github.com/finalpantasy/ffx-rust/blob/2c7e54581de305e88e9d99c3a1356d6b41c9171b/crates/ffx-field/src/yi.rs#L3313-L3343)
  reads the guide through the [scene chunks](https://github.com/finalpantasy/ffx-rust/blob/2c7e54581de305e88e9d99c3a1356d6b41c9171b/crates/ffx-field/src/guide.rs#L1543-L1627).
  The [model record](https://github.com/finalpantasy/ffx-rust/blob/2c7e54581de305e88e9d99c3a1356d6b41c9171b/crates/ffx-field/src/model.rs#L2632-L2658)
  contains [triangle packets](https://github.com/finalpantasy/ffx-rust/blob/2c7e54581de305e88e9d99c3a1356d6b41c9171b/docs/formats/field.md#L9-L48).
  A few rooms without an authored guide have one unambiguous
  [walk layer](https://github.com/finalpantasy/ffx-rust/blob/2c7e54581de305e88e9d99c3a1356d6b41c9171b/docs/formats/field.md#L1857-L1913).
  Spira omits ambiguous layouts and [fogged rooms](https://github.com/finalpantasy/ffx-rust/blob/2c7e54581de305e88e9d99c3a1356d6b41c9171b/crates/ffx-field/src/guide.rs#L1644-L1670).
- The [opening roadways](https://github.com/magcius/noclip.website/blob/6825ebad9f1b44fa4f404f15cc15307269b1c863/src/FinalFantasyX/scenes.ts#L1493-L1506)
  have no authored guide. Their primary walk layer gives a static outline
  of the field. On the main road it is the only layer containing all
  entry locations. Spira verifies and omits the two flat auxiliary planes.
  The outline excludes [player-blocked faces](https://github.com/finalpantasy/ffx-rust/blob/2c7e54581de305e88e9d99c3a1356d6b41c9171b/docs/formats/main.md#L290-L305).
  Scripted movement can put a character outside the outline. The diagram
  does not predict which paths are currently open.
- The layout preserves the aspect ratio in field space. Positive X points
  right and positive Z points up. Vertical Y is ignored. The
  [field angle](https://github.com/finalpantasy/ffx-rust/blob/2c7e54581de305e88e9d99c3a1356d6b41c9171b/crates/ffx-menu/src/math.rs#L341-L390)
  is measured from positive X toward positive Z. The [entrance coordinates](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/atel/script_chunk.cs#L9-L21)
  allow a cross-check against the independent walk geometry. Guide outlines
  can simplify the edges of the walkable area.
- Spira inspects [worker metadata](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/atel/script_header.cs#L9-L25)
  and a bounded set of [instructions](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/atel/insn.cs#L68-L127).
  It never executes event code. A [doorway](https://github.com/SolomonRFeldman/ffx-ue5-bridge/blob/40d1261fdac5f92bdae53e87abdcaf271238d99d/ffx/src/GameHarness/ExitTriggerSource.cs#L16-L63)
  needs a single direct [room transfer](https://github.com/SolomonRFeldman/ffx-ue5-bridge/blob/40d1261fdac5f92bdae53e87abdcaf271238d99d/ffx/src/GameHarness/ExitDestinationScanner.cs#L8-L48)
  with constant arguments. A conditional or computed destination stays
  unclassified.
- A retail interaction needs both [price setup](https://github.com/finalpantasy/ffx-rust/blob/2c7e54581de305e88e9d99c3a1356d6b41c9171b/crates/ffx-script/src/vm/bridge/native_move.rs#L1873-L1882)
  and a literal [menu request](https://github.com/finalpantasy/ffx-rust/blob/2c7e54581de305e88e9d99c3a1356d6b41c9171b/crates/ffx-script/src/vm/bridge/native_move.rs#L744-L763)
  for a [shop mode](https://github.com/finalpantasy/ffx-rust/blob/2c7e54581de305e88e9d99c3a1356d6b41c9171b/docs/formats/menu.md#L30-L45).
  A rest counter also needs a documented lodging area, a stationary
  [point trigger](https://github.com/finalpantasy/ffx-rust/blob/2c7e54581de305e88e9d99c3a1356d6b41c9171b/crates/ffx-script/src/vm/bridge/native_move.rs#L1482-L1498),
  [HP and MP recovery](https://github.com/Karifean/FFXDataParser/blob/f688c3d1f39819e7f9a4c80f8fa4407363b83bb8/src/main/java/atel/model/ScriptCallTargetLib.java#L364-L365)
  and a fade out and in. The optional rest at the [Besaid lodge](https://www.neoseeker.com/final-fantasy-x/faqs/46096-e.html)
  is distinct from the [story rest at a house](https://jegged.com/Games/Final-Fantasy-X/Walkthrough/05-Besaid-Village.html).
  A role identifies a possible service. The live reader must also establish
  that the interaction is active before showing its location.

These developer references describe PC and original field formats. The
supported main-adventure layouts were separately checked against the
mounted collection using the read-only host API on a Mac. The parser
resolved 146 X room variants and 123 X-2 variants, including 9 and 12
single walk layers respectively. These are archive checks. They do not
establish that every visit or service has been exercised during play.

## Player and interactions

The Local reader uses the active program's complete build identity and
mapped sizes. It rejects an unstable room, worker table, player or
interaction controller. It reads the current actor's field X, Z and yaw.
The arrow points right at zero radians and up at a quarter turn. The local
projection keeps one scale for both axes. The field coordinate system does
not establish geographic north.

The PS2 [guide lookup](https://github.com/khasinski/final-fantasy-x-decomp/blob/feb2b4989b9ccd04b8f8478f1a3b35affce04255/src/game/atel/atel_field.c#L377-L409)
uses actor bit 27 for the map. The [script interpreter](https://github.com/khasinski/final-fantasy-x-decomp/blob/feb2b4989b9ccd04b8f8478f1a3b35affce04255/src/game/atel/atel_script.c#L2877)
updates bit 3 for [signal handling](https://github.com/khasinski/final-fantasy-x-decomp/blob/feb2b4989b9ccd04b8f8478f1a3b35affce04255/src/game/atel/atel_signal.c#L355).
On the Thor, the controlled worker in X-2's Luca docks retained both
bits as it moved. The player and guide icons now use the map bit
independently of interaction eligibility.

The [interaction check](https://github.com/khasinski/final-fantasy-x-decomp/blob/feb2b4989b9ccd04b8f8478f1a3b35affce04255/src/game/atel/atel_actor.c#L936-L944)
can leave an old target after the button press. Only a live selection can
highlight it. During normal walking, [trigger activation](https://github.com/khasinski/final-fantasy-x-decomp/blob/feb2b4989b9ccd04b8f8478f1a3b35affce04255/src/game/atel/atel_script.c#L1835-L1879)
and the [character interaction conditions](https://github.com/khasinski/final-fantasy-x-decomp/blob/feb2b4989b9ccd04b8f8478f1a3b35affce04255/src/game/atel/atel_script.c#L1681-L1756)
decide eligibility. The [unbound member value](https://github.com/khasinski/final-fantasy-x-decomp/blob/feb2b4989b9ccd04b8f8478f1a3b35affce04255/include/ffx/types_atel.h#L686)
appeared on the Celsius save sphere and other non-party characters.

Visible guide doors and saves use the game's marker membership. A segment
uses its midpoint. Interactions additionally check the worker's identity,
live model, enabled interaction and visibility. A stationary service zone
uses its own active point trigger. An actor's name or an unused counter
alone never earns a service symbol. The [object IDs](https://github.com/fahrenheit-crew/fahrenheit/blob/main/src/core/ffx/ids/ObjectId.cs)
and [save-sphere observations](https://github.com/coderwilson/FFX_TAS_Python/blob/f31d2371611cbc720ea69f44d016715de55de49c/save_sphere.py#L35-L60)
are useful cross-checks. The in-range accent follows the game's selection.

Local markers refresh while the map is open. The reader rechecks the
IDs it saw last time and periodically discovers new actors. Only the
active room's service candidates cross from the archive reader to the
sampling thread. Field readings never become persistent flags.

## Verification scope

The [field tests](../../tests/atlas/field_test.cpp) build sparse artificial
programs with different pointer representations. The [floor tests](../../tests/atlas/test_floor.cpp)
use invented geometry and event records. The [room renderer tests](../../tests/ui/room_test.cpp)
check projection, rotation, service markers and touch positions without
access to any game files.

The [fixtures](../../tests/atlas/places_test.cpp) cover table consistency,
route connectivity, aliases, title collisions, unsupported IDs and service
gates. Published HD research does not establish that every room or facility
has been visited on the Switch build. Corrections should identify the game,
room ID, chapter or progress value, and a publicly checkable reference.
