# OCTOPATH TRAVELER tools

- `gen_manifest.py`: writes `packages/OctopathTraveler/dualscreen/manifest.json`.
- `build_helper_patch.py`: assembles `native/helper/ot1_guest_helper.S` with the NDK and writes the package's per-build patches. It checks every
  address against your own dump of the game's `main`; `--check` only compares.
- `helper_test.py`: runs the helper from those patches in an emulator (`pip install unicorn`) against a made-up game.
- `host_test.sh`: builds and runs the module's tests with g++. With a dumped romfs it also draws the pages.
- `build_android.sh`: builds the Android module and its `.dsmod.zip` without cmake.
- `NOTES.md`: how the module finds things in the running game, and the formulas it uses.

No file of the game is needed for the tests, and none is part of this repository.
