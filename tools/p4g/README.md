# Persona 4 Golden tools

- `gen_manifest.py`: writes `packages/Persona4Golden` (`dualscreen/manifest.json`, `package.json`, `p4g_font.txt` and the plain shapes in `dualscreen/img`). Needs Pillow; reads no game file. `--check` writes nothing and exits 1 if the committed JSON files or image names differ (77 without Pillow); `ctest -R dsmod-p4g-manifest` runs it.
- `gen_pins.py`: writes `native/modules/p4g_pins.inc`, the fingerprints of the game code the module relies on, from your own flat `main` image of game 1.0.2.

```sh
python3 tools/p4g/gen_manifest.py
python3 tools/p4g/gen_pins.py main.img [main.changed.tsv]
```

`main.changed.tsv` is the list of instructions Peanuts Native rewrites in its pack of the game; those are left out, so the fingerprints hold on Eden Duo and on Peanuts.
