# SPDX-FileCopyrightText: Copyright 2026 Shimirus
# SPDX-License-Identifier: GPL-3.0-or-later
# every 4-ingredient mix: the manifest's own expressions against a second hand-written reading of the game's rules
import json, re, itertools, sys
import os

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from data import *

PKG = sys.argv[1] if len(sys.argv) > 1 else HERE + "/../../packages/DontStarve"
m = json.load(open(PKG + "/dualscreen/manifest.json"))
E = {d["name"]: d["expr"] for d in m["derived"]}


def tern(e):
    d = 0
    for i, ch in enumerate(e):
        if ch == "(":
            d += 1
        elif ch == ")":
            d -= 1
        elif ch == "?" and d == 0:
            q = 0
            dd = 0
            for j in range(i + 1, len(e)):
                if e[j] == "(":
                    dd += 1
                elif e[j] == ")":
                    dd -= 1
                elif dd == 0 and e[j] == "?":
                    q += 1
                elif dd == 0 and e[j] == ":":
                    if q == 0:
                        return f"(({tern(e[i+1:j])}) if ({e[:i]}) else ({tern(e[j+1:])}))"
                    q -= 1
    return re.sub(r"\(([^()]*\?[^()]*)\)", lambda k: tern(k[1]), e)


def py(e):
    e = tern(e)
    e = e.replace("&&", " and ").replace("||", " or ")
    e = re.sub(r"!(?!=)", " not ", e)
    e = re.sub(r"@flag:(\w+)", r"F_\1", e)
    return re.sub(r"\b([a-z]+)\.([a-z_]+)", r"\1__\2", e)


order = []
seen = set()


def visit(n):
    if n in seen:
        return
    seen.add(n)
    for q in re.findall(r"[a-z_][\w.]*", E[n]):
        if q in E and q != n:
            visit(q)
    order.append(n)


for k in ("res0", "res1", "res2", "nb", "pct"):
    visit(k)
import math

src = (
    "def f(F_pot,F_rog):\n import math\n floor=math.floor\n"
    + "".join(f' {n.replace(".","__")}=({py(E[n])})\n' for n in order)
    + " return int(nb),int(res0),int(res1),int(res2)\n"
)
ns = {}
exec(src, ns)
f = ns["f"]


def rule(mix, rog):
    n = lambda *a: sum(mix.count(x) for x in a)
    t = {}
    for x in mix:
        for k, v in TG[x].items():
            t[k] = t.get(k, 0) + v
    g = lambda k: t.get(k, 0)
    meat, veg, fr, egg, sw, mon, ined, fish, fz, da, seed = map(
        g, "meat veggie fruit egg sweetener monster inedible fish frozen dairy seed".split()
    )
    r = [("wetgoop", -2)]

    def a(name, pr, ok):
        if ok:
            r.append((name, pr))

    a("butterflymuffin", 1, n("butterflywings") and not meat and veg)
    a("frogglebunwich", 1, n("froglegs") and veg)
    a("taffy", 10, sw >= 3 and not meat)
    a("pumpkincookie", 10, n("pumpkin") and sw >= 2)
    a("stuffedeggplant", 1, n("eggplant") and veg > 1)
    a("fishsticks", 10, fish and n("twigs") == 1)
    a("honeynuggets", 2, n("honey") and 0 < meat <= 1.5 and not ined)
    a("honeyham", 2, n("honey") and meat > 1.5 and not ined)
    a("dragonpie", 1, n("dragonfruit") and not meat)
    a("kabobs", 5, meat and n("twigs") == 1 and mon <= 1)
    a("mandrakesoup", 10, n("mandrake"))
    a("baconeggs", 10, egg > 1 and meat > 1 and not veg)
    a("meatballs", -1, meat and not ined)
    a("bonestew", 0, meat >= 3 and not ined)
    a("perogies", 5, egg and meat and veg and not ined)
    a("turkeydinner", 10, n("drumstick") > 1 and meat > 1 and (veg or fr))
    a("ratatouille", 0, not meat and veg and not ined)
    a("jammypreserves", 0, fr and not meat and not veg and not ined)
    a("fruitmedley", 0, fr >= 3 and not meat and not veg)
    a("fishtacos", 10, fish and n("corn"))
    a("waffles", 10, n("butter") and n("berries") and egg)
    a("monsterlasagna", 10, mon >= 2 and not ined)
    a("powcake", 10, n("twigs") and n("honey") and n("corn"))
    a("unagi", 20, n("cutlichen") and n("eel"))
    if rog:
        a("flowersalad", 10, n("cactus_flower") and veg >= 2 and not (meat or ined or egg or sw or fr))
        a("icecream", 10, fz and da and sw and not (meat or veg or ined or egg))
        a("watermelonicle", 10, n("watermelon") and fz and n("twigs") and not (meat or veg or egg))
        a(
            "trailmix",
            10,
            n("acorn_cooked") and seed >= 1 and n("berries") and fr >= 1 and not (meat or veg or egg or da),
        )
        a("hotchili", 10, meat >= 1.5 and veg >= 1.5)
        a("guacamole", 10, n("mole") and n("cactus_meat") and not fr)
    top = max(p for _, p in r)
    return {x for x, p in r if p == top}


TG = {g[0]: g[3] for g in ING}
ids = [g[0] for g in ING]
bad = tot = 0
ties = {}
for rog, N in ((0, NBASE), (1, len(ING))):
    for c in itertools.combinations_with_replacement(range(N), 4):
        nb, *rs = f(sum((i + 1) * 64**k for k, i in enumerate(c)), rog)
        w = rule([ids[i] for i in c], rog)
        got = {DISH[r - 1][0] for r in rs if r}
        tot += 1
        ties[nb] = ties.get(nb, 0) + 1
        if nb != len(w) or not got <= w or len(got) != min(3, nb):
            bad += 1
            if bad < 6:
                print([ids[i] for i in c], got, w, nb)
print("mixes", tot, "bad", bad, "ties", ties)
for d in DISH:
    ex = d[10].split()
    w = rule(ex, 1 if "r.rog" in d[8] else 0)
    if w != {d[0]}:
        print("exemple", d[0], w)
sys.exit(1 if bad else 0)
