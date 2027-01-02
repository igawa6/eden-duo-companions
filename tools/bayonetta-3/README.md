# Bayonetta 3 companion tools

- `gen_manifest.py`: writes `packages/Bayonetta3/package.json` and `dualscreen/manifest.json` (standard library only). `--check` verifies the committed files; CTest runs it.
- `make_pins.cpp`: prints `native/modules/b3_pins.inc` from a folder with the player's 1.2.0 RomFS. The module only unpacks archive entries whose hash is listed there, because ooz is not safe on unknown input.

## Build and test

From the repository root (see `native/README.md` for the Linux and Android NDK presets):

```sh
cmake -S native/modules -B build-host -DEDEN_SOURCE_ROOT=/path/to/eden-duo -DBUILD_TESTING=ON
cmake --build build-host --target dsmod-b3 dsmod-b3-module-test
ctest --test-dir build-host -R dsmod-b3 --output-on-failure

GAMES=b3 B3_LINUX_SO=... B3_ANDROID_SO=... tools/build_release.sh dist
```

The test uses made-up game memory and needs no game files.
