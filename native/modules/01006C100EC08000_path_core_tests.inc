// McdPath::Compute (mcd_path.h) on a synthetic memory: the constants as the game's data segment has them (slots filled by relocations, the S float 4-byte but not 8-byte aligned), the region graph
// as the disassembly describes it, a message for every failing check, the mapprobe dump and its replay, and the real NSO's constants when the image is present.
#include "mcd_path_dump.h"

struct PL {
    McdPath::Memory m;
    McdPath::In in;
    u64 main = 0x10000000, gp = 0x20000000, O = 0x20100000, next = 0x30000000;
    u64 regvec = 0, grid = 0, rows[200] = {}, edges = 0, reg[4] = {}, met[4] = {};
    static constexpr u64 kScAdd = 0x649dfd8, kSAdd = 0x649dfd4; // the relocation addends of the two slots in the real NSO
    u64 Alloc(u64 n) {
        const u64 a = (next + 15) & ~15ull;
        next = a + n + 16;
        const std::vector<u8> zero(static_cast<std::size_t>(n), 0);
        m.Write(a, zero.data(), zero.size());
        return a;
    }
    void WStr(u64 at, const std::string& t) {
        if (t.size() <= 22) {
            m.Put<u8>(at, static_cast<u8>(t.size() << 1));
            m.Write(at + 1, t.data(), t.size());
        } else {
            const u64 d = Alloc(t.size() + 1);
            m.Write(d, t.c_str(), t.size() + 1);
            m.Put<u64>(at, 1);
            m.Put<u64>(at + 8, t.size());
            m.Put<u64>(at + 16, d);
        }
    }
    void Edge(int n, long long a, long long b, const std::string& tag_a, const std::string& tag_b, int c0, int c1, int c2) {
        const u64 e = edges + 0x110ull * static_cast<u64>(n);
        m.Put<long long>(e, a);
        m.Put<long long>(e + 0x88, b);
        WStr(e + 8 + 0x48, tag_a);
        WStr(e + 0x90 + 0x48, tag_b);
        m.Put<s32>(e + 8 + 0x60, c0);
        m.Put<s32>(e + 8 + 0x64, c1);
        m.Put<s32>(e + 8 + 0x68, c2);
        m.Put<s32>(e + 0x90 + 0x60, c0 + 1000);
        m.Put<s32>(e + 0x90 + 0x64, c1);
        m.Put<s32>(e + 0x90 + 0x68, c2);
    }
    // regions 1 (hero), 2, 3; metrics 10, 4, 8; the hero stands at cell [141, 121] (x 14150, y 12150)
    PL(const std::string& tag12 = "door path 1", const std::string& tag13 = "fake path") {
        m.Put<float>(main + kScAdd, 0.01f);
        m.Put<float>(main + kSAdd, 100.0f);
        m.Put<u64>(main + McdPath::kSlotScale, main + kScAdd);
        m.Put<u64>(main + McdPath::kSlotSize, main + kSAdd);
        m.Put<u64>(gp + 0x488, O);
        m.Put<u8>(gp + 0x660, 0);
        const int metric[4] = {0, 10, 4, 8};
        regvec = Alloc(24);
        for (int i = 1; i <= 3; ++i) {
            reg[i] = Alloc(0x300);
            met[i] = Alloc(0x200);
            m.Put<s32>(met[i] + 0x188, metric[i]);
            m.Put<s32>(reg[i] + 0x250, 0);
            m.Put<s32>(reg[i] + 0x258, 0);
            m.Put<u64>(reg[i] + 0x260, met[i]);
            m.Put<s32>(reg[i] + 0x288, i);
            m.Put<s32>(reg[i] + 0x290, i * 3);
            m.Put<s32>(reg[i] + 0x2a0, i * 5);
            m.Put<s32>(reg[i] + 0x2b8, i * 7);
            m.Put<u64>(regvec + 8 * (i - 1), reg[i]);
        }
        m.Put<u64>(O + 0x5d0, regvec);
        m.Put<u64>(O + 0x5d8, regvec + 24);
        const int nrows = 160, ncols = 200;
        grid = Alloc(24 * nrows);
        for (int y = 0; y < nrows; ++y) {
            rows[y] = Alloc(2 * ncols);
            for (int x = 0; x < ncols; ++x) {
                u16 id = 0;
                if (y >= 110 && y < 130 && x >= 130 && x < 150)
                    id = 1;
                else if (y >= 110 && y < 140 && x >= 170 && x < 190)
                    id = 2;
                else if (y >= 110 && y < 130 && x >= 80 && x < 100)
                    id = 3;
                m.Put<u16>(rows[y] + 2 * x, id);
            }
            m.Put<u64>(grid + 24 * y, rows[y]);
            m.Put<u64>(grid + 24 * y + 8, rows[y] + 2 * ncols);
            m.Put<u64>(grid + 24 * y + 16, rows[y] + 2 * ncols);
        }
        m.Put<u64>(O + 0x608, grid);
        m.Put<u64>(O + 0x610, grid + 24 * nrows);
        m.Put<u16>(O + 0x600, 0);
        edges = Alloc(0x110 * 2);
        Edge(0, 0, 1, tag12, "other-side", 180, 40, 125);
        Edge(1, 0, 2, tag13, "other-side", 90, 30, 122);
        m.Put<u64>(O + 0x488, edges);
        m.Put<u64>(O + 0x490, edges + 0x220);
        in.main_base = main;
        in.gp = gp;
        in.hero_ok = true;
        in.hx = 14150;
        in.hy = 12150;
        in.hz = 5000;
        in.use_locations = true;
        in.list = {{1000, 2000, 50}, {3000, 4000, 60}};
        in.rd = [this](u64 at, void* out, std::size_t n) { return m.Read(at, out, n); };
    }
    void Erase(u64 at, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i)
            m.bytes.erase(at + i);
    }
    McdPath::Out Run() {
        McdPath::Out o;
        McdPath::Compute(in, o);
        return o;
    }
};
static constexpr u64 ms = 0x10000000; // the test image's main base (PL::main)
static bool PHas(const McdPath::Out& o, const std::string& s) { return o.Text().find(s) != std::string::npos; }

static void TestPathCore() {
    // the baseline: the constants as the real data segment has them, the passage tagged "path" chosen
    {
        PL p;
        const McdPath::Out o = p.Run();
        CHECK(o.ok && o.consts_ok && o.tables_ok && o.region_id == 1 && !o.list_here);
        CHECK(std::llround(o.x) == 18050 && std::llround(o.y) == 12550 && std::llround(o.z) == 4000);
        CHECK(PHas(o, "const sc = 0.01 (slot 0x18499788 -> 0x1649dfd8)"));
        CHECK(PHas(o, "const S = 100 (slot 0x184995b0 -> 0x1649dfd4)"));
        CHECK(((p.main + PL::kSAdd) & 7) == 4 && ((p.main + PL::kScAdd) & 7) == 0); // the S pointer is 4-byte aligned only: an earlier version refused it
        CHECK(PHas(o, "hero region 1: 2 adjacent (other:tag 2:'door path 1' 3:'fake path')") && PHas(o, "chose pass 1 adjacent #0 (edge 0, to region 2, tag 'door path 1') cell [180,40,125] -> [18050,12550,4000] cm"));
        CHECK(PHas(o, "list in the hero's region: no (calculation type 0, F 0, use 1, places 2)"));
    }
    // the rule: pass 2 by the metric, "fake" skipped, the B end of an edge, the hero in the other region
    {
        PL p("plain", "fake only");
        const McdPath::Out o = p.Run();
        CHECK(o.ok && PHas(o, "chose pass 2 adjacent #0") && std::llround(o.x) == 18050);
        PL q("fake", "plain");
        const McdPath::Out o2 = q.Run();
        CHECK(o2.ok && PHas(o2, "chose pass 2 adjacent #1") && std::llround(o2.x) == 9050 && std::llround(o2.y) == 12250 && std::llround(o2.z) == 3000);
        PL r("path", "x");
        r.Edge(0, 1, 0, "other-side", "path", 180, 40, 125); // the hero's region (index 0) is the B end: payload B holds the tag and the cell
        r.m.Put<s32>(r.edges + 0x90 + 0x60, 180);
        const McdPath::Out o3 = r.Run();
        CHECK(o3.ok && std::llround(o3.x) == 18050);
        PL s("path", "x");
        s.in.hx = 8100; // region 3: its one edge is the B end of edge 1 ("other-side": no "path", region 1's metric 10 is not smaller than 8)
        const McdPath::Out o4 = s.Run();
        CHECK(!o4.ok && o4.region_id == 3 && PHas(o4, "hero region 3: 1 adjacent (other:tag 1:'other-side')") && PHas(o4, "no edge chosen"));
    }
    // a list place in the hero's region: by type 0 (+0x288 and +0x290), 1 (+0x2a0), 2 (always), and the flag F (+0x2b8)
    {
        PL p;
        p.in.list = {{17500, 12500, 50}}; // region 2
        p.m.Put<s32>(p.reg[2] + 0x288, 1);
        p.m.Put<s32>(p.reg[2] + 0x290, 3);
        CHECK(p.Run().list_here); // type 0: equal to region 1's
        p.m.Put<s32>(p.reg[2] + 0x290, 4);
        CHECK(!p.Run().list_here);
        p.m.Put<u8>(p.gp + 0x660, 1);
        CHECK(!p.Run().list_here);
        p.m.Put<s32>(p.reg[2] + 0x2a0, 5);
        CHECK(p.Run().list_here);
        p.m.Put<u8>(p.gp + 0x660, 2);
        p.m.Put<s32>(p.reg[2] + 0x2a0, 99);
        CHECK(p.Run().list_here);
        p.m.Put<u8>(p.gp + 0x660, 9); // an unknown type: false
        CHECK(!p.Run().list_here);
        // F: [O+0x778] = P (flag byte +0xc 0, index +8, count +0x20, array +0x18), obj + 0x20 + 0xcd
        const u64 P = p.Alloc(0x40), arr = p.Alloc(16), obj = p.Alloc(0x200);
        p.m.Put<u8>(P + 0xc, 0);
        p.m.Put<s32>(P + 8, 1);
        p.m.Put<s32>(P + 0x20, 2);
        p.m.Put<u64>(P + 0x18, arr);
        p.m.Put<u64>(arr + 8, obj);
        p.m.Put<u8>(obj + 0x20 + 0xcd, 1);
        p.m.Put<u64>(p.O + 0x778, P);
        p.m.Put<s32>(p.reg[2] + 0x2b8, 7); // equal to region 1's (7): true by F even for the unknown type 9
        const McdPath::Out o = p.Run();
        CHECK(o.list_here && o.flagF == 1);
        p.in.use_locations = false; // bUseLocations clear: no list place counts
        CHECK(!p.Run().list_here);
    }
    // a message for every failing check, with the raw value, and the later stages still run
    struct Case {
        const char* name;
        std::function<void(PL&)> mut;
        const char* want;
        const char* later; // a message of a later stage that must still be there ("" = none)
    };
    const Case cases[] = {
        {"main 0", [](PL& p) { p.in.main_base = 0; }, "const sc: main_base is 0", "tables O"},
        {"sc slot unreadable", [](PL& p) { p.Erase(ms + McdPath::kSlotScale, 8); }, "const sc: the slot main+0x8499788 = 0x18499788 is not readable", "tables O"},
        {"sc slot not a pointer", [](PL& p) { p.m.Put<u64>(ms + McdPath::kSlotScale, 0x1234); }, "const sc: the slot 0x18499788 holds 0x1234, which is not a float pointer", "tables O"},
        {"sc slot odd pointer", [](PL& p) { p.m.Put<u64>(ms + McdPath::kSlotScale, ms + 0x649dfda); }, "const sc: the slot 0x18499788 holds 0x1649dfda, which is not a float pointer", "tables O"},
        {"sc float unreadable", [](PL& p) { p.Erase(ms + PL::kScAdd, 4); }, "const sc: the float at 0x1649dfd8 (slot 0x18499788) is not readable", "tables O"},
        {"sc out of range", [](PL& p) { p.m.Put<float>(ms + PL::kScAdd, 5.0f); }, "const sc: the float at 0x1649dfd8 is 5 (bits 0x40a00000), outside 0.0001..0.1", "tables O"},
        {"S slot unreadable", [](PL& p) { p.Erase(ms + McdPath::kSlotSize, 8); }, "const S: the slot main+0x84995b0 = 0x184995b0 is not readable", "tables O"},
        {"S slot null", [](PL& p) { p.m.Put<u64>(ms + McdPath::kSlotSize, 0); }, "const S: the slot 0x184995b0 holds 0x0, which is not a float pointer", "tables O"},
        {"S float unreadable", [](PL& p) { p.Erase(ms + PL::kSAdd, 4); }, "const S: the float at 0x1649dfd4 (slot 0x184995b0) is not readable", "tables O"},
        {"S out of range", [](PL& p) { p.m.Put<float>(ms + PL::kSAdd, 6000.0f); }, "const S: the float at 0x1649dfd4 is 6000", "tables O"},
        {"sc times S", [](PL& p) { p.m.Put<float>(ms + PL::kSAdd, 300.0f); }, "const sc 0.01 times S 300 is not about 1", "tables O"},
        {"GameBP+0x488 unreadable", [](PL& p) { p.Erase(p.gp + 0x488, 8); }, "GameBP+0x488 = 0x20000488 is not readable", ""},
        {"GameBP+0x488 null", [](PL& p) { p.m.Put<u64>(p.gp + 0x488, 0); }, "GameBP+0x488 holds 0x0 (not an object pointer)", ""},
        {"regions unreadable", [](PL& p) { p.Erase(p.O + 0x5d0, 16); }, "regions vector at O+0x5d0 = 0x201005d0 is not readable", "grid rows"},
        {"regions end before begin", [](PL& p) { p.m.Put<u64>(p.O + 0x5d8, 0x1000); }, "regions vector at 0x201005d0: end 0x1000 is before begin", "grid rows"},
        {"regions odd size", [](PL& p) { p.m.Put<u64>(p.O + 0x5d8, p.regvec + 20); }, "size is not a multiple of 8", "grid rows"},
        {"regions too many", [](PL& p) { p.m.Put<u64>(p.O + 0x5d8, p.regvec + 8 * 5000); }, "5000 regions is more than 4096", "grid rows"},
        {"grid unreadable", [](PL& p) { p.Erase(p.O + 0x608, 16); }, "grid vector at O+0x608 = 0x20100608 is not readable", "edges"},
        {"grid odd size", [](PL& p) { p.m.Put<u64>(p.O + 0x610, p.grid + 30); }, "size is not a multiple of 24", "edges"},
        {"grid too many rows", [](PL& p) { p.m.Put<u64>(p.O + 0x610, p.grid + 24 * 9000); }, "9000 rows is more than 8192", "edges"},
        {"edges unreadable", [](PL& p) { p.Erase(p.O + 0x488, 16); }, "edge vector at O+0x488 = 0x20100488 is not readable", "hero region id 1"},
        {"edges odd size", [](PL& p) { p.m.Put<u64>(p.O + 0x490, p.edges + 0x100); }, "size is not a multiple of 0x110", "hero region id 1"},
        {"edges too many", [](PL& p) { p.m.Put<u64>(p.O + 0x490, p.edges + 0x110ull * 3000); }, "3000 edges is more than 2048", "hero region id 1"},
        {"default unreadable", [](PL& p) { p.Erase(p.O + 0x600, 2); }, "default region value at O+0x600 = 0x20100600 is not readable", "hero region id 1"},
        {"no hero", [](PL& p) { p.in.hero_ok = false; }, "hero: no position", "tables O"},
        {"hero row header unreadable", [](PL& p) { p.Erase(p.grid + 24 * 121, 16); }, "hero region: grid row 121 header at", "tables O"},
        {"hero row not u16", [](PL& p) { p.m.Put<u64>(p.grid + 24 * 121 + 8, p.rows[121] + 5); }, "hero region: grid row 121 has begin", "tables O"},
        {"hero value unreadable", [](PL& p) { p.Erase(p.rows[121] + 2 * 141, 2); }, "hero region: grid value at", "tables O"},
        {"hero region id too big", [](PL& p) { p.m.Put<u16>(p.rows[121] + 2 * 141, 9); }, "hero region: region id 9 at cell [141,121] is more than the 3 regions", "tables O"},
        {"hero region pointer bad", [](PL& p) { p.m.Put<u64>(p.regvec, 0x5); }, "hero region: region pointer 0 at", "tables O"},
        {"hero region none", [](PL& p) { p.m.Put<u16>(p.rows[121] + 2 * 141, 0); }, "hero region: none at cell [141,121]", "tables O"},
        {"region fields unreadable", [](PL& p) { p.Erase(p.reg[1] + 0x250, 0x70); }, "hero region: the fields at", "no edge chosen|chose pass 1"},
        {"region +0x260 bad", [](PL& p) { p.m.Put<u64>(p.reg[1] + 0x260, 0x77); p.m.Put<u8>(p.edges + 0x50, 0); }, "+0x260 holds 0x77 (not a pointer)", "hero region 1"},
        {"metric unreadable", [](PL& p) { p.Erase(p.met[1] + 0x188, 4); }, "the metric word at 0x", "hero region 1"},
        {"edge chunk unreadable", [](PL& p) { p.Erase(p.edges + 0x110, 8); }, "edges: the read at 0x", "hero region id 1"},
        {"tag data unreadable", [](PL& p) { p.m.Put<u64>(p.edges + 0x50, 1); p.m.Put<u64>(p.edges + 0x58, 10); p.m.Put<u64>(p.edges + 0x60, 0x40000000); }, "edge 0 tag: long string data at 0x40000000 (10 bytes) is not readable", "hero region 1"},
        {"tag long and bad", [](PL& p) { p.m.Put<u64>(p.edges + 0x50, 1); p.m.Put<u64>(p.edges + 0x58, 500); p.m.Put<u64>(p.edges + 0x60, 0x4000); }, "edge 0 tag: long string at", "hero region 1"},
    };
    for (const Case& c : cases) {
        PL p;
        c.mut(p);
        const McdPath::Out o = p.Run();
        const bool want = PHas(o, c.want);
        if (!want)
            std::printf("  case '%s': message not found. wanted '%s', got: %s\n", c.name, c.want, o.Text().substr(0, 1500).c_str());
        CHECK(want);
        // the failure names the check and the run goes on: a later stage's line is there too
        bool later = true;
        std::string alts = c.later;
        if (!alts.empty()) {
            later = false;
            for (std::size_t at = 0; at <= alts.size();) {
                std::size_t e = alts.find('|', at);
                if (e == std::string::npos)
                    e = alts.size();
                if (PHas(o, alts.substr(at, e - at)))
                    later = true;
                at = e + 1;
            }
        }
        if (!later)
            std::printf("  case '%s': later stage '%s' missing: %s\n", c.name, c.later, o.Text().substr(0, 1500).c_str());
        CHECK(later);
    }
    // a cell outside the grid and a negative one read the default value at O+0x600 (0xe58ae0): 2 = region 2 here
    {
        PL p;
        p.m.Put<u16>(p.O + 0x600, 2);
        p.in.hx = 50000; // cell 500: beyond the 200 columns
        McdPath::Out o = p.Run();
        CHECK(o.region_id == 2 && o.hero_region_ok);
        p.in.hx = -300;
        o = p.Run();
        CHECK(o.region_id == 2);
    }
    // the mapprobe dump and its replay: the same memory, the same code, the same answer; a damaged dump is refused with the reason
    {
        PL p;
        McdPath::Out live;
        const std::vector<std::string> body = McdPath::BuildDump(p.in, &live);
        std::string text = "12-15 17:41:48.430 I/peanuts (1): [rt] x:1 operator():: [mcd] map: objective dump 1: lines follow\n";
        for (std::size_t i = 0; i < body.size(); ++i)
            text += "12-15 17:41:48.43 I/peanuts (1): [mcd] map: " + McdPath::DumpLine(1, i, body.size(), body[i]) + "\n";
        if (const char* out = std::getenv("MCD_PATH_LOG")) { // the replay input
            if (FILE* lf = std::fopen(out, "wb")) {
                std::fwrite(text.data(), 1, text.size(), lf);
                std::fclose(lf);
            }
        }
        if (std::getenv("MCD_PATH_STATS")) {
            std::size_t chars = 0;
            for (const std::string& b : body)
                chars += b.size() + 70;
            int reads = 0;
            McdPath::In cnt = p.in;
            const McdPath::Reader inner = p.in.rd;
            cnt.rd = [&](u64 at, void* o, std::size_t n) { ++reads; return inner(at, o, n); };
            McdPath::Out co;
            McdPath::Compute(cnt, co);
            std::printf("  path stats: compute %d reads; dump %zu lines, about %zu log bytes\n", reads, body.size(), chars);
        }
        McdPath::Dump d;
        std::string err;
        CHECK(McdPath::LoadDump(text, -1, d, err) && err.empty());
        CHECK(d.in.main_base == p.main && d.in.gp == p.gp && d.in.list.size() == 2 && d.in.use_locations && d.blocks > 5);
        const McdPath::Out rep = [&] { McdPath::Out o; McdPath::Compute(d.in, o); return o; }();
        CHECK(rep.ok && McdPath::SameResult(d, rep) && rep.Text() == live.Text());
        CHECK(d.grid_rows == 160);
        // the grid rebuilt from its compressed lines, the hero moved into region 3: the replay on the "real" data answers a question the run did not ask
        std::string e2;
        CHECK(McdPath::RebuildGrid(d, e2));
        d.in.hx = 8100;
        McdPath::Out moved;
        McdPath::Compute(d.in, moved);
        CHECK(moved.region_id == 3 && PHas(moved, "hero region 3: 1 adjacent"));
        d.in.hx = 14150;
        McdPath::Out back;
        McdPath::Compute(d.in, back);
        CHECK(back.ok && std::llround(back.x) == 18050);
        // a damaged line: the checksum names it; a missing line: the count does
        std::string bad = text;
        const std::size_t nl = bad.find('\n', bad.find(" blk "));
        bad[nl - 1] = bad[nl - 1] == 'a' ? 'b' : 'a';
        McdPath::Dump d2;
        CHECK(!McdPath::LoadDump(bad, -1, d2, err) && err.find("checksum") != std::string::npos);
        std::string cut = text;
        const std::size_t l1 = cut.find("objdump 1 3/");
        const std::size_t ls = cut.rfind('\n', l1) + 1, le = cut.find('\n', l1) + 1;
        cut.erase(ls, le - ls);
        CHECK(!McdPath::LoadDump(cut, 1, d2, err) && err.find(" lines") != std::string::npos);
        // the size cap: more recorded memory than allowed is refused, not logged
        PL big;
        const u64 many = big.Alloc(0x110 * 2000);
        big.m.Put<u64>(big.O + 0x488, many);
        big.m.Put<u64>(big.O + 0x490, many + 0x110ull * 2000);
        for (int i = 0; i < 2000; ++i) {
            big.m.Put<long long>(many + 0x110ull * i, 50);
            big.m.Put<long long>(many + 0x110ull * i + 0x88, 51);
        }
        const std::vector<std::string> b2 = McdPath::BuildDump(big.in);
        CHECK(b2.size() == 2 && b2[0].rfind("refused recorded ", 0) == 0);
    }
    // the projection: the five hero places on the device against the final objective at pitch 44 (the expected 22 24 27 19 22) and against the point the arrows meet at
    {
        const double hx[5] = {6350, 7166, 5760, 7257, 9022}, hy[5] = {6150, 6966, 7166, 5734, 7571}, want[5] = {22, 24, 27, 19, 22};
        for (int i = 0; i < 5; ++i)
            CHECK(std::fabs(McdPath::ArrowAngle(hx[i], hy[i], 21450, 14550, 44, 45) - want[i]) < 1.5);
        const double w2[4] = {45.9, 54.7, 56.5, 41.9};
        for (int i = 0; i < 4; ++i)
            CHECK(std::fabs(McdPath::ArrowAngle(hx[i], hy[i], 12400, 7000, 44, 45) - w2[i]) < 3.0);
        // the readings with the heights (the first two numbers are the scalar facts of the log, the game showed 85)
        CHECK(std::fabs(McdPath::ArrowAngle(10219, 8774, 11650, 7150, 44, 45) - 92.5) < 0.2);
        CHECK(std::fabs(McdPath::ArrowAngle3(10219, 8774, 7312, 11650, 7150, 7800, 44, 45) - 83.2) < 0.2);
        CHECK(std::fabs(McdPath::ArrowAngle3(10219, 8774, 7800, 11650, 7150, 7800, 44, 45) - McdPath::ArrowAngle(10219, 8774, 11650, 7150, 44, 45)) < 1e-9);
    }
    // the real NSO's constants (build 13f573e3): the slots are zero in the image and RELATIVE relocations fill them; the targets are floats in the read-only data
    {
        const char* env = std::getenv("MCD_NSO_IMG");
        // only when MCD_NSO_IMG names the main module image of the player's own game (decompressed); nothing of the game is in the repository
        const std::string path = env ? env : "";
        FILE* f = path.empty() ? nullptr : std::fopen(path.c_str(), "rb");
        if (!f) {
            std::printf("  MCD_NSO_IMG not set or not readable: constants test skipped\n");
        } else {
            std::vector<u8> img;
            u8 buf[65536];
            std::size_t n;
            while ((n = std::fread(buf, 1, sizeof buf, f)) > 0)
                img.insert(img.end(), buf, buf + n);
            std::fclose(f);
            const auto g32 = [&](u64 at) { u32 v = 0; std::memcpy(&v, &img[at], 4); return v; };
            const auto g64 = [&](u64 at) { u64 v = 0; std::memcpy(&v, &img[at], 8); return v; };
            const u64 mod0 = g32(4), dyn = mod0 + static_cast<s32>(g32(mod0 + 4));
            u64 rela = 0, relasz = 0;
            for (int i = 0; i < 4096 && g64(dyn + 16 * i) != 0; ++i) {
                if (g64(dyn + 16 * i) == 7)
                    rela = g64(dyn + 16 * i + 8);
                if (g64(dyn + 16 * i) == 8)
                    relasz = g64(dyn + 16 * i + 8);
            }
            u64 add_sc = 0, add_s = 0;
            for (u64 k = 0; k < relasz / 24; ++k) {
                const u64 off = g64(rela + 24 * k), info = g64(rela + 24 * k + 8), add = g64(rela + 24 * k + 16);
                if ((info & 0xffffffff) != 1027)
                    continue;
                if (off == McdPath::kSlotScale)
                    add_sc = add;
                if (off == McdPath::kSlotSize)
                    add_s = add;
            }
            CHECK(img.size() > 0x8499790 && g64(McdPath::kSlotScale) == 0 && g64(McdPath::kSlotSize) == 0); // filled by the loader
            CHECK(add_sc == 0x649dfd8 && add_s == 0x649dfd4 && (add_s & 7) == 4);
            float fsc = 0, fs = 0;
            std::memcpy(&fsc, &img[add_sc], 4);
            std::memcpy(&fs, &img[add_s], 4);
            CHECK(fsc == 0.01f && fs == 100.0f);
            PL p; // a base address that is a multiple of 0x1000 like a loaded module's: the slots hold base + addend
            p.m.bytes.clear();
            McdPath::Memory mm;
            mm.Put<u64>(p.main + McdPath::kSlotScale, p.main + add_sc);
            mm.Put<u64>(p.main + McdPath::kSlotSize, p.main + add_s);
            mm.Write(p.main + add_sc, &img[add_sc], 4);
            mm.Write(p.main + add_s, &img[add_s], 4);
            McdPath::In in;
            in.main_base = p.main;
            in.gp = 0;
            in.rd = [&mm](u64 at, void* out, std::size_t k) { return mm.Read(at, out, k); };
            McdPath::Out o;
            McdPath::Compute(in, o);
            CHECK(o.consts_ok && o.sc == 0.01f && o.S == 100.0f);
        }
    }
}
