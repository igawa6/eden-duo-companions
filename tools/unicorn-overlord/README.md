# Unicorn Overlord Companion Tools

- `gen_manifest.py` — Generates `packages/UnicornOverlord/dualscreen/manifest.json` and `C841FFE2717FF03A.json`. Pass `--check` to verify the committed files are up to date (also run via CTest).
- `gen_art.py` — Regenerates the original custom vector map pin PNGs in `packages/UnicornOverlord/dualscreen/pin_*.png` (requires Pillow).

## Building & Testing

From the repository root, configure and build the native module target `dsmod-uo` via `native/modules/CMakeLists.txt` (see `native/README.md` for Linux and Android NDK presets):

```sh
# Host unit tests + manifest check
cmake -S native/modules -B build-host \
  -DEDEN_SOURCE_ROOT=/path/to/eden-duo \
  -DBUILD_TESTING=ON
cmake --build build-host --target dsmod-uo dsmod-uo-module-test
ctest --test-dir build-host -R dsmod-uo --output-on-failure

# Pack release archive via build_release.sh
GAMES=uo UO_LINUX_SO=... UO_ANDROID_SO=... tools/build_release.sh dist
```
