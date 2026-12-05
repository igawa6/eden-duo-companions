# Kirby and the Forgotten Land tools

| File | What it does |
|---|---|
| `gen_manifest.py` | Writes `packages/KirbyAndTheForgottenLand/dualscreen/manifest.json` and `kfl_font.txt`. `--check` exits 1 when the committed files differ (CTest `dsmod-kfl-manifest`). Never edit the manifest by hand. |
| `gen_enums.py` | Writes `native/modules/kfl_enums.h` from a save file (`gen_enums.py <file0> <out.h>`): the order of the save's enum-keyed tables (figures, Treasure Roads, Copy Abilities), which is also their order in memory. Only key names are taken, no values. |
| `save_tree.py` | MessagePack decoder for the save, used by `gen_enums.py`. |

The module is `native/modules/01004D300C5AE000.cpp` with `kfl_*.{h,cpp}`:

| File | Part |
|---|---|
| `kfl_reader` | finds the live save root in the scene VM's Data heap |
| `kfl_progress` | stages, missions, collection and town from the save tree |
| `kfl_place` | the current map path (where the player is) |
| `kfl_data` | names, mission texts and tables from the romfs |
| `kfl_view` | the values the pages bind |
| `kfl_scene` | finds the scene's SceneChangeCtrl, whose first field leads to the live stage values |
| `kfl_live` | the stage's live missions and cages (Mission.Manager), through the scene control or straight from the heap |
| `kfl_scan` | heap sweeps in 64 KiB slices, retrying a refused slice page by page |
| `kfl_anim` | the page motions: cards sliding in, icon waves, counting numbers |

Build and test: `cmake --build <dir> --target dsmod-kfl` and `ctest -R dsmod-kfl`.
