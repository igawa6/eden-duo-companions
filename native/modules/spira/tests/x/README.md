# FFX reader

The host maps the active program separately from the collection launcher.
Peanuts places it near main. Eden Duo can place it anywhere in a region of
about 512 GiB. The shared resolver in
`src/x/nro.h` asks DSMod which guest pages are mapped. Each sample checks up
to twelve points spaced 768 MiB apart, from 16 GiB below the guest main module
to 512 GiB above it. Both programs are larger than that spacing.
On a hit it checks at most one mapping boundary, the public NRO header and the
program's full build ID, so another loaded program is passed over.
The resolver verifies segment sizes and endpoints before offering the writable
data and BSS to the readers. It rechecks the active header as the collection
loads and unloads programs. After a brief interruption it first tries the last
known address. A full pass takes about 12 seconds at five samples per second.
Once the full ID and layout match, the reader can identify the selected game
even while the title screen has no live party.

On DSMod v25 the X reader verifies the active program's full build ID, image
size and writable span on each sample. It reads the live field state directly
at a fixed offset within that span. The field state and settings take 1,574
bytes across seven SDK reads, including the program metadata. The reader skips
the launcher and X-2 even if they expose similar party data.

If mapping support is missing or the program identity does not match, live
data remains unavailable. The reader checks HP, MP, gauges and active slots.
It rejects a record immediately preceded by a matching save-file summary.
A failed sample leaves the caller's frame untouched.

The field party retains older values during combat. Names follow the standard
English roster. Each visible member must hold a current lineup slot and have
the current membership flag. The historical flag can remain set even after a
member leaves.

During the observed battle phase, the reader follows the current actor array
owner. The actor allocation moved between runs. Its address is never assumed
or cached. Each active row must agree with the corresponding field member's
maximum HP and MP, gauge capacity and valid ranges. The owner and phase
must still match after the read. A failed check keeps the field party intact.
A reserve always keeps its field values. The saved battle-system bit also
appears outside combat, so it cannot identify an active encounter by itself.
The indicator shows KO for zero HP and Defend for the verified active flag.
Other condition labels remain disabled pending confirmation in gameplay.

## Layout sources

- The [Peanuts loader](https://github.com/igawa6/peanuts-native/blob/7e40b7708a16682d8b7983119bdab896d464d692/engine/host/loader.c#L844-L850)
  maps additional programs separately. The [guest read policy](https://github.com/igawa6/peanuts-native/blob/7e40b7708a16682d8b7983119bdab896d464d692/engine/peanuts/peanuts.c#L499-L509)
  includes loaded modules. The [libnx NRO layout](https://github.com/switchbrew/libnx/blob/846b36ed45ee65afaafc683edc77cb115b58c689/nx/include/switch/nro.h#L15-L38)
  defines the three segments and BSS size.

- Fahrenheit documents the [save summary](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/savedata.cs#L13-L38),
  [room and time](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/savedata.cs#L248-L278),
  [story, money, party order and player data](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/savedata.cs#L307-L352)
  and [Al Bhed primer bit order](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/savedata.cs#L390-L415).
- Its [player record](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/plysave.cs#L13-L76)
  provides current and maximum stats, party membership and Overdrive.
  The [field HP reader](https://github.com/coderwilson/FFX_TAS_Python/blob/f31d2371611cbc720ea69f44d016715de55de49c/memory/main.py#L840-L891)
  independently confirms the 148-byte stride. The [main-menu check](https://github.com/coderwilson/FFX_TAS_Python/blob/f31d2371611cbc720ea69f44d016715de55de49c/load_game.py#L59-L67)
  identifies menu rooms, and the [opening sequence](https://github.com/coderwilson/FFX_TAS_Python/blob/f31d2371611cbc720ea69f44d016715de55de49c/area/dream_zan.py#L35-L46)
  distinguishes the title from the start of a new game.
- [Battle status windows](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/battle/btlui.cs#L54-L62)
  and [combat characters](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/battle/chr.cs#L8-L66)
  use separate structures. Farplane's [battle reader](https://github.com/topher-au/Farplane/blob/943b2c77cee47e06237a99286dd207480b561183/FFX/Data/Battle.cs#L15-L30)
  uses the presence of a player array on PC. The [actor layout](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/battle/chr.cs#L112-L194)
  places the stats inside each record. The Switch build has its own record
  stride and offsets. Its observed Defend indicator agrees with the
  [additional status bits](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/status.cs#L226-L243).

### Character progression in 1.2.1

The [remaster record](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/plysave.cs#L13-L95)
agrees with the [PS2 party structure](https://github.com/khasinski/final-fantasy-x-decomp/blob/feb2b4989b9ccd04b8f8478f1a3b35affce04255/include/ffx/types_save.h#L4-L39)
for the fields used here. The existing Switch reader supplies the build check,
party membership, actor stride and field sample. Only the seven regular allies
can supply progression, and only while in the formation. Battle HP, MP and
Overdrive still come from the verified combat actors. Growth shows field stats.

- The [AP calculation and spending rules](https://github.com/khasinski/final-fantasy-x-decomp/blob/feb2b4989b9ccd04b8f8478f1a3b35affce04255/src/game/battle/ms_save.c#L918-L967)
  distinguish lifetime AP from progress toward the next level. The curve uses
  available plus spent levels. It rounds two terms down independently through
  level 100, then uses the late-game cost. Spent levels stop counting at 101.
  A balance of 99 shows MAX. A transient reading at or over the next threshold
  hides the distance until the game finishes distributing AP.
- The [player table description](https://github.com/khasinski/final-fantasy-x-decomp/blob/feb2b4989b9ccd04b8f8478f1a3b35affce04255/include/ffx/types_save.h#L166-L181)
  suggests where to find the curve parameters. The [asset worker](../../src/ui/growth.cpp)
  checks the mounted remaster's table name, dimensions and bounds. It keeps seven
  small numeric records for the current mount. The Android package contains no
  game table. Missing data leaves the target unknown.
- The [Overdrive logic](https://github.com/khasinski/final-fantasy-x-decomp/blob/feb2b4989b9ccd04b8f8478f1a3b35affce04255/src/game/battle/ms_limit.c#L25-L115)
  separates credits remaining from the learned bit. Only the first 17 counters
  apply. An unlearned zero can be pending, and an unavailable counter reads as
  a dash. The equipped mode must be among the learned modes. The short
  [condition summaries](https://github.com/khasinski/final-fantasy-x-decomp/blob/feb2b4989b9ccd04b8f8478f1a3b35affce04255/src/game/battle/ms_limit.c#L177-L413)
  are guidance. The game's counters determine what qualifies.

These comparisons explain the fields. The PS2 project [cautions that names
and comments are interpretations](https://github.com/khasinski/final-fantasy-x-decomp#use-of-ai).
No PS2 addresses are used. See the [device checks](../../../../../packages/Spira/README.md#coverage).

### Monster Arena in 1.2.1

The [capture catalog](../../src/tracker/hunts.h) links 102 species to their
history counters. The [research notes](../../src/tracker/sources.md#capture-records)
explain the two gaps and the separate Gemini records. The reader compares two
104-byte samples at offset `0x420c` of the verified field state. It rechecks
formation, room, story and phase before accepting the result. An unknown
record leaves the counters blank and cannot mark an area complete.

The Journal requests counts for its index, Monster Arena and Area conquests.
Home also requests them for its partial-party Journal total or a pinned area.
The 1, 5 and 10 goals only change the display. The automatic list marks an
area after one capture of each species. No capture count is persisted.

## Host tests

Set `DSMOD_INCLUDE` to the folder containing `dsmod_module_abi.h`. Run from
the project root with a C++17 compiler. The tests generate synthetic records in
memory and never access a game or a save. They cover module discovery above
and below the main image, the read budget, mismatched build IDs and section
sizes, program unloads, sparse formations, reserve slots, all 26 primer bits,
a temporary failed read, battle allocation changes and owner or phase changes
during a read.

```sh
out=$(mktemp)
trap 'rm -f "$out"' EXIT
c++ -std=c++17 -fno-exceptions -fno-rtti -O2 -Wall -Wextra -Werror \
  -Isrc -I"$DSMOD_INCLUDE" src/x/reader.cpp tests/x/reader_test.cpp \
  -o "$out"
"$out"
```

## Dialogue

The shared Western decoder in `src/dialogue/codec.h` takes one visible, bounded
page supplied by a game reader. It reads up to the first terminator, folds line
breaks, normalizes punctuation for the panel font and recognizes an explicit
speaker prefix or a name token on its own first row. Callers check visibility
and supply the eligible speakers. The decoder rejects incomplete pages,
choices and unresolved references inside the sentence. An unknown speaker
leaves the name blank. The decoder has no guest memory or history access.

For X, the event window reader checks the [subtitle and name settings](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/savedata.cs#L378-L386).
It verifies the layout of the first three window pointers, the slot number
and the open state. It copies up to 512 bytes at the selected page and checks
the window and page again. Only text with an explicit speaker marker can be
added. The name setting controls whether to show the speaker. The reader can
resolve the current game name for a previously encountered member on a visible
name row. Inactive windows and choices stay hidden. The reader skips Al Bhed
pages because the raw English text could reveal letters the player has yet to
learn. A successful caption needs at most six extra reads totaling 924 bytes.

On the AYN Thor, the release package matched the five visible subtitle
bodies sampled after loading an early save. The history held exactly
five cards. Earlier reached the first three cards, and the party panel
returned automatically for battle.

- Fahrenheit documents [control widths](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/encoding.cs#L724-L752)
  and [Western character indexing](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/encoding.cs#L340-L368).
  Its [language selection](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/lang.cs#L222-L235)
  covers both games.
- FFXDataParser distinguishes [player-name tokens and dictionary entries](https://github.com/Karifean/FFXDataParser/blob/f688c3d1f39819e7f9a4c80f8fa4407363b83bb8/src/main/java/main/StringHelper.java#L418-L441)
  and documents the [Al Bhed display flag](https://github.com/Karifean/FFXDataParser/blob/f688c3d1f39819e7f9a4c80f8fa4407363b83bb8/src/main/java/atel/model/ScriptConstants.java#L394-L395).
- FFX Screen Reader describes [window slots](https://github.com/bladestorm360/FFX-X2-Screen-Reader/blob/9c6f869ba0fa10f27d4ebd4cce8931c0b460b0f8/src/native/messages.cpp#L41-L47)
  and [open-window checks](https://github.com/bladestorm360/FFX-X2-Screen-Reader/blob/9c6f869ba0fa10f27d4ebd4cce8931c0b460b0f8/src/native/messages.cpp#L166-L173).
  It distinguishes [current message pages and options](https://github.com/bladestorm360/FFX-X2-Screen-Reader/blob/9c6f869ba0fa10f27d4ebd4cce8931c0b460b0f8/src/native/message_text.cpp#L12-L54)
  from [event subtitles](https://github.com/bladestorm360/FFX-X2-Screen-Reader/blob/9c6f869ba0fa10f27d4ebd4cce8931c0b460b0f8/src/native/messages.cpp#L222-L237).
  The PC memory addresses differ from this port.

The codec test uses only newly written examples and generated invalid inputs.
The window test simulates a separate heap, ownership changes, closure, a
failed read, a changed page and malformed addresses.

```sh
out=$(mktemp)
trap 'rm -f "$out"' EXIT
c++ -std=c++17 -fno-exceptions -fno-rtti -O2 -Wall -Wextra -Werror \
  -Isrc -I"$DSMOD_INCLUDE" tests/x/codec_test.cpp -o "$out"
"$out"
c++ -std=c++17 -fno-exceptions -fno-rtti -O2 -Wall -Wextra -Werror \
  -Isrc -I"$DSMOD_INCLUDE" tests/x/window_test.cpp -o "$out"
"$out"
```
