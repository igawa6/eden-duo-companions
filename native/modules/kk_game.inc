// Read-only view of the game's own Area Map state (build E99DFFA39354B606 only).
// Found with the PC probe (kk_probe.inc); see HANDOFF.md "Game map state".
//   GUObjectArray.ObjObjects           main+0x95E99B8 (Objects**, PreAllocated, Max, Num, MaxChunks, NumChunks)
//   FNamePool block table pointer      main+0x8FB9E38 (same as companion/live.py)
//   UObject                            +0x08 flags, +0x0C index, +0x10 class, +0x18 FName, +0x20 outer
//   ATMapIconComponent                 +0xC8 EMapIcon type, +0xD0 bShowMapIcon; owner = outer actor
//   AActor                             +0x148 RootComponent; USceneComponent world location +0x1F0
//   Map_MS_C (AT_UIMiniMapRadar)       +0x7A8 CurrentAreaName (MapParam row, field or town)
//   AT_UIMiniMapNaviIcon               +0x28 TargetActor, +0xA8 outside panel ("...Main..." / "...Sub...")
// Objects are found by class name in a scan spread over many ticks; every published value is
// re-validated against the object table on the tick it is read.
namespace game {

using U = uint64_t;
constexpr U kObjects = 0x95E99B8;
constexpr U kNames = 0x8FB9E38;
constexpr int kPerTick = 2000;  // objects looked at per tick: a full pass takes about 3 s

struct Mem {
    const EdenDsmodHostApi* h;
    U base;
    template <class T> bool Read(U a, T& v) const { return h->read_memory(h->userdata, a, &v, sizeof v); }
    U P(U a) const { U v = 0; Read(a, v); return v; }
    uint32_t D(U a) const { uint32_t v = 0; Read(a, v); return v; }
    static bool Heap(U a) { return a >= 0x100000000ull && a < 0x8000000000ull && !(a & 7); }
    std::string Name(uint32_t id) const {
        const U table = P(base + kNames);
        if (!table) return {};  // the pool lives in main (.bss), not the heap
        const U block = P(table + 8ull * (id >> 16));
        if (!Heap(block)) return {};
        uint16_t hdr = 0;
        const U e = block + 2ull * (id & 0xFFFF);
        if (!Read(e, hdr) || (hdr & 1)) return {};
        const size_t len = hdr >> 6;
        if (!len || len > 128) return {};
        std::string s(len, '\0');
        return h->read_memory(h->userdata, e + 2, s.data(), len) ? s : std::string();
    }
    std::string ObjName(U o) const { return o ? Name(D(o + 0x18)) : std::string(); }
};

struct Ref { int32_t index; U ptr; };

struct Search { double x,y,radius;bool side=false;std::string owner;U actor=0; };   // side: of a substory (EMapIcon SUBQUEST_*), owner: name of the marker
struct Icon { double x, y; int type; };
struct Quest { double x, y; bool main; };
struct Mark { double x, y; std::string tex; float w, h; };  // a landmark picture, size in map pixels

struct State {
    bool ok = false;
    int retry = 0;
    std::string why;
    U objects = 0;                 // FUObjectItem** chunk table
    U class_class = 0, bpgc = 0, wbpgc = 0;  // UClass "Class", "BlueprintGeneratedClass", "WidgetBlueprintGeneratedClass"
    Ref party{-1,0};
    U k_party=0,k_party01=0;
    // The game's loading screen: one widget, owned by the game instance, visible (3) only during a load.
    U k_loading=0;Ref loading{-1,0};
    bool Loading(const Mem& m){
        if(loading.ptr&&!Alive(m,loading)){loading={-1,0};k_loading=0;}
        uint8_t vis=0;
        return loading.ptr&&m.Read(loading.ptr+0xc3,vis)&&vis==3;
    }
    static bool PartyName(const std::string& n){return n=="Start_Party_C"||n=="Start_Party01_C";}
    U k_demo=0;Ref demo{-1,0};
    U k_manager=0;Ref manager{-1,0};
    U k_community=0;Ref community{-1,0};
    U k_command=0; Ref command{-1,0};
    Ref treeTable{-1,0},fighters{-1,0};
    std::map<std::string,Ref> expTables;std::set<U> tables;   // EXP each level needs, one list per group of fighters
    U k_table=0;
    Ref passive{-1,0};
    U k_skill=0; Ref skill{-1,0};
    U k_point = 0, k_icon = 0, k_navi = 0, k_map = 0, k_chest = 0, k_fire = 0;
    // Scan in progress and its finished results.
    int32_t cursor = 0;
    std::vector<Ref> icons_scan, navi_scan, icons, navi, points_scan, points, chests_scan, chests, fires_scan, fires;
    Ref map_scan{-1, 0}, map{-1, 0};
    std::vector<uint8_t> chunk;
    // Objects of no interest, by slot: nothing is read of them again while the slot holds the same one,
    // except in every sixteenth pass. Forgotten when a class is found or lost, and when a fight or a
    // menu begins: those make new objects, and one of them can get the slot and place of an old one.
    std::vector<uint32_t> dull;U kinds=0;unsigned pass=0;bool fought=false,menu=false;
    static uint32_t Tag(U o){return uint32_t(o>>3)|1u;}
    U Kinds()const{
        U x=0;for(U k:{class_class,bpgc,wbpgc,k_party,k_party01,k_loading,k_demo,k_manager,k_community,k_command,k_table,k_skill,k_point,k_icon,k_navi,k_map,k_chest,k_fire})x=x*1099511628211ull+k;
        return x;
    }

    U Item(const Mem& m, int32_t i) const {
        const U chunk_ptr = m.P(objects + 8ull * (i >> 16));
        return Mem::Heap(chunk_ptr) ? m.P(chunk_ptr + 24ull * (i & 0xFFFF)) : 0;
    }
    // The widget's Slate weak references have strong owners only while it is shown.
    static bool OnScreen(const Mem& m, U widget) {
        const U ctrl=m.P(widget+0xe0), viewport=m.P(widget+0x210);
        return Mem::Heap(ctrl) && Mem::Heap(viewport) && int(m.D(ctrl+8))>0 && int(m.D(viewport+8))>0;
    }
    bool Alive(const Mem& m, const Ref& r) const { return r.ptr && Item(m, r.index) == r.ptr; }

    bool Check(const Mem& m) {
        const U at = m.base + kObjects;
        objects = m.P(at);
        const int32_t mx = int32_t(m.D(at + 0x10)), num = int32_t(m.D(at + 0x14));
        why = "table " + std::to_string(objects) + " max " + std::to_string(mx) + " num " + std::to_string(num);
        if (!Mem::Heap(objects) || mx < 65536 || mx > 8000000 || num < 1000 || num > mx) return false;
        int good = 0;
        for (int i = 1; i < 64; ++i) {
            const U o = Item(m, i);
            if (o && m.D(o + 0xC) == uint32_t(i)) ++good;
        }
        why += " slots " + std::to_string(good);
        if (good < 48) return false;
        class_class = m.P(Item(m, 1) + 0x10);  // object 1 is the UClass "Object"; its class is "Class"
        why += " class '" + m.ObjName(class_class) + "'";
        return m.ObjName(class_class) == "Class";
    }

    void Step(const Mem& m,bool all=false) {
        if (!ok) {
            if (retry-- > 0) return;
            retry = 300;  // the game may still be starting: look again in five seconds
            ok = Check(m);
            if (!ok) return;
        }
        const int32_t num = int32_t(m.D(m.base + kObjects + 0x14));
        if (num<=0 || num>8000000) return;
        if (cursor>num) cursor=0;
        const bool inMenu=m.h->get_i64 && m.h->get_i64(m.h->userdata,"pc.top",0)>0;
        // Stay inside one 64K chunk so its item array is one read.
        const int32_t end = std::min({num, cursor + kPerTick, (cursor | 0xFFFF) + 1});
        const U chunk_ptr = m.P(objects + 8ull * (cursor >> 16));
        chunk.resize(size_t(end - cursor) * 24);
        if(const U now=Kinds();now!=kinds){kinds=now;dull.clear();}
        if(dull.size()<size_t(num))dull.resize(size_t(num));
        if (end > cursor && Mem::Heap(chunk_ptr) &&
            m.h->read_memory(m.h->userdata, chunk_ptr + 24ull * (cursor & 0xFFFF), chunk.data(), chunk.size())) {
            for (int32_t i = cursor; i < end; ++i) {
                U o;
                std::memcpy(&o, &chunk[size_t(i - cursor) * 24], 8);
                if (!Mem::Heap(o)) continue;
                auto& known=dull[size_t(i)];
                if(!all&&known==Tag(o)&&((unsigned(i)+pass)&15))continue;
                known=0;
                const U k = m.P(o + 0x10);
                if (!k) continue;
                if (k == class_class || (bpgc && k == bpgc) || (wbpgc && k == wbpgc)) {
                    if (k_demo && k_manager && k_icon && k_point && k_navi && k_map && k_chest && k_fire && k_skill && k_table && k_command && k_loading && (k != wbpgc || !inMenu)) { known=Tag(o); continue; }
                    const std::string n = m.ObjName(o);
                    if (n == "BlueprintGeneratedClass") bpgc = o;
                    else if (n == "WidgetBlueprintGeneratedClass") wbpgc = o;
                    else if (n == "AT_UIMiniMapIcon") k_point = o;
                    else if (n == "ATMapIconComponent") k_icon = o;
                    else if (n == "TreasureAccessPoint") k_chest = o;
                    else if (n == "BonfireAnimationPlayer") k_fire = o;   // one stands at every campfire
                    else if (n == "AT_UIMiniMapNaviIcon") k_navi = o;
                    else if (n == "ATDemoManageComponent") k_demo=o;
                    else if (n == "ATCommunityManager") k_manager=o;
                    else if (n == "Start_Commu_Brd_C") k_community=o;
                    else if (n == "Start_Party_C") k_party = o;
                    else if (n == "Loading_C") k_loading = o;
                    else if (n == "Start_Party01_C") k_party01 = o;  // DAIMA Part 1, with a guest
                    else if(n=="Battle_Command_C") k_command=o;
                    else if(n=="DataTable") k_table=o;
                    else if(n=="CompositeDataTable") k_skill=o;
                    else if (n == "Map_MS_C") k_map = o;
                    else if(!n.empty())known=Tag(o);
                    continue;
                }
                if(k==k_demo && !(m.D(o+8)&0x30) && m.P(o+32)==m.P(m.h->get_i64(m.h->userdata,"ue.world",0)+0x128))demo={i,o};
                if(k_manager && k==k_manager && !(m.D(o+8)&0x30) && m.P(o+32)==m.P(m.h->get_i64(m.h->userdata,"ue.world",0)+0x128))manager={i,o};
                if(k_community && k==k_community && !(m.D(o+8)&0x30) && inMenu && m.P(o+0x618)==U(m.h->get_i64(m.h->userdata,"pc.top",0)) && m.D(o+0x508)>0)community={i,o};
                if(k_loading && k==k_loading && !(m.D(o+8)&0x30) && !loading.ptr && m.ObjName(o)=="Loading_C" &&
                    m.ObjName(m.P(o+32)).rfind("BP_ATGameInstance",0)==0)loading={i,o};
                if(k_command && k==k_command && !(m.D(o+8)&0x30) && m.ObjName(o)=="Battle_Command_C"
                    && Mem::Heap(m.P(o+0x7f0)))command={i,o};
                if(k_table && k==k_table && !passive.ptr && m.ObjName(o)=="PassiveSkillTable")passive={i,o};
                if(k_table && k==k_table && tables.insert(o).second){
                    const auto name=m.ObjName(o);
                    if(name.rfind("ExpTable_Cpl",0)==0)expTables[name]={i,o};
                }
                if(k_skill && k==k_skill){
                    auto name=m.ObjName(o);
                    if(name=="DT_Skill")skill={i,o};
                    if(name=="DT_SkillTree")treeTable={i,o};
                    if(name=="CharacterDataTable")fighters={i,o};
                }
                // Menu blueprints are unloaded and recreated between visits.
                // Check the instance name as well as the current class.
                if ((k == k_party || k == k_party01) && !(m.D(o+8) & 0x30)) {
                    uint8_t vis=0;
                    if (m.Read(o+0xc3,vis) && vis==3) {
                        // A closed screen stays in memory until the next clean-up. Never swap the one on screen for it.
                        if (PartyName(m.ObjName(o)) && (OnScreen(m,o) || !Alive(m,party) || !OnScreen(m,party.ptr))) party={i,o};
                    }
                }
                if (k != k_icon && k != k_point && k != k_navi && k != k_map && k != k_chest && k != k_fire) {
                    if(k!=k_demo&&k!=k_manager&&k!=k_community&&k!=k_loading&&k!=k_command&&k!=k_table&&k!=k_skill&&k!=k_party&&k!=k_party01)known=Tag(o);
                    continue;
                }
                if (m.D(o + 8) & 0x30) continue;  // class default object / archetype
                if (k == k_icon) icons_scan.push_back({i, o});
                else if (k == k_point) points_scan.push_back({i,o});
                else if (k == k_chest) chests_scan.push_back({i,o});
                else if (k == k_fire) fires_scan.push_back({i,o});
                else if (k == k_navi) navi_scan.push_back({i, o});
                else map_scan = {i, o};
            }
        }
        cursor = end;
        if (cursor >= num) {  // one full pass: publish its results, start the next
            points.swap(points_scan); points_scan.clear();
            chests.swap(chests_scan); chests_scan.clear();
            fires.swap(fires_scan); fires_scan.clear();
            icons.swap(icons_scan); navi.swap(navi_scan); map = map_scan;
            icons_scan.clear(); navi_scan.clear(); map_scan = {-1, 0};
            cursor = 0;++pass;
        }
    }

    bool ActorPos(const Mem& m, U actor, double& x, double& y) const {
        if (!Mem::Heap(actor)) return false;
        const U root = m.P(actor + 0x148);
        if (!Mem::Heap(root)) return false;
        float v[2];
        if (!m.Read(root + 0x1F0, v) || !std::isfinite(v[0]) || !std::isfinite(v[1])) return false;
        if (std::fabs(v[0]) > 2e6f || std::fabs(v[1]) > 2e6f || (v[0] == 0 && v[1] == 0)) return false;
        x = v[0]; y = v[1];
        return true;
    }

    // The game takes its quest marker (AT_UIMiniMapNaviIcon) off an area when that one is done and keeps those of
    // the others: Sub_Cpl064_01_MapIcon_01.._03.
    bool Marked(const Mem& m, U actor) const {
        return std::any_of(navi.begin(),navi.end(),[&](const Ref& r){
            return Alive(m,r)&&m.P(r.ptr+0x20)==map.ptr&&m.P(r.ptr+0x28)==actor;});
    }

    // A search area is over when what lies in it has been picked up. The game keeps the marker on until the whole
    // step is done. <quest>_MapIcon_NN goes with <quest>_TreasureAccessPoint_NN or <quest>_ItemSpawnPoint_NN, other
    // areas with the finds of that quest inside them. ATreasureAccessPoint +0x3BA TreasureState: 0 closed, 11 picked up.
    bool Found(const Mem& m, const Search& a) const {
        static const std::string icon="_MapIcon";
        const auto at=a.owner.find(icon);
        const auto number=at==std::string::npos?std::string():a.owner.substr(at+icon.size());
        bool any=false,left=false;
        for(const Ref& r:chests){
            uint8_t state=0;double x,y;
            if(!Alive(m,r)||!m.Read(r.ptr+0x3ba,state))continue;
            const auto name=m.ObjName(r.ptr);
            // Up to the word: "Sub_Cpl064_01" of Sub_Cpl064_01_ItemSpawnPoint_03.
            auto p=name.rfind("Point");
            if(p==std::string::npos)p=name.size();
            p=name.rfind('_',p);
            if(p==std::string::npos||a.owner.size()<=p||a.owner[p]!='_'||a.owner.compare(0,p,name,0,p))continue;
            const auto tail=name.find('_',p+1);
            if(!number.empty()&&tail!=std::string::npos&&!name.compare(tail,std::string::npos,number))return state!=0;
            if(ActorPos(m,r.ptr,x,y)&&std::hypot(x-a.x,y-a.y)<=a.radius){any=true;left|=state==0;}
        }
        return any&&!left;
    }

    // The MapParam row the game's minimap shows ("Area03_P", "area0201", ...); empty if unknown.
    std::string MapRow(const Mem& m) const {
        if (!Alive(m, map)) return {};
        return m.Name(m.D(map.ptr + 0x7A8));
    }

    void Icons(const Mem& m, U manager, std::vector<Icon>& out, std::vector<Search>& ranges) const {
        // A range-only HUD target can also use a type-less world component.
        // Validate the owner and target before trusting a retained radius.
        U targets[16]{};
        size_t count=0;
        U indicators[16]{};
        if(Alive(m,map) && m.Read(map.ptr+0x6b8,indicators)){
            for(U item:indicators){
                if(!Mem::Heap(item) || m.P(item+0x20)!=map.ptr)continue;
                U target=m.P(item+0x28);
                if(Mem::Heap(target))targets[count++]=target;
            }
        }
        for (const Ref& r : icons) {
            if (!Alive(m, r)) continue;
            uint8_t b[9] = {};
            if (!m.h->read_memory(m.h->userdata, r.ptr + 0xC8, b, sizeof b)) continue;
            // v1.70 EMapIcon: 71/72 are quest ranges without pins.
            // Ignore dormant NONE components even if they retain a radius.
            if ((b[8] && (b[0]==71 || b[0]==72 || b[0]==24 || b[0]==26)) ||
                (count && b[0]!=0 && b[0]!=73 && std::find(targets,targets+count,m.P(r.ptr+0x20))!=targets+count)) {
                float radius;
                std::memcpy(&radius,b+4,sizeof radius);
                double cx,cy;
                if (radius>0 && radius<=320000 && ranges.size()<16 &&
                    ActorPos(m,m.P(r.ptr+0x20),cx,cy) &&
                    std::none_of(ranges.begin(),ranges.end(),[&](const Search& s){
                        return s.x==cx && s.y==cy && s.radius==radius;
                    })) ranges.push_back({cx,cy,radius,b[0]==72||b[0]==26||b[0]==40||b[0]==47||b[0]==53||b[0]==59,m.ObjName(m.P(r.ptr+0x20)),m.P(r.ptr+0x20)});
            }
            if (!b[8] || b[0] == 0 || b[0] >= 70 || b[0] == 20 || b[0] == 21 || b[0] == 29) continue;  // not shown / player / markers
            double x, y;
            if (ActorPos(m, m.P(r.ptr + 0x20), x, y)) out.push_back({x, y, b[0]});
        }
        // Campfires. The game has an icon for them but leaves them off this map.
        if (Alive(m,map)) for (const Ref& r : fires) {
            double x, y;
            if (Alive(m,r) && ActorPos(m,r.ptr,x,y) && std::none_of(out.begin(),out.end(),[&](const Icon& ic){
                return ic.type==64 && std::abs(ic.x-x)<500 && std::abs(ic.y-y)<500;})) out.push_back({x,y,64});
        }
        // The list the game's own map is made from (AT_UIMapManager +0x178: type, actor at +0x18). It also holds
        // what has no icon component of its own, such as rumors and some dinosaurs.
        if (manager) {
            static thread_local std::vector<uint8_t> raw;
            const U list = m.P(manager+0x178);
            const unsigned n = m.D(manager+0x180);
            raw.resize(n<=512 ? n*0x28 : 0);
            if (!raw.empty() && Mem::Heap(list) && m.h->read_memory(m.h->userdata,list,raw.data(),raw.size()))
                for (unsigned i=0; i<raw.size()/0x28; ++i) {
                    const int type = raw[i*0x28];
                    U actor; std::memcpy(&actor,&raw[i*0x28+0x18],8);
                    if (!type || type>=70 || type==20 || type==21 || type==24 || type==26 || type==29 || !Mem::Heap(actor)) continue;
                    double x, y;
                    if (ActorPos(m,actor,x,y) && std::none_of(out.begin(),out.end(),[&](const Icon& ic){
                        return ic.type==type && std::abs(ic.x-x)<50 && std::abs(ic.y-y)<50;})) out.push_back({x,y,type});
                }
        }
        // Some v1.70 POIs use the minimap target list without an active world
        // icon component. Only accept entries owned by this map, and avoid
        // drawing the same target twice as the level streams in.
        if (!Alive(m,map)) return;
        for(const Ref& ref:points) {
            if(!Alive(m,ref) || m.P(ref.ptr+0x20)!=map.ptr) continue;
            const auto actor=m.P(ref.ptr+0x28);
            if(!Mem::Heap(actor)) continue;
            const auto cls=m.ObjName(m.P(actor+0x10));
            int type=0;
            if(cls=="FishingArea_BP_C") type=5;
            else if(cls=="A001_BP_C") type=7;
            else if(cls=="Racegame_Receptionist01_BP_C") type=13;
            else if(cls=="DragonBallStaticActor_C") type=28;
            else if(cls=="BP_EnemiesBaseFreezer_C") type=36;
            else if(cls=="BP_EnemiesBaseRR_C") type=32;
            else if(cls=="QuestCharacterBase_C" && m.ObjName(actor)=="QuestRetryNpc") type=19;
            if(!type) continue;
            double x,y;
            if(!ActorPos(m,actor,x,y)) continue;
            if(std::none_of(out.begin(),out.end(),[&](const Icon& ic){
                return ic.type==type && std::abs(ic.x-x)<50 && std::abs(ic.y-y)<50;
            })) out.push_back({x,y,type});
        }
    }

    // The minimap's landmark pictures (Map_Tex_C Img_Icon_AreaNN_* at +0x818..+0x9F8): those the game
    // shows for this field area, placed on its 1080 x 1080 map canvas (Dmy_Map, centred).
    // UWidget +0x28 Slot, +0xC3 Visibility; UCanvasPanelSlot +0x38 offsets (x, y, w, h), +0x58 alignment.
    void Marks(const Mem& m, double lx, double ly, double rx, double ry, std::vector<Mark>& out) const {
        if (!Alive(m, map)) return;
        const U tex = m.P(map.ptr + 0x508);
        if (!Mem::Heap(tex)) return;
        // The map's canvas holds one panel of pictures per area and story; the game shows the one it is on.
        auto each = [&](U canvas, auto&& use) {   // the visible children and their slots
            const U list = m.P(canvas + 0x108);
            const unsigned n = m.D(canvas + 0x110);
            if (!Mem::Heap(list) || n > 128) return;
            for (unsigned i = 0; i < n; ++i) {
                const U slot = m.P(list + 8 * i), w = Mem::Heap(slot) ? m.P(slot + 0x30) : 0;
                uint8_t vis = 1;
                if (Mem::Heap(w) && m.Read(w + 0xC3, vis) && vis != 1 && vis != 2) use(w, slot);
            }
        };
        const U root = m.P(tex + 0x3E8);
        if (!Mem::Heap(root)) return;
        each(root, [&](U panel, U) {
            if (m.ObjName(panel).compare(0, 8, "Pnl_Area") != 0) return;
            each(panel, [&](U img, U slot) {
                const U art = m.P(img + 0x150);
                if (!Mem::Heap(art)) return;
                const std::string t = m.ObjName(art);
                float l[8], al[2];
                uint8_t fit = 0;
                if (t.compare(0, 9, "Icon_Area") != 0 || !m.Read(slot + 0x38, l) || !m.Read(slot + 0x58, al)) return;
                if (m.Read(slot + 0x60, fit) && fit && (!m.Read(img + 0x110, l[2]) || !m.Read(img + 0x114, l[3]))) return;  // as large as its picture
                if (!(l[2] > 0 && l[3] > 0 && l[2] < 1080 && l[3] < 1080)) return;
                const double cx = 1080 * l[4] + l[0] + (0.5 - al[0]) * l[2], cy = 1080 * l[5] + l[1] + (0.5 - al[1]) * l[3];
                out.push_back({lx + cx / 1080 * (rx - lx), ly + cy / 1080 * (ry - ly), t, l[2], l[3]});
            });
        });
    }

    void Quests(const Mem& m, std::vector<Quest>& out) const {
        for (const Ref& r : navi) {
            if (!Alive(m, r) || m.P(r.ptr + 0x20) != map.ptr) continue;  // the minimap's own icons only
            double x, y;
            if (!ActorPos(m, m.P(r.ptr + 0x28), x, y)) continue;
            const std::string panel = m.ObjName(m.P(r.ptr + 0xA8));
            out.push_back({x, y, panel.find("Main") != std::string::npos});
        }
    }
};

}  // namespace game
