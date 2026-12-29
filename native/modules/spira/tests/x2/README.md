# X-2 reader

The reader uses DSMod’s copying memory callback. It verifies the active
program’s full 32-byte build ID, image size and writable span before using
the observed roster location. The launcher, X and X-2 share a title ID.
The loaded program distinguishes them. A fresh title has no room, chapter
or story position. After Game Over the title can keep the clock running
and give the sample trio room 23. Both states stay hidden. The two
opening members in room 286 remain visible before Chapter 1.

The reader rechecks the lineup, 128-byte player records and vitals on each
sample. A failed read leaves the previous output untouched. It reads the
live data directly without searching for copies on the heap. Missing module
mapping support or a different program build disables live data.

The three lineup slots determine which characters are active and their order.
A joined member outside those slots appears after the active party. Pointers
into game memory never reach the display. Captured creatures use their slot
numbers. The reader does not request their custom names.

## Creature Creator

Only this Journal page requests the eight recruitment records. The
joined flags must add up to the reported count. A vacant slot in the
middle of the table is valid. A creature listed in the active trio
must have a joined record. Missing or unstable rows give an unavailable
roster. Spira uses the default species table when it can decode a name
and uses the slot number otherwise.

Pod counts and tournament entries are separate readings. An unknown
pod type makes the pod panel unavailable. A roster mismatch leaves
valid cup and pod information intact. A different party, room, story
or chapter during the sample discards the collection data. Neither a
failed sample nor a zero count creates a persistent checkmark. See
[capture references](../../src/tracker/sources.md#capture-records).

## Story and battle readings

The story percentage uses the game’s voice flags. The reader checks the total
before counting them and leaves the percentage unknown on a bad or incomplete
read. It refreshes the count every two seconds and on a story change.

The field record keeps pre-battle HP and MP during combat. Actor storage
moves between encounters. The reader follows the game’s current pointer
to that storage and reads only active character IDs. The opening fight
exposed a stride of 0x1868 and current HP and MP 0x30 bytes after their
maximums. Both maximums may change during a dressphere change.

On the handheld, the equipped job and field maximums caught up during a
switch to Songstress. The actor HP and MP changed independently. If the
maximums disagree, the reader shows the combat values and omits the old
job label until the field record catches up.

The reader validates the level, attributes and HP/MP bounds. It checks the
pointer again after copying the rows. A released or changed pointer leaves
the field values in place. This also prevents stale damage appearing in
the field after a battle. The game’s phase value alone does not identify
a battle. The live combat checks cover the three main characters. Special
forms and captured creatures retain their field values.

## Event subtitles

The display and event records can retain a page between scenes. The
reader requires two event pointers and six display pointers to agree,
with the display open and both event markers active. An event can enter
state 1 for a single sample as the page changes. The reader allows that
transition and requires two consecutive samples in state 2 before copying
up to 512 bytes. It rechecks the selection, settings and combat allocation
after the copy. A battle ending or a marker returning cannot restart a
stale page.

On the handheld, ordinary subtitles could set bit 14 in either display
word at `+0x4c` or `+0x58`. The latter varied across runs of the same scene.
Treating those bits as language flags hid visible dialogue. The reader
checks the display state at `+0x48` and markers at `+0x88` and `+0x8c`.
A host replay of observed window transitions using synthetic text accepted
all seven page changes across one encounter and none during combat.

On the AYN Thor running 0.1.0, paired OCR of both screens matched all
seven subtitle bodies, four before combat and three after. History held
exactly seven entries. Earlier reached every card. Dialogue opened
automatically and returned to Party when the conversation ended.

The [shared Western decoder](../x/README.md) handles one terminated page.
The reader respects subtitle and speaker-name settings. It resolves name
tokens only for active party members. Unsupported controls, incomplete
pages and very brief lines may leave gaps. The two active event markers
exclude bit 14 in the corresponding event fields. The location of the
Al Bhed flag in X-2 remains unverified. The companion may show letters
that the game would hide or transform.

The synthetic host measured 1,005 bytes copied per steady field sample,
1,193 during a three-character battle and 1,881 during dialogue. The
periodic story check adds up to 16 KiB and a four-byte count.

## Layout sources

- Fahrenheit describes the [room, clock, chapter, party, gil and inventory](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/savedata.cs#L172-L271)
  and [save summary](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/savedata.cs#L8-L48).
  Its [player layout](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/plysave.cs#L24-L81),
  [party IDs](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/ids/ply_save.cs#L11-L35)
  and [job IDs](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/ids/job.cs#L11-L46)
  identify members and roles. Its [battle actor structure](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/battle/chr.cs#L8-L37)
  describes an additional set of maximums.
- Farplane corroborates the [row stride and relative HP and MP locations](https://github.com/topher-au/Farplane/blob/943b2c77cee47e06237a99286dd207480b561183/FFX2/Offsets.cs#L11-L57).
- Fahrenheit lists the [X-2 subtitle and name settings](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/savedata.cs#L352-L368).
  Its [32-bit X event window](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/meswin.cs#L8-L16)
  has a pair of pointers and a status field. Widening the pointers would
  place those fields at the offsets observed in X-2. This comparison and
  FFXDataParser’s [Al Bhed flag in X](https://github.com/Karifean/FFXDataParser/blob/f688c3d1f39819e7f9a4c80f8fa4407363b83bb8/src/main/java/atel/model/ScriptConstants.java#L394-L395)
  do not establish a language flag location in X-2.
- The [inventory ID order](https://github.com/Lucasifium/universal-save-editor/blob/69d0d0f501a31ec9e8914739f80b96f8f897529e/src/fmt/ffx2_tables.rs#L275-L296)
  maps to bits 0 through 18 of the tracker’s dressphere group.
- [Fahrenheit’s flag fields](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/savedata.cs#L216-L236),
  [Meth962’s completion calculation](https://github.com/Meth962/FFX2SaveEditor/blob/85d6a291c779833d7e80258e69c8f175c4794f98/FFX2SaveEditor/Saves/Ffx2Save.cs#L490-L495)
  and [Ultima Garden’s account of the in-game display](https://ultimagarden.net/archive/ff102100/comp.html)
  describe the story percentage.

## Host tests

Set `DSMOD_INCLUDE` to the folder containing `dsmod_module_abi.h`. Run from the
project root with a C++17 compiler. The fixture creates synthetic records in
memory. The test checks the roster and tracker order, failed reads, overflow,
duplicate slots, build mismatches, module unload, title-screen
data, combat damage, knockouts, moved battle allocations, a changed owner
during a read and a live HP change. Subtitle cases cover all four observed
bit combinations, opening transitions, disabled settings, stale pages,
a later page in the same buffer, unsupported text controls, inconsistent
pointers, speaker visibility and changes during the copy.
An invalid window or event state must suppress the page read itself.

```sh
c++ -std=c++17 -fno-exceptions -fno-rtti -O2 -Wall -Wextra -Werror \
  -Isrc -I"$DSMOD_INCLUDE" tests/x2/reader_test.cpp -o "$TMPDIR/ffx2-reader-test"
"$TMPDIR/ffx2-reader-test"
```
