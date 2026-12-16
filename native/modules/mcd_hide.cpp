// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dock hider (see mcd_hide.h). Everything that writes game memory is in this file, and only HudHider::Store calls the host's
// write_memory. A grep of the module's sources for that name finds this one call (01006C100EC08000_test.cpp checks it).
#include "mcd_hide.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <cstring>

namespace McdHide {

namespace {

using McdUe::PlausiblePtr;

u32 Le32(const u8* p) {
    u32 v;
    std::memcpy(&v, p, 4);
    return v;
}
u64 Le64(const u8* p) {
    u64 v;
    std::memcpy(&v, p, 8);
    return v;
}

constexpr s64 kSeedBudgetUs = 700;              // one sample step of the seeded selection (a clock check before every node)
constexpr u64 kAnchorSettle = 12;               // samples (ticks) the anchors must stand still before the selection starts; the selection is validated in full as before
constexpr s64 kCensusBudgetUs = 300;            // one step of the background census (and at most 48 objects)
constexpr u64 kRescanEmpty = 600;               // samples (10 s) before another selection when no dock widget or no root was found: the seed is cheap now
constexpr std::size_t kLedgerMax = 64;
constexpr u64 kGcPersistTicks = 30; // an Unreachable mark seen this long (and still there) is a loss, not a collection
constexpr u64 kLogMax = 900;                    // lines of the hide report per session; the rest is dropped

std::string Hex(u64 v) {
    char b[24];
    std::snprintf(b, sizeof b, "0x%llX", static_cast<unsigned long long>(v));
    return b;
}
std::string Bytes(const u8* p, std::size_t n) {
    char b[16];
    std::string s;
    for (std::size_t i = 0; i < n; ++i) {
        std::snprintf(b, sizeof b, "%02X", p[i]);
        s += b;
    }
    return s;
}

bool IdentChar(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

// The value after `"key"` in a JSON text, as a slice. Strict and bounded; no escapes.
bool FindValue(const std::string& text, const char* key, std::size_t& at) {
    const std::string needle = std::string("\"") + key + "\"";
    const std::size_t p = text.find(needle);
    if (p == std::string::npos)
        return false;
    std::size_t q = text.find(':', p + needle.size());
    if (q == std::string::npos)
        return false;
    ++q;
    while (q < text.size() && (text[q] == ' ' || text[q] == '\t' || text[q] == '\n' || text[q] == '\r'))
        ++q;
    at = q;
    return q < text.size();
}

} // namespace

// ---- settings ---------------------------------------------------------------------------------------------------------------------
Config ParseConfig(const char* json) {
    Config cfg;
    if (!json)
        return cfg;
    const std::string text(json, strnlen(json, 1u << 20));
    std::size_t at = 0;
    if (FindValue(text, "mcd_hide_stage", at)) {
        // exactly one digit 0, 1 or 2 and then a character that ends a JSON number; anything else (a string, 1.5, 7, -1, 12) is stage 0
        const char c = text[at];
        const char next = at + 1 < text.size() ? text[at + 1] : ',';
        const bool ends = next == ',' || next == '}' || next == ' ' || next == '\n' || next == '\r' || next == '\t';
        if (c >= '0' && c <= '2' && ends) {
            cfg.stage = c - '0';
        } else {
            cfg.stage = 0;
            cfg.problem = "mcd_hide_stage is not 0, 1 or 2: using 0";
        }
    }
    if (FindValue(text, "mcd_hide_bg_class", at)) {
        std::string s;
        if (text[at] == '"') {
            std::size_t e = at + 1;
            while (e < text.size() && text[e] != '"' && s.size() <= 64) {
                s += text[e];
                ++e;
            }
            bool ok = e < text.size() && text[e] == '"' && !s.empty() && s.size() <= 64;
            for (const char c : s)
                ok = ok && IdentChar(c);
            if (ok)
                cfg.bg_class = s;
            else if (cfg.problem.empty())
                cfg.problem = "mcd_hide_bg_class is not a class name: using the default";
        } else if (cfg.problem.empty()) {
            cfg.problem = "mcd_hide_bg_class is not a class name: using the default";
        }
    }
    if (FindValue(text, "mcd_hide_neutral", at) && text[at] == '[') {
        const std::size_t end = text.find(']', at);
        std::size_t p = at;
        while (end != std::string::npos && cfg.neutral.size() < 32) {
            const std::size_t a = text.find('"', p + 1);
            if (a == std::string::npos || a > end)
                break;
            const std::size_t b = text.find('"', a + 1);
            if (b == std::string::npos || b > end)
                break;
            const std::string s = text.substr(a + 1, b - a - 1);
            bool ok = !s.empty() && s.size() <= 64;
            for (const char c : s)
                ok = ok && IdentChar(c);
            if (ok)
                cfg.neutral.push_back(s);
            p = b;
        }
    }
    return cfg;
}

// ---- pure root selection ----------------------------------------------------------------------------------------------------------
bool IsContainerClass(const std::string& name) { return name.rfind(kContainerPrefix, 0) == 0; }

// Classes the log on the device showed under UMG_PlayerHUD_C / UMG_PlayerUIRoot_C and NOT under UMG_Hotbar_Solo_C (the Solo list was complete up to "UMG_Ho" and the
// other lists are alphabetical): the whole-HUD widgets themselves, damage numbers, the navigation bar, context prompts, the adventure hub, armor notifications,
// 9-slice windows, request timers, affector info.
bool IsVetoClass(const std::string& name) {
    static const char* const kVeto[] = {"UMG_PlayerHUD",     "UMG_PlayerUIRoot",   "BP_Damage_Pop",       "ContextSensitive", "NavigationBar",  "NavigationButton",
                                        "UMG_AdventureHub",  "UMG_ArmorProperty",  "UMG_9Slice",          "UMG_AcceptRequestTimer", "UMG_AffectorInfo"};
    for (const char* v : kVeto)
        if (name.rfind(v, 0) == 0)
            return true;
    return false;
}

Selection SelectRoots(const std::vector<Obj>& objs, const ClassTable& classes, const std::vector<u64>& anchors) {
    Selection sel;
    // address -> index, sorted (no hashing, no per-node allocation)
    std::vector<std::pair<u64, u32>> by;
    by.reserve(objs.size());
    for (u32 i = 0; i < objs.size(); ++i)
        by.emplace_back(objs[i].addr, i);
    std::sort(by.begin(), by.end());
    const auto find = [&](u64 addr) -> const Obj* {
        const auto it = std::lower_bound(by.begin(), by.end(), std::make_pair(addr, u32{0}));
        return it != by.end() && it->first == addr ? &objs[it->second] : nullptr;
    };
    const auto facts = [&](const Obj& o) -> const ClassFacts* {
        const auto it = classes.find(o.cls);
        return it == classes.end() ? nullptr : &it->second;
    };
    // children by outer
    std::vector<std::pair<u64, u32>> kids;
    kids.reserve(objs.size());
    for (u32 i = 0; i < objs.size(); ++i)
        if (UpOf(objs[i]))
            kids.emplace_back(UpOf(objs[i]), i);
    std::sort(kids.begin(), kids.end());

    // UserWidget ancestors (nearest first) of an object through its outer chain, the object itself first when it is a UserWidget.
    // Bounded by kMaxUp and by a visited set: a cyclic or absurdly deep outer chain ends the walk.
    const auto chain_of = [&](const Obj& o) {
        std::vector<u64> out;
        std::unordered_set<u64> seen;
        const Obj* cur = &o;
        for (int i = 0; cur && i < kMaxUp; ++i) {
            if (!seen.insert(cur->addr).second)
                break;
            const ClassFacts* f = facts(*cur);
            if (f && f->user)
                out.push_back(cur->addr);
            cur = UpOf(*cur) ? find(UpOf(*cur)) : nullptr;
        }
        return out;
    };
    // the highest node of an up-chain (any class): the widget a viewport holds, one per screen the game keeps
    const auto top_of = [&](const Obj& o) {
        std::unordered_set<u64> seen;
        const Obj* cur = &o;
        for (int i = 0; i < kMaxUp; ++i) {
            if (!seen.insert(cur->addr).second)
                break;
            const Obj* up = UpOf(*cur) ? find(UpOf(*cur)) : nullptr;
            if (!up)
                break;
            cur = up;
        }
        return cur->addr;
    };

    // the hotbar container of the anchors' own chain (see the header). Only live anchors count.
    u64 container = 0;
    std::string container_refusal;
    {
        std::vector<u64> found;
        bool missing = false, any = false;
        for (const u64 a : anchors) {
            const Obj* ao = a ? find(a) : nullptr;
            if (!ao || !ao->live)
                continue;
            any = true;
            u64 best = 0;
            for (const u64 u : chain_of(*ao)) {
                const Obj* uo = find(u);
                const ClassFacts* uf = uo ? facts(*uo) : nullptr;
                if (!uf)
                    continue;
                if (IsVetoClass(uf->name))
                    break;
                if (IsContainerClass(uf->name))
                    best = u;
            }
            if (best)
                found.push_back(best);
            else
                missing = true;
        }
        if (any && !missing && !found.empty()) {
            if (std::all_of(found.begin(), found.end(), [&](u64 x) { return x == found[0]; }))
                container = found[0];
            else
                container_refusal = "the anchors name different hotbar containers";
        }
        if (container) { // nothing that is clearly not the dock may sit under it
            std::map<std::string, int> vetoed;
            std::unordered_set<u64> seen{container};
            std::vector<u64> stack{container};
            while (!stack.empty()) {
                const u64 at = stack.back();
                stack.pop_back();
                const auto range = std::equal_range(kids.begin(), kids.end(), std::make_pair(at, u32{0}),
                                                    [](const std::pair<u64, u32>& a, const std::pair<u64, u32>& b) { return a.first < b.first; });
                for (auto it = range.first; it != range.second; ++it) {
                    const Obj& w = objs[it->second];
                    if (!seen.insert(w.addr).second)
                        continue;
                    const ClassFacts* wf = facts(w);
                    if (wf && wf->user && w.live && IsVetoClass(wf->name))
                        ++vetoed[wf->name];
                    stack.push_back(w.addr);
                }
            }
            if (!vetoed.empty()) {
                container_refusal = "the hotbar container " + Hex(container) + " holds widgets that are not the dock:";
                for (const auto& kv : vetoed)
                    container_refusal += " " + kv.first + " x" + std::to_string(kv.second);
                container = 0;
            }
        }
    }
    const auto under_container = [&](const Obj& o) {
        const std::vector<u64> ch = chain_of(o);
        return std::find(ch.begin(), ch.end(), container) != ch.end();
    };
    std::vector<const Obj*> dock;
    for (const Obj& o : objs) {
        const ClassFacts* f = facts(o);
        if (f && f->dock && f->widget) {
            ++sel.dock_all;
            if (!o.live)
                continue; // a copy the game keeps without a Slate widget (another screen, not built, being torn down): it draws nothing
            if (container && !under_container(o))
                continue; // another player's hotbar or a stale copy: not on the live anchors' own chain, not in the plan
            dock.push_back(&o);
            sel.dock.push_back(o.addr);
            const u64 t = top_of(o);
            if (std::find(sel.tops.begin(), sel.tops.end(), t) == sel.tops.end())
                sel.tops.push_back(t);
        }
    }
    sel.groups = static_cast<int>(sel.tops.size());
    if (dock.empty()) {
        sel.reason = "no live dock widget";
        return sel;
    }
    const int total = static_cast<int>(dock.size());
    std::vector<std::vector<u64>> chains;
    chains.reserve(dock.size());
    std::unordered_map<u64, int> covers;
    std::vector<u64> order; // candidates in first-seen order
    for (const Obj* d : dock) {
        chains.push_back(chain_of(*d));
        for (const u64 c : chains.back())
            if (covers[c]++ == 0)
                order.push_back(c);
    }

    // one downward walk per candidate: the subtree counts, the foreign UserWidgets and what is held outside the dock widgets
    std::unordered_map<u64, Candidate> info;
    for (const u64 c : order) {
        const Obj* co = find(c);
        Candidate cand;
        cand.addr = c;
        cand.covers = covers[c];
        cand.total = total;
        const ClassFacts* cf = co ? facts(*co) : nullptr;
        cand.cls = cf ? cf->name : std::string{};
        std::map<std::string, int> foreign;
        std::unordered_set<u64> seen{c};
        struct Frame {
            u64 addr;
            bool dock_on_path;
            int depth;
        };
        std::vector<Frame> stack;
        stack.push_back({c, cf && cf->dock, 0});
        while (!stack.empty()) {
            const Frame fr = stack.back();
            stack.pop_back();
            const auto range = std::equal_range(kids.begin(), kids.end(), std::make_pair(fr.addr, u32{0}),
                                                [](const std::pair<u64, u32>& a, const std::pair<u64, u32>& b) { return a.first < b.first; });
            for (auto it = range.first; it != range.second; ++it) {
                const Obj& w = objs[it->second];
                if (!seen.insert(w.addr).second || fr.depth + 1 > kMaxUp)
                    continue;
                const ClassFacts* wf = facts(w);
                const bool dock_here = fr.dock_on_path || (wf && wf->dock);
                if (wf && wf->widget) {
                    ++cand.subtree;
                    if (dock_here)
                        ++cand.under_dock;
                    else if (cand.direct.size() < 24)
                        cand.direct.push_back(w.addr);
                    if (wf->user && !wf->dock && !wf->neutral && !dock_here && w.live)
                        ++foreign[wf->name];
                }
                stack.push_back({w.addr, dock_here, fr.depth + 1});
            }
        }
        for (const auto& kv : foreign)
            cand.foreign.emplace_back(kv.first, kv.second);
        cand.sound = cand.foreign.empty();
        info.emplace(c, std::move(cand));
    }

    // the lowest common ancestor: the first node of the first dock widget's chain that covers every dock widget
    u64 lca = 0;
    for (const u64 c : chains[0])
        if (covers[c] == total) {
            lca = c;
            break;
        }
    if (lca && info[lca].sound) {
        sel.mode = 1;
        sel.roots.push_back(lca);
        sel.reason = "one root: the lowest common UserWidget ancestor, no foreign UserWidget below it";
    } else {
        // per group: for each dock widget, the highest node of its chain below the first node that holds a foreign UserWidget
        for (const auto& chain : chains) {
            u64 best = 0;
            for (const u64 c : chain) {
                if (!info[c].sound)
                    break;
                best = c;
            }
            if (best && std::find(sel.roots.begin(), sel.roots.end(), best) == sel.roots.end())
                sel.roots.push_back(best);
        }
        if (sel.roots.empty()) {
            sel.mode = 0;
            sel.reason = lca ? "no sound root: the common ancestor holds foreign UserWidgets and no group is sound"
                             : "no sound root: the dock widgets share no UserWidget ancestor and no group is sound";
        } else {
            sel.mode = 2;
            sel.reason = lca ? "per-group fallback: the common ancestor holds foreign UserWidgets"
                             : "per-group fallback: the dock widgets share no UserWidget ancestor";
        }
    }
    if (container) {
        sel.mode = 1;
        sel.by_container = true;
        sel.roots.assign(1, container);
        sel.tops.assign(1, container);
        sel.groups = 1;
        sel.reason = "one root: the hotbar container (" + std::string(kContainerPrefix) + "*) on the live anchors' own chain";
    } else if (!container_refusal.empty()) {
        sel.mode = 0;
        sel.roots.clear();
        sel.reason = "no root: " + container_refusal;
    }
    // dock widgets no root covers
    for (std::size_t i = 0; i < dock.size(); ++i) {
        bool covered = false;
        for (const u64 r : sel.roots)
            covered = covered || std::find(chains[i].begin(), chains[i].end(), r) != chains[i].end();
        if (!covered)
            sel.uncovered.push_back(dock[i]->addr);
    }
    // verdicts, in first-seen order (the first dock widget's own chain first)
    for (const u64 c : order) {
        Candidate& cand = info[c];
        const bool root = std::find(sel.roots.begin(), sel.roots.end(), c) != sel.roots.end();
        std::string fs;
        for (const auto& kv : cand.foreign)
            fs += (fs.empty() ? "" : ", ") + kv.first + " x" + std::to_string(kv.second);
        if (root && sel.by_container)
            cand.verdict = "ACCEPTED: the hotbar container of the live anchors' own chain (its foreign-looking UserWidgets are dock parts)";
        else if (root && sel.mode == 1)
            cand.verdict = "ACCEPTED: lowest common UserWidget ancestor of all " + std::to_string(total) + " dock widgets, no foreign UserWidget below it";
        else if (root)
            cand.verdict = "ACCEPTED as a group root (covers " + std::to_string(cand.covers) + " of " + std::to_string(total) + ")";
        else if (!cand.sound)
            cand.verdict = "REJECTED: foreign UserWidgets below it: " + fs;
        else if (cand.covers < total)
            cand.verdict = "not chosen: sound but covers only " + std::to_string(cand.covers) + " of " + std::to_string(total) + " dock widgets";
        else
            cand.verdict = "not chosen: sound, but above the lowest common ancestor";
        sel.candidates.push_back(cand);
    }
    return sel;
}

// ---- the hider: reads -----------------------------------------------------------------------------------------------------------------
HudHider::HudHider(McdUe::Reflection& ue, const EdenDsmodHostApi& host, Config cfg) : ue_(ue), host_(host), cfg_(std::move(cfg)) {
    reason_ = cfg_.stage == 0 ? "log only stage" : "starting";
}

bool HudHider::InMain(u64 p) const { return host_.main_size != 0 && p >= host_.main_base && p - host_.main_base < host_.main_size; }

// A pointer the hider is willing to read through: plausible and mapped (n bytes) as the host sees it. It is NOT limited to the guest's SetHeapSize
// range: through an earlier version it was, and every UE object was refused ("pointer ... not in range"), because UE allocates from the host's own allocator
// (scudo), which that range does not cover. What keeps a write honest is not where the pointer lies but how it was reached: a store goes only to an
// address Revalidate has just derived from a validated object chain (object array item, class, outer, serial) and granted (see Grant, Store).
bool HudHider::InRange(u64 p, std::size_t n) const {
    return PlausiblePtr(p) && host_.is_mapped && host_.is_mapped(host_.userdata, p, n);
}

// The grant: Revalidate calls it as its last step, with the field it has just proven reachable. Store refuses any other address.
bool HudHider::Grant(u64 addr, u8 size) {
    // a byte field (UWidget +0xb7) is not 8-aligned: the 8-byte word that holds it must be plausible and mapped, and the field must lie inside that word
    if (size == 0 || (addr & 7) + size > 8 || !InRange(addr & ~u64{7}, 8))
        return false;
    grant_addr_ = addr;
    grant_size_ = size;
    return true;
}

bool HudHider::ItemInfo(s32 index, u64 object, u32& flags, u32& serial) {
    namespace O = McdUe::Off;
    if (index < 0 || index >= ue_.ObjectCount())
        return false;
    const u64 item_at = ue_.ItemAddress(index);
    if (!item_at)
        return false;
    u8 item[O::ItemSize];
    if (!ue_.Read(item_at, item, sizeof item) || Le64(item) != object)
        return false;
    flags = Le32(item + 8);
    serial = Le32(item + 0x10);
    return true;
}

// A live object: plausible and mapped, header consistent with the object array, not a template, not being destroyed, not unreachable.
// the static analysis ("live instance test"), plus RF_ArchetypeObject (0x20), so a widget template is never written.
bool HudHider::ReadLive(u64 object, Live& out, std::string& why) {
    namespace S = McdUe::Static;
    out = {};
    destroyed_ = false;
    gone_ = false;
    if (!InRange(object, McdUe::Off::ObjSize)) {
        why = "pointer " + Hex(object) + " not in range";
        return false;
    }
    McdUe::ObjectHeader h;
    if (!ue_.ReadHeader(object, h) || !PlausiblePtr(h.cls) || !ue_.VerifyObject(object)) {
        why = "object " + Hex(object) + " is not a registered object";
        gone_ = true; // the address holds no object any more (freed at a level end): Store ends the plan quietly instead of counting a failure
        return false;
    }
    if (!ItemInfo(h.index, object, out.item_flags, out.serial)) {
        why = "object " + Hex(object) + " has no object array item";
        return false;
    }
    out.index = static_cast<u32>(h.index);
    out.flags = h.flags;
    out.cls = h.cls;
    out.outer = h.outer;
    if ((h.flags & (S::kObjClassDefault | 0x20u | S::kObjBeginDestroyed | S::kObjFinishDestroyed)) != 0) {
        why = "object " + Hex(object) + " flags " + Hex(h.flags) + " (template or being destroyed)";
        destroyed_ = (h.flags & (S::kObjBeginDestroyed | S::kObjFinishDestroyed)) != 0 && (h.flags & (S::kObjClassDefault | 0x20u)) == 0;
        return false;
    }
    if ((out.item_flags & (S::kItemUnreachable | S::kItemPendingKill)) != 0) {
        out.gc_mark = (out.item_flags & S::kItemPendingKill) == 0; // PendingKill is a real loss; Unreachable alone may be the collector's mark phase
        why = "object " + Hex(object) + " is unreachable or pending kill (item flags " + Hex(out.item_flags) + ")";
        return false;
    }
    if (object == gc_obj_) {
        Log("the garbage collector mark on " + Hex(object) + " is gone after " + std::to_string(ticks_ - gc_first_) + " tick(s)");
        gc_obj_ = 0;
    }
    out.cls_name = ue_.ClassName(object);
    if (out.cls_name.empty()) {
        why = "object " + Hex(object) + " has no class name";
        return false;
    }
    return true;
}

// UE 4.22 marks every object Unreachable at the start of a collection and clears the flag on those it reaches; a read during the pause sees the mark on a
// live object (the failure came with a 60.6 ms frame). Seen for fewer than kGcPersistTicks ticks it is waited out: no failure, no store. PendingKill, or a mark that stays,
// is a real loss.
bool HudHider::ReadLiveR(u64 object, Live& out, std::string& why, bool& defer) {
    if (ReadLive(object, out, why))
        return true;
    if (!out.gc_mark)
        return false;
    if (gc_obj_ != object) {
        gc_obj_ = object;
        gc_first_ = ticks_;
        Log("garbage collector mark seen on " + Hex(object) + " (item flags " + Hex(out.item_flags) + "): waiting, nothing is stored");
    }
    if (ticks_ - gc_first_ >= kGcPersistTicks) {
        why += ", for " + std::to_string(ticks_ - gc_first_) + " ticks";
        return false;
    }
    ++stats_.gc_marks;
    defer = true;
    why = "garbage collector mark on " + Hex(object);
    return false;
}

// both visibility fields of a widget root, read only (the report and the checks).
bool HudHider::ReadVis(u64 uw, u64 sw, VisRead& out) {
    out = {};
    out.ok_u = uw && ue_.Read(uw + Lay::WidgetVisibility, &out.uvis, 1);
    if (!sw)
        return out.ok_u;
    u8 b[2] = {0xff, 0xff};
    out.ok_s = ue_.Read(sw + Lay::SlateVis, b, 2) && ue_.Get(sw + Lay::SlateVisGetter, out.getter) && ue_.Get(sw + Lay::SlateVisGetterSize, out.gsize);
    out.svis = b[0];
    out.sset = b[1];
    ue_.Get(sw + Lay::SlateCache, out.cache);
    ue_.Get(sw + Lay::SlateCache + 8, out.cache_ctl);
    return out.ok_u && out.ok_s;
}

// The Slate side of a store's validation: a known EVisibility byte, bIsSet 0 or 1, and NO getter bound (a bound getter would overwrite what we store on the next read).
bool HudHider::ReadVisSlate(u64 sw, Facts& f, std::string& why) {
    VisRead v;
    ReadVis(0, sw, v);
    if (!v.ok_s) {
        why = "the slate visibility at " + Hex(sw + Lay::SlateVis) + " is unreadable";
        return false;
    }
    f.svis = v.svis;
    f.sset = v.sset;
    f.getter = v.getter;
    f.gsize = v.gsize;
    if (!Lay::EvKnown(v.svis) || v.sset > 1) {
        why = "the slate visibility at " + Hex(sw + Lay::SlateVis) + " reads " + Hex(v.svis) + "/" + Hex(v.sset) + ", not an EVisibility value";
        return false;
    }
    return true;
}

// 0 ok, 1 no live slate widget (not a fault), 2 a pointer or the vtable is not plausible (a fault)
int HudHider::ResolveSlateCode(u64 uw, SlateRef& out, std::string& why) {
    out = {};
    u64 gc = 0, gcc = 0, my = 0, myc = 0;
    if (!ue_.ReadPtr(uw + Lay::WidgetMyGc, gc) || !ue_.ReadPtr(uw + Lay::WidgetMyGcCtl, gcc) || !ue_.ReadPtr(uw + Lay::WidgetMy, my) ||
        !ue_.ReadPtr(uw + Lay::WidgetMyCtl, myc)) {
        why = "slate pointers of " + Hex(uw) + " unreadable";
        return 2;
    }
    const auto strong = [&](u64 ctl, s32& n) {
        return ctl != 0 && InRange(ctl, 16) && ue_.Get(ctl + Lay::CtlStrong, n) && n >= 1 && n <= 0x100000;
    };
    s32 n = 0;
    if (gc && strong(gcc, n)) {
        out = {gc, gcc, 1, n};
    } else if (my && strong(myc, n)) {
        out = {my, myc, 2, n};
    } else {
        why = "no slate widget with a strong count on " + Hex(uw);
        return 1;
    }
    u64 vt = 0;
    if (!InRange(out.sw, Lay::SlateVisGetterSize + 4) || !ue_.ReadPtr(out.sw, vt) || vt == 0 || !InMain(vt)) {
        why = "slate widget " + Hex(out.sw) + " has no plausible vtable (" + Hex(vt) + ")";
        return 2;
    }
    return 0;
}
bool HudHider::ResolveSlate(u64 uw, SlateRef& out, std::string& why) { return ResolveSlateCode(uw, out, why) == 0; }


// By-name layout checks, once: where the class index knows a property, it must sit where the static analysis says; a difference means the
// disassembled offset is not what this build uses and nothing is written.
bool HudHider::LayoutOk() {
    if (layout_checked_)
        return layout_ok_;
    if (!ue_.IndexDone())
        return false; // not decided yet: no store before the class index exists
    layout_checked_ = true;
    layout_ok_ = true;
    const auto check = [&](const char* cls, const char* prop, const char* type, u64 want, u64& use) {
        use = want;
        const auto info = ue_.FindPropertyInfo(cls, prop);
        if (!info)
            return; // not in the class index: the disassembled value stands (logged)
        if (info->type != type || info->offset != want) {
            layout_ok_ = false;
            layout_note_ = std::string(cls) + "." + prop + " is " + info->type + " at " + Hex(info->offset) + ", not " + type + " at " + Hex(want);
        }
        use = info->offset;
    };
    // the field written is Widget.Visibility (+0xb7); the class index must not place it elsewhere (its type name is not checked: an enum property is a ByteProperty in 4.22)
    if (const auto v = ue_.FindPropertyInfo("Widget", "Visibility"))
        if (v->offset != Lay::WidgetVisibility) {
            layout_ok_ = false;
            layout_note_ = std::string("Widget.Visibility is at ") + Hex(v->offset) + ", not " + Hex(Lay::WidgetVisibility);
        }
    check("PlayerController", "MyHUD", "ObjectProperty", Lay::ControllerMyHud, myhud_off_);
    slot_off_ = Lay::WidgetSlot;
    parent_off_ = Lay::PanelSlotParent;
    if (const auto s = ue_.FindPropertyInfo("Widget", "Slot"))
        slot_off_ = s->offset;
    if (const auto p = ue_.FindPropertyInfo("PanelSlot", "Parent"))
        parent_off_ = p->offset;
    if (!layout_ok_)
        Log("layout mismatch, no store will be made: " + layout_note_);
    return layout_ok_;
}

bool HudHider::ReadWorld(u64 controller, u64& hud, u64& bg) {
    hud = bg = 0;
    if (!controller || !ue_.ReadPtr(controller + (myhud_off_ ? myhud_off_ : Lay::ControllerMyHud), hud) || !hud)
        return false;
    return ue_.ReadPtr(hud + Lay::HudBackground, bg) && bg != 0;
}

// ---- the hider: the one write path ----------------------------------------------------------------------------------------------------
bool HudHider::StaticGate(Op op, Kind kind, std::string& why) const {
    if (!host_.write_memory || (host_.capabilities & EDEN_DSMOD_CAP_WRITE_MEMORY) == 0) {
        why = "the host gives no write access";
        return false;
    }
    if (!McdUe::BuildIdMatches(host_.build_id, sizeof host_.build_id)) {
        why = "build id mismatch";
        return false;
    }
    if (kind == Kind::Plate ? !PlateStage() : !RootsStage()) {
        why = "stage " + std::to_string(cfg_.stage) + " does not write this field";
        return false;
    }
    if (op == Op::Hide) {
        if (killed_) {
            why = "killed";
            return false;
        }
        if (!gate_open_) {
            why = "the conditions are not met";
            return false;
        }
    }
    return true;
}

void HudHider::Fail(const std::string& why, const char* what) {
    ++stats_.validation_failures;
    Log(std::string("VALIDATION FAILED (") + what + "): " + why + " [failure " + std::to_string(stats_.validation_failures) + " of 2]");
    last_fail_ = why;
    rescan_ = true;
    next_scan_ = last_sample_ + 120;
    if (stats_.validation_failures >= 2)
        KillSwitch("two validation failures, last: " + why);
}

void HudHider::KillSwitch(const std::string& why) {
    if (killed_)
        return;
    killed_ = true;
    kill_reason_ = why;
    Log("KILL SWITCH: " + why + "; nothing more is hidden this session, remembered fields are restored");
}

// Re-reads everything the store depends on. False with `why`; `defer` marks a state that is not a fault (nothing to write yet).
bool HudHider::Revalidate(Cell& c, std::string& why, bool& defer, Facts& f) {
    defer = false;
    f = {};
    replaced_ = false;
    if (!LayoutOk()) {
        why = layout_ok_ || !layout_checked_ ? std::string("class index not ready") : layout_note_;
        defer = !layout_checked_;
        return false;
    }
    Live lo;
    if (c.kind == Kind::Plate) {
        if (world_.hud != c.owner || world_.bg != c.aux) {
            why = "the world changed under the plate";
            defer = true;
            return false;
        }
        u64 hud2 = 0, bg2 = 0;
        if (!ReadWorld(world_.controller, hud2, bg2) || hud2 != c.owner || bg2 != c.aux) {
            why = "the controller no longer points at the remembered HUD and plate";
            return false;
        }
        if (!ReadLiveR(c.owner, lo, why, defer) || !ue_.InstanceIsA(c.owner, "DungeonHUD")) {
            if (why.empty())
                why = "the HUD object is not a DungeonHUD";
            return false;
        }
        if (c.owner_serial && (lo.serial != c.owner_serial || lo.index != c.owner_index)) {
            why = "the HUD object was replaced (serial changed)";
            replaced_ = true;
            return false;
        }
        c.owner_index = lo.index;
        c.owner_serial = lo.serial;
        Live lb;
        if (!ReadLiveR(c.aux, lb, why, defer))
            return false;
        if (!ue_.InstanceIsA(c.aux, cfg_.bg_class)) {
            why = "the plate object is a " + lb.cls_name + ", not a " + cfg_.bg_class;
            return false;
        }
        if (lb.outer != c.owner) {
            why = "the plate object is not owned by the HUD";
            return false;
        }
        if (c.aux_serial && (lb.serial != c.aux_serial || lb.index != c.aux_index)) {
            why = "the plate object was replaced (serial changed)";
            replaced_ = true;
            return false;
        }
        c.aux_index = lb.index;
        c.aux_serial = lb.serial;
        u32 size = 0;
        if (!ue_.Get(lb.cls + McdUe::Off::StructSize, size) || size < Lay::BgMinClassSize) {
            why = "the plate class is smaller than the visible byte";
            return false;
        }
        f.addr = c.aux + Lay::BgVisible;
        if (c.addr != f.addr) {
            why = "the plate field address changed";
            return false;
        }
        if (!InRange(f.addr & ~u64{7}, 8) || !ue_.Read(f.addr, &f.plate, 1) || f.plate > 1) {
            why = "the plate byte is not 0 or 1";
            return false;
        }
        if (!Grant(f.addr, 1)) {
            why = "the plate field " + Hex(f.addr) + " is not mapped";
            return false;
        }
        return true;
    }
    // a widget (UObj, Slate)
    if (!ReadLiveR(c.owner, lo, why, defer))
        return false;
    if (!ue_.InstanceIsA(c.owner, "Widget") || (!c.cls.empty() && lo.cls_name != c.cls)) {
        why = "the object at " + Hex(c.owner) + " is a " + lo.cls_name + ", not the remembered " + c.cls;
        return false;
    }
    if (c.owner_serial && (lo.serial != c.owner_serial || lo.index != c.owner_index)) {
        why = "the widget was replaced (serial changed)";
        replaced_ = true;
        return false;
    }
    c.owner_index = lo.index;
    c.owner_serial = lo.serial;
    u32 size = 0;
    if (!ue_.Get(lo.cls + McdUe::Off::StructSize, size) || size < Lay::WidgetMinClassSize) {
        why = "the widget class is smaller than the visibility byte";
        return false;
    }
    if (!ue_.Read(c.owner + Lay::WidgetVisibility, &f.uvis, 1) || f.uvis > 4) {
        why = "the widget visibility byte at " + Hex(c.owner + Lay::WidgetVisibility) + " is not 0..4";
        return false;
    }
    if (c.kind == Kind::UObj) {
        f.addr = c.owner + Lay::WidgetVisibility;
        if (c.addr != f.addr) {
            why = "the widget field address changed";
            return false;
        }
    }
    SlateRef s;
    const int sc = ResolveSlateCode(c.owner, s, why);
    if (sc != 0) {
        defer = sc == 1;
        return false;
    }
    if (!ReadVisSlate(s.sw, f, why))
        return false;
    if (f.getter != 0 || f.gsize != 0) { // a bound getter would put its own value back on every read: nothing is written, and it is not a fault
        defer = true;
        why = "the slate visibility of " + Hex(s.sw) + " is bound to a getter (" + Hex(f.getter) + ", size " + std::to_string(f.gsize) + ")";
        return false;
    }
    if (c.kind == Kind::Slate) {
        f.addr = s.sw + Lay::SlateVis;
        if (c.addr != f.addr) {
            why = "the slate widget changed";
            return false;
        }
    }
    if (!Grant(f.addr, c.size)) {
        why = "the visibility field " + Hex(f.addr) + " is not mapped";
        return false;
    }
    return true;
}

static const char* FieldName(int kind) { return kind == 0 ? "W3 plate byte" : kind == 1 ? "W2 widget visibility" : "W1 slate visibility"; }

// the full-validation period of a field. Different periods per field kind, so the three fields do not all fall due on the same tick (a tick that validated
// two or three fields at once cost 3 to 5 times a tick that validated one).
bool HudHider::CheapEligible(const Cell& c) const {
    return c.have && (c.applied || c.kind == Kind::Plate) && c.at_ours && c.full_tick != 0 && ticks_ - c.full_tick < CheapPeriod(c) && !killed_ && gate_open_;
}

u64 HudHider::CheapPeriod(const Cell& c) { return c.kind == Kind::UObj ? kCheapTicks : c.kind == Kind::Slate ? kCheapTicks + 3 : kCheapTicks + 9; }

// the short plain words the second screen shows for a wait (the detail stays in the log and the diagnostics line).
static std::string PlainWait(const std::string& note) {
    const auto has = [&](const char* s) { return note.find(s) != std::string::npos; };
    if (has("garbage collector"))
        return "the game is cleaning up";
    if (has("getter"))
        return "the game controls the dock itself";
    if (has("differ"))
        return "the game values do not agree yet";
    if (has("destroyed"))
        return "a new level is loading";
    if (has("changed the value"))
        return "the game changed the dock itself";
    return "the game is not ready";
}

// THE store. The only caller of the host's write_memory in the module. Order: static gates, a fresh validation of everything the field
// hangs on, the value rules (original or our own value only), the store of exactly the field's size, a read back.
HudHider::Res HudHider::Store(Op op, Cell& c) {
    // between full validations a hidden field is only read (no write on this path): about every kCheapTicks-th tick re-validates everything (a full
    // validation of every field on every sample cost 8.5 to 9.6 ms against a 500 us budget). A field that no longer reads our value falls through to the full path.
    if (op == Op::Hide && CheapEligible(c)) {
        u8 cur0[4] = {};
        if (ue_.Read(c.addr, cur0, c.size)) {
            if (c.kind == Kind::Plate)
                plate_seen_ = cur0[0];
            if (std::memcmp(cur0, c.ours, c.size) == 0) {
                ++stats_.cheap_checks;
                return Res::NoChange;
            }
        }
        // the plate reads something else (the game set it: a pause, the map or the inventory closed): the store needs a fresh world; it is read now if this tick did not
        if (c.kind == Kind::Plate && world_tick_ != ticks_) {
            world_stale_ = true;
            return Res::NoChange;
        }
    }
    std::string why;
    if (!StaticGate(op, c.kind, why)) {
        ++stats_.refused;
        return Res::Refused;
    }
    if (op == Op::Unhide && !(c.have && c.applied))
        return Res::NoChange;
    bool defer = false;
    Facts f;
    grant_addr_ = 0;
    grant_size_ = 0;
    if (!Revalidate(c, why, defer, f)) {
        if (defer) {
            ++stats_.deferred;
            wait_note_ = why;
            return Res::Deferred;
        }
        if (c.kind != Kind::Plate && destroyed_) { // the widget is being destroyed (a level change): the plan ends normally, no failure
            destroyed_ = false;
            DropLedger(c.addr);
            ++stats_.ended;
            plan_end_ = op == Op::Hide;
            wait_note_ = "the root widget was destroyed";
            Log("root widget " + Hex(c.owner) + " is being destroyed (level change): its plan ends, nothing to restore (" + why + ")");
            c = Cell{};
            return Res::Skipped;
        }
        // a target that is no longer a registered object is a level ending (the game frees its widgets before the module's chain read sees the pawn go; the
        // order depends on the sample phase). Nothing is written to it (Revalidate already refused), the plan ends as a normal event and the new level is planned afresh. It does
        // not count toward the two-failure switch. Real surprises keep counting: a live object of the wrong class or a foreign value is a different reason, and so is a
        // world that loses more than kGoneBudget targets without ever changing.
        if (op == Op::Hide && gone_ && (c.have || c.applied) && gone_in_world_ < kGoneBudget) { // only a target we had bound and read before: a never-validated garbage pointer is still a failure
            gone_ = false;
            ++gone_in_world_;
            ++stats_.ended;
            DropLedger(c.addr);
            Log("hide target " + Hex(c.owner ? c.owner : c.addr) + " is gone (level ending): its plan ends, nothing written, no failure counted (" + why + ")");
            if (c.kind != Kind::Plate)
                plan_end_ = true;
            c = Cell{};
            return Res::Skipped;
        }
        gone_ = false;
        if (op == Op::Hide) {
            const bool replaced = replaced_;
            replaced_ = false;
            Fail(why, c.kind == Kind::Plate ? "plate" : c.kind == Kind::UObj ? "widget" : "slate");
            if (replaced) { // the object at this address is a new one: forget the old cell without a write, bind again next time
                RememberLedger(c);
                c = Cell{};
            }
            return Res::Failed;
        }
        // restoring a field whose owner is gone or was replaced: nothing is written (a dead widget has no pixels)
        ++stats_.restore_skipped;
        Log("restore skipped, nothing written: " + why);
        if (c.have && c.applied)
            RememberLedger(c); // the same object seen again is put back to its true original, not taken for an original that is our value
        else
            DropLedger(c.addr);
        c = Cell{};
        return Res::Skipped;
    }
    c.full_tick = ticks_;
    u8 cur[4] = {};
    if (!ue_.Read(c.addr, cur, c.size)) {
        if (op == Op::Hide) {
            Fail("the field " + Hex(c.addr) + " is unreadable", "read");
            return Res::Failed;
        }
        ++stats_.restore_skipped;
        c = Cell{};
        return Res::Skipped;
    }
    if (c.kind == Kind::Plate)
        plate_seen_ = cur[0];
    if (c.kind == Kind::Plate) {
        // the byte is set by the game's own Blueprint on events (SetHotbarBackgroundVisibility 0x1008960, called from its exec thunk 0x14c43c0): 1 while the dock is drawn, 0 on the map
        // screen, in cutscenes, on the death screen and in the pause menu. So there is no "original" to remember: while hiding, a 1 is put back to 0 whenever the game sets it (a normal event);
        // on a restore the byte becomes what the game wants NOW: 1 when the dock is being drawn (DockDrawn), else it stays 0.
        if (op == Op::Hide) {
            c.have = true;
            c.orig[0] = 1;
            c.applied = true; // while hiding, this module holds the plate down: a restore asks the rule, whether or not it wrote a 0 itself (the byte may already have read 0)
        } else {
            c.orig[0] = plate_want_ ? 1 : 0;
            if (c.orig[0] == 0 && cur[0] == 0) {
                Log("plate left at 0, not restored: the game wants no plate now (" + plate_why_ + ")");
                DropLedger(c.addr);
                c = Cell{};
                return Res::NoChange;
            }
        }
    }
    if (op == Op::Hide && !c.have) {
        const Ledger* lg = FindLedger(c.addr, c.owner_serial);
        bool via_ledger = false, holds_ours = false;
        if (lg && std::memcmp(cur, lg->ours, c.size) == 0) {
            via_ledger = true;
            std::memcpy(c.orig, lg->orig, c.size); // the same object we changed before, seen again: its original is known
            c.applied = true;
            c.have = true;
            DropLedger(c.addr);
        } else if (c.inherit && std::memcmp(cur, c.ours, c.size) == 0) {
            std::memcpy(c.orig, c.inh, c.size); // a Slate widget rebuilt from our hidden UObject value: same original as the UObject side
            c.applied = true;
            c.have = true;
        } else {
            if (lg)
                DropLedger(c.addr);
            // The two sides agree at rest. The Slate side is stored after the UObject side, which then already holds our value, so
            // it is compared with the UObject side's remembered original instead.
            // the two sides agree at rest: the Slate EVisibility is the table's image of the UObject byte (the UObject side is stored first, so its remembered original is used)
            const u8 ref = c.kind == Kind::Slate && c.inherit ? c.inh[0] : Lay::EvOf(f.uvis);
            if (c.kind != Kind::Plate && ref != f.svis) {
                ++stats_.deferred;
                wait_note_ = "UObject and Slate visibility differ (" + Hex(ref) + " as EVisibility and " + Hex(f.svis) + ")";
                return Res::Deferred;
            }
            std::memcpy(c.orig, cur, c.size);
            c.have = true;
            holds_ours = std::memcmp(cur, c.ours, c.size) == 0; // nothing of ours is remembered for it: the game (or an earlier session) put this value there; never restored
        }
        if (via_ledger)
            Log(std::string("original of ") + (FieldName(static_cast<int>(c.kind))) + " at " + Hex(c.addr) +
                " taken from the ledger (the field holds our value " + Bytes(c.ours, c.size) + "): " + Bytes(c.orig, c.size));
        else if (holds_ours)
            Log(std::string("the field at ") + Hex(c.addr) + " already holds the hiding value " + Bytes(c.ours, c.size) + " and no entry of ours explains it: not taken as an original, nothing will be restored");
        else
        Log(std::string("remember original of ") + (FieldName(static_cast<int>(c.kind))) +
            " at " + Hex(c.addr) + ": " + Bytes(c.orig, c.size));
    }
    const u8* want = op == Op::Hide ? c.ours : c.orig;
    const bool at_ours = std::memcmp(cur, c.ours, c.size) == 0;
    const bool at_orig = std::memcmp(cur, c.orig, c.size) == 0;
    if (op == Op::Hide) {
        c.at_ours = at_ours;
        if (at_ours)
            return Res::NoChange; // already hidden (by us, or by the game: then `applied` stays false and nothing is restored)
        if (!at_orig) {
            ++stats_.foreign; // the game moved it to a third value: not ours to overwrite
            c.at_ours = false;
            wait_note_ = "the game changed the value to " + Bytes(cur, c.size);
            return Res::NoChange;
        }
    } else {
        if (at_orig && !at_ours) { // already back (the game restored it itself)
            DropLedger(c.addr);
            c = Cell{}; // a whole new cell the next time: nothing of this round (inherit, serials) carries over
            return Res::NoChange;
        }
        if (!at_ours) {
            ++stats_.restore_skipped; // the game changed it meanwhile: leave the game's value alone
            Log("restore skipped: " + Hex(c.addr) + " holds " + Bytes(cur, c.size) + ", not our " + Bytes(c.ours, c.size));
            DropLedger(c.addr);
            c = Cell{};
            return Res::Skipped;
        }
    }
    if (grant_addr_ != c.addr || grant_size_ != c.size) { // never reached with a failed Revalidate; kept so no store can bypass the grant
        if (op == Op::Hide) {
            Fail("no grant for the field " + Hex(c.addr), "grant");
            return Res::Failed;
        }
        ++stats_.restore_skipped;
        c = Cell{};
        return Res::Skipped;
    }
    if (!host_.write_memory(host_.userdata, c.addr, want, c.size)) {
        if (op == Op::Hide) {
            Fail("the host refused the store at " + Hex(c.addr), "store");
            return Res::Failed;
        }
        ++stats_.restore_skipped;
        c = Cell{};
        return Res::Skipped;
    }
    u8 back[4] = {};
    if (op == Op::Hide)
        c.applied = true; // from here a restore is due, whatever the read back says
    if (!ue_.Read(c.addr, back, c.size) || std::memcmp(back, want, c.size) != 0) {
        KillSwitch("read back mismatch at " + Hex(c.addr) + ": stored " + Bytes(want, c.size) + ", read " + Bytes(back, c.size));
        return Res::Failed;
    }
    if (c.kind == Kind::Plate)
        plate_seen_ = back[0]; // the byte after the store (the next read of it is up to two ticks away)
    if (op == Op::Hide) {
        const bool again = c.stored_once;
        ++stats_.writes;
        if (again) {
            ++stats_.reasserts;
            if (c.kind == Kind::Plate)
                ++stats_.plate_reasserts;
        }
        c.stored_once = true;
        c.at_ours = true;
        if (!(c.kind == Kind::Plate && again && stats_.plate_reasserts > 5 && stats_.plate_reasserts % 50 != 0)) // the game's own plate events may be frequent: the log keeps the first few and every 50th
        Log(std::string(again ? "re-assert " : "store ") + (FieldName(static_cast<int>(c.kind))) +
            " at " + Hex(c.addr) + " " + Bytes(c.orig, c.size) + " -> " + Bytes(c.ours, c.size));
    } else {
        ++stats_.restores;
        Log(std::string("restore ") + (FieldName(static_cast<int>(c.kind))) + " at " + Hex(c.addr) +
            " -> " + Bytes(want, c.size));
        DropLedger(c.addr);
        c = Cell{}; // a whole new cell the next time: nothing of this round (inherit, serials) carries over
    }
    return Res::Written;
}

// ---- ledger -----------------------------------------------------------------------------------------------------------------------------------
void HudHider::RememberLedger(const Cell& c) {
    if (!c.have || !c.applied)
        return;
    DropLedger(c.addr);
    if (ledger_.size() >= kLedgerMax)
        ledger_.erase(ledger_.begin());
    Ledger l;
    l.addr = c.addr;
    l.serial = c.owner_serial;
    l.size = c.size;
    std::memcpy(l.orig, c.orig, 4);
    std::memcpy(l.ours, c.ours, 4);
    ledger_.push_back(l);
}
const HudHider::Ledger* HudHider::FindLedger(u64 addr, u32 serial) const {
    for (const Ledger& l : ledger_)
        if (l.addr == addr && l.serial == serial)
            return &l;
    return nullptr;
}
void HudHider::DropLedger(u64 addr) {
    ledger_.erase(std::remove_if(ledger_.begin(), ledger_.end(), [&](const Ledger& l) { return l.addr == addr; }), ledger_.end());
}

// ---- enforcement ------------------------------------------------------------------------------------------------------------------------------------
void HudHider::Log(const std::string& line) {
    if (log_lines_ >= kLogMax)
        return;
    if (++log_lines_ == kLogMax)
        log_.push_back("hide log capped at " + std::to_string(kLogMax) + " lines");
    else
        log_.push_back("hide " + line);
}
std::vector<std::string> HudHider::TakeLog() {
    std::vector<std::string> out;
    out.swap(log_);
    return out;
}

bool HudHider::AnyApplied() const {
    if (plate_.applied)
        return true;
    for (const RootT& r : roots_)
        if (r.uobj.applied || r.slate.applied)
            return true;
    return false;
}

int HudHider::targets() const {
    int n = world_.valid && cfg_.stage != 1 ? 1 : 0; // the plate is a target at stage 2 (and in the log-only stage 0, which shows the most a run could do)
    if (plan_ready_)
        n += 2 * static_cast<int>(roots_.size());
    return n;
}

// Forget what is remembered WITHOUT writing: the objects are (or may be) gone. An applied field is noted in the ledger, so the same
// object seen again is restored to its true original instead of to our value.
void HudHider::Forget(const char* why) {
    int n = 0;
    hud_panel_ = 0;
    hud_find_tries_ = 0;
    around_active_ = false;
    around_q_.clear();
    const auto drop = [&](Cell& c) {
        if (c.have && c.applied) {
            RememberLedger(c);
            ++n;
        }
        c = Cell{};
    };
    drop(plate_);
    for (RootT& r : roots_) {
        drop(r.uobj);
        drop(r.slate);
    }
    stats_.forgotten += static_cast<u64>(n);
    if (n)
        Log(std::string("forgot ") + std::to_string(n) + " remembered field(s) without a write: " + why);
}

void HudHider::RefreshWorld() {
    World nw;
    nw.controller = chain_controller_;
    nw.pawn = chain_pawn_;
    if (nw.controller) {
        LayoutOk();
        nw.valid = ReadWorld(nw.controller, nw.hud, nw.bg);
        if (!nw.valid && nw.hud == 0)
            nw.bg = 0;
    }
    const bool hard = nw.controller != world_.controller || nw.hud != world_.hud || nw.bg != world_.bg;
    const bool soft = !hard && nw.pawn != world_.pawn;
    if (hard) {
#ifndef MCD_PRE_012
        RestoreAll("the world changed"); // what was written is put back where the object is still the same one; a gone object is skipped
#endif
        Forget("controller, HUD or plate changed");
        roots_.clear();
        plan_ready_ = false;
        plate_ = Cell{};
        scan_phase_ = 0;
        objs_.clear();
        node_idx_.clear();
        tops_.clear();
        census_ = Census{};
        stats_.census_done = false;
        gone_in_world_ = 0;
        seeded_anchors_ = {};
        no_anchor_logged_ = false;
        wait_text_.clear();
        rescan_ = true;
        next_scan_ = last_sample_ + 60;
        if (world_.controller || nw.controller)
            Log("world changed: controller " + Hex(nw.controller) + " hud " + Hex(nw.hud) + " plate " + Hex(nw.bg));
    } else if (soft) {
        Forget("pawn changed");
    }
    world_ = nw;
}

void HudHider::ObserveChain(const McdUe::PlayerChain& chain) {
    chain_controller_ = (chain.failed_at.empty() || chain.failed_at == "pawn") ? chain.controller : 0;
    chain_pawn_ = chain.failed_at.empty() ? chain.pawn : 0;
    RefreshWorld();
}

void HudHider::HideRoot(RootT& r) {
    if (r.dead)
        return;
    Cell& u = r.uobj;
    if (u.addr == 0) {
        u.kind = Kind::UObj;
        u.owner = r.uw;
        u.cls = r.cls;
        u.size = 1;
        u.owner_index = r.index;
        u.owner_serial = r.serial;
        u.addr = r.uw + Lay::WidgetVisibility;
        u.ours[0] = Lay::UvHidden; // ESlateVisibility::Hidden: the neighbours keep their places (Collapsed would take the dock's space away)
    }
    // a field inside its validation period is read on every second tick (the UObject byte on even ticks, the Slate pair on odd ones): the game has never written either back, and the plate
    // byte (the one it does write) is read on every tick. A field whose period is over is validated on its own tick as before.
    const bool u_skip = CheapEligible(u) && ticks_ % solo_every_ != McdRates::kPhaseSoloU % solo_every_; // the Solo fields at the sample rate, not every second tick
    const Res a = u_skip ? Res::NoChange : Store(Op::Hide, u);
    if (a == Res::Failed) {
        r.dead = true;
        return;
    }
    if (plan_end_)
        return;
    if (a != Res::Written && a != Res::NoChange)
        return;
    Cell& s = r.slate;
    if (s.addr != 0 && CheapEligible(s)) { // between full validations no Slate pointers are re-read either
        if (ticks_ % solo_every_ != McdRates::kPhaseSoloS % solo_every_)
            return; // read at the sample rate, on another tick than the UObject byte
        Store(Op::Hide, s);
        return;
    }
    SlateRef sr;
    std::string why;
    const int code = ResolveSlateCode(r.uw, sr, why);
    if (code != 0) {
        if (code == 1) {
            ++stats_.deferred;
            wait_note_ = why;
        }
        return;
    }
    const u64 want_addr = sr.sw + Lay::SlateVis;
    if (s.addr != 0 && s.addr != want_addr) {
        // the Slate widget was rebuilt: the old one is gone from this widget, nothing is written to it
        ++stats_.rebinds;
        Log("slate widget under " + Hex(r.uw) + " replaced (" + Hex(s.addr) + " -> " + Hex(want_addr) + "): old field forgotten without a write");
        s = Cell{};
    }
    if (s.addr == 0) {
        s.kind = Kind::Slate;
        s.owner = r.uw;
        s.cls = r.cls;
        s.size = 2;
        s.owner_index = u.owner_index;
        s.owner_serial = u.owner_serial;
        s.addr = want_addr;
        s.ours[0] = Lay::EvHidden; // value byte (+0xa0) and bIsSet (+0xa1): one 2-byte store, the getter fields are never touched
        s.ours[1] = 1;
        if (u.have && u.applied) { // the UObject side holds our value, so a rebuilt Slate widget does too: same original
            s.inherit = true;
            s.inh[0] = Lay::EvOf(u.orig[0]); // the Slate image of the UObject side's original: value byte and bIsSet
            s.inh[1] = 1;
        }
    }
    Store(Op::Hide, s);
}

void HudHider::HideAll() {
    wait_note_.clear();
    // the root's visibility first (the one write that is seen), the plate byte after it (stage 2 only; it is written only where it reads 1)
    if (RootsStage() && plan_ready_) {
        for (RootT& r : roots_) {
            HideRoot(r);
            if (plan_end_)
                break;
        }
        if (plan_end_) { // a root widget was destroyed (a level change): the whole plan ends, as a normal event; the new level is planned afresh
            plan_end_ = false;
            for (RootT& r : roots_) {
                if (r.uobj.addr)
                    DropLedger(r.uobj.addr);
                if (r.slate.addr)
                    DropLedger(r.slate.addr);
                r.uobj = Cell{};
                r.slate = Cell{};
            }
            roots_.clear();
            plan_ready_ = false;
            sel_ = Selection{};
            rescan_ = true;
            next_scan_ = last_sample_ + 30;
            wait_text_ = "waiting for the hotbar widgets";
            Log("plan ended: the root widget was destroyed");
            return;
        }
    }
    if (PlateStage() && world_.valid) {
        if (plate_.addr == 0 || plate_.owner != world_.hud || plate_.aux != world_.bg) {
            plate_ = Cell{};
            plate_.kind = Kind::Plate;
            plate_.owner = world_.hud;
            plate_.aux = world_.bg;
            plate_.cls = "DungeonHUD";
            plate_.size = 1;
            plate_.addr = world_.bg + Lay::BgVisible;
            plate_.ours[0] = 0;
        }
        // inside its validation period the plate byte is read every kPlateEvery-th tick (30 Hz); a full validation, a first store and a changed byte are not held back
        if (!(CheapEligible(plate_) && ticks_ % McdRates::kPlateEvery != 0))
            Store(Op::Hide, plate_);
    }
}

// Puts every remembered original back (a field is written only while it still holds our value). Allowed in every state, also after
// the kill switch and with the screen hidden.
void HudHider::RestoreAll(const char* why) {
    if (!AnyApplied())
        return;
    if (plate_.have && plate_.applied)
        plate_want_ = DockDrawn(plate_why_); // before anything is put back: the rule reads the roots' remembered originals
    int done = 0;
    const auto undo = [&](Cell& c) {
        if (c.have && c.applied && Store(Op::Unhide, c) == Res::Written)
            ++done;
    };
    for (RootT& r : roots_) { // the visible Slate field first, then the UObject side
        undo(r.slate);
        undo(r.uobj);
    }
    undo(plate_);
    if (done)
        Log(std::string("restored ") + std::to_string(done) + " field(s): " + why);
}

void HudHider::Tick(const Inputs& in) {
    ++ticks_;
    in_ = in;
    const bool toggle_edge = in.toggle && !prev_toggle_;
    if (toggle_edge)
        around_demand_ = true; // the report of the surroundings is made when the switch is turned on, so a screenshot and the report show the same moment
    prev_toggle_ = in.toggle;
    // two pointer reads per tick were a fifth of a hiding tick. While hiding steadily the world is read every 4th tick (and at once when the plate needs a store, see Store).
    // while the switch is off nothing here reads the game (the module's chain walk, at the sample rate, brings the world up to date through ObserveChain); with the switch on and
    // not yet hiding the pointers are read every kPlateEvery-th tick and at once when the switch was just turned on; while hiding steadily every kWorldEvery-th tick.
    {
        const bool steady = state_ == HideState::Active && gate_open_;
        const bool want = steady ? ticks_ % McdRates::kWorldEvery == McdRates::kPhaseWorld % McdRates::kWorldEvery
                                 : in.toggle && (toggle_edge || ticks_ % McdRates::kPlateEvery == 0);
        if (want) {
            world_tick_ = ticks_;
            RefreshWorld();
        }
    }
    // the plan belongs to the anchors it was made from. When they are lost or replaced, whatever was written is put back and the plan is dropped; the
    // selection starts again when the module hands over matched widgets.
#ifdef MCD_PRE_012
    if (false) {
#else
    if (plan_ready_ && plan_anchors_ != anchors_) {
#endif
        RestoreAll("the hotbar widgets changed or were lost");
        Forget("the hotbar widgets changed");
        roots_.clear();
        plan_ready_ = false;
        sel_ = Selection{};
        rescan_ = true;
        next_scan_ = last_sample_ + 30;
        wait_text_ = "waiting for the hotbar widgets";
        Log("plan dropped: the hotbar widgets it was made from changed or were lost");
    }
    const bool screen = in.aux_known && in.aux_present;
    const bool page = in.page_known && in.page_dock;
    // stage 0 runs the same conditions as stage 2 (so the switch can be tried with nothing written) and ends before the first store
    const bool ready = cfg_.stage == 0 ? !killed_
                                       : cfg_.stage >= 1 && !killed_ && host_.write_memory && (host_.capabilities & EDEN_DSMOD_CAP_WRITE_MEMORY) != 0 &&
                                             McdUe::BuildIdMatches(host_.build_id, sizeof host_.build_id);
    const char* why = nullptr;
    // The reasons are the texts the page shows, in the order of the conditions.
    if (!ready)
        why = killed_ ? "killed" : "not ready";
    else if (!in.toggle)
        why = "off";
    else if (!screen)
        why = "second screen hidden";
    else if (!page)
        why = "not on the HUD page";
    else if (!in.hud_ok)
        why = "waiting for the hero";
    else if (!in.drawing)
        why = "waiting for the companion dock";
    else if (!world_.valid)
        why = "waiting for the world";
    else if ((RootsStage() || cfg_.stage == 0) && !plan_ready_)
        why = scan_phase_ ? "looking for the dock widgets" : wait_text_.empty() ? "waiting for the hotbar widgets" : wait_text_.c_str(); // stage 2 writes nothing, not even the plate, before a root is chosen
    else if ((RootsStage() || cfg_.stage == 0) && roots_.empty())
        why = sel_.dock.empty() ? "no dock widget found yet" : "no single widget holds the whole dock";
    gate_why_ = why ? why : "";
    if (cfg_.stage == 0) {
        const bool now = why == nullptr;
        if (now && !would_)
            Log("LOG ONLY: with the switch on, stage 1 would hide now: " + WouldText());
        would_ = now;
        gate_open_ = false; // StaticGate also refuses every store at this stage: two independent reasons that nothing is written
        UpdateState(in);
        return;
    }
    gate_open_ = why == nullptr;
    if (!gate_open_)
        RestoreAll(why);
    else {
        HideAll();
        if (world_stale_) {
            world_stale_ = false;
            world_tick_ = ticks_;
            RefreshWorld();
            if (gate_open_ && world_.valid)
                HideAll();
        }
    }
    UpdateState(in);
}

void HudHider::Shutdown() {
    gate_open_ = false;
    RestoreAll("destroy");
    if (AnyApplied()) // a restore that could not be done: say so
        Log("shutdown: some fields could not be restored (object gone or value changed by the game)");
}

void HudHider::UpdateState(const Inputs& in) {
    const bool cap = host_.write_memory && (host_.capabilities & EDEN_DSMOD_CAP_WRITE_MEMORY) != 0;
    const bool build = McdUe::BuildIdMatches(host_.build_id, sizeof host_.build_id);
    if (killed_) {
        state_ = HideState::Killed;
        reason_ = "stopped after errors: " + kill_reason_;
    } else if (cfg_.stage == 0 && !build) {
        state_ = HideState::Unavailable;
        reason_ = "wrong game build";
    } else if (cfg_.stage == 0) {
        state_ = HideState::LogOnly;
        reason_ = would_ ? "log only: would hide " + std::to_string(would_targets()) + " fields" : "log only: " + (gate_why_.empty() ? std::string("starting") : gate_why_);
        if (!cfg_.problem.empty())
            reason_ += " (invalid setting)";
    } else if (!cap) {
        state_ = HideState::Unavailable;
        reason_ = "the host gives no write access";
    } else if (!build) {
        state_ = HideState::Unavailable;
        reason_ = "wrong game build";
    } else if (layout_checked_ && !layout_ok_) {
        state_ = HideState::Unavailable;
        reason_ = "layout differs from the analysed build";
    } else if (!in.aux_known || !in.page_known) {
        state_ = HideState::Unavailable;
        reason_ = "the host cannot report the screen or the page";
    } else if (RootsStage() && plan_ready_ && roots_.empty() && !rescan_pending()) {
        state_ = HideState::Unavailable;
        reason_ = sel_.dock.empty() ? "no dock widget found" : "no sound root widget";
    } else {
        bool all = gate_open_ && world_.valid && (!PlateStage() || plate_.at_ours);
        if (RootsStage()) {
            bool any_root = false;
            for (const RootT& r : roots_) {
                if (r.dead)
                    continue;
                any_root = true;
                all = all && r.uobj.at_ours && r.slate.at_ours;
            }
            all = all && any_root;
        }
        if (all) {
            state_ = HideState::Active;
            reason_ = sel_.mode == 2 ? "hiding, per group fallback" : "hiding";
        } else {
            state_ = HideState::Off;
            if (!gate_open_)
                reason_ = gate_why_.empty() ? "waiting" : gate_why_;
            else
                reason_ = wait_note_.empty() ? "waiting" : "waiting: " + PlainWait(wait_note_);
        }
    }
    // the text (and the reads it needs: the root's class name, HUD bIsVisible, PlayerHUD) is rebuilt when something it shows changed, and at most 30 ticks apart. one device run measured the text
    // costing about half of a hiding tick (the class name of the root alone is three reads).
    {
        DiagSig sg;
        sg.state = static_cast<int>(state_);
        sg.writes = stats_.writes;
        sg.restores = stats_.restores;
        sg.fails = stats_.validation_failures;
        sg.reasserts = stats_.plate_reasserts;
        sg.plate = plate_seen_;
        sg.valid = world_.valid;
        sg.plan = plan_ready_;
        sg.roots = roots_.size();
        const DiagSig& o = diag_sig_;
        const bool same = sg.state == o.state && sg.writes == o.writes && sg.restores == o.restores && sg.fails == o.fails && sg.reasserts == o.reasserts && sg.plate == o.plate &&
                          sg.valid == o.valid && sg.plan == o.plan && sg.roots == o.roots && reason_ == diag_reason_;
        if (diag_tick_ != 0 && same && ticks_ - diag_tick_ < 30)
            return;
        diag_sig_ = sg;
        diag_reason_ = reason_;
        diag_tick_ = ticks_;
    }
    RefreshTimeline();
    const std::string sel_text = !plan_ready_ ? std::string(scan_phase_ ? "scanning" : "no scan yet")
                                  : sel_.mode == 1 ? "one root " + (sel_.roots.empty() ? std::string{} : ue_.ClassName(sel_.roots[0]))
                                  : sel_.mode == 2 ? "groups " + std::to_string(sel_.roots.size())
                                                   : "none";
    root_text_ = McdUe::DiagSafe(sel_text, 60);
    diag_ = McdUe::DiagSafe("stage " + std::to_string(cfg_.stage) + " " + reason_ + " dock " + std::to_string(sel_.dock.size()) + " root " + sel_text + " plate " +
                                (world_.valid ? "found" : "missing") + " scan " + ScanText() + " writes " + std::to_string(stats_.writes) + " restores " + std::to_string(stats_.restores) +
                                " fails " + std::to_string(stats_.validation_failures) + timeline_ + (stats_.plate_reasserts ? " plate reasserts " + std::to_string(stats_.plate_reasserts) : std::string{}) + (replan_note_.empty() ? std::string{} : " " + replan_note_) + (stats_.gc_marks ? " gc marks " + std::to_string(stats_.gc_marks) : std::string{}),
                            300);
}

// The fields a stage 1 or 2 run would store now: the two visibility fields of each chosen root (stage 1), and the plate byte where it reads 1 (stage 2).
int HudHider::would_targets() const {
    int n = 0;
    if (world_.valid) {
        u8 now = 0;
        if (ue_.Read(world_.bg + Lay::BgVisible, &now, 1) && now == 1)
            ++n;
    }
    for (const RootT& r : roots_)
        if (!r.dead)
            n += 2;
    return n;
}
std::string HudHider::WouldText() {
    std::string t;
    for (const RootT& r : roots_)
        t += (t.empty() ? "" : "; ") + Hex(r.uw) + "(" + r.cls + ")+0xb7 and its Slate widget +0xa0";
    u8 now = 0xff;
    if (world_.valid)
        ue_.Read(world_.bg + Lay::BgVisible, &now, 1);
    return t + "; stage 2 adds the plate " + Hex(world_.bg + Lay::BgVisible) + (now == 1 ? " (reads 1)" : " (reads " + std::to_string(now) + ", nothing to write)");
}

bool HudHider::rescan_pending() const { return scan_phase_ != 0 || (rescan_ && !plan_ready_); }

// ---- scan and report ------------------------------------------------------------------------------------------------------------------------------
// Since an earlier version the selection is SEEDED. The module's own hotbar pass names the three live slot widgets (the anchors); this code walks up from each by
// "Slot.Parent, else the WidgetTree's owner" to the top of its tree, walks down every top by the engine's own properties (UserWidget.WidgetTree,
// WidgetTree.RootWidget, PanelWidget.Slots, PanelSlot.Content), and runs the pure SelectRoots on the nodes it has seen. It never sweeps the object
// array to find widgets: an earlier version did, kept the first 60000 widgets of 612587 objects (the live ones sit at the high indices), and reported "NO ROOT".
// Every step ends on a clock check, a node count is capped, and the whole thing resumes in the next sample the module grants the heavy slot.
bool HudHider::FillClass(u64 cls, ClassFacts& f) {
    f = {};
    f.name = ue_.ObjectName(cls);
    f.widget = ue_.ClassIsA(cls, "Widget");
    f.tree = ue_.ClassIsA(cls, "WidgetTree");
    if (!f.widget && !f.tree)
        return true;
    ue_.LearnClassChain(cls); // the index may not hold it; this object's class and its supers are real
    f.user = ue_.ClassIsA(cls, "UserWidget");
    f.inval = ue_.ClassIsA(cls, "InvalidationBox");
    f.panel = f.widget && ue_.ClassIsA(cls, "PanelWidget");
    for (const char* d : kDockClasses)
        f.dock = f.dock || ue_.ClassIsA(cls, d);
    for (const std::string& n : cfg_.neutral)
        f.neutral = f.neutral || ue_.ClassIsA(cls, n);
    return true;
}

const ClassFacts& HudHider::FactsOf(u64 cls) {
    auto it = classes_.find(cls);
    if (it == classes_.end()) {
        ClassFacts f;
        FillClass(cls, f);
        it = classes_.emplace(cls, std::move(f)).first;
    }
    return it->second;
}

// asked again until it holds; it never decides for good. "PanelWidget.Slots not in the class index" ended the selection (an earlier version asked once,
// after the index was done, and gave up). A class the index missed (the index is one pass over a growing array) is learned from the live widgets the up
// walk has met (FillClass -> Reflection::LearnClassChain), so this runs after the up walk, and when something is still missing the selection waits and
// asks again, with the reason in the log (class not indexed / property not in the list / list not readable).
namespace {
// the four offsets of the seed walk as the static analysis of build 13F573E3017996E4 has them (cooldown-xp/props.tsv, rows verified there; the module
// is gated to that build). They are used only when the live property lookup finds nothing or something else, and only after StaticSane has checked them on live
// objects of the right class.
struct StaticWalkProp {
    const char* cls;
    const char* prop;
    const char* type;
    u64 off;
};
constexpr StaticWalkProp kStaticWalk[4] = {{"UserWidget", "WidgetTree", "ObjectProperty", 0x1a8},
                                           {"WidgetTree", "RootWidget", "ObjectProperty", 0x28},
                                           {"PanelWidget", "Slots", "ArrayProperty", 0x108},
                                           {"PanelSlot", "Content", "ObjectProperty", 0x30}};
} // namespace

// Checks offset `off` of property k (0 UserWidget.WidgetTree, 1 WidgetTree.RootWidget, 2 PanelWidget.Slots, 3 PanelSlot.Content) on the live nodes of the up
// walk. Only objects whose class derives (by name, up the live Super chain) from the property's class are looked at: a static offset is never read on an
// object that failed the class check. True when at least one object agrees and none contradicts.
bool HudHider::StaticSane(int k, u64 off, std::string& detail) {
    int agree = 0, bad = 0;
    std::string note;
    const auto widget_of = [&](u64 p) { return p && PlausiblePtr(p) && ue_.InstanceIsA(p, "Widget"); };
    for (const Obj& o : objs_) {
        if (agree >= 3 || bad)
            break;
        u64 v = 0;
        switch (k) {
        case 0: // the UserWidget's tree: a WidgetTree whose outer is this widget
            if (!ue_.ClassIsA(o.cls, "UserWidget") || !ue_.ReadPtr(o.addr + off, v) || !v)
                break;
            {
                McdUe::ObjectHeader h;
                if (PlausiblePtr(v) && ue_.InstanceIsA(v, "WidgetTree") && ue_.ReadHeader(v, h) && h.outer == o.addr) {
                    ++agree;
                    note = "widget " + Hex(o.addr) + " tree " + Hex(v);
                } else
                    ++bad;
            }
            break;
        case 1: // the tree's root: a widget whose outer is the tree
            if (!ue_.ClassIsA(o.cls, "WidgetTree") || !ue_.ReadPtr(o.addr + off, v) || !v)
                break;
            {
                McdUe::ObjectHeader h;
                if (widget_of(v) && ue_.ReadHeader(v, h) && h.outer == o.addr) {
                    ++agree;
                    note = "tree " + Hex(o.addr) + " root " + Hex(v);
                } else
                    ++bad;
            }
            break;
        case 2: { // a panel's slots: a small array of PanelSlot objects, each with this panel as its Parent
            if (!ue_.ClassIsA(o.cls, "PanelWidget"))
                break;
            McdUe::TArrayHeader th;
            if (!ue_.ReadTArray(o.addr + off, th) || th.num == 0)
                break;
            bool ok = th.num > 0 && th.num <= 512 && th.num <= th.max && th.max <= 4096 && PlausiblePtr(th.data);
            for (s32 i = 0; ok && i < std::min<s32>(th.num, 8); ++i) {
                u64 slot = 0, parent = 0;
                ok = ue_.ReadPtr(th.data + 8ull * static_cast<u64>(i), slot) && PlausiblePtr(slot) && ue_.InstanceIsA(slot, "PanelSlot") &&
                     ue_.ReadPtr(slot + (parent_off_ ? parent_off_ : Lay::PanelSlotParent), parent) && parent == o.addr;
            }
            if (ok) {
                ++agree;
                note = "panel " + Hex(o.addr) + " with " + std::to_string(th.num) + " slots";
            } else
                ++bad;
            break;
        }
        case 3: { // a widget's slot: its Content points back at the widget
            u64 slot = 0;
            if (!ue_.ClassIsA(o.cls, "Widget") || !ue_.ReadPtr(o.addr + (slot_off_ ? slot_off_ : Lay::WidgetSlot), slot) || !slot || !PlausiblePtr(slot) || !ue_.InstanceIsA(slot, "PanelSlot"))
                break;
            if (ue_.ReadPtr(slot + off, v) && v == o.addr) {
                ++agree;
                note = "slot " + Hex(slot) + " content " + Hex(v);
            } else
                ++bad;
            break;
        }
        }
    }
    detail = bad ? "an object of the right class disagrees" : agree ? note : "no live object of the class to check it on yet";
    return agree > 0 && bad == 0;
}

// asked again until it holds; it never decides for good. "PanelWidget.Slots not in the class index" ended the selection (an earlier version asked once,
// after the index was done, and gave up). A class the index missed (the index is one pass over a growing array) is learned from the live widgets the up
// walk has met (FillClass -> Reflection::LearnClassChain), so this runs after the up walk, and when something is still missing the selection waits and
// asks again, with the reason in the log (class not indexed / property not in the list / list not readable).
// one device run had every property but PanelWidget.Slots, "not in the property list of PanelWidget", for 14 minutes. Three things changed: the lookup no longer
// believes an old "missing" (Reflection::FindPropertyInfo asks again after 2 s, tries every class object of the name), the log says what was walked
// (Reflection::DescribeWalk: class address, outer, size, properties per struct, cache state), and a property that is still not found live takes the static
// offset of this build after StaticSane has checked it on live objects. Which source was used is in the log.
bool HudHider::WalkPropsOk() {
    if (wp_.ok)
        return true;
    wp_.missing.clear();
    wp_.source.clear();
    if (!ue_.IndexDone()) {
        wp_.missing = "the class index is not complete yet";
        return false;
    }
    u64* const out[4] = {&wp_.user_tree, &wp_.tree_root, &wp_.panel_slots, &wp_.slot_content};
    std::string live_why[4];
    u64 live[4] = {};
    const auto lookup = [&] {
        for (int k = 0; k < 4; ++k) {
            const StaticWalkProp& sp = kStaticWalk[k];
            live[k] = 0;
            live_why[k].clear();
            const auto i = ue_.FindPropertyInfo(sp.cls, sp.prop);
            if (i && i->type == sp.type)
                live[k] = i->offset;
            else if (i)
                live_why[k] = std::string(sp.cls) + "." + sp.prop + " is " + i->type + ", not " + sp.type;
            else {
                live_why[k] = ue_.WhyNoProperty(sp.cls, sp.prop);
                if (live_why[k].empty())
                    live_why[k] = std::string(sp.cls) + "." + sp.prop + " not found";
            }
        }
    };
    lookup();
    bool lacking = false;
    for (int k = 0; k < 4; ++k)
        lacking = lacking || live[k] == 0;
    if (lacking) { // learn again from the classes of the nodes met so far (their first sight may have come before the class could be read)
        int n = 0;
        for (const Obj& o : objs_)
            if (n++ < 16)
                ue_.LearnClassChain(o.cls);
        lookup();
    }
    std::string why_all;
    for (int k = 0; k < 4; ++k) {
        const StaticWalkProp& sp = kStaticWalk[k];
        const std::string name = std::string(sp.cls) + "." + sp.prop;
        std::string detail;
        u64 use = 0;
        if (live[k] && live[k] == sp.off) {
            use = live[k];
            wp_.source += (wp_.source.empty() ? "" : ", ") + name + " live, the same as static";
        } else if (live[k] && (StaticSane(k, live[k], detail) || detail.rfind("an object", 0) != 0)) {
            // live differs from static: the reflection data is the authority unless a live object contradicts it ("no object to check on yet" is not a contradiction)
            use = live[k];
            wp_.source += (wp_.source.empty() ? "" : ", ") + name + " live " + Hex(live[k]) + " (static " + Hex(sp.off) + " differs; live " + (detail.rfind("no live", 0) == 0 ? "not checked yet" : "checked: " + detail) + ")";
        } else if (StaticSane(k, sp.off, detail)) {
            use = sp.off;
            wp_.source += (wp_.source.empty() ? "" : ", ") + name + " STATIC " + Hex(sp.off) + " (" + (live[k] ? "live " + Hex(live[k]) + " did not check out" : "live: " + live_why[k]) + "; checked: " + detail + ")";
        } else {
            why_all += (why_all.empty() ? "" : "; ") + (live[k] ? name + " live " + Hex(live[k]) + " differs from static " + Hex(sp.off) + " and neither checks out (" + detail + ")"
                                                              : live_why[k] + "; static " + Hex(sp.off) + " not used: " + detail);
        }
        *out[k] = use;
        if (use && use == sp.off && live[k] != sp.off && !wp_.detail_logged[k]) {
            // the live walk and the static table disagree: say what each one sees
            wp_.detail_logged[k] = true;
            Log("seed walk detail: " + ue_.DescribeWalk(sp.cls, sp.prop));
            const u64 cls = ue_.FindClass(sp.cls);
            if (cls)
                Log(std::string("seed walk detail: raw Children of ") + sp.cls + " " + Hex(cls) + ": " + ue_.DescribeChildren(cls, 40));
            for (const Obj& o : objs_) {
                if (!ue_.ClassIsA(o.cls, sp.cls))
                    continue;
                std::string chain;
                u64 c = o.cls;
                for (int d = 0; c && d < 8; ++d) {
                    chain += (chain.empty() ? "" : " > ") + ue_.ObjectName(c) + " " + Hex(c) + (c == cls ? " (the indexed " + std::string(sp.cls) + ")" : "");
                    c = ue_.Super(c);
                }
                Log("seed walk detail: class chain of " + Hex(o.addr) + ": " + chain);
                break;
            }
        }
    }
    wp_.missing = why_all;
    wp_.ok = wp_.missing.empty() && wp_.user_tree && wp_.tree_root && wp_.panel_slots && wp_.slot_content;
    if (wp_.ok) {
        Log("seed walk properties: UserWidget.WidgetTree " + Hex(wp_.user_tree) + ", WidgetTree.RootWidget " + Hex(wp_.tree_root) + ", PanelWidget.Slots " + Hex(wp_.panel_slots) +
            ", PanelSlot.Content " + Hex(wp_.slot_content) + "; sources: " + wp_.source + " (classes learned from live widgets: " + std::to_string(ue_.stats().classes_learned) + ")");
    } else {
        // one line when the reason changes; the long description of what was walked follows it once
        if (wp_.missing != wp_.logged) {
            wp_.logged = wp_.missing;
            wp_.described = false;
            Log("seed walk waits, asks again in 2 s: " + wp_.missing + " (classes learned from live widgets: " + std::to_string(ue_.stats().classes_learned) + ")");
        }
        if (!wp_.described) {
            wp_.described = true;
            for (int k = 0; k < 4; ++k)
                if (!*out[k])
                    Log("seed walk detail: " + ue_.DescribeWalk(kStaticWalk[k].cls, kStaticWalk[k].prop));
        }
    }
    return wp_.ok;
}

void HudHider::WaitProps(u64 sample) {
    scan_phase_ = 0;
    rescan_ = true;
    next_scan_ = sample + 120;
    wait_text_ = ue_.IndexDone() ? "waiting for the widget classes" : "waiting for the class index";
    ++stats_.props_waits;
    seed_retry_ = true;
}

// One node of the widget graph: a live (not being destroyed) UObject whose class is a widget or a widget tree. `parent` is the panel that holds it when
// the caller knows it; else the Slot's Parent is read. Returns the index in objs_, or -1 (not a widget, unreadable, or the node cap).
int HudHider::AddNode(u64 addr, u64 parent) {
    const auto hit = node_idx_.find(addr);
    if (hit != node_idx_.end()) {
        if (parent && !objs_[hit->second].parent)
            objs_[hit->second].parent = parent;
        return static_cast<int>(hit->second);
    }
    if (objs_.size() >= kMaxNodes || !PlausiblePtr(addr) || !ue_.VerifyObject(addr))
        return -1;
    McdUe::ObjectHeader h;
    if (!ue_.ReadHeader(addr, h) || (h.flags & (McdUe::Static::kObjBeginDestroyed | McdUe::Static::kObjFinishDestroyed)) != 0)
        return -1;
    u32 item_flags = 0, serial = 0;
    if (ItemInfo(h.index, addr, item_flags, serial) && (item_flags & (McdUe::Static::kItemUnreachable | McdUe::Static::kItemPendingKill)) != 0) {
        if ((item_flags & McdUe::Static::kItemPendingKill) == 0)
            gc_hit_ = true; // possibly the collector's mark: the walk is repeated, see Scan
        return -1; // an object the game has dropped (an anchor kept from before a level change)
    }
    const ClassFacts& f = FactsOf(h.cls);
    if (!f.widget && !f.tree)
        return -1;
    Obj o;
    o.addr = addr;
    o.cls = h.cls;
    o.outer = h.outer;
    o.index = static_cast<u32>(h.index);
    o.name_index = h.name_index;
    o.name_number = h.name_number;
    o.parent = parent;
    if (!o.parent && f.widget) {
        u64 slot = 0, par = 0;
        if (ue_.ReadPtr(addr + (slot_off_ ? slot_off_ : Lay::WidgetSlot), slot) && slot && PlausiblePtr(slot) &&
            ue_.ReadPtr(slot + (parent_off_ ? parent_off_ : Lay::PanelSlotParent), par) && PlausiblePtr(par))
            o.parent = par;
    }
    o.live = true; // Slate liveness is read in the link step (dock and UserWidget nodes only)
    objs_.push_back(o);
    node_idx_.emplace(addr, static_cast<u32>(objs_.size() - 1));
    return static_cast<int>(objs_.size() - 1);
}

void HudHider::NoteAnchors(u64 sample) {
    if (anchors_ == seen_anchors_)
        return;
    seen_anchors_ = anchors_;
    anchor_change_ = sample;
    seed_retry_ = false; // other anchors: a new start, logged
    no_anchor_logged_ = false;
    bool any = false;
    for (const u64 a : anchors_)
        any = any || a != 0;
    if (any && anchors_ != seeded_anchors_) { // new anchors (a rebuilt HUD, another hero): select again once they have settled
        rescan_ = true;
        if (scan_phase_ >= 1 && scan_phase_ <= 3)
            scan_phase_ = 0;
    }
}

bool HudHider::HeavyDue(u64 sample) const {
    if (!world_.valid || !chain_pawn_ || !WantScan())
        return false;
    if (scan_phase_ != 0 || around_active_ || (around_demand_ && plan_ready_ && !roots_.empty()))
        return true;
    bool any = false;
    for (const u64 a : anchors_)
        any = any || a != 0;
    return rescan_ && any && sample >= next_scan_ && sample - anchor_change_ >= kAnchorSettle;
}

bool HudHider::IdleDue() const {
    return world_.valid && chain_pawn_ && WantScan() && scan_phase_ == 0 && !census_.done && ue_.IndexDone() && plan_ready_;
}

std::string HudHider::ScanText() const {
    switch (scan_phase_) {
    case 1: return "up " + std::to_string(up_i_ + 1) + "/3";
    case 2: return "down " + std::to_string(objs_.size()) + " nodes";
    case 3: return "links " + std::to_string(link_cursor_) + "/" + std::to_string(objs_.size());
    case 4: return "report " + std::to_string(report_step_) + "/7";
    default: break;
    }
    if (census_.done)
        return "census done";
    if (census_.active) // tens of percent
        return "census " + std::to_string(census_.total > 0 ? (census_.total - std::max<s32>(census_.cursor, -1) - 1) * 10 / census_.total * 10 : 0) + " percent";
    return plan_ready_ ? "idle" : "waiting for anchors";
}

void HudHider::BeginSeed(u64 sample) {
    scan_phase_ = 1;
    gc_hit_ = false;
    rescan_ = false;
    seeded_anchors_ = anchors_;
    objs_.clear();
    node_idx_.clear();
    tops_.clear();
    chains_ = {};
    for (int i = 0; i < 3; ++i)
        chains_[static_cast<std::size_t>(i)].anchor = anchors_[static_cast<std::size_t>(i)];
    up_i_ = 0;
    down_head_ = 0;
    panel_ = 0;
    link_cursor_ = 0;
    report_step_ = 0;
    root_hist_.clear();
    if (!seed_retry_) // a start that follows a wait for the walk properties is not logged again
        Log("seeded selection #" + std::to_string(stats_.scans + 1) + " starts at sample " + std::to_string(sample) + " from the anchors " + Hex(anchors_[0]) + " " + Hex(anchors_[1]) + " " +
            Hex(anchors_[2]));
}

// The up walk, one anchor after the other, one node per clock check: Slot.Parent when the widget sits in a panel, else its outer (a root widget's outer
// is its WidgetTree, a tree's outer is the UserWidget that owns it). It ends where the next link is not a widget or a widget tree (the player's
// controller, the world): the node before is the top.
bool HudHider::UpStep(s64 deadline) {
    while (up_i_ < 3) {
        Chain& ch = chains_[static_cast<std::size_t>(up_i_)];
        if (ch.anchor == 0 || ch.done) {
            if (ch.anchor == 0 && ch.end.empty())
                ch.end = "no anchor";
            ++up_i_;
            continue;
        }
        u64 cur = ch.nodes.empty() ? ch.anchor : ch.nodes.back();
        while (!ch.done) {
            if (McdUe::NowUs() >= deadline)
                return false;
            if (ch.nodes.empty()) {
                if (AddNode(cur, 0) < 0) {
                    ch.end = "the anchor is not a live widget object";
                    ch.done = true;
                    break;
                }
                ch.nodes.push_back(cur);
            }
            const Obj& o = objs_[node_idx_[cur]];
            u64 next = 0;
            char link = 'O';
            if (o.parent && o.parent != cur) {
                next = o.parent;
                link = 'S';
            } else {
                next = o.outer;
            }
            if (ch.nodes.size() >= static_cast<std::size_t>(McdHide::kMaxUp)) {
                ch.end = "depth cap";
                ch.done = true;
                break;
            }
            if (std::find(ch.nodes.begin(), ch.nodes.end(), next) != ch.nodes.end()) {
                ch.end = "cycle at " + Hex(next);
                ch.done = true;
                break;
            }
            if (!next || AddNode(next, 0) < 0) {
                ch.end = next ? "next link " + Hex(next) + " is not a widget" : "no outer";
                if (next) {
                    McdUe::ObjectHeader nh;
                    if (ue_.ReadHeader(next, nh))
                        ch.end += " (" + ue_.ClassName(next) + ")";
                }
                ch.done = true;
                break;
            }
            ch.links.push_back(link);
            ch.nodes.push_back(next);
            cur = next;
        }
        ++up_i_;
    }
    for (const Chain& ch : chains_)
        if (!ch.nodes.empty() && std::find(tops_.begin(), tops_.end(), ch.nodes.back()) == tops_.end())
            tops_.push_back(ch.nodes.back());
    return true;
}

// The down walk of each top, breadth first over the objects already added (the queue is objs_ itself, from index down_head_). A UserWidget leads to its
// WidgetTree, a tree to its RootWidget, a panel to the Content of each of its Slots.
bool HudHider::DownStep(s64 deadline) {
    if (down_head_ == 0 && panel_ == 0) {
        for (const u64 t : tops_)
            (void)AddNode(t, 0);
    }
    while (down_head_ < objs_.size()) {
        if (McdUe::NowUs() >= deadline)
            return false;
        const std::size_t at = down_head_;
        const u64 addr = objs_[at].addr;
        const ClassFacts& f = FactsOf(objs_[at].cls);
        if (f.user) {
            u64 tree = 0;
            if (ue_.ReadPtr(addr + wp_.user_tree, tree) && tree)
                (void)AddNode(tree, 0);
        } else if (f.tree) {
            u64 root = 0;
            if (ue_.ReadPtr(addr + wp_.tree_root, root) && root)
                (void)AddNode(root, 0);
        }
        if (f.panel) {
            if (panel_ != addr) { // a panel's slot array: read once, then one child per clock check
                McdUe::TArrayHeader th;
                panel_ = addr;
                panel_k_ = 0;
                panel_num_ = 0;
                panel_data_ = 0;
                if (ue_.ReadTArray(addr + wp_.panel_slots, th) && th.num > 0 && th.num <= 512 && PlausiblePtr(th.data)) {
                    panel_num_ = th.num;
                    panel_data_ = th.data;
                }
            }
            while (panel_k_ < panel_num_) {
                if (McdUe::NowUs() >= deadline)
                    return false;
                u64 slot = 0, child = 0;
                if (ue_.ReadPtr(panel_data_ + static_cast<u64>(panel_k_) * 8, slot) && slot && PlausiblePtr(slot) && ue_.ReadPtr(slot + wp_.slot_content, child) && child)
                    (void)AddNode(child, addr);
                ++panel_k_;
            }
        }
        panel_ = 0;
        ++down_head_;
    }
    return true;
}

// Slate liveness (a strong count on the widget's Slate object) of every dock widget and UserWidget node, a clock check per node.
bool HudHider::LinkStep(s64 deadline) {
    while (static_cast<std::size_t>(link_cursor_) < objs_.size()) {
        if (McdUe::NowUs() >= deadline)
            return false;
        Obj& o = objs_[static_cast<std::size_t>(link_cursor_++)];
        const ClassFacts& f = FactsOf(o.cls);
        if (f.widget && (f.dock || f.user)) {
            SlateRef sr;
            std::string why;
            o.live = ResolveSlateCode(o.addr, sr, why) == 0;
        }
    }
    return true;
}

void HudHider::Scan(u64 sample, bool core_ready, bool heavy_ok, int idle_arg) {
    last_sample_ = sample;
    const bool idle_ok = idle_arg < 0 ? heavy_ok : idle_arg != 0;
    if (!core_ready || !chain_pawn_ || !world_.valid) {
        if (scan_phase_ && !chain_pawn_)
            scan_phase_ = 0;
        return;
    }
    NoteAnchors(sample);
    if (!WantScan())
        return; // another page: a seed in progress stands still where it is (the module's anchors are found on the dock page only)
    {
        bool any = false;
        for (const u64 x : anchors_)
            any = any || x != 0;
        if (scan_phase_ == 0 && !any && !plan_ready_) {
            // no anchors is a wait, not an end. The plan stays "not ready",
            // the reason says what is awaited, and the selection starts by itself when the module hands over anchors (NoteAnchors) or the world changes.
            wait_text_ = "waiting for the hotbar widgets";
            if (!no_anchor_logged_ && sample - anchor_change_ >= 60) {
                no_anchor_logged_ = true;
                Log("no hotbar widget anchors from the module yet (waiting for them, the selection starts when they arrive)");
            }
        }
    }
    if (scan_phase_ == 0 && !HeavyDue(sample) && !IdleDue())
        return;
    if (scan_phase_ == 0 && heavy_ok && (around_active_ || (around_demand_ && plan_ready_ && !roots_.empty()))) { // the AROUND report on demand (the switch was turned on)
        if (!around_active_) {
            around_demand_ = false;
            AroundBegin(roots_[0].uw);
        }
        AroundStep(3);
        return;
    }
    if (!heavy_ok) {
        if (scan_phase_ != 0 || HeavyDue(sample))
            ++stats_.deferred_scans;
        return;
    }
    LayoutOk(); // decides (and logs) the by-name layout checks once; a mismatch blocks stores, not the read-only scan
    const s64 deadline = McdUe::NowUs() + kSeedBudgetUs;
    if (scan_phase_ == 0) {
        if (HeavyDue(sample)) {
            BeginSeed(sample);
        } else {
            if (idle_ok)
                CensusStep(McdUe::NowUs() + kCensusBudgetUs); // the census waits for a sample nothing else wants
            return;
        }
    }
    McdUe::Reflection::FastWalk fast(ue_); // this step's reads are cheaper (see Reflection::SetFastWalk); the stores and their validation run elsewhere
    ++stats_.seed_steps;
    ++link_ticks_;
    stats_.link_ticks = link_ticks_;
    bool finished = true;
    if (scan_phase_ == 1) {
        finished = UpStep(deadline);
        if (finished) {
            if (!WalkPropsOk()) { // the up walk has shown the classes of the live widgets: what is still missing is not in this game's reflection data (yet)
                WaitProps(sample);
                return;
            }
            seed_retry_ = false;
#ifndef MCD_PRE_012
            RestrictToContainer();
#endif
            scan_phase_ = 2;
        }
    }
    if (finished && scan_phase_ == 2) {
        finished = DownStep(deadline);
        if (finished) {
            scan_phase_ = 3;
            Log("down walk done: " + std::to_string(objs_.size()) + " widget and tree nodes under " + std::to_string(tops_.size()) + " top(s)" + (objs_.size() >= kMaxNodes ? " (NODE CAP)" : ""));
        }
    }
    if (finished && scan_phase_ == 3) {
        finished = LinkStep(deadline);
        if (finished) {
            // no selection and no report from widgets that are not live: a dead early copy made one device run's first report (NO ROOT)
#ifdef MCD_PRE_012
            const std::string dead;
#else
            const std::string dead = AnchorsNotLive();
#endif
            if (!dead.empty()) {
                if (dead != dead_logged_) {
                    dead_logged_ = dead;
                    Log("the hotbar widgets handed over are not live Slate widgets (" + dead + "): no selection and no report from them, waiting for the module's matched widgets");
                }
                scan_phase_ = 0;
                objs_.clear();
                node_idx_.clear();
                rescan_ = true;
                next_scan_ = sample + 120;
                wait_text_ = "waiting for live hotbar widgets";
                return;
            }
            dead_logged_.clear();
            if (gc_hit_ && gc_repeats_ < 3) { // a node carried the Unreachable mark during the walk (a collection in progress, or a dropped object): walk again, report nothing from this one
                gc_hit_ = false;
                ++gc_repeats_;
                Log("the walk met an Unreachable mark (garbage collection?): repeated, no selection from this walk");
                scan_phase_ = 0;
                objs_.clear();
                node_idx_.clear();
                rescan_ = true;
                next_scan_ = sample + 60;
                return;
            }
            gc_hit_ = false;
            gc_repeats_ = 0; // a mark that stays through three walks is a dropped object, not a collection
            Analyze(sample);
            scan_phase_ = 4;
            report_step_ = 0;
        }
    }
    if (!finished)
        ++stats_.seed_over;
    else if (scan_phase_ == 4 && McdUe::NowUs() < deadline) {
        if (ReportStep(idle_ok)) {
            scan_phase_ = 0;
            objs_.clear();
            objs_.shrink_to_fit();
        }
    }
}

// The census: every object of the array once per world, newest first, a few dozen per idle sample (REPORT ONLY: nothing is selected from it). It says
// how many dock widgets the game keeps, how many have a Slate widget, at which array indices the live ones sit, and whether any live one lies outside
// the tree the seed walked (a stray: the selection would miss it).
void HudHider::CensusStep(s64 deadline) {
    if (!census_.active) {
        census_ = Census{};
        census_.active = true;
        census_.cursor = ue_.ObjectCount() - 1;
        census_.total = census_.cursor + 1;
        Log("census of the object array starts (" + std::to_string(ue_.ObjectCount()) + " objects, newest first, report only)");
    }
    namespace S = McdUe::Static;
    census_.cursor = ue_.SweepObjectsDown(census_.cursor, 48, static_cast<int>(deadline - McdUe::NowUs()), [&](u64 object, const McdUe::ObjectHeader& h, u32 item_flags) {
        if ((item_flags & (S::kItemUnreachable | S::kItemPendingKill)) != 0 || (h.flags & (S::kObjClassDefault | S::kObjBeginDestroyed | S::kObjFinishDestroyed)) != 0)
            return;
        const ClassFacts& f = FactsOf(h.cls);
        if (!f.dock || !f.widget)
            return;
        ++census_.dock_all;
        SlateRef sr;
        std::string why;
        if (ResolveSlateCode(object, sr, why) != 0)
            return;
        ++census_.dock_live;
        if (census_.live_hi < 0)
            census_.live_hi = h.index;
        census_.live_lo = h.index;
        if (!node_idx_.count(object)) {
            ++census_.strays;
            if (census_.stray_list.size() < 8)
                census_.stray_list.push_back({object, h.index, f.name});
        }
    });
    census_.objects = static_cast<u64>(census_.total - std::max<s32>(census_.cursor, -1) - 1); // array entries passed, empty ones included
    stats_.census_objects = census_.objects;
    stats_.census_dock = census_.dock_all;
    stats_.census_live = census_.dock_live;
    stats_.census_strays = census_.strays;
    if (census_.cursor >= 0)
        return;
    census_.active = false;
    census_.done = true;
    stats_.census_done = true;
    Log("census done: " + std::to_string(census_.objects) + " objects, " + std::to_string(census_.dock_all) + " dock widgets by class, " + std::to_string(census_.dock_live) +
        " with a Slate widget (array indices " + std::to_string(census_.live_lo) + ".." + std::to_string(census_.live_hi) + "), " + std::to_string(census_.strays) +
        " live outside the walked tree" + (census_.strays ? " (STRAYS)" : ""));
    for (const auto& s : census_.stray_list)
        Log("  stray " + Hex(s.addr) + " " + s.cls + " at index " + std::to_string(s.index));
}

// the root is found by structure, so the walk can stay below it: the chain nodes up to the hotbar container, and the container's own subtree. one device run walked
// the whole UMG_PlayerUIRoot_C (3300 nodes, the node cap 4096, 47 of 63 dock widgets, stale copies and other players' panels with them). When the chains name no
// container (an older layout, another game build) nothing changes: the whole top tree is walked as before.
void HudHider::RestrictToContainer() {
    u64 cont = 0;
    bool bad = false;
    int n = 0;
    for (const Chain& ch : chains_) {
        if (ch.nodes.empty())
            continue;
        ++n;
        u64 best = 0;
        for (const u64 a : ch.nodes) {
            const auto it = node_idx_.find(a);
            if (it == node_idx_.end())
                continue;
            const ClassFacts& f = FactsOf(objs_[it->second].cls);
            if (!f.user)
                continue;
            if (IsVetoClass(f.name))
                break;
            if (IsContainerClass(f.name))
                best = a;
        }
        if (!best || (cont && cont != best))
            bad = true;
        else
            cont = best;
    }
    if (bad || !cont || n == 0)
        return;
    std::vector<u64> keep;
    for (const Chain& ch : chains_)
        for (const u64 a : ch.nodes) {
            if (std::find(keep.begin(), keep.end(), a) == keep.end())
                keep.push_back(a);
            if (a == cont)
                break;
        }
    objs_.clear();
    node_idx_.clear();
    for (const u64 a : keep)
        (void)AddNode(a, 0);
    tops_.assign(1, cont);
    Log("the walk stays below the hotbar container " + Hex(cont) + " (" + ue_.ClassName(cont) + "): " + std::to_string(keep.size()) + " chain nodes kept");
}

std::string HudHider::AnchorsNotLive() {
    std::string out;
    for (const u64 a : seeded_anchors_) {
        if (!a)
            continue;
        const auto it = node_idx_.find(a);
        if (it == node_idx_.end() || !objs_[it->second].live)
            out += (out.empty() ? "" : " ") + Hex(a);
    }
    return out;
}

void HudHider::Analyze(u64 sample) {
    ++stats_.scans;
    stats_.scan_widgets = objs_.size();
    // a Slot.Parent that is not among the nodes is no link (the outer stays the parent)
    for (Obj& o : objs_)
        if (o.parent && !node_idx_.count(o.parent))
            o.parent = 0;
    plan_anchors_ = seeded_anchors_;
    std::vector<u64> av;
    for (const u64 a : seeded_anchors_)
        if (a)
            av.push_back(a);
#ifdef MCD_PRE_012
    av.clear(); // the root is chosen by the foreign-class rule alone
#endif
    sel_ = SelectRoots(objs_, classes_, av);
    BuildPlan();
    // the chosen roots' class histogram: every widget node below each root, by class, the largest first
    root_hist_.clear();
    if (!sel_.roots.empty()) {
        std::unordered_map<u64, std::vector<u32>> kids;
        for (u32 i = 0; i < objs_.size(); ++i)
            if (UpOf(objs_[i]))
                kids[UpOf(objs_[i])].push_back(i);
        std::map<std::string, int> hist;
        std::unordered_set<u64> seen;
        std::vector<u64> stack(sel_.roots.begin(), sel_.roots.end());
        while (!stack.empty()) {
            const u64 a = stack.back();
            stack.pop_back();
            if (!seen.insert(a).second)
                continue;
            const auto kit = kids.find(a);
            if (kit == kids.end())
                continue;
            for (const u32 k : kit->second) {
                const ClassFacts& f = FactsOf(objs_[k].cls);
                if (f.widget)
                    ++hist[f.name];
                stack.push_back(objs_[k].addr);
            }
        }
        std::vector<std::pair<int, std::string>> ord;
        for (const auto& kv : hist)
            ord.emplace_back(-kv.second, kv.first);
        std::sort(ord.begin(), ord.end());
        for (std::size_t i = 0; i < ord.size() && i < 12; ++i)
            root_hist_ += (i ? ", " : "") + ord[i].second + " x" + std::to_string(-ord[i].first);
        if (ord.size() > 12)
            root_hist_ += ", +" + std::to_string(ord.size() - 12) + " more classes";
    }
    plan_ready_ = true;
    wait_text_.clear();
    rescan_ = sel_.dock.empty() || roots_.empty();
    next_scan_ = sample + (rescan_ ? kRescanEmpty : 0); // a plan with dock widgets is not made again on a timer, only when the anchors change
}

// a new plan onto the SAME root (same address, index and serial) keeps that root's remembered fields: the original stays the original, and nothing is
// stored again while the fields hold our value. An earlier version forgot the cells into the ledger first and rebuilt them from it; the log then read "remember original ... 1.0"
// for a field that held our 0.0. A root that is not in the new plan is put back first (after the usual validation); a restore that cannot be done now stays in the ledger.
void HudHider::BuildPlan() {
    std::vector<RootT> old = std::move(roots_);
    roots_.clear();
    int kept = 0;
    for (const u64 a : sel_.roots) {
        Live lo;
        std::string why;
        if (!ReadLive(a, lo, why)) {
            if (!lo.gc_mark) { // a collector mark on a live root is not a reason to drop it; the stores wait for it to clear
                Log("root " + Hex(a) + " dropped from the plan: " + why);
                continue;
            }
            lo.cls_name = ue_.ClassName(a);
            if (lo.cls_name.empty()) {
                Log("root " + Hex(a) + " dropped from the plan: " + why);
                continue;
            }
        }
        RootT r;
        r.uw = a;
        r.index = lo.index;
        r.serial = lo.serial;
        r.cls = lo.cls_name;
        for (RootT& o : old) {
            if (o.uw == a && o.index == r.index && o.serial == r.serial) { // (a root marked dead by a failure is validated again below: the new one is not dead)
                r.uobj = o.uobj;
                r.slate = o.slate;
                for (const Cell* c : {&r.uobj, &r.slate})
                    if (c->have && c->applied)
                        ++kept;
                o.uw = 0; // carried over
                break;
            }
        }
        roots_.push_back(std::move(r));
    }
    int put_back = 0, left = 0;
    for (RootT& o : old) {
        if (!o.uw)
            continue;
        for (Cell* c : {&o.slate, &o.uobj}) {
            if (c->have && c->applied) {
                if (Store(Op::Unhide, *c) == Res::Written)
                    ++put_back;
            }
            if (c->have && c->applied) { // not restorable now (deferred): keep it in the ledger, the same object seen again is put back to its true original
                RememberLedger(*c);
                ++left;
            }
        }
    }
    if (put_back || left)
        Log("the new plan left out a root that was hidden: " + std::to_string(put_back) + " field(s) put back, " + std::to_string(left) + " kept in the ledger");
    stats_.kept += static_cast<u64>(kept);
    replan_note_ = kept ? "kept " + std::to_string(kept) + " hidden field(s) of the same root, no new store" : std::string{};
    if (kept)
        Log("the new plan is the same root: " + std::to_string(kept) + " remembered field(s) kept with their originals, no new store");
}

// The logical parent: Slot -> PanelSlot.Parent inside one tree, else the UserWidget that owns the tree.
u64 HudHider::ParentOf(u64 widget) {
    u64 slot = 0, parent = 0;
    if (ue_.ReadPtr(widget + (slot_off_ ? slot_off_ : Lay::WidgetSlot), slot) && slot && ue_.VerifyObject(slot) &&
        ue_.ReadPtr(slot + (parent_off_ ? parent_off_ : Lay::PanelSlotParent), parent) && parent && ue_.VerifyObject(parent))
        return parent;
    McdUe::ObjectHeader h;
    if (ue_.ReadHeader(widget, h) && h.outer && ue_.InstanceIsA(h.outer, "WidgetTree")) {
        McdUe::ObjectHeader t;
        if (ue_.ReadHeader(h.outer, t) && t.outer && ue_.VerifyObject(t.outer))
            return t.outer;
    }
    return 0;
}

// The staged report: one section per call (each a few dozen reads), so it never costs a sample more than a fraction of a millisecond. Returns true when
// the last section is done. The first four reports are in full; later ones are one line.
std::string HudHider::ChainText(const Chain& c) {
    std::string out;
    for (std::size_t i = 0; i < c.nodes.size(); ++i) {
        if (i >= static_cast<std::size_t>(kMaxChain)) {
            out += " ... (" + std::to_string(c.nodes.size() - i) + " more levels)";
            break;
        }
        const auto it = node_idx_.find(c.nodes[i]);
        const std::string cls = it == node_idx_.end() ? std::string("?") : classes_[objs_[it->second].cls].name;
        out += (i ? std::string(" <") + c.links[i - 1] + "< " : std::string{}) + cls;
    }
    return out + " | end: " + c.end;
}

bool HudHider::ReportStep(bool idle_ok) {
    // the long report is the log-only package's (stage 0), and only on a sample no other section wants; every other selection logs one line (the report of the default package
    // took the heavy slot for 1 s after every switch to the HUD page)
    const bool long_form = cfg_.stage == 0 && report_count_ < 4;
    (void)idle_ok; // the long report runs in the HIDE lane's own samples (its lane gets one sample in four while the HUD lane has a pass to run, the HUD lane's reads are not in it)
    if (!long_form) { // one line
        Log("selection " + std::to_string(stats_.scans) + ": " + std::to_string(objs_.size()) + " nodes, dock widgets " + std::to_string(sel_.dock.size()) + ", mode " + std::to_string(sel_.mode) +
            ", " + sel_.reason);
        ++report_count_;
        return true;
    }
    const int step = report_step_++;
    std::string why;
    if (step == 0) {
        Log("REPORT " + std::to_string(report_count_ + 1) + " stage " + std::to_string(cfg_.stage) + " (stage 0 writes nothing; the lines below say what stages 1 and 2 would store)");
        u32 hudflag = 0;
        u64 flag87c = world_.controller && ue_.Get(world_.controller + Lay::ControllerHudFlag, hudflag) ? hudflag : 0;
        Log("player controller " + Hex(world_.controller) + " class " + ue_.ClassName(world_.controller) + " pawn " + Hex(world_.pawn) + " class " + ue_.ClassName(world_.pawn) +
            " [PC+0x87c]=" + std::to_string(flag87c) + "; seeded nodes " + std::to_string(objs_.size()) + (objs_.size() >= kMaxNodes ? " (NODE CAP)" : "") + ", tops " +
            std::to_string(tops_.size()));
        Live lh;
        if (world_.hud && ReadLive(world_.hud, lh, why))
            Log("MyHUD " + Hex(world_.hud) + " class " + lh.cls_name + " object flags " + Hex(lh.flags) + " item flags " + Hex(lh.item_flags) + " serial " + std::to_string(lh.serial));
        else
            Log("MyHUD " + Hex(world_.hud) + " not usable: " + why);
        return false;
    }
    if (step == 1) { // the three anchors
        for (int i = 0; i < 3; ++i) {
            const u64 a = chains_[static_cast<std::size_t>(i)].anchor;
            if (!a) {
                Log("anchor " + std::to_string(i) + ": none from the module");
                continue;
            }
            Live la;
            if (!ReadLive(a, la, why)) {
                Log("anchor " + std::to_string(i) + " " + Hex(a) + " not usable: " + why);
                continue;
            }
            SlateRef sr;
            std::string sw_why;
            const int sc = ResolveSlateCode(a, sr, sw_why);
            VisRead vr;
            ReadVis(a, sc == 0 ? sr.sw : 0, vr);
            // the four raw Slate words and their strong counts, so a wrong controller offset shows up in the log instead of as "not live"
            u64 gc = 0, gcc = 0, my = 0, myc = 0;
            s32 n1 = -1, n2 = -1;
            ue_.ReadPtr(a + Lay::WidgetMyGc, gc);
            ue_.ReadPtr(a + Lay::WidgetMyGcCtl, gcc);
            ue_.ReadPtr(a + Lay::WidgetMy, my);
            ue_.ReadPtr(a + Lay::WidgetMyCtl, myc);
            if (gcc)
                ue_.Get(gcc + Lay::CtlStrong, n1);
            if (myc)
                ue_.Get(myc + Lay::CtlStrong, n2);
            Log("anchor " + std::to_string(i) + " " + Hex(a) + " " + ue_.ObjectName(a) + " class " + la.cls_name + " (array index " + std::to_string(la.index) + ") slate " +
                (sc == 0 ? std::string(sr.which == 1 ? "MyGCWidget " : "MyWidget ") + Hex(sr.sw) + " strong " + std::to_string(sr.strong) : "NONE (" + sw_why + ")") + " visibility uobject " +
                std::to_string(vr.uvis) + " slate " + Hex(vr.svis) + "/" + Hex(vr.sset) + (vr.bound() ? " BOUND" : " unbound") + " raw gc " + Hex(gc) + "/" + Hex(gcc) + "=" + std::to_string(n1) + " my " + Hex(my) + "/" + Hex(myc) + "=" +
                std::to_string(n2));
        }
        return false;
    }
    if (step == 2) { // the chains to the top
        for (int i = 0; i < 3; ++i)
            if (chains_[static_cast<std::size_t>(i)].anchor)
                Log("chain " + std::to_string(i) + " (" + std::to_string(chains_[static_cast<std::size_t>(i)].nodes.size()) + " levels; S slot parent, O outer): " +
                    ChainText(chains_[static_cast<std::size_t>(i)]));
        return false;
    }
    if (step == 3) { // the selection
        Log("dock widgets: " + std::to_string(sel_.dock.size()) + " live in the walked tree(s), " + std::to_string(sel_.dock_all) + " there by class, " + std::to_string(sel_.groups) +
            " top-level group(s)");
        for (std::size_t i = 0; i < sel_.candidates.size() && i < 8; ++i) {
            const Candidate& c = sel_.candidates[i];
            Log("candidate " + std::to_string(i + 1) + " " + Hex(c.addr) + " " + c.cls + " covers " + std::to_string(c.covers) + "/" + std::to_string(c.total) + ", subtree " +
                std::to_string(c.subtree) + " (" + std::to_string(c.under_dock) + " under dock widgets): " + c.verdict);
        }
        if (sel_.candidates.size() > 8)
            Log("(" + std::to_string(sel_.candidates.size() - 8) + " more candidates not listed)");
        std::map<std::string, int> foreign;
        for (const Candidate& c : sel_.candidates)
            for (const auto& f : c.foreign)
                foreign[f.first] = std::max(foreign[f.first], f.second);
        if (!foreign.empty()) {
            std::string t;
            for (const auto& kv : foreign)
                t += (t.empty() ? "" : ", ") + kv.first + " x" + std::to_string(kv.second);
            Log("foreign UserWidget classes that disqualified candidates: " + t);
        }
        std::string rt;
        for (const u64 r : sel_.roots)
            rt += " " + Hex(r) + "(" + ue_.ClassName(r) + ")";
        Log(std::string("selection: ") + (sel_.mode == 1 ? "ONE ROOT" : sel_.mode == 2 ? "PER-GROUP FALLBACK" : "NO ROOT") + ", " + sel_.reason + ", roots:" + (rt.empty() ? " none" : rt) +
            ", dock widgets not covered: " + std::to_string(sel_.uncovered.size()));
        if (!sel_.roots.empty())
            Log("root subtree classes: " + root_hist_);
        return false;
    }
    if (step == 4) { // invalidation boxes on the anchors' paths
        std::string boxes;
        for (int i = 0; i < 3; ++i) {
            const Chain& c = chains_[static_cast<std::size_t>(i)];
            std::size_t root_at = c.nodes.size();
            for (std::size_t k = 0; k < c.nodes.size(); ++k)
                if (std::find(sel_.roots.begin(), sel_.roots.end(), c.nodes[k]) != sel_.roots.end()) {
                    root_at = k;
                    break;
                }
            for (std::size_t k = 0; k < c.nodes.size(); ++k) {
                const auto it = node_idx_.find(c.nodes[k]);
                if (it != node_idx_.end() && FactsOf(objs_[it->second].cls).inval)
                    boxes += " [chain " + std::to_string(i) + "] " + Hex(c.nodes[k]) + " " + ue_.ObjectName(c.nodes[k]) +
                             (root_at == c.nodes.size() ? "" : k < root_at ? " (inside the root)" : k == root_at ? " (is the root)" : " (above the root)");
            }
        }
        Log("invalidation boxes on the anchors' paths:" + (boxes.empty() ? std::string(" none") : boxes));
        return false;
    }
    if (step >= 6) { // what is around the root, and the plate object's bytes
        if (!around_active_ && step == 6) {
            if (!roots_.empty())
                AroundBegin(roots_[0].uw);
            else if (!sel_.roots.empty())
                AroundBegin(sel_.roots[0]);
            else {
                ReportPlate();
                ++report_count_;
                return true;
            }
        }
        if (!AroundStep(3)) {
            --report_step_; // the next call continues the same step
            return false;
        }
        ++report_count_;
        return true;
    }
    // step 5: the plate and the exact stores
    if (world_.valid) {
        u8 now = 0xff;
        ue_.Read(world_.bg + Lay::BgVisible, &now, 1);
        Live lb;
        std::string ph;
        if (ReadLive(world_.bg, lb, ph))
            Log("hotbar background " + Hex(world_.bg) + " class " + lb.cls_name + " (expected " + cfg_.bg_class + ", " + (ue_.InstanceIsA(world_.bg, cfg_.bg_class) ? "match" : "NO MATCH") +
                ") outer " + Hex(lb.outer) + (lb.outer == world_.hud ? " = the HUD" : " (NOT the HUD)") + " visible byte [+0x28] = " + std::to_string(now));
        else
            Log("hotbar background " + Hex(world_.bg) + " not usable: " + ph);
        {
            std::string dw;
            const bool drawn = DockDrawn(dw);
            Log("would W3 (stage 2 only): " + (now == 1 ? "store 1 byte 00 at " + Hex(world_.bg + Lay::BgVisible) + " (now 1)" : std::string("the plate byte at ") + Hex(world_.bg + Lay::BgVisible) + " reads " + std::to_string(now) + " (the plate is not drawn now)") +
                "; the game sets this byte itself on events (its Blueprint calls SetHotbarBackgroundVisibility, 0x1008960 through the exec thunk 0x14c43c0): 1 while the dock is drawn, 0 on the map screen, in cutscenes, on the death screen and in the pause menu; there is no stored source flag to read. Stage 2 puts a 1 back to 0 whenever it appears (counted as plate reasserts) and on a restore writes 1 only if the dock is drawn now (now: " +
                (drawn ? "yes" : "no") + ", " + dw + "), else the byte stays 0");
        }
    } else {
        Log("would W3: no HUD or plate in the world, nothing to store");
    }
    for (const RootT& r : roots_) {
        SlateRef sref;
        std::string sw_why;
        const int sc = ResolveSlateCode(r.uw, sref, sw_why);
        VisRead vr;
        ReadVis(r.uw, sc == 0 ? sref.sw : 0, vr);
        Log("would W2 (stage 1): store 1 byte 02 (ESlateVisibility::Hidden) at " + Hex(r.uw + Lay::WidgetVisibility) + " on " + Hex(r.uw) + " " + r.cls + " (now " + std::to_string(vr.uvis) +
            (vr.ok_u ? ")" : ", UNREADABLE)"));
        if (sc == 0) {
            const u8 want_ev = Lay::EvOf(vr.uvis);
            const bool agree = want_ev == vr.svis;
            Log("would W1 (stage 1): store 2 bytes 04 01 (EVisibility::Hidden, IsSet) at " + Hex(sref.sw + Lay::SlateVis) + " on the " + (sref.which == 1 ? "MyGCWidget" : "MyWidget") + " " + Hex(sref.sw) +
                " (now " + Hex(vr.svis) + " " + Hex(vr.sset) + "); getter pointer " + Hex(vr.getter) + " size " + std::to_string(vr.gsize) + ": " + (vr.bound() ? "BOUND, a store is refused" : "unbound") +
                (agree ? "; sides agree" : "; THE TWO SIDES DIFFER (UObject " + std::to_string(vr.uvis) + " maps to " + Hex(want_ev) + "): a store would be deferred") +
                "; layout cache " + Hex(vr.cache) + "/" + Hex(vr.cache_ctl) + (vr.cache ? " (the root itself sits in a cache: a hide may need the game's own invalidation)" : " (none on the root)") +
                "; Hidden keeps the dock's space (Collapsed would not)");
        } else
            Log("would W1 (stage 1): not possible now: " + sw_why);
    }
    {
        // every UserWidget class the walk reached below the chosen root(s), so one report shows whether anything outside the dock is in the plan
        std::map<std::string, int> per;
        for (const Obj& o : objs_) {
            const auto cf = classes_.find(o.cls);
            if (cf != classes_.end() && cf->second.user)
                ++per[cf->second.name];
        }
        std::string line;
        int part = 0;
        for (const auto& kv : per) {
            line += (line.empty() ? "" : ", ") + kv.first + (kv.second > 1 ? " x" + std::to_string(kv.second) : "");
            if (line.size() > 600) {
                Log("plan classes " + std::to_string(++part) + ": " + line);
                line.clear();
            }
        }
        if (!line.empty())
            Log("plan classes " + std::to_string(++part) + ": " + line);
    }
    if (cfg_.stage == 0)
        Log("stage 0: nothing is written. Set \"mcd_hide_stage\" in the manifest to 1 (the root's two visibility fields) or 2 (and the plate) to allow the stores above, only while the page's switch is on");
    return false;
}

// ---- the surroundings of the root (stage 0 report, read only) --------------------------------------------------------------------------------
static std::string Flt(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%g", static_cast<double>(v));
    return b;
}

std::string HudHider::DescribeWidget(u64 w) {
    std::string out = Hex(w) + " " + ue_.ClassName(w) + " '" + ue_.ObjectName(w) + "'";
    if (!ue_.InstanceIsA(w, "Widget"))
        return out + " (not a widget)";
    u8 uv = 0xff;
    ue_.Read(w + Lay::WidgetVisibility, &uv, 1);
    float uo = -1, so = -1;
    ue_.Get(w + 0xb8, uo);
    SlateRef sr;
    std::string why;
    const int sc = ResolveSlateCode(w, sr, why);
    VisRead vr;
    ReadVis(0, sc == 0 ? sr.sw : 0, vr);
    if (sc == 0)
        ue_.Get(sr.sw + 0xb8, so);
    out += " vis u" + std::to_string(uv) + " s" + (sc == 0 ? Hex(vr.svis) + (vr.bound() ? "(BOUND)" : "") : std::string("none")) + " opacity u" + Flt(uo) + " s" + Flt(so);
    u64 slot = 0;
    if (ue_.ReadPtr(w + (slot_off_ ? slot_off_ : Lay::WidgetSlot), slot) && slot && ue_.VerifyObject(slot)) {
        const std::string sc2 = ue_.ClassName(slot);
        out += " slot " + sc2;
        float f[10] = {};
        for (int i = 0; i < 10; ++i)
            ue_.Get(slot + 0x38 + 4 * static_cast<u64>(i), f[i]);
        if (sc2.find("CanvasPanelSlot") != std::string::npos) { // LayoutData at +0x38: offsets L T R B, anchors min x y, max x y, alignment x y; ZOrder at +0x64
            u32 z = 0;
            ue_.Get(slot + 0x64, z);
            out += " offsets " + Flt(f[0]) + "," + Flt(f[1]) + "," + Flt(f[2]) + "," + Flt(f[3]) + " anchors " + Flt(f[4]) + "," + Flt(f[5]) + "," + Flt(f[6]) + "," + Flt(f[7]) + " align " +
                   Flt(f[8]) + "," + Flt(f[9]) + " z " + std::to_string(z);
        } else { // padding and size/alignment words of the box and overlay slots (+0x38.. as floats; the exact meaning depends on the slot class)
            out += " words";
            for (int i = 0; i < 8; ++i)
                out += " " + Flt(f[i]);
        }
    }
    return out.size() > 420 ? out.substr(0, 420) : out;
}

static std::string LowerAscii(std::string s) {
    for (char& ch : s)
        if (ch >= 'A' && ch <= 'Z')
            ch = static_cast<char>(ch - 'A' + 'a');
    return s;
}

// kinds: 0 up (a = node, n = depth), 1 children of a panel (a = panel, n = depth), 2 one child (a = slot array data, n = index, panel in the next task field via around_panels_), 3 the plate lines
void HudHider::AroundBegin(u64 root) {
    around_q_.clear();
    around_i_ = 0;
    around_panels_.clear();
    around_root_ = root;
    around_active_ = true;
    Log("AROUND root " + Hex(root) + ": the ancestors, nearest first, then the children of its two nearest panels (and of any MainHUD or MapOverlay panel among them)");
    around_q_.push_back({0, root, 0});
}

bool HudHider::AroundStep(int max_tasks) {
    for (int done = 0; done < max_tasks && around_i_ < around_q_.size(); ++done) {
        const AroundTask t = around_q_[around_i_++];
        if (t.kind == 0) {
            const u64 cur = t.a;
            const u64 par = ParentOf(cur);
            Log("up " + std::to_string(t.n) + ": " + DescribeWidget(cur));
            if (IsPlayerHud(cur))
                hud_panel_ = cur;
            if (par && t.n < 2 && wp_.ok && ue_.InstanceIsA(par, "PanelWidget"))
                around_panels_.push_back(par);
            if (!par) {
                McdUe::ObjectHeader h;
                if (ue_.ReadHeader(cur, h) && h.outer)
                    Log("up end: outer " + Hex(h.outer) + " " + ue_.ClassName(h.outer) + " '" + ue_.ObjectName(h.outer) + "'");
            } else if (t.n + 1 < 14) {
                around_q_.push_back({0, par, t.n + 1});
            }
            if ((!par || t.n + 1 >= 14) && around_i_ >= around_q_.size()) {
                for (const u64 p : around_panels_)
                    around_q_.push_back({1, p, 0});
                around_q_.push_back({3, 0, 0});
            }
        } else if (t.kind == 1) {
            McdUe::TArrayHeader th;
            if (!ue_.ReadTArray(t.a + wp_.panel_slots, th) || th.num <= 0 || th.num > 512 || !PlausiblePtr(th.data)) {
                Log("children of " + Hex(t.a) + ": the slot array is not readable");
                continue;
            }
            Log("children of " + Hex(t.a) + " " + ue_.ClassName(t.a) + " '" + ue_.ObjectName(t.a) + "' (" + std::to_string(th.num) + (th.num > 24 ? ", first 24" : "") + "):");
            for (s32 i = 0; i < th.num && i < 24; ++i) {
                u64 slot = 0;
                if (ue_.ReadPtr(th.data + static_cast<u64>(i) * 8, slot) && slot)
                    around_q_.push_back({2, slot, i + (t.n << 8)});
            }
        } else if (t.kind == 2) {
            u64 child = 0;
            if (!ue_.ReadPtr(t.a + wp_.slot_content, child) || !child)
                continue;
            Log("  child " + std::to_string(t.n & 0xff) + (child == around_root_ ? " (the root)" : "") + ": " + DescribeWidget(child));
            const int depth = t.n >> 8;
            const std::string lo = LowerAscii(ue_.ObjectName(child));
            if (depth < 2 && (lo.find("mainhud") != std::string::npos || lo.find("mapoverlay") != std::string::npos) && ue_.InstanceIsA(child, "PanelWidget"))
                around_q_.push_back({1, child, depth + 1});
        } else {
            ReportPlate();
        }
    }
    if (around_i_ >= around_q_.size() && !around_q_.empty() && around_q_.back().kind == 3) {
        around_active_ = false;
        around_q_.clear();
        around_i_ = 0;
        return true;
    }
    if (around_i_ >= around_q_.size() && around_active_ && (around_q_.empty() || around_q_.back().kind != 3)) {
        around_active_ = false; // nothing more was queued (an unreadable chain)
        return true;
    }
    return false;
}

// on the device the widget is the object 'UMG_PlayerHUD_C_0' of the class UMG_PlayerHUD_C, not an object named PlayerHUD.
bool HudHider::IsPlayerHud(u64 w) {
    const std::string n = LowerAscii(ue_.ObjectName(w));
    if (n == "playerhud" || n.compare(0, 15, "umg_playerhud_c") == 0)
        return true;
    return LowerAscii(ue_.ClassName(w)) == "umg_playerhud_c";
}

u64 HudHider::FindPlayerHud(bool force) {
    if (hud_panel_) { // a light check only (ReadLive has side effects on the failure bookkeeping): still a registered object with the same name
        if (ue_.VerifyObject(hud_panel_) && IsPlayerHud(hud_panel_))
            return hud_panel_;
        hud_panel_ = 0;
    }
    if (roots_.empty())
        return 0;
    // one walk per plan, a few more while it is not found (the tree may not be complete yet), then one every 256 ticks
    if (!force && hud_find_tries_ >= 3 && ticks_ - hud_find_tick_ < 256)
        return 0;
    ++hud_find_tries_;
    hud_find_tick_ = ticks_;
    std::vector<u64> starts;
    if (!sel_.roots.empty())
        starts.push_back(sel_.roots[0]);
    for (const RootT& r : roots_)
        starts.push_back(r.uw);
    for (const u64 s : starts) {
        u64 cur = s;
        for (int depth = 0; depth < 16 && cur; ++depth) {
            if (IsPlayerHud(cur)) {
                hud_panel_ = cur;
                return cur;
            }
            cur = ParentOf(cur);
        }
        break; // the first start is the selected root; the same chain is not walked twice
    }
    return 0;
}

// The rule that decides what the plate byte is restored to.
bool HudHider::DockDrawn(std::string& why) {
    u8 hv = 0xff;
    if (!world_.hud || !ue_.Read(world_.hud + Lay::HudVisible, &hv, 1) || hv == 0) {
        why = "HUD bIsVisible is " + std::to_string(hv);
        return false;
    }
    for (const RootT& r : roots_)
        if (r.slate.have && (r.slate.orig[0] == Lay::EvCollapsed || r.slate.orig[0] == Lay::EvHidden)) {
            why = "the root was hidden by the game";
            return false;
        }
    if (const u64 p = FindPlayerHud(true)) {
        SlateRef sr;
        std::string w;
        VisRead v;
        if (ResolveSlateCode(p, sr, w) == 0 && ReadVis(p, sr.sw, v) && v.ok_s) {
            if (v.svis != Lay::EvVisible && v.svis != Lay::EvSelfHitTestInvisible && v.svis != Lay::EvHitTestInvisible) {
                why = "PlayerHUD is " + Hex(v.svis);
                return false;
            }
        }
    }
    why = "the dock is drawn";
    return true;
}

void HudHider::RefreshTimeline() {
    std::string t;
    if (world_.valid) {
        u8 hv = 0xff;
        ue_.Read(world_.hud + Lay::HudVisible, &hv, 1);
        // the byte is shown only while the module holds it (hiding), or in the log-only stage (one read per text). With the switch off nothing reads it, so the text shows a dash instead of the
        // value of the last time.
        std::string pb = "-";
        if (cfg_.stage == 0) {
            ue_.Read(world_.bg + Lay::BgVisible, &plate_seen_, 1);
            pb = std::to_string(plate_seen_);
        } else if (gate_open_ && plate_seen_ != 0xff) {
            pb = std::to_string(plate_seen_);
        } else {
            plate_seen_ = 0xff;
        }
        t += " plate byte " + pb + " hudvis " + std::to_string(hv);
    }
    if (!roots_.empty() && plan_ready_) {
        if (!hud_panel_)
            FindPlayerHud();
        if (hud_panel_) {
            u8 uv = 0xff;
            ue_.Read(hud_panel_ + Lay::WidgetVisibility, &uv, 1);
            SlateRef sr;
            std::string w;
            u8 sv = 0xff;
            if (ResolveSlateCode(hud_panel_, sr, w) == 0)
                ue_.Read(sr.sw + Lay::SlateVis, &sv, 1);
            t += " playerhud u" + std::to_string(uv) + " s" + Hex(sv);
        }
    }
    timeline_ = t;
}

void HudHider::ReportPlate() {
    if (!world_.valid) {
        Log("plate bytes: no plate object");
        return;
    }
    u8 b[0x20] = {};
    u32 size = 0;
    Live lb;
    std::string why;
    if (!ReadLive(world_.bg, lb, why) || !ue_.Get(lb.cls + McdUe::Off::StructSize, size)) {
        Log("plate bytes: object not usable (" + why + ")");
        return;
    }
    const std::size_t n = std::min<std::size_t>(sizeof b, size > 0x20 ? size - 0x20 : 0);
    if (n && ue_.Read(world_.bg + 0x20, b, n))
        Log("plate object " + Hex(world_.bg) + " class size " + Hex(size) + " bytes [0x20..0x" + Hex(0x20 + n).substr(2) + "): " + Bytes(b, n) + " (+0x28 is the visible byte read by Draw 0x1009090)");
    u8 hv = 0xff;
    ue_.Read(world_.hud + Lay::HudVisible, &hv, 1);
    Log("HUD " + Hex(world_.hud) + " bIsVisible [+0x420] = " + std::to_string(hv) + " (never written); Draw 0x1009090 returns at once when [plate+0x28] is 0, else it draws solid black quads (colour 0,0,0,1) through 0x2ce4d30");
}

} // namespace McdHide
