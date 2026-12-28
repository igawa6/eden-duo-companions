#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate original map pin icons for the Unicorn Overlord companion.

All artwork is drawn procedurally with Pillow; zero game assets are used.
The Overworld / Battle map backdrop itself is decoded live at runtime from the
player's own romfs:/Unicorn.CPK (GUI/Minimap_BG.ftx) via native/uo_cpk.h.

Outputs into packages/UnicornOverlord/dualscreen/:
  - pin_player.png     (Gold player beacon)
  - pin_rapport.png    (Emerald ready-rapport pin)
  - pin_ally.png       (Royal blue ally squad shield)
  - pin_enemy.png      (Crimson enemy squad diamond)
"""

from __future__ import annotations

import pathlib
from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "packages" / "UnicornOverlord" / "dualscreen"


def draw_pin_player(s: int = 64) -> None:
    """Glowing gold diamond/crown beacon for the live player position."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    c = s // 2
    d.ellipse((4, 4, s - 4, s - 4), fill=(232, 192, 104, 75))
    d.ellipse((11, 11, s - 11, s - 11), fill=(255, 214, 102, 255), outline=(14, 20, 38, 255), width=4)
    d.polygon([(c, 16), (c + 11, c + 8), (c, c + 3), (c - 11, c + 8)], fill=(18, 26, 48, 255))
    img.save(OUT / "pin_player.png", optimize=True)


def draw_pin_rapport(s: int = 48) -> None:
    """Emerald heart-badge pin for ready Rapport conversations."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    d.ellipse((3, 3, s - 3, s - 3), fill=(92, 224, 148, 95))
    d.ellipse((7, 7, s - 7, s - 7), fill=(62, 214, 130, 255), outline=(12, 24, 34, 255), width=3)
    # Crisp white heart inside
    d.ellipse((14, 15, 25, 26), fill=(255, 255, 255, 255))
    d.ellipse((23, 15, 34, 26), fill=(255, 255, 255, 255))
    d.polygon([(15, 22), (33, 22), (24, 35)], fill=(255, 255, 255, 255))
    img.save(OUT / "pin_rapport.png", optimize=True)


def draw_pin_ally(s: int = 48) -> None:
    """Royal blue & gold shield pin for live deployed Ally squads."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    pts = [(24, 5), (41, 11), (39, 28), (24, 43), (9, 28), (7, 11)]
    d.polygon(pts, fill=(58, 165, 255, 255), outline=(238, 205, 112, 255))
    d.line(pts + [pts[0]], fill=(242, 212, 128, 255), width=3)
    d.ellipse((18, 17, 30, 29), fill=(245, 250, 255, 240))
    img.save(OUT / "pin_ally.png", optimize=True)


def draw_pin_enemy(s: int = 48) -> None:
    """Crimson tactical diamond for live deployed Enemy squads."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    pts = [(24, 5), (43, 24), (24, 43), (5, 24)]
    d.polygon(pts, fill=(235, 68, 78, 255))
    d.line(pts + [pts[0]], fill=(255, 218, 218, 255), width=3)
    d.ellipse((19, 19, 29, 29), fill=(34, 10, 14, 230))
    img.save(OUT / "pin_enemy.png", optimize=True)


def draw_pin_pinned_quest(s: int = 56) -> None:
    """Bright gold star badge for the currently Pinned Active Quest."""
    import math
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    c = s / 2.0
    d.ellipse((2, 2, s - 2, s - 2), fill=(255, 216, 72, 110))
    d.ellipse((7, 7, s - 7, s - 7), fill=(255, 198, 36, 255), outline=(22, 16, 6, 255), width=3)
    pts = []
    for i in range(10):
        ang = -math.pi / 2 + i * math.pi / 5
        r = 16.0 if (i % 2 == 0) else 7.2
        pts.append((c + r * math.cos(ang), c + r * math.sin(ang)))
    d.polygon(pts, fill=(255, 252, 232, 255), outline=(36, 22, 6, 255))
    img.save(OUT / "pin_pinned_quest.png", optimize=True)


def draw_pin_quest(s: int = 48) -> None:
    """Royal violet badge with gold exclamation mark for Active Quests & Stages."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    d.ellipse((3, 3, s - 3, s - 3), fill=(168, 92, 255, 90))
    d.ellipse((7, 7, s - 7, s - 7), fill=(138, 66, 235, 255), outline=(245, 228, 255, 255), width=3)
    d.rectangle((21, 13, 27, 27), fill=(255, 224, 102, 255))
    d.ellipse((20, 30, 28, 37), fill=(255, 224, 102, 255))
    img.save(OUT / "pin_quest.png", optimize=True)


def draw_pin_delivery(s: int = 48) -> None:
    """Vibrant amber-orange crate/supply badge for Towns & Cities Needing Deliveries."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    d.ellipse((2, 2, s - 2, s - 2), fill=(255, 162, 42, 105))
    d.rounded_rectangle((7, 7, s - 7, s - 7), radius=9, fill=(242, 134, 24, 255), outline=(255, 244, 214, 255), width=3)
    # Crisp white supply box + cross strap inside
    d.rectangle((14, 16, 34, 33), fill=(255, 248, 230, 255), outline=(92, 42, 8, 255), width=2)
    d.line([(14, 24), (34, 24)], fill=(196, 86, 12, 255), width=3)
    d.line([(24, 16), (24, 33)], fill=(196, 86, 12, 255), width=3)
    img.save(OUT / "pin_delivery.png", optimize=True)


def draw_pin_town(s: int = 44) -> None:
    """Royal sky-blue house badge for Rebuilt Allied Towns, Cities & Harbors."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    d.ellipse((4, 4, s - 4, s - 4), fill=(48, 146, 242, 255), outline=(14, 26, 48, 255), width=3)
    # Crisp white house roof & body
    d.polygon([(22, 11), (34, 22), (10, 22)], fill=(245, 252, 255, 255))
    d.rectangle((14, 22, 30, 33), fill=(245, 252, 255, 255))
    d.rectangle((20, 26, 24, 33), fill=(48, 146, 242, 255))
    img.save(OUT / "pin_town.png", optimize=True)


def draw_pin_fort(s: int = 44) -> None:
    """Steel-slate battlement tower badge for Forts & Citadels."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    d.rounded_rectangle((4, 4, s - 4, s - 4), radius=8, fill=(84, 102, 130, 255), outline=(228, 236, 248, 255), width=2)
    # Castle battlements
    d.rectangle((12, 19, 32, 34), fill=(235, 242, 252, 255))
    for bx in (12, 19, 26):
        d.rectangle((bx, 12, bx + 5, 19), fill=(235, 242, 252, 255))
    d.rectangle((19, 25, 25, 34), fill=(52, 66, 88, 255))
    img.save(OUT / "pin_fort.png", optimize=True)


def draw_pin_task(s: int = 44) -> None:
    """Teal/cyan monument badge for Cemeteries, Stone Slabs, Quarries, Shrines & Bridges."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    pts = [(22, 4), (40, 22), (22, 40), (4, 22)]
    d.polygon(pts, fill=(32, 196, 214, 255))
    d.line(pts + [pts[0]], fill=(230, 255, 255, 255), width=3)
    d.polygon([(22, 13), (30, 22), (22, 31), (14, 22)], fill=(12, 44, 58, 255))
    img.save(OUT / "pin_task.png", optimize=True)


def draw_pin_collect(s: int = 38) -> None:
    """Warm sparkle-gold gem pin for Overworld Collectibles, Treasures & Gatherables."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    c = s // 2
    d.ellipse((4, 4, s - 4, s - 4), fill=(255, 236, 120, 95))
    pts = [(c, 6), (c + 5, c - 4), (s - 6, c), (c + 5, c + 4), (c, s - 6), (c - 5, c + 4), (6, c), (c - 5, c - 4)]
    d.polygon(pts, fill=(255, 232, 92, 255), outline=(64, 42, 8, 255))
    img.save(OUT / "pin_collect.png", optimize=True)


def draw_pin_bat_hq(filename: str, fill_rgb: tuple[int, int, int], s: int = 48) -> None:
    """Command Post / HQ crown badge for Stage Battle maps (Ally blue / Enemy crimson)."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    d.ellipse((3, 3, s - 3, s - 3), fill=(*fill_rgb, 255), outline=(255, 232, 128, 255), width=3)
    # Gold crown silhouette inside
    crown = [(11, 31), (11, 18), (18, 23), (24, 13), (30, 23), (37, 18), (37, 31)]
    d.polygon(crown, fill=(255, 224, 96, 255), outline=(28, 18, 6, 255))
    d.rectangle((12, 31, 36, 35), fill=(255, 240, 170, 255))
    img.save(OUT / filename, optimize=True)


def draw_pin_bat_base(filename: str, fill_rgb: tuple[int, int, int], s: int = 42) -> None:
    """Faction-colored garrison/town/fort/tower battlement badge for Stage Battle maps."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    d.rounded_rectangle((3, 3, s - 3, s - 3), radius=7, fill=(*fill_rgb, 255), outline=(245, 248, 255, 255), width=2)
    d.rectangle((10, 18, 32, 32), fill=(245, 248, 255, 255))
    for bx in (10, 18, 26):
        d.rectangle((bx, 11, bx + 5, 18), fill=(245, 248, 255, 255))
    d.rectangle((18, 24, 24, 32), fill=(*fill_rgb, 255))
    img.save(OUT / filename, optimize=True)


def draw_pin_bat_struct(s: int = 40) -> None:
    """Amber/steel structure & obstacle badge for neutral garrisons, towers, bridges & barricades."""
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")
    c = s // 2
    pts = [(c, 4), (s - 4, c), (c, s - 4), (4, c)]
    d.polygon(pts, fill=(196, 152, 72, 255))
    d.line(pts + [pts[0]], fill=(255, 244, 212, 255), width=2)
    d.rectangle((c - 5, c - 5, c + 5, c + 5), fill=(42, 34, 24, 255))
    img.save(OUT / "pin_bat_struct.png", optimize=True)


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    draw_pin_player()
    draw_pin_rapport()
    draw_pin_ally()
    draw_pin_enemy()
    draw_pin_pinned_quest()
    draw_pin_quest()
    draw_pin_delivery()
    draw_pin_town()
    draw_pin_fort()
    draw_pin_task()
    draw_pin_collect()
    draw_pin_bat_hq("pin_bat_hq_ally.png", (36, 126, 232))
    draw_pin_bat_hq("pin_bat_hq_enemy.png", (212, 42, 54))
    draw_pin_bat_base("pin_bat_base_ally.png", (44, 138, 238))
    draw_pin_bat_base("pin_bat_base_enemy.png", (204, 48, 58))
    draw_pin_bat_struct()
    for name in (
        "pin_player.png", "pin_rapport.png", "pin_ally.png", "pin_enemy.png",
        "pin_pinned_quest.png", "pin_quest.png", "pin_delivery.png",
        "pin_town.png", "pin_fort.png", "pin_task.png", "pin_collect.png",
        "pin_bat_hq_ally.png", "pin_bat_hq_enemy.png",
        "pin_bat_base_ally.png", "pin_bat_base_enemy.png", "pin_bat_struct.png",
    ):
        p = OUT / name
        print(f"Wrote {p} ({p.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
