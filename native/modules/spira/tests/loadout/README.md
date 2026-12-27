# Live items and gear

The readers only request the inventory when the Loadout panel needs it. The
normal party and dialogue paths keep their existing guest read budgets.
A successful sample preserves the player's bag order. Items at zero quantity
stay hidden. Each panel distinguishes an empty bag from an unavailable read.
The display uses current fields only and stores no bag or equipment history.

## Reading an inventory

The [X layout](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/savedata.cs#L328-L352)
and [X-2 layout](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/savedata.cs#L239-L271)
give offsets within each game's live state. The two ID arrays have room for
256 entries each. In X-2 there are only 68 valid item types, so a sparse
inventory still needs a full slot scan. X-2's [slot tags and counts](https://github.com/Meth962/FFX2SaveEditor/blob/85d6a291c779833d7e80258e69c8f175c4794f98/FFX2SaveEditor/Saves/Ffx2Save.cs#L241-L269)
are independent. The [empty ID marker](https://github.com/Meth962/FFX2SaveEditor/blob/85d6a291c779833d7e80258e69c8f175c4794f98/FFX2SaveEditor/Saves/Ffx2Save.cs#L375-L396)
cannot identify a stack even if the count is nonzero. The [HD inventory layouts](https://github.com/Lucasifium/universal-save-editor/blob/69d0d0f501a31ec9e8914739f80b96f8f897529e/src/fmt/ffx2.rs#L9-L11)
include the additional 64-byte file header absent from the live state.

| Game | Inventory IDs | Counts | Gear |
| --- | --- | --- | --- |
| X | 0x3ecc | 0x40cc | 200 records at 0x449c |
| X-2 | 0x7940 | 0x7b40 | 128 accessory IDs at 0x7c80, counts at 0x7d80 |

Each body is copied twice. A mismatch, unreadable page, duplicate populated
stack, invalid ID or out-of-range quantity hides that part of the snapshot.
The final room, story and roster checks discard both parts on a transition.
Every read stays inside the verified program mapping.

X has a [22-byte record per weapon or armor piece](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/equip.cs#L8-L34).
The reader skips absent and hidden records, special actors and gear for
anyone outside the current roster. A piece's wearer must agree with the
[owner's weapon or armor slot](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/plysave.cs#L31-L40).
Only the declared slots, at most four, can contribute abilities. The
[empty ability marker and list indices](https://github.com/Lucasifium/universal-save-editor/blob/69d0d0f501a31ec9e8914739f80b96f8f897529e/src/fmt/ffx2.rs#L194-L204)
distinguish unused slots from an occupied ability with index zero.

X-2 keeps [two accessories after the job and garment grid](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/plysave.cs#L42-L65)
in each regular player's record. The reader uses [16-bit IDs](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/typedefs.cs#L21-L24)
at offsets 30 and 32 relative to current HP. The two equipped positions and
the amount in the bag are separate observations. The panel does not add them
together. Creature and special-form equipment is outside this reader.

## Labels

The ID ranges follow the public field definitions for
[X items](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/ids/item.cs#L18-L129),
[X abilities](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx/ids/a_ability.cs#L9-L137),
[X-2 items](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/ids/item.cs#L12-L79)
and [X-2 accessories](https://github.com/fahrenheit-crew/fahrenheit/blob/c649d2906c51db5f647f0d63c33a7e1bafea777c/src/core/ffx2/ids/accessory.cs#L9-L136).
The [X-2 guide sample, page 5](https://www.piggyback.com/en/wp-content/uploads/sites/7/2020/04/FFX-2_E_SamplePages.pdf#page=5)
lists the accessory stat modifiers. X's recovery amounts and status effects
follow the [community lookup tool's item facts](https://github.com/andreasSchauer/ffx-lookup-tool/blob/b44e0bf9910997eaea8d8c7042523162ced22633/ffx_lookup_tool/data/items.json).
The panel omits acquisition locations.

An X equipment name depends on both the name ID and owning character.
Only the image worker requests the player's [English name table](https://github.com/Karifean/FFXDataParser/blob/f688c3d1f39819e7f9a4c80f8fa4407363b83bb8/src/main/java/main/DataReadingManager.java#L60-L82).
It checks the [index range and row span](https://github.com/Karifean/FFXDataParser/blob/f688c3d1f39819e7f9a4c80f8fa4407363b83bb8/src/main/java/reading/DataFileReader.java#L27-L45)
and selects the relevant [character offset](https://github.com/Karifean/FFXDataParser/blob/f688c3d1f39819e7f9a4c80f8fa4407363b83bb8/src/main/java/model/WeaponNameDataObject.java#L20-L64)
inside a 72-byte row. A missing table or unsupported text falls back to the
recognized basic piece or equipment type and one-based slot. The
[character-specific name indices](https://github.com/Lucasifium/universal-save-editor/blob/69d0d0f501a31ec9e8914739f80b96f8f897529e/src/fmt/data/ffx.txt)
include several aliases for plain equipment.

The selected item's description comes from the same player's language files.
[X's description offset](https://github.com/Karifean/FFXDataParser/blob/f688c3d1f39819e7f9a4c80f8fa4407363b83bb8/src/main/java/model/NameDescriptionTextObject.java#L39-L47)
follows both forms of the name. X-2 uses a [different header](https://github.com/HeartlessSeph/FFX2-010-Templates/blob/ccabec180cff0552484104654973d0a0129a798f/common/common.bt#L1-L8)
and has a single name before the help offset for
[items](https://github.com/HeartlessSeph/FFX2-010-Templates/blob/ccabec180cff0552484104654973d0a0129a798f/item.bt#L15-L16)
and [accessories](https://github.com/HeartlessSeph/FFX2-010-Templates/blob/ccabec180cff0552484104654973d0a0129a798f/accessory.bt#L17-L18).
Each lookup checks a directory slot against the entire path. A reordered
directory can use a bounded search for one matching English table. The view
caches each validated table or failed lookup until the game or mount changes.
Unsupported or truncated descriptions use brief offline summaries. No guest
file is written.

## Verification

Follow the [host build instructions](../../../../../packages/Spira/README.md#build-and-test). The tests use invented records and strings. They exercise slot order,
roster changes, independent read failures, torn table reads, hidden equipment,
accessory positions, malformed names, cache reuse and label coverage.
For a live check compare both bags to the in-game menus, then use an item,
change an equipped piece and reload an earlier save. Confirm depleted stacks
and old wearers disappear. Check a title change for stale data.
