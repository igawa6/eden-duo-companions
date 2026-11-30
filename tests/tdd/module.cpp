// Compile the native callback implementation into this host-only test translation unit.
#include "0100606026F12000.cpp"
#include <cassert>

void SessionChecks() {
    ffr::MapState map;
    map.valid = true;
    map.texture = "town";
    map.bw = map.bh = 100;
    map.icons = {{2, 3, "shop"}, {2, 3, "shop"}, {2, 3, "inn"}};
    assert(Frame(map).icons.size() == 2);
    map.icons.clear();
    assert(Frame(map).icons.empty());
    map.valid = false;
    assert(Frame(map).mode == 0);
}
