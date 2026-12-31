// Switch v1.70. QuestProgress.PlayingDlcId is the active story, unlike
// PreviouslyPlayedDlcId or the per-story quest history retained on return.
static int StoryId(const std::string& id){
    if(id=="DLC_Beerus"||id=="DLC_Bills")return 1;
    if(id=="DLC_Freezer")return 2;
    if(id=="DLC_Trunks")return 3;
    for(int i=1;i<=8;++i)if(id=="DLC_Story_0"+std::to_string(i))return i;
    return 0;
}
void Instance::StoryScreen::Update(const game::Mem& m,const game::State& g,game::U world,int ticks){
    using game::Mem;
    auto ptr=[&](game::U p,int off){return Mem::Heap(p)?m.P(p+off):0;};
    auto instance=ptr(world,0x170);
    auto pc=ptr(ptr(ptr(instance,0x38),0),0x30);
    // The normal camera stays active in prerendered story movies.
    // Only accept the active demo list belonging to this world's game mode.
    cinematic=encounter=false;
    auto demo=g.demo.ptr;
    auto mode=ptr(world,0x128);
    if(g.ok&&Mem::Heap(mode)&&Mem::Heap(demo)&&g.Alive(m,g.demo)&&
       m.P(demo+16)==g.k_demo&&m.P(demo+32)==mode){
        struct { game::U data; int32_t count,capacity; } playing{};
        if(m.Read(demo+0x138,playing)&&Mem::Heap(playing.data)&&playing.count>0&&
           playing.count<=playing.capacity&&playing.capacity<=1024&&m.D(playing.data))
            cinematic=true;
    }
    bool own=true;std::string camera;   // the player's own camera
    if(!cinematic&&Mem::Heap(pc)){
        auto target=ptr(ptr(pc,0x2c8),0x10c0);
        auto cls=ptr(target,16);
        if(Mem::Heap(cls)){
            auto name=m.ObjName(cls);
            encounter=name=="ViewActorEncounter";
            own=name=="ViewActorNormal"||name=="ViewActorFlyPlayer";camera=name;
            cinematic=name=="CameraActorIngameDemo"||name=="CineCameraActor"||
                      name=="ViewActorTalkFocus"||name=="ViewActorCookDemo"||
                      name=="ViewActorSubQuest";
        }
    }
    // A scene starts with a line in the field HUD's dialogue window (+0x618, Field_Talk_Win_C, visible
    // = 3), with a scene camera or with the scene input. Between two lines, in a camera change, in a
    // fade and in a load none of those has to be there. So it ends only when the player can walk or
    // is in a menu again: that is the enabled byte (+0x201) of the controller's named inputs (+0x770).
    {
        if(pc!=in.pc||--in.age<=0){
            in={};in.pc=pc;in.age=60;
            struct { game::U data; int32_t count,capacity; } list{};
            if(Mem::Heap(pc)&&m.Read(pc+0x770,list)&&Mem::Heap(list.data)&&list.count>0&&list.count<=64&&list.count<=list.capacity)
                for(int i=0;i<list.count;++i){
                    const auto o=m.P(list.data+8*i);game::U key=0;
                    if(!Mem::Heap(o)||!m.Read(o+24,key))continue;
                    const auto n=progress::Name(m,key);
                    if(n=="Move")in.move=o;else if(n=="Field")in.field=o;else if(n=="TALK")in.talk=o;else if(n=="talk_event")in.event=o;
                    else if(n=="Demo")in.demo=o;else if(n=="MENU")in.menu=o;else if(n=="UI_COMMON")in.common=o;
                    else if(n=="DURING_FADE")in.fade=o;
                    // Everything that takes the buttons for something the player does.
                    if(n!="Move"&&n!="Field"&&n!="TALK"&&n!="talk_event"&&n!="Demo"&&n!="DURING_FADE"&&n!="NOW_LOADING"&&n!="Camera"&&
                       n!="Action"&&n!="FIELD_RIDE_SELECT"&&n!="DEBUG"&&n!="DebugMenu"&&n.compare(0,5,"ATCmn"))in.own.push_back(o);
                }
        }
        auto on=[&](game::U o){uint8_t v=0;return Mem::Heap(o)&&m.Read(o+0x201,v)&&v==1;};
        const bool known=in.move&&in.field,fight=I(m.h,"fight.count")>0,top=I(m.h,"pc.top")>0;
        const auto field=game::U(I(m.h,"pc.field")),win=ptr(field,0x618);uint8_t vis=1;
        const bool open=Mem::Heap(win)&&m.Read(win+0xc3,vis)&&vis==3&&m.ObjName(ptr(win,16))=="Field_Talk_Win_C";
        const bool walk=known&&!on(in.fade)&&(on(in.move)||on(in.field));
        const bool menu=known&&!on(in.talk)&&((top&&on(in.menu))||DirectWorldMap::Open(m,ptr(field,0x5f0)));
        const bool away=!Mem::Heap(pc)||!Mem::Heap(field)||loading;
        const auto cls=ptr(pc,16);
        // Behind a loading screen the window reads as visible too, with nobody talking.
        const bool line=open&&(!known||on(in.talk)||on(in.event)||(!away&&arriving<=0));
        talk=line&&!top&&!fight&&!walk?std::min(talk+1,90):0;
        const bool scene=cinematic||(on(in.demo)&&!walk)||talk>=(known?3:10);
        // After a load it can take seconds until the first line, or until the player can walk.
        if(away)arriving=1200;
        else if(!known||walk||menu||top||fight||scene||holding)arriving=0;
        else if(arriving>0)--arriving;
        // A scene begins when the control goes away, well before its first line: talk_event is on at once. A menu, a window, a
        // minigame or a fight takes the buttons within a few frames: wait for that. On a roof
        // in a town the game lifts the player back into the air: that takes the control too, no scene does it.
        float z=height;{const auto root=ptr(game::U(I(m.h,"ue.pawn")),0x148);if(Mem::Heap(root))m.Read(root+0x1f8,z);}
        const bool lifted=z>height+2;height=z;
        const bool busy=!known||away||arriving>0||top||fight||encounter||(!walk&&std::any_of(in.own.begin(),in.own.end(),on));
        if(walk){armed=known&&!busy;quiet=0;}
        else if(busy){armed=false;quiet=0;}
        else if(lifted)quiet=0;
        else if(armed&&!holding&&++quiet>=(on(in.event)||on(in.talk)?2:!own||on(in.fade)?8:15)){holding=soft=true;free=lost=0;}
        if(soft&&(scene||fight))soft=false;
        if(soft&&busy&&!walk){holding=soft=false;free=lost=0;}   // it was something else
        // After a fight of a mission the game keeps talk_event on until its scene starts, up to ten seconds later:
        // the EXP and the rewards come in between. The player has no control in that time, so it belongs to the scene.
        const bool battle=fight||(I(m.h,"fight.enemyVisibility")==3&&I(m.h,"fight.target")>0);
        if(battle){fought=240;if(after||before)holding=after=false;before=0;}
        else if(walk||menu||away)fought=0;
        else if(fought>0&&!top){
            if(!holding&&known&&on(in.event)){holding=after=true;soft=false;free=lost=fought=0;}
            else --fought;
        }
        if(scene||!holding){after=false;before=0;}
        // Paused. In a fight the game's pause screen takes the buttons (UI_COMMON) from everything else; in the
        // field its menu is the page on top. The World Map is neither. A menu the story opens is no page of the
        // main menu, but takes the buttons as MENU, and a window over it as UI_COMMON.
        const bool list=!walk&&(on(in.menu)||(paused==2&&!top&&on(in.common)&&!DirectWorldMap::Open(m,ptr(field,0x5f0))));
        // Game Over comes up in the same way, with the player at 0 HP.
        const double hp=F(m.h,"fight.hp"),most=F(m.h,"fight.hpMax");
        // In a fight of the story the enemy is gone by then, and the player still has the control until it is up.
        const bool beaten=known&&!away&&most>0&&hp>=0&&hp<1&&I(m.h,"fight.hero")==I(m.h,"ue.pawn");
        const int stop=!known||away||scene?0:beaten&&!walk&&on(in.common)?3:holding?0:battle?!walk&&on(in.common)?1:0:top||list?2:0;
        pausing=stop&&stop==paused?0:stop?pausing+1:0;
        if(!stop||(stop==2&&top)||pausing>=2)paused=stop;
        if(fight||(Mem::Heap(cls)&&m.ObjName(cls)=="ATTitleController")){holding=false;free=lost=0;}
        else if(scene){holding=true;free=lost=0;}
        else if(holding){
            // Half a second of control: the next line of the same scene can come right after it.
            // On the way into a fight the player can move before the enemy's gauge is up. The battle page is next, not the Map.
            if(!away&&known&&(before||(walk&&camera=="ViewActorBattle"))&&before<480){++before;free=lost=0;}
            else if(away&&!walk)free=0;     // the loading widget can outlive the load itself
            else if(!known)free+=open?0:2;
            else if(walk||menu)free+=open?1:4;
            else free=0;
            // Never stay for good: 30 seconds without a line, a scene camera or a load. Someone can take
            // longer to read a pop-up window (UI_COMMON without the World Map), and a scene can go on after it.
            // While talk_event is on it is the story that waits: the first Community board has to be filled in there.
            lost=open||away||on(in.event)?0:lost+(on(in.common)?1:4);
            if(free>=120||lost>=7200){holding=soft=armed=after=false;free=lost=0;}
        }
        // A window or a menu of the story: nothing goes on before the player does something up there.
        prompt=holding&&!away&&(on(in.common)||on(in.menu))?std::min(prompt+1,8):0;
    }
    if(ticks%6==0){
        auto save=ptr(ptr(instance,0x1ed8),0x100);
        game::U key=0;
        if(Mem::Heap(save)&&m.ObjName(ptr(save,16))=="ATSaveGame"&&
           m.Read(save+0x4fe48+0xa50+0x364,key)){
            auto id=progress::Name(m,key);
            if(!key||!id.empty())story=StoryId(id);
        }
        auto pcClass=ptr(pc,16);
        if(Mem::Heap(pcClass)&&m.ObjName(pcClass)=="ATTitleController")story=0;
    }
    PubI(m.h,"kk.talking",holding);
    PubI(m.h,"kk.after",after);
    PubI(m.h,"kk.paused",paused);
    cinematic|=holding;
    PubI(m.h,"kk.scene",cinematic);
    PubI(m.h,"kk.wait",cinematic?prompt>=8?2:1:0);
    PubI(m.h,"kk.storyId",story);
    PubT(m.h,"kk.storyLogo","module:kk:story:"+std::to_string(story));
}

bool StoryLogo(kk::Library& lib,const std::string& key,kk::Image& img){
    if(key.size()!=10||key[9]<'0'||key[9]>'8')return false;
    int story=key[9]-'0';
    if(story>=3){
        const char* crops[]={"12,8,1336,596","166,4,1053,632","181,4,1023,632",
                             "155,10,1074,606","0,28,1356,608","168,28,1072,608"};
        if(lib.Load("kk:x:Lang_Chap_Logo0"+std::to_string(story+1)+":@"+crops[story-3]+":=1100,600",img))return true;
    }
    // Lang_Logo is the Project AT placeholder. Only the first two stories
    // lack chapter artwork. Set their subtitles using the game's Latin font.
    if(!lib.Load("kk:x:Reg_Logo:@50,36,1490,520:=1100,600",img))return false;
    if(story==1||story==2){
        kk::Image label;
        if(lib.Load("kk:t:1100:110:53:c:FFEA86:O381604:A NEW POWER AWAKENS   PART "+std::to_string(story),label)&&label.w==1100&&label.h==110){
            auto stride=1100*4;
            std::memmove(img.rgba.data(),img.rgba.data()+stride*45,stride*445);
            std::fill(img.rgba.begin()+stride*445,img.rgba.end(),0);
            std::copy(label.rgba.begin(),label.rgba.end(),img.rgba.begin()+stride*450);
        }
    }
    return true;
}
