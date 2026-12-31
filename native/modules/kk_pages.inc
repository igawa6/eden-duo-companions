// Reading the game costs a system call each time on a phone, whatever the size: 6,400 small reads took
// 6 ms of every tick on an AYN Thor. During one sample every page is read once, whole, and the rest is
// served from that copy. The copies end with the sample, and a write drops the pages it touches.
struct Pages {
    static constexpr uint64_t kSize=4096;static constexpr unsigned kSlots=1024;
    struct Slot { uint64_t page=0;uint32_t round=0;bool ok=false; };
    const EdenDsmodHostApi* real=nullptr;
    EdenDsmodHostApi host{};
    std::array<Slot,kSlots> slot{};
    std::vector<uint8_t> bytes=std::vector<uint8_t>(size_t(kSlots)*kSize);
    uint32_t round=0;
    inline static Pages* active=nullptr;   // samples never overlap

    static EdenDsmodBool Read(void* user,uint64_t at,void* out,size_t n){
        auto* c=active;
        if(!c||!c->real)return EDEN_DSMOD_FALSE;
        return c->Get(user,at,out,n);
    }
    static EdenDsmodBool Write(void* user,uint64_t at,const void* in,size_t n){
        auto* c=active;
        if(!c||!c->real||!c->real->write_memory)return EDEN_DSMOD_FALSE;
        if(n)for(uint64_t p=at/kSize;p<=(at+n-1)/kSize;++p){auto& s=c->slot[Index(p)];if(s.page==p)s.round=0;}
        return c->real->write_memory(user,at,in,n);
    }
    static unsigned Index(uint64_t p){return unsigned((p*0x9E3779B97F4A7C15ull)>>54);}
    EdenDsmodBool Direct(void* user,uint64_t at,void* out,size_t n){
        return real->read_memory(user,at,out,n);
    }
    EdenDsmodBool Get(void* user,uint64_t at,void* out,size_t n){
        if(!n||n>2*kSize||at+n<at)return Direct(user,at,out,n);
        auto* to=static_cast<uint8_t*>(out);
        while(n){
            const uint64_t p=at/kSize,off=at%kSize;const size_t part=size_t(std::min<uint64_t>(n,kSize-off));
            const unsigned i=Index(p);auto& s=slot[i];uint8_t* copy=&bytes[size_t(i)*kSize];
            if(s.page!=p||s.round!=round){s.page=p;s.round=round;s.ok=Direct(user,p*kSize,copy,kSize);}
            if(s.ok)std::memcpy(to,copy+off,part);
            else if(!Direct(user,at,to,part))return EDEN_DSMOD_FALSE;   // a page only partly there
            to+=part;at+=part;n-=part;
        }
        return EDEN_DSMOD_TRUE;
    }
    // While this lives, `host` answers from the copies; everything else in it is the real one's.
    struct Sampling {
        Pages& c;
        Sampling(Pages& cache,const EdenDsmodHostApi* h):c(cache){
            if(!++c.round){c.slot.fill({});c.round=1;}
            c.real=h;c.host=*h;c.host.read_memory=Read;
            if(h->write_memory)c.host.write_memory=Write;
            active=&c;
        }
        ~Sampling(){active=nullptr;c.real=nullptr;}
    };
};
