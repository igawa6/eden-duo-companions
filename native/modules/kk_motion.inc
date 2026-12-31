// Movement that answers something that happened: a panel opens, a hit lands, a form changes.
// Values go to x_bind, y_bind and scale_bind of the page (companion/motion.py lists them) and are
// published only while they move, so an idle page costs nothing. A page that has not opened yet
// keeps its start position published: its first frame is then already the first of the entrance.
struct Motion {
    enum Ch { Card,Toast,Sheet,Quest,Zone,Atlas,Chip,Panel,Window,Foe,Hit,Ko,Form,Fight,Win,Ally0,Ally1,Badge,Ball0,Count=Ball0+7 };
    double at[Count],now=0,last=0,jolt=0,health=-1,ki=0,hp=0,dots=0;
    bool on[Count]{},hold=false;double opened=0;
    uint64_t foe=0,form=0,hero=0;
    int color=0,skills=0;unsigned balls=128;
    std::string zone,quest,toast;
    Motion(){for(auto& v:at)v=-1e9;}

    struct Input {
        const char* page="";
        bool card=false,toastOn=false,sheet=false,atlas=false,drawn=true,chip=false,panel=false,window=false,world=false;
        bool dot=false,cool[2]{};
        std::string zone,quest,toast;
        uint64_t foe=0,form=0,hero=0;
        double health=-1,top=0,hp=0,ki=0;
        int skills=0;unsigned balls=128;    // 7 bits, 128 while unknown
        int color=0;                        // of the current form: 0 gold, 1 red, 2 blue, 3 white
    };
    static double out(double u){u=1-std::clamp(u,0.,1.);return 1-u*u*u;}
    double t(int c)const{return now-at[c];}
    void go(int c,double wait=0){at[c]=now+wait;}
    void stop(int c){at[c]=-1e9;}
    void edge(int c,bool v){if(v&&!on[c])go(c);if(!v)stop(c);on[c]=v;}
    // Counters inside an objective are not a new objective.
    static std::string plain(const std::string& s){std::string r;for(char c:s)if(c<'0'||c>'9')r+=c;return r;}

    template<class Put,class PutF>void step(const Input& in,double ms,const Put& put,const PutF& putF){
        now=ms;const double dt=std::clamp(now-last,0.,100.);last=now;
        const bool fight=!std::strcmp(in.page,"fight"),win=!std::strcmp(in.page,"victory"),team=!std::strcmp(in.page,"character")||!std::strcmp(in.page,"stats")||!std::strcmp(in.page,"know");
        auto slide=[&](const char* k,int c,double from,double length){
            double u=t(c)/length;if(u<1)put(k,int(std::lround(from*(1-out(u)))));   // before its start: parked
        };
        auto pop=[&](const std::string& k,int c,double from,double length){
            // Past the final size and back, once.
            double v=t(c);if(v<0||v>=length)return;
            double u=v/length;put(k,int(std::lround(1000*(1+(from-1)*std::exp(-5*u)*std::cos(u*7)))));
        };
        auto hop=[&](const std::string& k,double v,int high){
            if(v>=0&&v<420)put(k,int(std::lround(-high*std::abs(std::sin(v*3.14159/210))*(v<210?1:.45))));
        };
        // Map
        edge(Card,in.card);slide("mk",Card,230,190);
        edge(Sheet,in.sheet);slide("mf",Sheet,700,210);
        // The World Map waits out of sight until its new picture is there, half a second at most.
        if(in.atlas&&!on[Atlas]){hold=true;opened=now;}
        edge(Atlas,in.atlas);
        if(hold&&in.atlas){if(in.drawn||now-opened>500){hold=false;go(Atlas,30);}else go(Atlas,1);}
        slide("ma",Atlas,926,230);
        edge(Chip,in.chip);slide("mc",Chip,-800,230);
        edge(Toast,in.toastOn);if(in.toastOn&&in.toast!=toast&&!toast.empty())go(Toast);toast=in.toastOn?in.toast:"";
        pop("mo",Toast,.72,300);
        if(in.zone!=zone){if(!in.zone.empty())go(Zone);zone=in.zone;}
        slide("mz",Zone,-640,320);
        if(auto q=plain(in.quest);q!=quest){if(!q.empty())go(Quest);quest=q;}
        slide("mj",Quest,-1240,360);
        if(in.balls<128){if(balls<128)for(int i=0;i<7;++i)if((in.balls&~balls)>>i&1)go(Ball0+i);balls=in.balls;}else balls=128;
        for(int i=0;i<7;++i){double v=t(Ball0+i);if(v>=0&&v<1300)hop("mb"+std::to_string(i),std::fmod(v,430),26);}
        // Tab signs: a hop when they appear and again now and then.
        if(!in.dot)dots=now;
        else hop("mq",std::fmod(now-dots,6000),12);
        if(in.skills>skills)go(Badge);
        skills=in.skills;hop("ms",t(Badge),14);
        // Skill tree
        edge(Panel,in.panel);slide("mt",Panel,620,200);
        edge(Window,in.window);slide("mw",Window,620,220);
        // Party bars run to their value, also after healing.
        if(!team)hp=ki=0;
        else for(auto [show,want]:{std::pair{&hp,in.hp},std::pair{&ki,in.ki}}){
            *show+=(want-*show)*(1-std::exp(-dt/110));if(std::abs(want-*show)<want*.002+.5)*show=want;
        }
        putF("mhp",hp);putF("mki",ki);
        // Battle
        edge(Fight,fight);
        for(int row=0;row<6;++row){
            double u=fight?(t(Fight)-45*row)/280:0;if(u>=1)continue;
            int far=int(std::lround(660*(1-out(u))));auto k=std::to_string(row);
            if(row==5)put("mI",far/4);
            else{put("mL"+k,-far);put("mR"+k,far);}
        }
        const bool same=in.foe&&in.foe==foe;
        // The stamp belongs to the one who fell, not to the next target.
        if(in.foe&&!same){go(Foe);jolt=0;if(t(Ko)<1100)at[Ko]=std::min(at[Ko],now-(t(Ko)<450?650:1100));}
        if(same&&health>=0&&in.health>=0&&in.top>0&&in.health<health){
            double part=(health-in.health)/in.top;
            if(in.health<=0&&health>0)go(Ko);
            if(part>.002&&(t(Hit)>90||part>.05)){jolt=std::min(15.,4+45*part);go(Hit);}
        }
        foe=in.foe;health=in.health;
        if(!fight){stop(Ko);stop(Hit);stop(Foe);}
        pop("hs",Foe,.45,420);slide("hn",Foe,-60,260);
        if(double v=t(Hit);v>=0&&v<300){
            double a=jolt*std::exp(-v/110);
            put("hx",int(std::lround(a*std::sin(v*.075))));put("hy",int(std::lround(.6*a*std::cos(v*.061))));
        }
        if(double v=t(Ko);v>=0&&v<1100){put("mn",1);put("mm",v<150?int(2600-1600*out(v/150)):1000);}
        if(in.hero!=hero||!fight)form=in.form;
        else if(in.form!=form){color=in.form?in.color:3;form=in.form;go(Form);}
        hero=in.hero;
        if(double v=t(Form);v>=0&&v<360){put("mg",1+int(v/60));put("mh",color);}
        for(int i=0;i<2;++i){if(fight&&on[Ally0+i]&&!in.cool[i])go(Ally0+i);on[Ally0+i]=in.cool[i];if(double v=t(Ally0+i);v>=0&&v<900)put("mp"+std::to_string(i),int(std::lround(1000+320*std::abs(std::sin(v*3.14159/450))*(v<450?1:.6))));}
        // Victory: face, title, rewards, button
        edge(Win,win);
        const double v=win?t(Win):0;
        if(!win||v<420)put("va",win?int(std::lround(1000*(1-std::exp(-v/70)*std::cos(v/75)))):0);
        if(!win||v<330)put("vb",v<130?0:int(2400-1400*out((v-130)/190)));
        if(!win||v<760)put("vc",v<340?0:int(std::lround(1000*(1-.5*std::exp(-(v-340)/80)*std::cos((v-340)/70)))));
        if(!win||v<760)put("vd",int(std::lround(270*(1-out((v-500)/250)))));
        // Waiting for the game: the seven balls take turns.
        if(!in.world)for(int i=0;i<7;++i)hop("ml"+std::to_string(i),std::fmod(now+1500-150*i,1500),30);
    }
};
