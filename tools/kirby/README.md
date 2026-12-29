# Kirby's Return to Dream Land Deluxe tools

`gen_manifest.py` writes `packages/KirbysReturnToDreamLandDeluxe/dualscreen/manifest.json` and three
plans that the module reads:

- `shatter.txt`: Grand Doomer's and Magolor's cuts, pieces and shards;
- `finale.txt`: the Master Crown finale;
- `soul.txt`: Magolor Soul's second phase.

```sh
python3 tools/kirby/gen_manifest.py         # the release manifest
python3 tools/kirby/gen_manifest.py --dev   # adds the research actions used with the desktop memory console
python3 tools/kirby/gen_manifest.py --check # compares with the committed files (ctest dsmod-kirby-manifest)
```

The script needs only the Python standard library and no game files. Running it reproduces the
committed files exactly. The research actions work only with a module built with
`-DEDEN_KIRBY_BUILD_DEV=ON`; the release module refuses them.

`gen_shader_changes.py` writes `dualscreen/shader_changes.json`, what the module writes into Kirby's
shaders for each colour. Peanuts Native translates a game's shaders before it runs, so it needs that
list; Eden Duo does not. The file holds the changed bits only, none of the game's code.

```sh
python3 tools/kirby/gen_shader_changes.py <romfs>   # your own dump's RomFS folder; CXX names the C++20 compiler
```

Run it again when the presets or the patched words in `kirby_colour.cpp` / `.h` change. It compiles
`shader_changes.cpp` with the module's own sources and reads the shaders from your dump. It needs
Python 3.14, or `backports.zstd` before it.

Every piece of game art in the manifest is a `module:kirby:...` key. The module decodes each one
from the player's own romfs: zstd and LZ4 archives, SARC, BNTX, BFLYT, BFRES, BFFNT and MSBT. The
module is `01006B601380E000.cpp` and `kirby_*.cpp` under `native/modules`.
