# FINAL FANTASY VI (Pixel Remaster) guest helper (format-2 load plan)

Title `0100AA001415E000`, update v458752, main build `E77331AA7883B5886F853491D38D61EF`.
Source `ff6_guest_helper.S`; plan built by `tools/ff6/build_helper_plan.py` from the player's own
exefs `main` (`FF6_NSO`), written to
`packages/FinalFantasyVI/dualscreen/guest/<build>/load-plan.json` and referenced by the manifest's
`load_plan`. Module side: `native/modules/ff6_helper_mailbox.h`. Modelled on
`MS-HELPER.md` (Monster Sanctuary); it has no requests, only the hide.

This helper **changes the game**, and the package README says so: "Hide battle menu on top".

## Hook

`MainGame.LateUpdate` RVA `0x1B14E90`, first instruction `stp x29, x30, [sp, #-0x40]!`
(`fd7bbca9`), replaced by `b code`. The helper re-executes that instruction, saves everything it
touches in its own 0xB0-byte frame and branches back to `0x1B14E94`. `MainGame` is the scene
object that lives for the whole play session (field and battle); Unity calls `LateUpdate` once per
frame on the main thread after every `Update` and after the Animator evaluation, so the scale
written there is the scale the frame is drawn with.

Root: TypeInfo slot `BattleUIManager` (`SingletonMonoBehaviour<BattleUIManager>`) `main+0x44DEE38`
-> klass `+0xB8` -> static 0 = the manager; `menu = [ui+0xA0]` (KeyInput `BattleMenuController`),
`info = [menu+0x30]` (`BattleInfomationController`). Both are checked for a live native object
(`UnityEngine.Object.m_CachedPtr` at `+0x10` not 0) before anything is called on them: a destroyed
Unity object makes `get_transform` throw, and a managed exception cannot unwind through the helper.

Called functions (RVA, checked for a frame-opening first instruction by the plan builder):
`Component.get_transform` `0x276D810`, `Transform.get_localScale` `0x26D61B0`,
`Transform.set_localScale` `0x26D6260`.

## What is held (stage 1 evidence)

The prefab `battle_info_window` and `menu_parent` of the game's KeyInput battle UI (bundle
`key_battle_assets_all.bundle`, read with the research tooling, see the research notes) give the
tree. `BattleInfomationView.rootObject` is `battle_info_window/root/root`, which holds the command
list, the party window, the enemy window and the key help bar together, so it cannot be scaled
as a whole. The helper scales the narrower window roots instead. Each controller is a Component
of its window's root GameObject, so `get_transform` of the controller is the window itself:

| k | window (prefab name) | field | offset |
|---|---|---|---|
| 0 | `command_select_window` | `BattleInfomationController.commandSelectController` | `info+0x40` |
| 1 | `item_info_window` | `itemSelectController` | `info+0x50` |
| 2 | `target_info_window` (user, command, MP cost) | `targetInfomationController` | `info+0x58` |
| 3 | `ability_info_window` (magic, Lore, Rage, Esper list) | `abilityController` | `info+0x70` |
| 4 | `equip_select_window` | `equipInfomationConroller` | `info+0x78` |
| 5 | `key_help_content` of the idle state | `iconController` | `info+0x80` |
| 6 | `command_message_window` (speaker / command name banner) | `BattleMenuController.messageController` | `menu+0x28` |
| 7 | `command_input_window` (Blitz input) | `commandInputController` | `menu+0x38` |

Left alone: `player_info_window` and `enemy_info_window` (the idle ones and their twins inside
`target_select_info_window`, which stays drawn during target choice), the Setzer slot window, the
pause menu (`BattlePauseController`) and the result screens.

## Mailbox (4096 bytes, epoch at 0xFFC)

| Off | Field | Writer |
|---|---|---|
| 0x000 | magic `FF6H` (0x48364646) | module, last at configure |
| 0x004 | heartbeat, +1 per `MainGame.LateUpdate` | guest |
| 0x080 | hide bits (bit 0: the battle menu) | module, every sample |
| 0x084 | hide lease (a heartbeat value) | module, every sample (`hb + 90`) |
| 0x0A0 | passes that held (option on, lease fresh) | guest |
| 0x0A4 | held windows, bit k = window k | guest |
| 0x0A8 | `BattleInfomationController` state tag, -1 without a battle UI | guest |
| 0x0B0 / 0x0B8 | menu / info object pointers (u64) | guest |
| 0x100 + k*0x20 | window k: held (u32), transform (u64 at +8), the game's scale (3 f32 at +0x10) | guest |

## Rules

* Hold = option bit set and `lease - heartbeat >= 0` (as a signed 32-bit difference).
* The held scale is the mark `(2^-20, 2^-20, 0.125)`: finite, so layout and scroll code that
  inverts the transform keeps working, and never a value the game writes, so any other scale on a
  held transform is the game's own and becomes the scale to give back.
* Release (option off, lease out, companion closed): a held window whose transform is still the
  one held and still at the mark gets the saved scale back; one the game has re-scaled since is
  left alone; a destroyed or replaced window is forgotten.
* Gates: only `MainGame.LateUpdate`'s own frame; no gameplay value, no save data, no input.
