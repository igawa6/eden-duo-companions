// Party changes run through the game's own Party menu. The bottom screen must
// never open anything on the top one, so that menu stays invisible meanwhile.
//   UGameViewportClient's overlay      SOverlay +0x2b0 slots {FOverlaySlot*}, Num +0x2b8; slot +0x10 widget
//   UUserWidget                        +0x208 its canvas in that overlay (weak), canvas +0x260 the overlay (weak)
//   SWidget                            +0x08 itself, +0x10 its controller, +0x1a0 visibility, +0x1b8 RenderOpacity
//   Field manager (pc.field)           +0x670 title, +0x680 Xcmn_Fade_Blur_C; game instance +0x20a0 key hints
// Everything the game adds to the screen while the menu is up gets opacity 0. The picture of the
// field behind the menu belongs to Xcmn_Fade_Blur_C: only its blur and its dark layer are taken away.
// A widget is written only while it is in the overlay, and gets its own value back at the end.
struct MenuVeil {
    using U=game::U;
    struct Layer {U slate;uint8_t before;};
    bool on=false;
    U overlay=0;
    std::vector<U> known;
    std::vector<std::pair<U,float>> hid;
    std::array<Layer,2> layer{};
    int age=0,closed=0,first=80;

    static bool Slate(const game::Mem& m,U p){
        if(!game::Mem::Heap(p)||m.P(p+8)!=p)return false;
        const U c=m.P(p+16);
        return game::Mem::Heap(c)&&c+16==p&&int(m.D(c+8))>0;
    }
    static U Canvas(const game::Mem& m,U widget,const char* name){
        if(!game::Mem::Heap(widget)||m.ObjName(m.P(widget+16))!=name)return 0;
        const U p=m.P(widget+0x208);
        return Slate(m,p)?p:0;
    }
    static bool List(const game::Mem& m,U overlay,std::vector<U>& out){
        out.clear();
        const U at=m.P(overlay+0x2b0);const unsigned n=m.D(overlay+0x2b8);
        if(!game::Mem::Heap(at)||!n||n>400)return false;
        std::vector<U> slots(n);
        for(unsigned i=0;i<n;i+=8)
            if(!m.h->read_memory(m.h->userdata,at+8*i,&slots[i],8*std::min(8u,n-i)))return false;
        for(U s:slots)if(game::Mem::Heap(s))if(U p=m.P(s+16);Slate(m,p))out.push_back(p);
        return !out.empty();
    }
    // Child i of a panel, checked both ways.
    static U Child(const game::Mem& m,U panel,int i,const char* cls){
        const U slots=m.P(panel+0x108);
        if(!game::Mem::Heap(slots)||int(m.D(panel+0x110))<=i)return 0;
        const U slot=m.P(slots+8*i);
        if(!game::Mem::Heap(slot)||m.P(slot+0x28)!=panel)return 0;
        const U w=m.P(slot+0x30);
        return game::Mem::Heap(w)&&m.P(w+0x28)==slot&&m.ObjName(m.P(w+16))==cls?w:0;
    }
    static std::array<U,2> Layers(const game::Mem& m,U fade){
        std::array<U,2> out{};
        const U tree=m.P(fade+0x1a8);
        if(!game::Mem::Heap(tree)||m.P(tree+32)!=fade)return out;
        U p=m.P(tree+40);
        if(!game::Mem::Heap(p)||m.P(p+32)!=tree)return out;
        p=Child(m,p,0,"Border");if(p)p=Child(m,p,0,"CanvasPanel");
        if(!p)return out;
        const char* cls[]={"BackgroundBlur","Image"},*names[]={"Blur_Bg","Img_Black_Fade"};
        for(int k=0;k<2;++k)for(int i=0;i<4;++i)if(U w=Child(m,p,i,cls[k]);w&&m.ObjName(w)==names[k]){
            if(U s=m.P(w+0xd8);Slate(m,s))out[k]=s;
            break;
        }
        return out;
    }
    void Off(const game::Mem& m){
        if(!on)return;
        std::vector<U> now;
        if(Slate(m,overlay)&&List(m,overlay,now))for(auto& [p,v]:hid){
            float cur=1;
            if(std::find(now.begin(),now.end(),p)!=now.end()&&m.Read(p+0x1b8,cur)&&cur==0)
                m.h->write_memory(m.h->userdata,p+0x1b8,&v,4);
        }
        for(auto& l:layer){
            uint8_t v=0;
            if(l.slate&&Slate(m,l.slate)&&m.Read(l.slate+0x1a0,v)&&v==4)
                m.h->write_memory(m.h->userdata,l.slate+0x1a0,&l.before,1);
        }
        *this={};
    }
    void Hold(const game::Mem& m,U field,U instance){
        const auto h=m.h;
        if(!h->write_memory||!(h->capabilities&EDEN_DSMOD_CAP_WRITE_MEMORY)||
           !game::Mem::Heap(field)||!game::Mem::Heap(instance))return;
        const U fade=m.P(field+0x680),back=Canvas(m,fade,"Xcmn_Fade_Blur_C");
        // The game takes the picture away for a moment between two menu screens. The overlay stays.
        if(!on&&!back)return;
        const U over=on?overlay:m.P(back+0x260);
        std::vector<U> now;
        if(!Slate(m,over)||!List(m,over,now))return;
        if(!on){
            if(std::find(now.begin(),now.end(),back)==now.end())return;
            on=true;overlay=over;age=closed=0;
            // A menu that was open before can still be there, collapsed. Only what is on screen now is known.
            for(U p:now){uint8_t v=0;if(m.Read(p+0x1a0,v)&&(v&1))known.push_back(p);}
        }
        // The place of a closed widget can be used again by a new one.
        known.erase(std::remove_if(known.begin(),known.end(),[&](U p){return std::find(now.begin(),now.end(),p)==now.end();}),known.end());
        const U head=Canvas(m,m.P(field+0x670),"Xcmn_Header_C"),keys=Canvas(m,m.P(instance+0x20a0),"Xcmn_Keyhelp_C"),
            menu=Canvas(m,m.P(field+0x688),"Start_Top_C");
        const float none=0;
        for(U p:now){
            if(p==back||(p!=head&&p!=keys&&p!=menu&&std::find(known.begin(),known.end(),p)!=known.end()))continue;
            float v=0;
            if(!m.Read(p+0x1b8,v)||!(v>0&&v<=1))continue;
            if(h->write_memory(h->userdata,p+0x1b8,&none,4)&&
               std::none_of(hid.begin(),hid.end(),[&](auto& a){return a.first==p;}))hid.push_back({p,v});
        }
        if(!back)return;
        const auto want=Layers(m,fade);
        const uint8_t gone=4;
        for(int k=0;k<2;++k){
            uint8_t v=0;
            if(!want[k]||!m.Read(want[k]+0x1a0,v)||(v!=0x11&&v!=0x19&&v!=1))continue;
            if(h->write_memory(h->userdata,want[k]+0x1a0,&gone,1))layer[k]={want[k],v};
        }
    }
    // Called every tick after the route. Returns the button to press: a route that stopped half way
    // must not leave the player in a menu nobody can see, so it is closed with B, or shown again.
    int Update(const game::Mem& m,bool driving,U field,U instance,U top,bool safe,int pulse){
        if(driving){Hold(m,field,instance);age=closed=0;return pulse;}
        if(!on)return pulse;
        if(!age++)first=pulse==5?80:16;  // the route closes a finished change itself
        if(!top){if(++closed>=24)Off(m);else Hold(m,field,instance);return pulse;}
        closed=0;
        if(!safe||age>380){Off(m);return pulse;}
        Hold(m,field,instance);
        return !pulse&&age>=first&&(age-first)%60==0?5:pulse;
    }
};
