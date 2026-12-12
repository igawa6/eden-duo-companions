// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "kfl_scene.h"

#include "kfl_scan.h"

#include <cstring>
#include <vector>

namespace KflScene {
namespace {
constexpr std::size_t Chunk = 0x10000;
constexpr std::size_t MaxRejected = 4096; ///< forget the rejected descriptors past this

bool Rd(const ReadFn& read, u64 at, u64& out) {
    return read(at, &out, sizeof out);
}
} // namespace

bool Finder::Matches(const ReadFn& read, u64 desc) {
    u64 size, fields, name;
    char text[sizeof ClassName];
    return Rd(read, desc + ClassSizeAt, size) && size == ObjectSize &&
                     Rd(read, desc + ClassFieldsAt, fields) && fields == FieldCount &&
                     Rd(read, desc + ClassNameAt, name) && name && read(name, text, sizeof text) &&
                     std::memcmp(text, ClassName, sizeof text) == 0;
}

bool Finder::IsClass(const ReadFn& read, u64 desc) {
    if (not_class_.contains(desc))
        return false;
    if (is_class_.contains(desc))
        return true;
    const bool yes = Matches(read, desc);
    if (yes)
        is_class_.insert(desc);
    else {
        if (not_class_.size() >= MaxRejected)
            not_class_.clear();
        not_class_.insert(desc);
    }
    return yes;
}

void Finder::Forget() {
    class_ = 0;
    not_class_.clear(); // a reused heap can hold the class where a rejected word was
    is_class_.clear();
}

bool Finder::Holds(const ReadFn& read, u64 obj, const Heaps& h) const {
    u64 cls;
    return class_ && obj >= h.data_lo + ClassAt && obj + ObjectSize <= h.data_hi && Rd(read, obj - ClassAt, cls) &&
           cls == class_;
}

void Finder::Skip(u64 obj) {
    if (!obj)
        return;
    skipped_.insert(obj);
    if (obj_ == obj) {
        obj_ = 0;
        scan_at_ = obj + 8; // on past it
    }
}

void Finder::Rescan() {
    obj_ = scan_at_ = 0;
    skipped_.clear();
}

u64 Finder::Sample(const ReadFn& read, const Heaps& h, const Check& check) {
    if (!h.data_lo || h.data_hi <= h.data_lo || !h.sys_lo || h.sys_hi <= h.sys_lo) {
        obj_ = scan_at_ = data_lo_ = 0;
        return 0;
    }
    if (h.data_lo != data_lo_) { // another scene heap: search it from the start
        data_lo_ = h.data_lo;
        obj_ = scan_at_ = 0;
        skipped_.clear();
    }
    // the descriptor moves when the System heap is reused by the next scene: check it once per pass
    if (class_ && (class_ < h.sys_lo || class_ >= h.sys_hi || (scan_at_ == 0 && !Matches(read, class_))))
        Forget();
    if (obj_ && Holds(read, obj_, h))
        return obj_;
    obj_ = 0;
    if (scan_at_ < h.data_lo || scan_at_ >= h.data_hi) {
        scan_at_ = (h.data_lo + 7) & ~u64{7};
        pass_seen_ = pass_turned_down_ = pass_bad_ = 0;
    }
    const u64 end = h.data_hi - scan_at_ < Budget ? h.data_hi : scan_at_ + Budget;
    std::vector<unsigned char> buf(Chunk);
    bool stopped;
    pass_bad_ += KflScan::Sweep(read, scan_at_, end, buf, [&](u64 at, u64 w) {
        if (w < h.sys_lo || w >= h.sys_hi || (w & 7) != 0)
            return false;
        // any descriptor that checks out: a stale object can carry the scene before's copy
        if (w != class_ && !IsClass(read, w))
            return false;
        class_ = w;
        const u64 obj = at + ClassAt;
        if (skipped_.contains(obj) || !Holds(read, obj, h))
            return false;
        ++pass_seen_;
        if (check && !check(obj)) {
            ++pass_turned_down_;
            return false;
        }
        obj_ = obj;
        return true;
    }, stopped);
    if (!obj_ && end >= h.data_hi) { // a whole pass without it: the class may have moved, and what was
        skipped_.clear();             // skipped may have been the right one after all
        seen_ = pass_seen_, turned_down_ = pass_turned_down_, bad_pages_ = pass_bad_;
        if (class_)
            Forget();
    }
    scan_at_ = obj_ || end >= h.data_hi ? 0 : end;
    return obj_;
}

} // namespace KflScene
