# Donkey Kong Country: Tropical Freeze tools

- `gen_manifest.py`: Generates `packages/DonkeyKongCountryTropicalFreeze/dualscreen/manifest.json`, including `module.build_ids` for both supported builds (`v131072` update and `v0` base).
- `extract_collectible_coords.py`: Offline generator run against the developer's own dumped Switch RomFS (`tools/local/romfs_dump/romfs/Worlds/*.pak`) and `tools/local/saves/base/200pct/save.bin` to regenerate `native/modules/dkctf_stage_guids.h` and `native/modules/dkctf_stage_coords.h` (IDs and numeric coordinates/progress ratios only; no game assets).

Run from the repository root:

```sh
python3 tools/donkey-kong-country-tropical-freeze/gen_manifest.py
python3 tools/donkey-kong-country-tropical-freeze/gen_manifest.py --check
python3 tools/donkey-kong-country-tropical-freeze/extract_collectible_coords.py
```

`ctest -R dsmod-dkctf-manifest` runs `--check` automatically to confirm the committed manifest matches the generator output byte-for-byte.
