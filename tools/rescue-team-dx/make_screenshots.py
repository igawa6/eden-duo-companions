# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
"""Stacks a top-screen capture over a bottom-screen capture into one README screenshot (1240x1792).

usage: make_screenshots.py <top.png> <bottom.png> <out.png>
The top screen is scaled to 1240x712 and the companion to 1240x1080.
"""
import sys
from PIL import Image

top = Image.open(sys.argv[1]).convert('RGB').resize((1240, 712), Image.LANCZOS)
bot = Image.open(sys.argv[2]).convert('RGB').resize((1240, 1080), Image.LANCZOS)
out = Image.new('RGB', (1240, 1792))
out.paste(top, (0, 0))
out.paste(bot, (0, 712))
out.save(sys.argv[3], optimize=True)
