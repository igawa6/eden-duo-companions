# OCTOPATH TRAVELER notes

Update 1.0.5 (v327680), build `67DACC049CEEE858...`, Unreal Engine 4.18, project `Kingship`.

Read from the code of this build and used on the running game.

- Name table: pointer at `main+0x499eb60`, to 512 chunk pointers of 0x4000 entries, count at +0x1000. An entry: `index << 1 | wide` at +0,
  text at +0x10 (wide: 4 bytes a character).
- Object array: `main+0x49a5880`: items +0x10, max +0x18, count +0x1c, 0x18 bytes an item.
- `UObject`: index +0xc, class +0x10, name +0x18, outer +0x20. `UStruct`: parent +0x30, first member +0x38. `UProperty`: element size +0x34,
  offset +0x44, inner type +0x70. Everything else goes by member name, through these.
- `LevelManagerBP_C`: level id +0x36c, level name +0x378 (native, not reflected).
- The player: `KSGameInstanceBP_C.LocalPlayers[0].PlayerController.Pawn.RootComponent.RelativeLocation`, the middle of a capsule
  (`CapsuleHalfHeight`, 80). Read live. +X is up on the screen, +Y is right, a tile is 100 units. Chests: `SpawnPosX/Y/Z` in `PlacementInfoData`.
- `KSSaveDataManagerBP_C.SaveData` is the live save. `PlayerParty` holds indexes into `PlayerMember` (-1: empty), not character ids.

Formulas (checked on a save's level 1 members): maximum HP and SP = (the level's row of `CharacterGrowData` + `DopingParam`) * the character's
`ParameterRevision` / 100 * the second job's `ParameterRevision` / 100, whole numbers at each step, + support skills + equipment.

Draw the pages on a PC: run `010057D006492000_test.cpp` with `OT1_ROMFS` (a dumped romfs) and `OT1_OUT` (a folder for the pictures).
