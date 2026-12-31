// Room for one more learned skill.
// A loaded save packs every skill list to an even size, so the learned list is
// often exactly full, and the module cannot allocate for the game. Lists can
// trade blocks instead: a TArray only cares that its block came from the game's
// allocator and is big enough. Besides the 24 skill lists, two engine lists
// with a fixed size always have spare room and are idle in free roam:
// PlayerController.ClickEventKeys (one mouse button, 96 bytes) and
// SkillActivateSafetyInfoManager.ScanDirections (seven vectors, 288 bytes).
struct GameList {
    U at=0;TreePurchase::List l{};unsigned elem=8;
    unsigned bytes()const{return l.capacity*elem;}
    unsigned used()const{return l.count*elem;}
    bool load(const Mem& m,U header,unsigned size=8){
        at=header;elem=size;
        return m.Read(at,l)&&Mem::Heap(l.data)&&l.count<=l.capacity&&l.capacity&&l.capacity<=1024;
    }
};
void SpareLists(const Mem& m,std::vector<GameList>& all){
    const U world=I(m.h,"ue.world");
    auto step=[&](U a,U off){return Mem::Heap(a)?m.P(a+off):U(0);};
    auto cls=[&](U o){return Mem::Heap(o)?m.ObjName(m.P(o+16)):string{};};
    GameList d;
    const U pc=step(step(step(step(world,0x170),0x38),0),0x30);
    if(cls(pc)=="ATPlayerController"&&d.load(m,pc+0x450,24)&&d.l.count==1)all.push_back(d);
    const U scan=step(step(world,0x128),0x4d8);
    if(cls(scan)=="SkillActivateSafetyInfoManager"&&d.load(m,scan+0xc8,12)&&d.l.count==7)all.push_back(d);
}
bool EnsureRoom(Instance& s,const Mem& m,U save,int actor,int steps){
    std::vector<GameList> all;
    GameList mine;
    const U at=save+0x100+actor*0x300+0x100;
    if(!mine.load(m,at))return false;
    const unsigned need=(mine.l.count+steps)*8;
    if(mine.bytes()>=need)return true;
    for(int i=0;i<24;++i){
        GameList d;
        const U where=save+0x100+i/2*0x300+(i%2?0x100:0xf0);
        if(where!=at&&d.load(m,where))all.push_back(d);
    }
    SpareLists(m,all);
    for(size_t i=0;i<all.size();++i){
        if(all[i].l.data==mine.l.data)return false;
        for(size_t j=0;j<i;++j)if(all[i].l.data==all[j].l.data)return false;
    }
    std::stable_sort(all.begin(),all.end(),[](auto& a,auto& b){return a.bytes()>b.bytes();});
    // mine moves into the first block, its owner into the next, the last one into mine.
    std::vector<const GameList*> chain;
    std::function<bool(unsigned)> place=[&](unsigned size){
        for(auto& d:all){
            if(d.bytes()<size||std::find(chain.begin(),chain.end(),&d)!=chain.end())continue;
            chain.push_back(&d);
            if(d.used()<=mine.bytes()||(chain.size()<4&&place(d.used())))return true;
            chain.pop_back();
        }
        return false;
    };
    if(!place(need)){s.room.failed=300;return false;}
    Changes c,heads;
    bool ok=true;
    auto move=[&](const GameList& from,const GameList& block){
        std::vector<uint8_t> was(from.used()),now(from.used());
        if(!now.empty()&&(!m.h->read_memory(m.h->userdata,from.l.data,now.data(),now.size())||
           !m.h->read_memory(m.h->userdata,block.l.data,was.data(),was.size())))ok=false;
        c.plan(block.l.data,was.data(),now.data(),now.size());
        auto head=from.l;head.data=block.l.data;head.capacity=block.bytes()/from.elem;
        heads.plan(from.at,&from.l,&head,sizeof head);
    };
    move(mine,*chain[0]);
    for(size_t i=0;i<chain.size();++i)move(*chain[i],i+1<chain.size()?*chain[i+1]:mine);
    // Contents first, then the headers that point at them.
    c.list.insert(c.list.end(),heads.list.begin(),heads.list.end());
    const U world=I(m.h,"ue.world"),pawn=I(m.h,"ue.pawn");
    if(ok&&c.apply(s,m,[&](){return FieldReady(m,save)&&U(I(m.h,"ue.world"))==world&&U(I(m.h,"ue.pawn"))==pawn;})){
        s.room.failed=0;return true;
    }
    s.room.failed=300;return false;
}
