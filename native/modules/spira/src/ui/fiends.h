#pragma once
#include "live.h"
#include "tracker/hunts.h"

namespace spira::ui {
// Journal subpages have their own controls. They never reuse a checkbox or
// put a species, name, count or spoiler preference in persistent flags.
struct Fiends {
    enum Page { Closed, Areas, Hunt, Roster, Cups } page = Closed;
    int area = 0, target = 1;
    bool names = false;
    bool open() const { return page != Closed; }
    int slot() const { return 800 + int(page) * 16 + (page == Hunt ? area : 0); }
    bool operator!=(const Fiends& b) const {
        return page != b.page || area != b.area || target != b.target || names != b.names;
    }
    static int here(const Frame&);
    bool act(bool sequel, const Frame&, int action);
};
} // namespace spira::ui
