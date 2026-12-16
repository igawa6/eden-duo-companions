# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
"""Reference check for the Wonder Mail table.

Reads wonder_mail.bin from your own game's native_data folder with an independent reader and compares it
with what the module's table loader reads (the test program run with --romfs).

usage: check_gamedata.py <native_data folder> <path to the dsmod-rtdx-test program>
Prints the number of mails compared and every difference; exit status 1 when there is any.
"""
import struct
import subprocess
import sys

nd, prog = sys.argv[1].rstrip('/'), sys.argv[2]
wm = open(nd + '/wonder_mail.bin', 'rb').read()
ref = []
for k in range(74):
    o = 0x12a0 + k * 32
    cp, ip, f, num = struct.unpack_from('<QQQQ', wm, o)
    code = wm[cp:cp + 16].decode('utf-16-le')
    ident = wm[ip:ip + 26].decode('utf-16-le')
    assert ident.startswith('MAIL_PRESENT_'), ident
    ref.append((num, code, 1 if (f >> 32) else 0))
ref.sort()
out = subprocess.run([prog, '--romfs', nd], capture_output=True, text=True, check=True).stdout.splitlines()
got = []
for line in out:
    p = line.split('\t')
    got.append((int(p[0]), p[1], int(p[2])))
bad = 0
if len(got) != len(ref):
    print('count', len(got), 'vs', len(ref)); bad += 1
for a, b in zip(ref, got):
    if a != b:
        print('differs: mail', a[0]); bad += 1
print(len(ref), 'mails compared,', bad, 'differences')
sys.exit(1 if bad else 0)
