#include "atlas/places.h"

#include <array>
#include <cassert>
#include <climits>
#include <cstring>

namespace {
using namespace spira::atlas;

void check_name(const char* text) {
    assert(text && *text && std::strlen(text) <= 23);
    for (; *text; ++text) assert(*text >= 32 && *text <= 126);
}

void check_table(bool sequel) {
    const int count = region_count(sequel);
    assert(count > 0 && count <= 64);
    assert(!region(sequel, -1) && !region(sequel, count));
    int nodes = 0;
    for (int r = 0; r < count; ++r) {
        const auto& map = *region(sequel, r);
        check_name(map.name);
        assert((map.x == -1 && map.y == -1) ||
               (map.x >= 0 && map.x <= 1000 && map.y >= 0 && map.y <= 1000));
        assert(map.count > 0 && map.count <= 64 && map.places);
        nodes += map.count;
        for (int i = 0; i < map.count; ++i) {
            const auto& node = map.places[i];
            check_name(node.name);
            assert(node.x >= 0 && node.x <= 1000 && node.y >= 0 && node.y <= 1000);
            assert(node.room > 0 && node.room < 480);
            assert(!(node.poi & ~(Save | Shop | Inn | Transport | Landmark)));
            int region_id = -1, item = -1;
            // A duplicate canonical room or an alias shadowing a canonical
            // room fails this round trip.
            assert(locate(sequel, node.room, region_id, item));
            assert(region_id == r && item == i);
            for (int j = 0; j < i; ++j) {
                const auto& other = map.places[j];
                assert(node.x != other.x || node.y != other.y);
            }
        }
        std::array<bool, 64> reached{};
        reached[0] = true;
        for (int pass = 1; pass < map.count; ++pass) {
            for (int i = 0; i < map.link_count; ++i) {
                const auto& link = map.links[i];
                assert(link.a >= 0 && link.a < map.count);
                assert(link.b >= 0 && link.b < map.count && link.b != link.a);
                if (reached[link.a] || reached[link.b])
                    reached[link.a] = reached[link.b] = true;
            }
        }
        for (int i = 0; i < map.count; ++i) assert(reached[i]);
    }
    int ids = 0;
    for (int room = 1; room < 480; ++room) {
        int r, i;
        if (!locate(sequel, room, r, i)) continue;
        ++ids;
        const int key = region(sequel, r)->places[i].room;
        assert(services(sequel, room, 360, 2) == services(sequel, key, 360, 2));
    }
    assert(nodes >= (sequel ? 167 : 209));
    assert(ids >= (sequel ? 214 : 265));
}

void known(bool sequel, int id, const char* area, const char* label, int canonical) {
    int r, i;
    assert(locate(sequel, id, r, i));
    const auto& map = *region(sequel, r);
    assert(!std::strcmp(map.name, area));
    assert(!std::strcmp(map.places[i].name, label));
    assert(map.places[i].room == canonical);
}

void unknown(bool sequel, int id) {
    int r = 10, i = 12;
    assert(!locate(sequel, id, r, i) && r == -1 && i == -1);
    assert(!services(sequel, id, 3400, 5));
}
}  // namespace

int main() {
    using namespace spira::atlas;
    check_table(false);
    check_table(true);
    for (int id : {INT_MIN, -1, 0, 23, 348, 349, 65535, INT_MAX}) {
        unknown(false, id);
        unknown(true, id);
    }
    for (int id : {132, 143, 165, 347}) unknown(false, id);
    for (int id : {16, 59, 168, 176, 188, 191, 285, 342, 356, 645}) unknown(true, id);

    known(false, 368, "Zanarkand", "Harbor", 368);
    known(false, 376, "Zanarkand", "Overpass", 376);
    known(false, 370, "Zanarkand", "Stadium", 371);
    known(false, 389, "Zanarkand", "Main roadway", 389);
    known(false, 49, "Submerged Ruins", "Underwater hall", 49);
    known(false, 70, "Besaid", "Beach", 19);
    known(false, 123, "Luca", "Stadium gate", 123);
    known(false, 267, "Luca", "Dock 2", 86);
    known(false, 311, "Mt. Gagazet", "Summit", 311);
    known(false, 194, "Airship", "Bridge", 194);

    known(true, 311, "Luca", "Stadium", 311);
    known(true, 184, "Luca", "Stadium gate", 156);
    known(true, 185, "Luca", "Dock 1", 157);
    known(true, 186, "Luca", "Dock 2", 158);
    known(true, 187, "Luca", "Dock 3", 159);
    known(true, 182, "Celsius", "Bridge", 182);
    known(true, 194, "Celsius", "Engine room", 194);
    known(true, 123, "Besaid", "Ancient road", 123);
    known(true, 60, "Moonflow", "South wharf", 60);

    assert(!(services(false, 389, 15, -1) & Save));
    assert(services(false, 389, 16, -1) & Save);
    assert(services(false, 144, 134, -1) & Shop);
    assert(!(services(false, 70, 114, -1) & Transport));
    assert(services(false, 19, 218, -1) & Transport);
    assert(services(false, 243, 1300, -1) == (Inn | Save));
    assert(!(services(false, 194, 1950, -1) & Transport));
    assert(services(false, 255, 2900, -1) & Transport);
    assert(services(true, 182, -1, 1) == (Save | Transport));
    assert(services(true, 193, -1, 1) == (Shop | Inn));
    assert(services(true, 133, -1, 1) & Shop);
    assert(services(true, 126, -1, 1) & Save);
    assert(services(true, 35, -1, 2) & Save);
    assert(!(services(true, 35, -1, -1) & Save));
    assert(services(true, 169, -1, 5) & Save);
    assert(services(true, 169, -1, 1) & Save);
    assert(!(services(true, 169, -1, 4) & Save));
    assert(!(services(true, 311, -1, 1) & (Shop | Save | Inn | Transport)));
    assert(!(services(true, 120, -1, 1) & Save));
    assert(services(true, 120, -1, 2) & Save);
    assert(services(true, 180, -1, 1) == (Save | Shop));
    assert(services(true, 170, -1, 2) == (Save | Shop));
    assert(services(true, 173, -1, 3) == Save);
    assert(services(true, 215, -1, 3) == Save);
    assert(services(true, 142, -1, 2) == (Save | Shop));
    assert(services(true, 142, -1, 5) == Save);
    assert(services(false, 267, 425, -1) & Save);
    assert(!(services(false, 86, 514, -1) & Save));
    assert(services(false, 235, 1000, -1) & Save);
}
