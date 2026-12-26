#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs the DRAGON QUEST XI S guest helper out of the package's load plan in an emulator (pip install unicorn), against a made-up
game: its relocations are applied as the host does, the game's functions are stubs that spoil every register they may, and each
of the helper's rules is tried on its own. Needs none of the game's files.  usage: helper_test.py"""
import json
import struct
from pathlib import Path

from unicorn import UC_ARCH_ARM64, UC_HOOK_CODE, UC_MODE_ARM, Uc
from unicorn import arm64_const as A

PLAN = next((Path(__file__).resolve().parents[2] / "packages/DragonQuestXIS/dualscreen/guest").glob("*/load-plan.json"))
MAIN, CODE, BOX, HEAP, STACK = 0x10000000, 0x18000000, 0x18010000, 0x30000000, 0x40000000
HOOK, BATTLE_TICK, INSTANCE = 0x7D0F40, 0x7C61E0, 0x7817C30
HUD, MENU, LEARNED, TABLE, WANT, TRAVEL = 0xADC430, 0x7CE6D0, 0xE27500, 0xAC6700, 0x2CA2820, 0xB770E0
INFO, FITS, USE = 0xDE55E0, 0xDE9DB0, 0xA3A9F0
DUAL, WORN, MAY, CLASS, GEAR_FITS, VALUES = 0x982680, 0xA38F60, 0xA3BAA0, 0xA2CF80, 0xA3BBB0, 0x981750
ON, OFF, SHOW, ROOM, MOVE, ALLOCATOR = 0xA3C180, 0xA38DA0, 0xDE1EB0, 0xA39930, 0xA39830, 0x78C0CC0
MENU_MAY, BUTTONS, OPEN, OPENED, NAME, HIDE = 0xDAE4E0, 0xDAE7A0, 0xE87860, 0x7CEAA0, 0x177DFC0, 0x154A230
STUBS = (HUD, MENU, LEARNED, TABLE, WANT, TRAVEL, INFO, FITS, USE, DUAL, WORN, MAY, CLASS, GEAR_FITS, VALUES, ON, OFF, SHOW, ROOM, MOVE, MENU_MAY, BUTTONS,
         OPEN, OPENED, NAME, HIDE)
FLAG_VALUE, FREE, END = 0x1000, 0x1100, 0x2000  # (made-up addresses: the flag group's method, the allocator's, the end of the run)
X = [getattr(A, f"UC_ARM64_REG_X{i}") for i in range(31)]
V = [getattr(A, f"UC_ARM64_REG_V{i}") for i in range(32)]
WHY = {n: i for i, n in enumerate(("ok", "not loaded", "battle", "menu", "busy", "forbidden", "not learned", "not found", "closed", "gone",
                                    "not by touch", "no need", "no effect", "not here", "away", "cannot wear", "bag full", "no armour", "no points"))}
SWORD, SHIELD, GREAT, CLOTHES, RING = 0x100000801, 0x802, 0x803, 0x804, 0x805  # (a number in the upper half, as names have)
PLACES = {SWORD: (1, 2), SHIELD: (2,), GREAT: (1,), CLOTHES: (4,), RING: (5, 6)}
KINDS = {SWORD: 1, SHIELD: 12, GREAT: 6, CLOTHES: 13, RING: 20}


class Game:
    def __init__(self):
        plan = json.loads(PLAN.read_text(encoding="utf-8"))
        u = self.u = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
        for base, size in ((MAIN, 0x8000000), (CODE, 0x10000), (BOX, 0x2000), (HEAP, 0x100000), (STACK, 0x10000)):
            u.mem_map(base, size)
        bases = {"main": MAIN, "code": CODE, "mailbox": BOX}
        guest, patch = plan["guest_code"], plan["patches"][0]
        assert patch["offset"] == HOOK and len(plan["patches"]) == 1
        self.place(CODE, bytes.fromhex(guest["bytes"]), guest["relocations"], bases)
        self.place(MAIN + HOOK, bytes.fromhex(patch["replacement"]), patch["relocations"], bases)
        for f in (*STUBS, FLAG_VALUE, FREE):
            u.mem_write(MAIN + f, struct.pack("<I", 0xD65F03C0))  # ret
        # (entered in the middle: ldp x29, x30, [sp, #0x20]; ldp x20, x19, [sp, #0x10]; ldr x21, [sp], #0x30; ret)
        u.mem_write(MAIN + OPENED, struct.pack("<4I", 0xA9427BFD, 0xA9414FF4, 0xF84307F5, 0xD65F03C0))
        u.reg_write(A.UC_ARM64_REG_CPACR_EL1, 3 << 20)
        u.hook_add(UC_HOOK_CODE, self.step)
        self.next, self.seq, self.calls = HEAP, 0, []
        self.can_open, self.learned, self.has_table, self.flags = 1, 1, True, {}
        self.fits, self.used = {3, 0}, 1  # whom the item may be used on, whether using it works
        self.may, self.dual, self.room, self.works, self.menu_may, self.opens, self.held = {0, 3}, False, 5, True, 1, 26, set()
        self.build()

    def place(self, at, code, relocs, bases):
        code = bytearray(code)
        for r in relocs:
            pc, to = at + r["offset"], bases[r["target"]] + r["addend"]
            w = struct.unpack_from("<I", code, r["offset"])[0]
            if r["kind"] == "aarch64_branch26":
                assert abs(to - pc) < 1 << 27
                w = w & 0xFC000000 | ((to - pc) >> 2) & 0x3FFFFFF
            elif r["kind"] == "aarch64_adrp":
                d = (to >> 12) - (pc >> 12)
                w = w & 0x9F00001F | (d & 3) << 29 | ((d >> 2) & 0x7FFFF) << 5
            else:
                w = w & ~(0xFFF << 10) | (to & 0xFFF) << 10
            struct.pack_into("<I", code, r["offset"], w)
        self.u.mem_write(at, bytes(code))

    def new(self, size):
        at, self.next = self.next, self.next + (size + 15 & ~15)
        return at

    def q(self, at, v): self.u.mem_write(at, struct.pack("<Q", v & 0xFFFFFFFFFFFFFFFF))
    def d(self, at, v): self.u.mem_write(at, struct.pack("<I", v & 0xFFFFFFFF))
    def b(self, at, v): self.u.mem_write(at, bytes([v]))
    def r32(self, at): return struct.unpack("<I", self.u.mem_read(at, 4))[0]

    def array(self, at, items):
        data = self.new(8 * max(len(items), 1))
        for i, v in enumerate(items): self.q(data + 8 * i, v)
        self.q(at, data), self.d(at + 8, len(items)), self.d(at + 12, len(items))

    def build(self):
        self.pc, self.vt, self.gi, self.gp = self.new(0x900), self.new(0x500), self.new(0x200), self.new(0x300)
        self.q(self.pc, self.vt), self.q(self.vt + 0x438, MAIN + HOOK)
        local = self.new(0x80)
        self.q(local + 0x40, self.pc), self.array(self.gi + 0x48, [local]), self.q(self.gi + 0x128, self.gp)
        cond, self.cond = self.new(0x1E0), self.new(26 * 0x70)
        self.q(self.gp + 0xA0, cond), self.q(cond + 0x1C8, self.cond), self.d(cond + 0x1D0, 26)
        self.members = [self.new(0x660) for _ in range(4)]
        for m, who, joined, away in zip(self.members, (3, 0, 5, 6), (1, 1, 0, 1), (0, 0, 0, 1)): self.b(m + 0x75, who), self.b(m + 0x651, joined), self.b(m + 0x653, away)
        self.array(self.gp + 0xF0, [self.members[0], 0, *self.members[1:]])
        self.hud, self.menus = self.new(0x620), self.new(0x440)
        self.q(self.hud + 0x610, self.menus)
        manager, self.group, other, vt = self.new(0x80), self.new(0x40), self.new(0x40), self.new(0x280)
        self.d(other + 0x34, 13), self.d(self.group + 0x34, 4), self.q(self.group, vt), self.q(vt + 0x270, MAIN + FLAG_VALUE)
        self.array(manager + 0x60, [other, self.group]), self.q(self.gi + 0x108, manager)
        self.table, self.count = self.new(0x100), 65  # more than 64 rows, so the in-use bits are on the heap
        self.array(self.table + 0x90, [0x1000 + i for i in range(self.count)])
        self.rows, self.bits = self.new(0x18 * self.count), self.new(16)
        for i in range(self.count): self.flags[0x5000 + i] = 1
        self.q(self.table + 0x40, self.rows), self.q(self.table + 0x60, self.bits)
        # the bags: 40 things in the common one, two with the companion 3
        self.items, self.accessor, self.info = self.new(0x760), self.new(0x40), self.new(0x100)
        self.q(self.gi + 0x130, self.items), self.q(self.menus + 0x430, self.accessor)
        for bag, n in ((8, 40), (3, 2)):
            data = self.new(16 * n)
            for i in range(n):
                stack = self.new(0x30)
                self.q(stack + 0x10, bag << 32 | 0x700 + i), self.d(stack + 0x18, i + 1), self.q(data + 16 * i, stack)
            self.q(self.items + 0x128 + 0x30 * bag, data), self.d(self.items + 0x130 + 0x30 * bag, n)
        self.b(self.info + 0x8D, 1), self.b(self.info + 0xF3, 1), self.b(self.info + 0xE2, 1)
        for m, who in zip(self.members, (3, 0, 5, 6)): self.b(m + 0x650, who)
        self.challenges, malloc, table = self.new(0x80), self.new(16), self.new(0x40)
        self.q(self.gi + 0x170, self.challenges), self.q(MAIN + ALLOCATOR, malloc), self.q(malloc, table), self.q(table + 0x28, MAIN + FREE)
        self.q(self.pc + 0x420, self.hud), self.q(self.menus + 0x248, 1)
        self.d(self.members[0] + 0xB4, 7)
        self.q(MAIN + INSTANCE, self.gi)
        self.d(BOX, 0x31315144), self.d(BOX + 0xFFC, 7)

    # A bag as the game keeps it, from and to [name, how many, worn at]
    def bag(self, n):
        at, out = self.items + 0x128 + 0x30 * n, []
        for i in range(self.r32(at + 8)):
            s = self.r64(self.r64(at) + 16 * i)
            out.append([self.r64(s + 0x10), self.r32(s + 0x18), self.u.mem_read(s + 0x20, 1)[0]])
        return out

    def fill(self, n, things):
        at, data = self.items + 0x128 + 0x30 * n, self.new(16 * max(len(things), 1))
        for i, (name, count, worn) in enumerate(things):
            s = self.new(0x30)
            self.q(s + 0x10, name), self.d(s + 0x18, count), self.d(s + 0x20, worn | 0x1A00), self.q(data + 16 * i, s)
        self.q(at, data), self.d(at + 8, len(things))

    def r64(self, at): return struct.unpack("<Q", self.u.mem_read(at, 8))[0]

    def given(self, at, items):  # an array the caller has to give back
        assert self.r64(at) == 0 and self.r64(at + 8) == 0
        self.array(at, items), self.held.add(self.r64(at))

    def off_for(self, who, name, place):  # what comes off for it
        two_handed = [i for i, (n, _, w) in enumerate(self.bag(who)) if w and (w == place or name == GREAT and w == 2 or place == 2 and n == GREAT)]
        return two_handed

    def gear_call(self, at, a):
        who, w = a[1] & 0xFF, lambda v: v & 0xFFFFFFFF
        stack = lambda n, i: self.r64(self.r64(self.items + 0x128 + 0x30 * n) + 16 * i)
        if at == DUAL:
            assert a[2] == a[1] + 0x5D8 and w(a[3]) == 0x1F and a[1] in self.members
            self.given(a[0], [1] if self.dual else [])
        if at == WORN: assert a[1] == self.items; self.given(a[0], [stack(w(a[2]), i) for i, t in enumerate(self.bag(w(a[2]))) if t[2]])
        if at == MAY: assert a[0] == self.items; return 0xFFFFFF00 | (who in self.may and self.r64(a[2]) in PLACES)
        if at == CLASS:
            assert a[0] == self.items
            row = self.new(0x10)
            self.b(row + 8, KINDS[self.r64(a[1])])
            return row
        if at == GEAR_FITS:
            who, place, name = w(a[2]), w(a[3]), self.r64(a[4] + 0x10)
            assert a[0] == self.items and self.r64(a[1]) in self.held and self.u.mem_read(a[4] + 0x20, 1)[0] == 0
            if place not in PLACES[name] or name == SWORD and place == 2 and not self.dual: return 0xFFFFFF00
            self.given(a[5], [stack(who, i) for i in self.off_for(who, name, place)])
            return 0xFFFFFF01
        if at == VALUES:
            assert a[1] in self.members and w(a[3]) & 0xFF == 0 and w(a[4]) & 0xFF == 1
            n = self.r32(a[2] + 8)
            self.asked = [(self.r64(self.r64(a[2]) + 16 * i), self.u.mem_read(self.r64(a[2]) + 16 * i + 8, 1)[0]) for i in range(n)]
            self.u.mem_write(a[0], struct.pack("<20I", *[100 + n + i for i in range(20)]))
        if at == ROOM: assert a[0] == self.items and w(a[1]) in (0, 3) and a[2] in PLACES; return self.room
        if at == MOVE:
            to, source, i, n = (w(v) for v in a[1:5])
            assert a[0] == self.items and n == 1 and i < len(self.bag(source)) and self.bag(source)[i][2] == 0
            if not self.works: return 0
            b = self.bag(source)
            name, b[i][1] = b[i][0], b[i][1] - 1
            self.fill(source, [t for t in b if t[1]]), self.fill(to, [[name, 1, 0], *self.bag(to)])  # (first: places change)
            return 1
        if at == ON:
            place, i = w(a[2]), w(a[3])
            b = self.bag(who)
            assert a[0] == self.items and b[i][2] == 0
            for k in self.off_for(who, b[i][0], place): b[k][2] = 0
            if self.works: b[i][2] = place
            self.fill(who, b[::-1])
        if at == OFF and self.works: self.fill(who, [[n, c, 0 if p == w(a[2]) else p] for n, c, p in self.bag(who)][::-1])
        if at == SHOW: assert a[0] == self.accessor
        if at == FREE: assert a[0] == self.r64(MAIN + ALLOCATOR); self.held.remove(a[1])
        # the menus
        if at == MENU_MAY: assert a[0] == self.hud; return 0xFFFFFF00 | self.menu_may
        if at == BUTTONS: assert a[0] == self.hud and a[1] == self.pc and a[2] & 0xFF == 0
        if at == NAME: assert self.u.mem_read(a[1], 12) == b"MainCommand\0" and [w(v) for v in a[2:6]] == [0, 1, 1, 0xFFFFFFFF]; self.q(a[0], 0x4D41494E)
        if at == OPEN:
            assert a[0] == self.menus and w(a[1]) == 26 and a[2] == 0x4D41494E and w(a[3]) == 0 and a[4] & 0xFF == 0
            if self.opens:
                menu = self.new(0x60)
                self.d(menu + 0x40, self.opens), self.array(self.menus + 0x380, [menu])
        if at == HIDE: assert a[0] == self.menus and self.r64(a[1] + 0x20) == 0
        return 0

    def step(self, u, address, size, _):
        at = address - MAIN
        if at not in (*STUBS, FLAG_VALUE, FREE): return
        a = [u.reg_read(X[i]) for i in range(6)]
        assert u.reg_read(A.UC_ARM64_REG_SP) % 16 == 0
        self.calls.append((at, a))
        if at == OPENED: assert u.reg_read(X[19]) == self.pc
        out = self.gear_call(at, a)
        for i in [*range(18)]: u.reg_write(X[i], 0xDEAD0000 + i)
        for i in [*range(8), *range(16, 32)]: u.reg_write(V[i], 0xBAD << 64 | i)
        if at == HUD: assert a[0] == self.pc; out = self.hud
        if at == MENU: assert a[0] == self.pc; out = 0xFFFFFF00 | self.can_open  # (a bool: only its low bits count)
        if at == LEARNED: out = 0xFFFFFF00 | self.learned
        if at == TABLE: assert a[0] & 0xFFFFFFFF == 0x39F; out = self.table if self.has_table else 0
        if at == WANT:  # a row is read in when it is first asked for
            i = struct.unpack("<Q", u.mem_read(a[1], 8))[0] - 0x1000
            assert a[0] == self.table and 0 <= i < self.count
            if not self.r32(self.bits + i // 32 * 4) >> i % 32 & 1:
                row = self.new(0x60)
                self.q(row + 0x10, 0x9000 + i), self.q(row + 0x30, 0x5000 + i), self.q(self.rows + 0x18 * i, 0x1000 + i), self.q(self.rows + 0x18 * i + 8, row)
                self.d(self.bits + i // 32 * 4, self.r32(self.bits + i // 32 * 4) | 1 << i % 32), self.d(self.table + 0x48, max(self.r32(self.table + 0x48), i + 1))
        if at == INFO: assert a[0] == self.accessor and u.mem_read(a[1], 8) == u.mem_read(BOX + 0x20, 8); out = self.info
        if at == FITS:
            assert a[0] == self.accessor and a[1] == self.info and a[3] & 0xFF == 0 and a[2] & 0xFFFFFFFF in (0, 3)  # (only those there are)
            out = 0xFFFFFF00 | (a[2] & 0xFF in self.fits)
        if at == USE: out = 0xFFFFFF00 | self.used
        if at == FLAG_VALUE: assert a[0] == self.group; out = self.flags[struct.unpack("<Q", u.mem_read(a[1], 8))[0]]
        u.reg_write(X[0], out)

    def tick(self):
        """One tick of the controller: what the helper may not touch comes back as it was, up to the function's second instruction."""
        u, self.calls = self.u, []
        sp, before = STACK + 0x8000, {}
        u.reg_write(A.UC_ARM64_REG_SP, sp)
        for i in range(31): before[X[i]] = 0x1111 * (i + 1)
        before[X[0]] = self.pc
        for i in [0, *range(8, 16)]: before[V[i]] = 0x7000 + i
        for reg, v in before.items(): u.reg_write(reg, v)
        u.emu_start(MAIN + HOOK, MAIN + HOOK + 4, count=20000)
        assert u.reg_read(A.UC_ARM64_REG_PC) == MAIN + HOOK + 4 and u.reg_read(A.UC_ARM64_REG_SP) == sp - 0x90
        for reg in [X[0], *X[19:31], V[0], *V[8:16]]: assert u.reg_read(reg) == before[reg], reg
        assert struct.unpack("<Q", u.mem_read(sp - 0x90, 8))[0] == 0x7000 + 12  # d12, the overwritten instruction

    def ask(self, op, flag=0x5000, epoch=7):
        self.seq += 1
        self.q(BOX + 0x18, flag), self.d(BOX + 0xC, op), self.d(BOX + 0x10, epoch), self.d(BOX + 8, self.seq)
        self.tick()
        assert self.r32(BOX + 0x60) == self.seq
        travels = [a for at, a in self.calls if at == TRAVEL]
        code, why = self.r32(BOX + 0x64), self.r32(BOX + 0x68)
        assert len(travels) == (op == 2 and code == 0)
        for a in travels:
            assert a[0] == self.pc and a[1] & 0xFF == 1 and a[2] == flag + 0x4000 and a[3] & 0xFF == 8 and a[4] & 0xFFFFFFFF == 0xFFFFFFFF and a[5] & 0xFF == 0
        return code, why


    def item(self, op, bag=8, index=39, count=None, target=3, name=None):
        """(code, why, whom, reach) for an item, and never a use of anything else, or where the answer is no."""
        self.seq += 1
        self.q(BOX + 0x20, (bag << 32 | 0x700 + index) if name is None else name)
        for at, v in ((0x28, bag), (0x2C, index), (0x30, index + 1 if count is None else count), (0x34, target), (0xC, op), (0x10, 7), (8, self.seq)): self.d(BOX + at, v)
        self.tick()
        assert self.r32(BOX + 0x60) == self.seq and not [1 for at, _ in self.calls if at in (TRAVEL, LEARNED, TABLE)]
        out = tuple(self.r32(BOX + at) for at in (0x64, 0x68, 0x6C, 0x70))
        uses = [a for at, a in self.calls if at == USE]
        assert len(uses) == (op == 4 and (out[0] == 0 or out[1] == WHY["no effect"]))
        for a in uses: assert a[0] == self.items and [v & 0xFFFFFFFF for v in a[1:4]] == [bag, index, target]
        return out


    def gear(self, op, bag=9, name=SWORD, place=1, who=3, index=None):
        """(code, why, what comes off, second weapon) for a piece of gear, or for a place (bag -1); what the game was asked to do is in `calls`."""
        self.seq += 1
        if index is None: index = next((i for i, t in enumerate(self.bag(bag)) if t[0] == name and not t[2]), 0) if bag >= 0 else 0
        self.q(BOX + 0x20, name)
        for at, v in ((0x28, bag), (0x2C, index), (0x30, 1), (0x34, who), (0x38, place), (0xC, op), (0x10, 7), (8, self.seq)): self.d(BOX + at, v)
        self.tick()
        out = tuple(self.r32(BOX + at) for at in (0x64, 0x68, 0x6C, 0x70))
        assert self.r32(BOX + 0x60) == self.seq and not self.held  # every array was given back
        assert not [1 for at, _ in self.calls if at in (TRAVEL, LEARNED, TABLE, USE, INFO, OPEN, BUTTONS)]
        did = [at for at, _ in self.calls if at in (MOVE, ON, OFF)]
        assert not did or op in (6, 7) and out[1] in (0, WHY["no effect"])
        assert ([a[1] & 0xFF for at, a in self.calls if at == SHOW] == [who]) == (op in (6, 7) and out[0] == 0)
        return out

    def stats(self): return struct.unpack("<11I", self.u.mem_read(BOX + 0x80, 44))


def refused(change, why):
    g = Game()
    change(g)
    for op in (1, 2): assert g.ask(op) == (5, WHY[why]), (why, g.ask(op))


def left(change, why, **more):
    g = Game()
    change(g)
    for op in (3, 4): assert g.item(op, **more)[:2] == (5, WHY[why]), (why, g.item(op, **more))


def items():
    g = Game()
    for bag, index in ((8, 0), (8, 39), (3, 1)):
        for op in (3, 4): assert g.item(op, bag, index) == (0, 0, 0b1001, 1)
    assert g.item(4, target=0)[0] == 0
    for target in (1, 7, 8, 0xFFFFFFFF): assert g.item(4, target=target)[:2] == (5, WHY["no need"])
    g.b(g.info + 0xE2, 4)
    assert g.item(3) == (0, 0, 0b1001, 4)  # everyone at once
    g.fits = {0}
    assert g.item(3)[2] == 1 and g.item(4, target=3)[:2] == (5, WHY["no need"])
    g.used = 0
    assert g.item(4, target=0)[:2] == (5, WHY["no effect"])
    assert g.ask(1) == (0, 0) and (g.r32(BOX + 0x6C), g.r32(BOX + 0x70)) == (0, 0)  # nothing of an earlier answer stays
    nothing = lambda g: None
    for more in (dict(bag=9), dict(bag=0xFFFFFFFF), dict(bag=0, index=0), dict(index=40), dict(index=0xFFFFFFFF), dict(count=39), dict(name=0x701), dict(name=0)): left(nothing, "gone", **more)
    left(lambda g: g.q(g.gi + 0x130, 0), "not loaded")
    left(lambda g: g.q(g.menus + 0x430, 0), "not loaded")
    left(lambda g: g.b(g.items + 0x759, 1), "busy")
    left(lambda g: setattr(g, "info", 0), "not here")
    for at, v in ((0x8D, 0), (0xE1, 1)): left(lambda g: g.b(g.info + at, v), "not here")
    for at, v in ((0xF3, 0), (0x68, 5), (0x6C, 1)): left(lambda g: g.b(g.info + at, v), "not by touch")
    left(lambda g: setattr(g, "fits", set()), "no need")
    left(lambda g: g.d(g.gp + 0xF8, 0), "no need")
    left(lambda g: [g.b(m + 0x651, 0) for m in g.members], "no need")
    # the rules both share; Zoom's own are none of an item's
    left(lambda g: g.q(g.vt + 0x438, MAIN + BATTLE_TICK), "battle")
    left(lambda g: g.q(MAIN + INSTANCE, 0), "not loaded")
    left(lambda g: g.d(g.menus + 0x388, 1), "menu")
    left(lambda g: g.b(g.cond + 0x1B, 1), "busy")
    left(lambda g: setattr(g, "can_open", 0), "busy")
    g = Game()
    g.b(g.cond + 15 * 0x70 + 0x1B, 1), setattr(g, "learned", 0)
    assert g.item(4)[0] == 0


def gear():
    def new():
        g = Game()
        g.fill(3, [[SWORD, 1, 1], [SHIELD, 1, 2], [CLOTHES, 1, 4], [RING, 1, 0]]), g.fill(9, [[RING, 2, 0], [GREAT, 1, 0], [SWORD, 1, 0], [CLOTHES, 1, 0]]), g.fill(0, [])
        return g

    def no(change, why, ops=(5, 6), **more):
        for op in ops:
            g = new()
            change(g)
            before = [g.bag(n) for n in (0, 3, 9)]
            assert g.gear(op, **more)[:2] == (5, WHY[why]), (why, op, g.gear(op, **more))
            assert [g.bag(n) for n in (0, 3, 9)] == before

    g = new()
    before = g.bag(3), g.bag(9)
    assert g.gear(5) == (0, 0, 0b10, 0) and sorted(g.asked) == sorted([(SWORD, 1), (SHIELD, 2), (CLOTHES, 4)]) and g.stats() == tuple(range(103, 114))
    assert g.gear(5, name=GREAT) == (0, 0, 0b110, 0) and sorted(g.asked) == sorted([(GREAT, 1), (CLOTHES, 4)])
    assert g.gear(5, name=RING, place=6) == (0, 0, 0, 0) and len(g.asked) == 4
    assert g.gear(5, -1, SHIELD, 2) == (0, 0, 0b100, 0) and sorted(g.asked) == sorted([(SWORD, 1), (CLOTHES, 4)])  # that place left empty
    assert g.gear(5, -1, 0, 3) == (0, 0, 0, 0) and len(g.asked) == 3                                               # it is
    assert (g.bag(3), g.bag(9)) == before
    g.dual = True
    assert g.gear(5, place=2) == (0, 0, 0b100, 1)
    # on, from the gear's bag: what it replaces goes there, a shield it has no hand for stays with them
    g = new()
    assert g.gear(6, name=GREAT)[:3] == (0, 0, 0b110)
    assert sorted(g.bag(3)) == sorted([[GREAT, 1, 1], [SHIELD, 1, 0], [CLOTHES, 1, 4], [RING, 1, 0]]) and sorted(g.bag(9)) == sorted([[RING, 2, 0], [SWORD, 1, 0], [SWORD, 1, 0], [CLOTHES, 1, 0]])
    # on, from their own bag: nothing moves
    g = new()
    assert g.gear(6, 3, RING, 5)[0] == 0 and [RING, 1, 5] in g.bag(3) and g.bag(9) == new().bag(9) and MOVE not in [at for at, _ in g.calls]
    # on, from another companion's; one of the same is worn already
    g = new()
    g.fill(0, [[RING, 1, 5], [SWORD, 1, 0]])
    assert g.gear(6, 0)[0] == 0 and g.bag(0) == [[RING, 1, 5]] and [SWORD, 1, 1] in g.bag(3) and g.bag(9)[0] == [SWORD, 1, 0]
    # off
    g = new()
    assert g.gear(7, -1, SHIELD, 2)[0] == 0 and [SHIELD, 1, 0] in g.bag(3) and len(g.bag(3)) == 4 and g.bag(9) == new().bag(9)
    nothing = lambda g: None
    for more in (dict(bag=10), dict(index=4), dict(index=0xFFFFFFFF), dict(index=0), dict(place=0), dict(place=7), dict(name=0, index=2), dict(bag=3, index=0)): no(nothing, "gone", **more)
    no(nothing, "gone", (6,), bag=-1), no(nothing, "gone", (7,)), no(nothing, "gone", (7,), bag=-1, name=0, place=3), no(nothing, "gone", (5, 7), bag=-1, name=SHIELD, place=1)
    for who in (5, 6, 4, 8, 0xFFFFFFFF): no(nothing, "away", who=who)
    no(lambda g: g.may.discard(3), "cannot wear"), no(nothing, "cannot wear", place=4), no(nothing, "cannot wear", place=2)
    no(lambda g: setattr(g, "room", 0), "bag full")
    g = new()
    g.room = 0
    assert g.gear(6, 3, RING, 5)[0] == 0
    for name, place in ((SHIELD, 2), (CLOTHES, 4), (RING, 5)):
        g = new()
        g.b(g.challenges + 0x4A, 1), g.fill(9, [[name, 1, 0]])
        assert g.gear(6, name=name, place=place)[:2] == (5, WHY["no armour"])
    assert g.gear(6, 3, RING, 5)[:2] == (5, WHY["no armour"])
    g = new()
    g.b(g.challenges + 0x4A, 1)
    assert g.gear(6)[0] == 0
    g = new()
    g.works = False
    assert g.gear(6)[:2] == (5, WHY["no effect"]) and g.gear(7, -1, SHIELD, 2)[:2] == (5, WHY["no effect"]) and g.gear(6, 3, RING, 5)[:2] == (5, WHY["no effect"])
    no(lambda g: g.q(g.gi + 0x130, 0), "not loaded"), no(lambda g: g.b(g.members[0] + 0x650, 9), "not loaded"), no(lambda g: g.b(g.items + 0x759, 1), "busy")
    no(lambda g: g.q(g.vt + 0x438, MAIN + BATTLE_TICK), "battle"), no(lambda g: g.d(g.menus + 0x388, 1), "menu"), no(lambda g: setattr(g, "can_open", 0), "busy")


def skills():
    def no(change, why):
        for op in (8, 9):
            g = Game()
            change(g)
            assert g.ask(op) == (5, WHY[why]) and not [1 for at, _ in g.calls if at in (BUTTONS, OPEN, OPENED)]

    g = Game()
    start = g.new(0x140)
    g.q(g.gi + 0x1D0, start), g.b(start + 0x138, 1)
    done = lambda: [at for at, _ in g.calls if at in (BUTTONS, NAME, OPEN, OPENED, HIDE)]
    assert g.ask(8) == (0, 0) and not done() and g.u.mem_read(start + 0x138, 1)[0] == 1
    assert g.ask(9) == (0, 0) and done() == [BUTTONS, NAME, OPEN, OPENED] and g.u.mem_read(start + 0x138, 1)[0] == 0
    for _ in range(40): g.tick(); assert not done()  # while it is open
    assert g.ask(9) == (5, WHY["menu"])
    g.d(g.menus + 0x388, 0)
    for _ in range(5): g.tick(); assert not done()
    g.d(g.menus + 0x388, 1), g.tick(), g.d(g.menus + 0x388, 0)  # another one in between: counted anew
    beats = [(g.tick(), done())[1] for _ in range(40)]
    assert [b for b in beats if b] == [[HIDE]] and beats.index([HIDE]) == 10
    g = Game()
    g.opens = 0
    assert g.ask(9) == (5, WHY["no effect"]) and OPENED in done()
    no(lambda g: g.d(g.members[0] + 0xB4, 0), "no points")
    no(lambda g: (g.d(g.members[0] + 0xB4, 0), g.d(g.members[2] + 0xB4, 9), g.d(g.members[3] + 0xB4, 9)), "no points")  # (they are not there)
    no(lambda g: setattr(g, "menu_may", 0), "busy"), no(lambda g: g.q(g.menus + 0x248, 0), "busy"), no(lambda g: g.q(g.pc + 0x420, 0), "busy")
    no(lambda g: g.d(g.menus + 0x388, 1), "menu"), no(lambda g: g.q(g.vt + 0x438, MAIN + BATTLE_TICK), "battle"), no(lambda g: setattr(g, "can_open", 0), "busy")


def main():
    g = Game()
    g.tick(), g.tick()
    assert g.r32(BOX + 4) == 2 and not g.calls  # it beats, and asks nothing of the game unasked
    for flag in (0x5000, 0x5000 + 31, 0x5000 + 32, 0x5000 + 64): assert g.ask(1, flag) == (0, 0) and g.ask(2, flag) == (0, 0)
    g.tick()
    assert not g.calls  # a request is answered once
    assert g.ask(2, epoch=6)[0] == 3 and g.ask(0)[0] == 2 and g.ask(10)[0] == 2
    g.d(BOX, 0), g.tick()
    assert not g.calls
    refused(lambda g: g.q(g.vt + 0x438, MAIN + BATTLE_TICK), "battle")
    refused(lambda g: g.q(MAIN + INSTANCE, 0), "not loaded")
    refused(lambda g: g.d(g.gi + 0x50, 0), "not loaded")
    refused(lambda g: g.array(g.gi + 0x48, [g.new(0x80)]), "not loaded")  # somebody else's controller
    refused(lambda g: g.q(g.gi + 0x128, 0), "not loaded")
    refused(lambda g: g.q(g.gp + 0xA0, 0), "not loaded")
    refused(lambda g: setattr(g, "hud", 0), "not loaded")
    refused(lambda g: g.d(g.menus + 0x388, 1), "menu")
    for i in (0, 1, 10): refused(lambda g: g.b(g.cond + i * 0x70 + 0x1B, 1), "busy")
    refused(lambda g: setattr(g, "can_open", 0), "busy")
    refused(lambda g: g.b(g.cond + 15 * 0x70 + 0x1B, 1), "forbidden")
    refused(lambda g: setattr(g, "learned", 0), "not learned")
    refused(lambda g: g.b(g.members[1] + 0x75, 1), "not learned")  # no hero: the game's own check would read through null
    refused(lambda g: g.array(g.gp + 0xF0, []), "not learned")
    refused(lambda g: setattr(g, "has_table", False), "not loaded")
    refused(lambda g: g.q(g.gi + 0x108, 0), "not loaded")
    refused(lambda g: g.d(g.group + 0x34, 5), "not loaded")
    refused(lambda g: g.flags.update({0x5000: 0}), "not found")
    refused(lambda g: g.flags.update({0x5000: 2}), "closed")
    g = Game()
    assert g.ask(2, 0x4242) == (5, WHY["not found"]) and g.ask(2, 0) == (5, WHY["not found"])
    items()
    gear()
    skills()
    print("helper passed")


main()
