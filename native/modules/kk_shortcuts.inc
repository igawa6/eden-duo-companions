// Battle shortcuts (ATSaveGameItem.PaletteItems) from the Items tab, like Register Palette in the game:
// any Recovery item goes on any slot, an item that already has a slot trades places, a slot can be emptied.
// A slot is an FString {text, length, room} and the number in the bag. An empty slot has no text block, and
// a module cannot ask the game's allocator for one. MaterialFunction::FunctionExpressions is an editor list
// that is always empty in the game but still owns a block of the same allocator: that block changes owner.
struct Shortcuts {
    using U=game::U;
    struct Slot {U text;uint32_t length,room,count;};
    static constexpr unsigned kLength=11,kRoom=16;   // "Item_12001" and its end; what the game reserves for it
    static constexpr U kObjects=157194680;           // GUObjectArray.ObjObjects, from main
    U world=0,cls=0;
    unsigned at=0;
    bool searched=false;
    std::vector<U> spare;   // objects with an unused block

    static bool Load(const game::Mem& m,U a,Slot& s){
        uint8_t b[20];
        if(!m.h->read_memory(m.h->userdata,a,b,sizeof b))return false;
        std::memcpy(&s.text,b,8);std::memcpy(&s.length,b+8,12);return true;
    }
    static bool Store(const game::Mem& m,U a,const Slot& s){
        uint8_t b[20];std::memcpy(b,&s.text,8);std::memcpy(b+8,&s.length,12);
        Slot now;
        return m.h->write_memory(m.h->userdata,a,b,sizeof b)&&Load(m,a,now)&&now.text==s.text&&now.length==s.length&&now.room==s.room&&now.count==s.count;
    }
    static bool Sound(const Slot& s){
        if(!s.text)return !s.length&&!s.room;
        return game::Mem::Heap(s.text)&&s.room>=kLength&&s.room<=64&&(s.length<=1||s.length==kLength);
    }
    bool Unused(const game::Mem& m,U o)const{
        const unsigned room=m.D(o+0x5c);
        return cls&&m.P(o+16)==cls&&m.ObjName(cls)=="MaterialFunction"&&game::Mem::Heap(m.P(o+0x50))&&!m.D(o+0x58)&&room>=4&&room<=64;
    }
    // A few thousand objects a tick, only while a slot without a block is on the page.
    void Search(const game::Mem& m,U now){
        if(world!=now){*this={};world=now;}
        if(searched||spare.size()>=4)return;
        const U list=m.h->main_base+kObjects,chunks=m.P(list);
        const unsigned count=m.D(list+0x14);
        if(!game::Mem::Heap(chunks)||count<1000||count>8000000){searched=true;return;}
        for(int part=0;part<16&&spare.size()<4;++part){
            if(at>=count){searched=true;return;}
            const U chunk=m.P(chunks+8*U(at>>16));
            const unsigned n=std::min({256u,65536u-(at&65535u),count-at});
            U items[3*256];
            if(game::Mem::Heap(chunk)&&m.h->read_memory(m.h->userdata,chunk+24*U(at&65535u),items,24*n))
                for(unsigned i=0;i<n;++i){
                    const U o=items[3*i];
                    if(!game::Mem::Heap(o))continue;
                    const U c=m.P(o+16);
                    if(!cls&&game::Mem::Heap(c)&&m.D(c+0x18)&&m.ObjName(c)=="MaterialFunction")cls=c;
                    if(cls&&c==cls&&Unused(m,o)&&spare.size()<4)spare.push_back(o);
                }
            at+=n;
        }
    }
    // Puts `text` on slot i of the four at `base`. Everything was checked by the caller.
    bool Assign(const game::Mem& m,U base,const std::array<Slot,4>& now,int i,int same,const std::string& text,unsigned count){
        auto h=m.h;
        const U a=base+24*U(i);
        if(same==i){Slot s=now[size_t(i)];s.count=count;return Store(m,a,s);}
        if(same>=0){   // the two trade places
            Slot s=now[size_t(same)];s.count=count;
            if(!Store(m,a,s))return Store(m,a,now[size_t(i)])&&false;
            if(Store(m,base+24*U(same),now[size_t(i)]))return true;
            Store(m,base+24*U(same),now[size_t(same)]);Store(m,a,now[size_t(i)]);return false;
        }
        std::array<uint16_t,kLength> wide{},before{};
        if(text.size()!=kLength-1)return false;
        for(size_t k=0;k<text.size();++k)wide[k]=uint16_t(text[k]);
        Slot s=now[size_t(i)];
        U owner=0;uint64_t list[2]{};
        if(!s.text){
            while(!spare.empty()&&!owner){if(Unused(m,spare.back()))owner=spare.back();spare.pop_back();}
            const uint64_t none[2]{};
            if(!owner||!m.Read(owner+0x50,list)||!h->write_memory(h->userdata,owner+0x50,none,16))return false;
            s.text=list[0];s.room=kRoom;
        }else if(!h->read_memory(h->userdata,s.text,before.data(),sizeof before))return false;
        s.length=kLength;s.count=count;
        if(h->write_memory(h->userdata,s.text,wide.data(),sizeof wide)&&Store(m,a,s))return true;
        if(owner){if(Store(m,a,now[size_t(i)]))h->write_memory(h->userdata,owner+0x50,list,16);}
        else{h->write_memory(h->userdata,s.text,before.data(),sizeof before);Store(m,a,now[size_t(i)]);}
        return false;
    }
    // The block stays with the slot, for the next item.
    static bool Clear(const game::Mem& m,U base,const std::array<Slot,4>& now,int i){
        Slot s=now[size_t(i)];s.length=s.count=0;
        return Store(m,base+24*U(i),s)||(Store(m,base+24*U(i),now[size_t(i)])&&false);
    }
};
