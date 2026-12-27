#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs the OCTOPATH TRAVELER guest helper out of the package's patches in an emulator (pip install unicorn), against a made-up
game: the words are written as the host does, ProcessEvent is a stub that spoils every register it may, and each of the
helper's rules is tried on its own. Needs none of the game's files.  usage: helper_test.py"""
import json
import struct
from pathlib import Path

from unicorn import UC_ARCH_ARM64, UC_HOOK_CODE, UC_MODE_ARM, Uc
from unicorn import arm64_const as A

PATCHES = Path(__file__).resolve().parents[2] / "packages/OctopathTraveler/dualscreen/67DACC049CEEE858.json"
MAIN, HEAP, STACK = 0x10000000, 0x30000000, 0x40000000
BOX = MAIN + 0x48227C0
UNUSED, UNUSED_END = 0x1437C88, 0x143A230
HOOK, OBJECTS, EVENT, OTHER_EVENT, END = 0x16B650C, 0x49A5880, 0x1000, 0x1100, 0x2000  # (the last three are made up)
MAGIC, BEAT, SEQ, STEPS, REQ_EPOCH, DONE, CODE_AT, STEP_AT, VALUE, LIST, EPOCH = 0, 4, 8, 0xC, 0x10, 0x20, 0x24, 0x28, 0x2C, 0x40, 0x14
OK, BAD_LIST, STALE, UNLOADED, REFUSED = 0, 2, 3, 4, 5
X = [getattr(A, f"UC_ARM64_REG_X{i}") for i in range(31)]
V = [getattr(A, f"UC_ARM64_REG_V{i}") for i in range(32)]


class Game:
    def __init__(self):
        patches = json.loads(PATCHES.read_text(encoding="utf-8"))["patches"]
        u = self.u = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
        for base, size in ((MAIN, 0x8000000), (HEAP, 0x100000), (STACK, 0x10000)):
            u.mem_map(base, size)
        assert len(patches) == 2 and int(patches[1]["at"][5:], 16) == HOOK and len(patches[1]["write"]) == 1, "the code first, then the hook"
        at, hook = int(patches[0]["at"][5:], 16), int(patches[1]["write"][0], 16)
        self.entry = MAIN + HOOK + 4 * ((hook & 0x3FFFFFF) - ((hook & 0x2000000) << 1))
        assert hook >> 26 == 5 and self.entry == MAIN + UNUSED_END - 4, "in by the unused function's last word"
        assert UNUSED <= at and at + 4 * len(patches[0]["write"]) == UNUSED_END, "the functions before and after stay whole"
        for p in patches:
            u.mem_write(MAIN + int(p["at"][5:], 16), b"".join(struct.pack("<I", int(w, 16)) for w in p["write"]))
        for f in (EVENT, OTHER_EVENT):
            u.mem_write(MAIN + f, struct.pack("<I", 0xD65F03C0))  # ret
        u.reg_write(A.UC_ARM64_REG_CPACR_EL1, 3 << 20)
        u.hook_add(UC_HOOK_CODE, self.step)
        self.calls, self.answers, self.during, self.seq = [], {}, None, 0
        # 40 objects, each with a table of its own whose ProcessEvent is one of two
        self.items = HEAP + 0x1000
        self.objects = [HEAP + 0x10000 + 0x100 * i for i in range(40)]
        for i, o in enumerate(self.objects):
            table = HEAP + 0x20000 + 0x400 * i
            self.q(self.items + 0x18 * i, o), self.q(o, table), self.q(table + 0x200, MAIN + (OTHER_EVENT if i % 2 else EVENT))
        self.q(MAIN + OBJECTS + 0x10, self.items), self.d(MAIN + OBJECTS + 0x1C, len(self.objects))
        self.box(MAGIC, 0x3131544F), self.box(EPOCH, 1)

    def q(self, at, v): self.u.mem_write(at, struct.pack("<Q", v))
    def d(self, at, v): self.u.mem_write(at, struct.pack("<I", v & 0xFFFFFFFF))
    def box(self, at, v): self.d(BOX + at, v)
    def get(self, at): return struct.unpack("<I", self.u.mem_read(BOX + at, 4))[0]

    def step(self, u, at, size, _):
        if at - MAIN not in (EVENT, OTHER_EVENT): return
        obj, fn, params = (u.reg_read(X[i]) for i in range(3))
        assert u.reg_read(A.UC_ARM64_REG_SP) % 16 == 0
        n = self.objects.index(obj)
        assert at - MAIN == (OTHER_EVENT if n % 2 else EVENT), "the object's own ProcessEvent"
        self.calls.append((n, self.objects.index(fn), params - BOX))
        for off, v in self.answers.get(self.objects.index(fn), {}).items(): self.box(params - BOX + off, v)
        if self.during: self.during(len(self.calls))
        for i in range(19): u.reg_write(X[i], 0xDEAD0000 + i)
        for i in (*range(0, 8), *range(16, 32)): u.reg_write(V[i], 0xBAD)
        for i in range(8, 16): u.reg_write(V[i], u.reg_read(V[i]) & (1 << 64) - 1)

    def ask(self, *steps, count=None, epoch=1):
        for i, s in enumerate(steps):
            s = dict(dict(obj=2, fn=3, params=0x500, look=0, mask=0, want=0, unless=0, src=0, dst=0, words=0), **s)
            at = BOX + LIST + 0x40 * i
            self.q(at, self.objects[s["obj"]] if s["obj"] is not None else 0), self.q(at + 8, self.objects[s["fn"]] if s["fn"] is not None else 0)
            for k, v in enumerate((s.get("obj_at", s["obj"] or 0), s.get("fn_at", s["fn"] or 0), s["params"], s["look"], s["mask"], s["want"], s["unless"], s["src"], s["dst"],
                                   s["words"])): self.d(at + 0x10 + 4 * k, v)
        self.box(STEPS, len(steps) if count is None else count), self.box(REQ_EPOCH, epoch)
        self.seq += 1
        self.box(SEQ, self.seq)
        return self.tick()

    def tick(self):
        """One frame: the engine's tick is entered and must find everything as its caller left it."""
        u = self.u
        self.calls = []
        regs = {r: 0x1111000000000000 + i for i, r in enumerate(X)}
        regs[X[30]] = MAIN + END
        for r, v in regs.items(): u.reg_write(r, v)
        for i, r in enumerate(V): u.reg_write(r, 0x2222000000000000 + i)
        sp = STACK + 0x8000
        u.reg_write(A.UC_ARM64_REG_SP, sp)
        u.emu_start(MAIN + HOOK, MAIN + HOOK + 4, count=20000)
        assert u.reg_read(A.UC_ARM64_REG_PC) == MAIN + HOOK + 4, "back behind the hook"
        assert u.reg_read(A.UC_ARM64_REG_SP) == sp - 0xB0, "the replaced instruction ran"
        for i in (0, 1, *range(19, 31)): assert u.reg_read(X[i]) == regs[X[i]], f"x{i}"
        assert u.reg_read(V[0]) & (1 << 64) - 1 == 0x2222000000000000, "the frame's time"
        for i in range(8, 16): assert u.reg_read(V[i]) & (1 << 64) - 1 == 0x2222000000000000 + i, f"d{i}"
        return self.get(CODE_AT), self.get(STEP_AT), self.get(VALUE)


def main():
    g = Game()
    assert g.tick() and g.calls == [] and g.get(BEAT) == 1 and g.get(DONE) == 0, "nothing asked, nothing done"

    g.answers = {3: {8: 0xAB01}, 5: {0x10: 7}}
    ask = dict(fn=3, look=0x508, mask=0xFF, want=1)
    assert g.ask(ask, dict(obj=7, fn=5, params=0x600, look=0x610, mask=0xFFFFFFFF, want=0, unless=1)) == (OK, 2, 7)
    assert g.calls == [(2, 3, 0x500), (7, 5, 0x600)] and g.get(DONE) == g.seq
    assert g.tick() and g.calls == [], "once only"

    assert g.ask(dict(ask, want=0), dict(fn=5)) == (REFUSED, 0, 1) and len(g.calls) == 1, "a no ends the list"
    assert g.ask(dict(fn=5), dict(ask, unless=1), dict(fn=5)) == (REFUSED, 1, 1) and len(g.calls) == 2, "must not be"
    assert g.ask(dict(ask, want=2, unless=1))[0] == OK
    assert g.ask(dict(ask, want=1, mask=0))[0] == OK, "nothing to look at"

    g.box(0x600, 0x11), g.box(0x604, 0x22), g.box(0x708, 0)
    assert g.ask(dict(src=0x600, dst=0x700, words=2))[0] == OK and (g.get(0x700), g.get(0x704), g.get(0x708)) == (0x11, 0x22, 0), "handed on"
    assert g.ask(dict(src=0x600, dst=0x700, words=65))[0] == BAD_LIST and g.calls == []
    g.box(0x600, 0x33)
    assert g.ask(dict(src=0x2E01, dst=0x4F02, words=1))[0] == OK and g.get(0x700) == 0x33, "offsets stay inside"
    assert g.ask(dict(params=0x2D00))[0] == OK and g.calls == [(2, 3, 0x500)]

    assert g.ask(count=0)[0] == BAD_LIST and g.ask(dict(), count=17)[0] == BAD_LIST and g.calls == []
    assert g.ask(*[dict()] * 16) == (OK, 16, 0) and len(g.calls) == 16

    assert g.ask(dict(), epoch=2)[0] == STALE and g.calls == []
    g.box(EPOCH, 0)
    assert g.ask(dict(), epoch=0)[0] == STALE and g.calls == [], "no epoch yet"
    g.box(EPOCH, 1)

    for bad in (dict(obj=None), dict(fn=None), dict(obj_at=4), dict(fn_at=4), dict(obj_at=40), dict(fn_at=0xFFFFFFFF)):
        assert g.ask(dict(), dict(bad), dict())[:2] == (UNLOADED, 1) and len(g.calls) == 1, bad

    def unload(n): g.q(g.items + 0x18 * 7, 0)
    g.during = unload  # (gone while the list runs)
    assert g.ask(dict(), dict(obj=7))[:2] == (UNLOADED, 1) and len(g.calls) == 1
    g.during = None
    g.q(MAIN + OBJECTS + 0x10, 0)
    assert g.ask(dict())[0] == UNLOADED and g.calls == []
    g.q(MAIN + OBJECTS + 0x10, g.items)

    beat = g.get(BEAT)
    g.box(MAGIC, 0)
    g.ask(dict())
    assert g.calls == [] and g.get(BEAT) == beat and g.get(DONE) != g.seq, "nothing without the companion"

    # the hook is there and the code is not: what stood at the way in returns, and the engine's tick is skipped
    g = Game()
    g.u.mem_write(g.entry, struct.pack("<I", 0xD65F03C0))
    g.u.reg_write(X[30], MAIN + END)
    g.u.emu_start(MAIN + HOOK, MAIN + END, count=10)
    assert g.u.reg_read(A.UC_ARM64_REG_PC) == MAIN + END
    print("helper: every rule holds")


if __name__ == "__main__":
    main()
