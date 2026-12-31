// v1.70 field HUD only. Validate both widget and its Slate control before
// each write. Restore only the visibility byte changed by this instance.
struct RadarVisibility {
    const bool quest;
    const char* const name;   // the class of a panel other than the radar
    explicit RadarVisibility(bool isQuest=false,const char* cls="Quest_Navi_C"):quest(isQuest),name(cls){}
    game::Ref owner{-1,0};
    game::U slate=0;
    uint8_t original=0;
    static constexpr uint8_t hidden=4;
    game::U Widget(const game::State& g,const game::Mem& m,game::Ref ref) {
        using game::Mem;
        if(!g.ok||!Mem::Heap(ref.ptr)||ref.index<0||ref.index>=8000000||!g.Alive(m,ref)||
           m.D(ref.ptr+12)!=unsigned(ref.index)||
           (m.D(ref.ptr+8)&0x30))return 0;
        auto cls=m.P(ref.ptr+16);
        if(!Mem::Heap(cls)||(quest?m.ObjName(cls)!=name:cls!=g.k_map))return 0;
        auto p=m.P(ref.ptr+0xd8),control=m.P(ref.ptr+0xe0);
        if(!Mem::Heap(p)||!Mem::Heap(control)||control+16!=p||!m.D(control+8)||
           m.P(p+8)!=p||m.P(p+16)!=control||m.P(p+0x30)!=m.P(ref.ptr+0xe8))return 0;
        return p;
    }
    void Update(const game::State& g,const game::Mem& m,bool hide,game::Ref questRef={-1,0}) {
        const auto h=m.h;
        if(!h->write_memory||!(h->capabilities&EDEN_DSMOD_CAP_WRITE_MEMORY))return;
        // Slate may recreate the radar as Visible or HitTestInvisible after a movie.
        auto target=quest?questRef:g.map;
        auto next=hide?Widget(g,m,target):0;
        if(!quest && next && m.P(g.map.ptr+0x810)!=game::U(h->get_i64(h->userdata,"ue.pawn",0)))next=0;
        uint8_t v=0;
        if(slate){
            bool own=Widget(g,m,owner)==slate && m.Read(slate+0x1a0,v) && v==hidden;
            if(own && next==slate && owner.ptr==target.ptr)return;
            if(own&&!h->write_memory(h->userdata,slate+0x1a0,&original,1))return;
            slate=0;
        }
        if(next&&m.Read(next+0x1a0,v)&&
           (quest?v==1:(v==0x11||v==1||v==0x19))&&
           h->write_memory(h->userdata,next+0x1a0,&hidden,1)){
            original=v;owner=target;slate=next;
        }
    }
};
