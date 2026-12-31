// Straight to the World Map, without the area map in between. The game does this itself where there is no area
// map (King Kai's planet): its map button asks ATFieldManager+0xda "is there an area map here" and, if not,
// opens the World Map through Map_MS_World_C, when +0x418 "may be opened" is set there. +0x419: it is open.
// For the one press of the button both bytes say so. Restore() puts them back, whatever happens.
struct DirectWorldMap {
    game::U world=0,manager=0,place=0,panel=0;
    uint8_t old=0;
    static bool Byte(const game::Mem& m,game::U a,uint8_t& v){return m.Read(a,v)&&v<=1;}
    static bool Put(const game::Mem& m,game::U a,uint8_t v){return m.h->write_memory(m.h->userdata,a,&v,1)!=0;}
    // The field manager is one of the game mode's own components (AActor::OwnedComponents, a set).
    static game::U Field(const game::Mem& m,game::U world){
        using game::Mem;
        const auto mode=m.P(world+0x128),set=Mem::Heap(mode)?m.P(mode+0x1b0):0;
        const auto n=Mem::Heap(mode)?m.D(mode+0x1b8):0;
        if(!Mem::Heap(set)||!n||n>512||n>m.D(mode+0x1bc))return 0;
        for(unsigned i=0;i<n;++i){
            const auto o=m.P(set+16ull*i);
            if(Mem::Heap(o)&&Mem::Heap(m.P(o+16))&&m.P(o+0x20)==mode&&m.ObjName(m.P(o+16))=="ATFieldManager")return o;
        }
        return 0;
    }
    static game::U Panel(const game::Mem& m,game::U manager){
        using game::Mem;
        const auto w=Mem::Heap(manager)?m.P(manager+0xa8):0;
        return Mem::Heap(w)&&Mem::Heap(m.P(w+16))&&m.ObjName(m.P(w+16))=="Map_MS_World_C"?w:0;
    }
    static bool Open(const game::Mem& m,game::U manager){
        const auto w=Panel(m,manager);uint8_t v=0;
        return w&&Byte(m,w+0x419,v)&&v;
    }
    bool Begin(const game::Mem& m,game::U world_,game::U manager_){
        if(place||!m.h->write_memory||!(m.h->capabilities&EDEN_DSMOD_CAP_WRITE_MEMORY))return false;
        const auto f=Field(m,world_),w=Panel(m,manager_);
        uint8_t area=0,may=0,up=0;
        if(!f||!w||!Byte(m,f+0xda,area)||!Byte(m,w+0x418,may)||!Byte(m,w+0x419,up)||!area||up)return false;
        world=world_;manager=manager_;place=f;panel=w;old=may;
        if(Put(m,w+0x418,1)&&Put(m,f+0xda,0))return true;
        Restore(m);return false;
    }
    void Restore(const game::Mem& m){
        using game::Mem;
        if(!place)return;
        const auto f=place,w=panel;place=panel=0;
        // Both are only touched while they are still the same objects of the same world.
        if(Field(m,world)==f){
            uint8_t has=1;   // what the game asks when it sets the byte: does the radar have a map (AT_UIMapManager+0x98, +0x68a)
            const auto radar=Panel(m,manager)==w?m.P(manager+0x98):0;
            if(Mem::Heap(radar)&&!m.Read(radar+0x68a,has))has=1;
            Put(m,f+0xda,has!=0);
        }
        if(Panel(m,manager)==w)Put(m,w+0x418,old);
    }
};
