# GTA San Andreas companion tools

- `make_pins.py`: writes `native/modules/gta_sa_pins.inc`, the places of the radar map, icons, lettering and texts in the player's own `pakchunk0-Switch.pak`, with their sizes and CRC-32 values. Needs Peanuts Native's `uepak.py` and `unoodle`. The output has no game data.
- `gen_manifest.py`: writes `packages/GTASanAndreas/dualscreen/manifest.json`.
- `make_art.py`: draws the buttons, CJ's arrow and the level marks (needs Pillow).
