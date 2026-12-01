// Exercise the actual module callbacks with independent synthetic game snapshots.
#include "0100606026F12000.cpp"
#include <iostream>
#include <sstream>
#include <fstream>
#ifdef FFR_PROFILE
#include "profile.h"
#endif

namespace {
struct Host {
    EdenDsmodHostApi api{};
    std::map<std::string, std::string> snapshot;
    int turn = 0, reads = 0, images = 0, publications = 0;
    size_t bytes = 0;

    Host() {
        api.userdata = this;
        api.publish_i64 = [](void* p, const char* k, int64_t v) { static_cast<Host*>(p)->put(k, std::to_string(v)); };
        api.publish_text = [](void* p, const char* k, const char* v) { static_cast<Host*>(p)->put(k, v); };
        api.publish_f64 = [](void* p, const char* k, double v) { static_cast<Host*>(p)->put(k, std::to_string(v)); };
        api.get_i64 = [](void* p, const char* k, int64_t d) -> int64_t {
            return std::string(k) == "@flag:ffr.turn_view" ? static_cast<Host*>(p)->turn : d;
        };
        api.read_memory = [](void* p, uint64_t, void*, size_t n) -> EdenDsmodBool {
            auto& h = *static_cast<Host*>(p);
            ++h.reads;
            h.bytes += n;
            return EDEN_DSMOD_FALSE;
        };
    }
    void put(const std::string& k, const std::string& v) {
        ++publications;
        snapshot[k] = v;
    }
    void publish(Instance& in) {
        snapshot.clear();
        in.ticks = 1;  // intermediate sample: publish the injected reader snapshot
        Sample(&in, &api);
    }
};

void Replay(int id, const std::string& mutation) {
#ifdef FFR_PROFILE
    profile = {};
#endif
    Host host;
    Instance in;
    in.host = host.api;
    auto& s = in.state;
    auto& v = in.view;
    int seed = id % 16;
    s.in_game = s.save_ok = true;
    s.money = 51 * seed;
    s.party = {1001};
    s.units.resize(1);
    s.units[0].id = 1001;
    s.units[0].hp = seed + 10;
    std::ostringstream trace;
    switch (id / 16) {
    case 0: {
        auto& m = s.map;
        for (int scene = 0; scene < 4; ++scene) {
            m.valid = scene != 1;
            m.map_id = seed + scene;
            m.texture = scene == 0 ? "town" : "dungeon";
            m.bw = m.bh = 100 + seed;
            m.world = scene == 3;
            m.islands = {{1,"world",0,0,500,500}};
            m.icons = {{double(seed), double(scene), "shop"}};
            if (mutation == "marker" || m.world) m.icons.clear();
            in.frame = Frame(m);
            v.map_ok = MapAvailable(&in,s);
            OnAction(&in,"tab",ffr::kTabMap);
            host.publish(in);
            trace << host.snapshot["ffr.map.town"] << host.snapshot["ffr.map.world"]
                  << host.snapshot["ffr.map.icon0.x"] << ',' << host.snapshot["ffr.map.icon0.src"] << '/';
        }
        break;
    }
    case 1: {
        ffr::TalkState read;
        read.valid = read.active = true;
        for (int step = 0; step < 36 + seed; ++step) {
            if (step == 18 && mutation == "reset") in.talk.seen.clear();
            read.active = step != 18;
            read.backlog.push_back({"Speaker",std::to_string(step + seed)});
            if (read.backlog.size() > 30) read.backlog.erase(read.backlog.begin());
            StepTalk(&in, read, s);
            if (step == 24) OnAction(&in,"dscroll",1);
        }
        trace << s.dialog_total << '/' << s.dialog.back().text;
        OnAction(&in,"dlatest",0);
        trace << '/' << s.dialog.back().text;
        break;
    }
    case 2: {
        v.tab = ffr::kTabBattle;
        s.in_battle = s.menu.valid = s.menu.open = true;
        s.menu.entries = {{2, seed + 1}};
        s.menu.cursor = 0;
        for (int i = 0; i < 2 + seed % 4; ++i) {
            ffr::BattleUnit u;
            u.enemy = i == 0;
            u.id = 40 + seed + i;
            u.hp = u.max_hp = 200;
            u.unit = i + 1;
            s.battle.push_back(u);
        }
        for (int phase = 0; phase < 4; ++phase) {
            host.turn = phase == 2;
            s.menu.state = phase == 1;
            s.result.showing = phase == 3;
            host.publish(in);
            trace << host.snapshot["ffr.battle_menu"] << host.snapshot["ffr.in_battle"];
            if (phase == 1) {
                int x = mutation == "target" ? 620 : 50 + seed;
                auto hit = ffr::BattleHit(s, x, 193 + seed);
                trace << '/' << hit.kind << ',' << hit.index;
            }
        }
        break;
    }
    case 3: {
        for (int i = 0; i < 4; ++i) {
            int tab = 1 + (i + seed) % 4;
            OnAction(&in,"tab",tab);
            host.publish(in);
            trace << host.snapshot["ffr.tab"] << host.snapshot["ffr.tabs"];
            if (tab == ffr::kTabParty) {
                OnAction(&in,"member",0);
                host.publish(in);
                trace << host.snapshot["ffr.party_detail"];
            }
        }
        break;
    }
    }
    // A colored synthetic header sprite checks the compositor's position and opacity.
    ffr::Font font;
    ffr::Image star{1,1,{251, 7, 181, 255}};
    ffr::Art art;
    art.regular = art.bold = art.title = &font;
    art.image = [&](const std::string& k) -> const ffr::Image* {
        ++host.images;
        return k.ends_with("T_HeaderStarIcon.uasset") ? &star : nullptr;
    };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    ffr::Canvas canvas(ffr::kW,ffr::kH);
    ffr::ComposePage(canvas,s,v,art);
    const auto& px = canvas.pixels();
    size_t pos = (50 * ffr::kW + 52) * 4;
    for (int c = 0; c < 4; ++c) trace << '/' << int(px[pos + c]);
    if (const char* dir = std::getenv("FFR_RENDER_DIR")) {
        std::ofstream out(std::string(dir) + "/" + std::to_string(id) + ".rgba", std::ios::binary);
        out.write(reinterpret_cast<const char*>(px.data()), px.size());
    }
#ifdef FFR_PROFILE
    // Exercise the ABI's image request, followed by 12 ticks of unavailable guest reads during loading.
    int loads = 0;
    auto receive = [](void* p, uint32_t, uint32_t, const uint8_t*, size_t) { ++*static_cast<int*>(p); };
    in.assets.tried = true;
    LoadImage(&in, &host.api, "module:ffr:page:1", &loads, receive);
    in.reader_ok = true;
    in.ticks = 0;
    for (int tick = 0; tick < 12; ++tick) Sample(&in, &host.api);
    const auto measured = profile;
    const auto scans = in.reader.Debug();
    std::cerr << id << " " << host.reads << " " << host.bytes << " " << host.publications
              << " " << in.serial << " " << host.images << " " << loads << " " << measured.hashes
              << " " << measured.allocations << " " << measured.bytes << " " << scans << "\n";
#endif
    std::cout << id << ' ' << trace.str() << ' ' << host.reads << ' ' << host.bytes << ' '
              << host.publications << ' ' << in.serial << ' ' << host.images << '\n';
}
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    for (int i = 2; i < argc; ++i) Replay(std::stoi(argv[i]), argv[1]);
}
