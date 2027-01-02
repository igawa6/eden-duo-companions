# SPDX-FileCopyrightText: Copyright 2026 Shimirus
# SPDX-License-Identifier: GPL-3.0-or-later
# native/helper/dstarve_guest_helper.c -> format-2 load plan: one object file, its relocations become the plan's.
import subprocess, struct, json, sys, os, tempfile

MAIN = dict(
    g_loadbuffer=0x313868,
    g_pcall=0x312768,
    g_gettop=0x30E620,
    g_settop=0x30E630,
    g_tolstring=0x30F92C,
    g_resume=0x10A14,
    game_ptr=0x5480C8,
)
BUILD = "5649325AFA6F4F47ABF8DA03FF7BA678"
MAIL = 32768


def build(layout, src):
    obj = os.path.join(tempfile.mkdtemp(), "helper.o")
    subprocess.check_call(
        [
            "clang",
            "--target=aarch64-linux-gnu",
            "-O2",
            "-ffreestanding",
            "-fno-stack-protector",
            "-ffixed-x18",
            "-fno-unwind-tables",
            "-fno-asynchronous-unwind-tables",
            "-mno-outline-atomics",
            "-fvisibility=hidden",
            "-fno-pic",
            "-DTEXTMAX=%d" % (MAIL - 256 - 16),
            "-c",
            src,
            "-o",
            obj,
        ]
    )
    d = open(obj, "rb").read()
    so = struct.unpack_from("<Q", d, 0x28)[0]
    n, sx = struct.unpack_from("<HH", d, 0x3C)
    S = [struct.unpack_from("<IIQQQQIIQQ", d, so + 64 * i) for i in range(n)]
    st = S[sx][4]
    name = lambda o: d[o : d.index(b"\0", o)].decode()
    N = [name(st + s[0]) for s in S]
    code = bytearray()
    base = {}
    for i, s in enumerate(S):
        if s[2] & 2 and s[5] and s[1] == 1:
            assert not s[2] & 1, N[i]
            while len(code) % max(4, s[8]):
                code += b"\0"
            base[i] = len(code)
            code += d[s[4] : s[4] + s[5]]
    while len(code) % 4:
        code += b"\0"
    T = next(s for s in S if s[1] == 2)
    ss = S[T[6]][4]
    sym = []
    for k in range(T[5] // 24):
        nm, info, oth, shn, val, sz = struct.unpack_from("<IBBHQQ", d, T[4] + 24 * k)
        sym.append((name(ss + nm), shn, val))
    K = {
        275: "aarch64_adrp",
        277: "aarch64_add_lo12",
        282: "aarch64_branch26",
        283: "aarch64_branch26",
        285: "aarch64_ldr32_lo12",
        286: "aarch64_ldr64_lo12",
    }
    R = []
    for s in S:
        if s[1] != 4 or s[7] not in base:
            continue
        for k in range(s[5] // 24):
            o, inf, ad = struct.unpack_from("<QQq", d, s[4] + 24 * k)
            nm, shn, val = sym[inf >> 32]
            t, a = (
                ("mailbox", ad)
                if nm == "mailbox"
                else ("main", MAIN[nm] + ad) if shn == 0 else ("code", base[shn] + val + ad)
            )
            R.append(dict(offset=base[s[7]] + o, kind=K[inf & 0xFFFFFFFF], target=t, addend=a))
    ent = next(base[x[1]] + x[2] for x in sym if x[0] == "companion_entry")
    loc, bss = layout
    for i in range(0, len(code), 4):
        w = struct.unpack_from("<I", code, i)[0]
        assert not (w >> 24 == 0xD4 or (w >> 24 == 0xD5 and w != 0xD503201F)), hex(w)
    return dict(
        format=2,
        title_id="0100751007ADA000",
        build_id=BUILD + "0" * 32,
        module="main",
        layout=dict(segments=[dict(location=a, size=b) for a, b in loc], bss_size=bss),
        mailbox_size=MAIL,
        mailbox_epoch_offset=28,
        patches=[
            dict(
                offset=0x10A10,
                expected="e80f1dfc",
                replacement="00000014",
                relocations=[dict(offset=0, kind="aarch64_branch26", target="code", addend=ent)],
            )
        ],
        guest_code=dict(bytes=code.hex(), relocations=R),
    )
