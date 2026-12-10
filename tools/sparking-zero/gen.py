#!/usr/bin/env python3
"""Build the companion. Proven input sequences here; PDF-style rendering in design.py."""
import os
import sys

TITLE = "010035F022078000"
VERSION = "0.40.11"
FONT_PATH = os.environ.get("FONT_PATH", "C:/Windows/Fonts/calibriz.ttf" if os.name == "nt" else
                           "/usr/share/fonts/truetype/dejavu/DejaVuSans-BoldOblique.ttf")

# Modifier must precede the final chord. Do not collapse these to a single button action.
MOVES = {
    "b1": ("ZR", "ZR+Y", 5),
    "b2": ("ZR", "ZR+X", 5),
    "s1": ("ZR", "ZR+DUp", 5),
    "s2": ("ZR", "ZR+DLeft", 5),
    "ub": ("ZR", "ZR+A", 5),
}
PICKS = {}
for face in ["Y", "X", "A", "B"]:
    # Wheel picks: hold the D-pad long enough for the wheel to open before the face button
    # (a face button that lands before the wheel opens fires a Ki blast / attack instead).
    # One stage per 60 Hz tick: lead 40 put the face button at ~0.67 s and the D-pad was held 70 ticks (~1.2 s).
    # v0.27: face button at 12 ticks (0.2 s; the switch wheel needs ~134 ms on PC), D-pad let go at 24 ticks (0.4 s).
    PICKS["tf" + face.lower()] = ("DUp", "DUp+" + face, 12)
    PICKS["sw" + face.lower()] = ("DLeft", "DLeft+" + face, 12)

actions, enforce, flags = {}, [], {}


def chain(mid, modifier, final, lead, after_page=None, flash_ticks=18, fire_frames=6, mod_extra=10, mod_frames=None):
    """Tap -> hold `modifier`, wait `lead` ticks, press `final` while it is still held.
    Stage flags step once per tick (rules run last stage first, so a stage set this tick is
    handled on the next). `<mid>.f` stays on for flash_ticks so the tile shows SENT."""
    n = lead + flash_ticks
    actions[f"{mid}.tap"] = {"kind": "flag", "flag": f"{mid}.0", "value": 1}
    actions[f"{mid}.mod"] = {"kind": "button", "button": modifier, "frames": mod_frames or lead + mod_extra}
    actions[f"{mid}.fire"] = {"kind": "button", "button": final, "frames": fire_frames}
    actions[f"{mid}.f_on"] = {"kind": "flag", "flag": f"{mid}.f", "value": 1}
    actions[f"{mid}.f_off"] = {"kind": "flag", "flag": f"{mid}.f", "value": 0}
    flags[f"{mid}.f"] = 0
    rules = []
    for k in range(n, -1, -1):  # last stage first
        flags[f"{mid}.{k}"] = 0
        actions[f"{mid}.{k}_off"] = {"kind": "flag", "flag": f"{mid}.{k}", "value": 0}
        if k < n:
            actions[f"{mid}.{k + 1}_on"] = {"kind": "flag", "flag": f"{mid}.{k + 1}", "value": 1}
        if k == 0:
            rules += [f"{mid}.mod", f"{mid}.f_on"]
        if k == lead:
            rules.append(f"{mid}.fire")
            if after_page:
                rules.append(f"go.{after_page}")
        if k == n:
            rules.append(f"{mid}.f_off")
        else:
            rules.append(f"{mid}.{k + 1}_on")
        rules.append(f"{mid}.{k}_off")
        for a in rules:
            enforce.append({"action": a, "flag": f"{mid}.{k}", "value": True, "every_ms": 1})
        rules = []


for mid, m in MOVES.items():
    chain(mid, m[0], m[1], m[2])
for mid, p in PICKS.items():
    # D-pad stays held through the face press (fire 10 ticks), then lets go.
    chain(mid, p[0], p[1], p[2], after_page="battle", fire_frames=10, mod_frames=24)

for page in ["hud", "battle", "objectives", "stats"]:
    actions[f"go.{page}"] = {"kind": "page", "page": page, "transition": "fade", "duration_ms": 120}


if __name__ == "__main__":
    from design import build
    build(sys.modules[__name__])
