# Rhythm Heaven Groove tools

`gen_package.py` writes `packages/RhythmHeavenGroove/`: the manifest, the per-build data file with its code patches, and every picture.
Nothing is taken from the game.

```
pip install pillow
python tools/rhythm-heaven-groove/gen_package.py path/to/NotoSansKR-VF.ttf
python tools/build_dualscreen_package.py --package packages/RhythmHeavenGroove --version 1.0.0 --output dist
```

The font is Noto Sans KR (variable weight), SIL Open Font License 1.1; see `licenses/`.
