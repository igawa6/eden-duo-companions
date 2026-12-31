#include "kk_substories.inc"
namespace atlas {
static void readArea(Frame& f,const Mem& m,U save){
    if(!Mem::Heap(save)||m.ObjName(m.P(save+16))!="ATSaveGame"||f.dlc)return;
    uint8_t locks[16]{};
    if(m.Read(save+0xc5850,locks)){
        for(int i=1;i<=16;i++){
            f.area[i].locked=locks[i-1]!=1&&locks[i-1]!=2;
            f.area[i].fresh=locks[i-1]==1;
        }
        f.area[19].locked=f.area[7].locked;
    }
    uint8_t flags[360]{};
    if(m.Read(save+0x51ee8,flags)&&all_of(flags,flags+360,[](auto v){return v<=1;})){
        f.valid=true;
        for(int i=0;i<360;i++){
            auto& r=f.area[medals[i]];r.total++;r.medals+=flags[i];
        }
    }
    // TMap<FName, EFieldMemoriesFoundStatus>, packed entries have a 20-byte stride.
    U t=save+0xdb1b0,base=m.P(t);unsigned count=m.D(t+8);
    if(Mem::Heap(base)&&count&&count<=128&&count<=m.D(t+12)&&!m.D(t+0x34)){
        for(unsigned i=0;i<count;i++){
            U row=base+20*i;
            string id=progress::Name(m,m.P(row));
            int status=m.D(row+8)&255;
            if(status>2)continue;
            for(auto& x:memories)if(id==x.collection){
                auto& r=f.area[region(x.area)];r.mem++;r.found+=status!=0;
                if(status==0)r.bits|=8;
                break;
            }
        }
    }
    for(auto& r:f.area)if(r.medals<r.total)r.bits|=8;
    auto done=progress::Names(m,save+0x50898);
    auto mark=[&](const string& id,int phase,bool main){
        if(id.empty()||find(done.begin(),done.end(),id)!=done.end())return;
        for(auto& q:routes){
            if(id!=q.id||q.first<0||phase<q.first||phase>q.last)continue;
            auto& r=f.area[region(q.area)];
            r.bits|=main?1:2;
            for(auto& c:progress::chapters)if(id==c.id){
                if(main){r.main=c.title;r.level=c.level;}
                else{++r.subs;if(r.sub.empty()){r.sub=c.title;r.sideLevel=c.level;}}
                break;
            }
        }
    };
    string main=progress::Name(m,m.P(save+0x51458));
    mark(main,int(m.D(save+0x51460)),true);
    vector<string> started;
    U a=save+0x508a8,p=m.P(a);count=m.D(a+8);
    if(Mem::Heap(p)&&count<=128&&count<=m.D(a+12))
        for(unsigned i=0;i<count;i++){
            auto id=progress::Name(m,m.P(p+0x48*i));
            started.push_back(id);
            if(id!=main&&id.find("Sub_")==0)mark(id,int(m.D(p+0x48*i+8)),false);
        }
    // Substories nobody has started yet.
    std::function<bool(const char*)> finished=[&](const char* id){return find(done.begin(),done.end(),id)!=done.end();},
        begun=[&](const char* id){return find(started.begin(),started.end(),id)!=started.end();};
    const int now=StoryPoint(main,int(m.D(save+0x51460)));
    // ATSaveGameDragonball.WishedCount: TMap<wish, times>, 16-byte entries.
    U wishes=save+0xcb420+0xc8,entry=m.P(wishes);unsigned made=m.D(wishes+8);
    auto wished=[&](int id){
        if(!Mem::Heap(entry)||made>64||made>m.D(wishes+12))return false;
        for(unsigned i=0;i<made;++i)if(int(m.D(entry+16*i))==id&&m.D(entry+16*i+4)>0&&m.D(entry+16*i+4)<100000)return true;
        return false;
    };
    for(auto& o:offered)if(Startable(o,now,finished,begun,wished)){
        auto& r=f.area[region(o.area)];
        r.bits|=2;++r.subs;
        if(r.sub.empty())for(auto& c:progress::chapters)if(!strcmp(o.id,c.id)){r.sub=c.title;r.sideLevel=c.level;break;}
    }
}
constexpr int medalType=101;
const string medalIcon="module:kk:x:AT/Content/Art/UI/Icon_Item/Tex/Icon_Item:@680,816,136,136";
void medalPins(Instance& s,const Mem& m,U save,Frame& f,double px,double py){
    if(!f.valid||f.dlc||s.area<1||s.area>16||!Mem::Heap(save))return;
    U gi=m.P(s.currentWorld+0x170),manager=Mem::Heap(gi)?m.P(gi+0x1ee8):0;
    if(!Mem::Heap(manager)||m.P(manager+32)!=m.P(s.currentWorld+0x128)||m.ObjName(m.P(manager+16))!="TreasureManager")return;
    U p=m.P(manager+0xf0);auto n=m.D(manager+0xf8);
    if(!Mem::Heap(p)||n>512||n>m.D(manager+0xfc))return;
    vector<U> items(n);
    if(!n||!m.h->read_memory(m.h->userdata,p,items.data(),n*sizeof(U)))return;
    for(U actor:items){
        if(!Mem::Heap(actor)||m.P(actor+32)!=m.P(s.currentWorld+0x30))continue;
        auto index=m.D(actor+0x394);
        if(index>=360||medals[index]!=s.area||m.ObjName(m.P(actor+16))!="DMedalTreasure_BP_C")continue;
        uint8_t taken=1;double x,y;
        if(!m.Read(save+0x51ee8+index,taken)||taken||!s.game.ActorPos(m,actor,x,y))continue;
        f.hasMedal=true;
        f.pins.push_back({medalType+int(index),int(lround(hypot(px-x,py-y)/91.44)),x,y,"D Medal"});
    }
}
// Fast Travel in the Demon Realm opens during the first part's story, and with the free roam after the second.
// Before that the game's area map has no Fast Travel at all.
bool fastOpen(Instance& s,const Mem& m,U world){
    if(s.story.story<7)return false;
    if(s.ticks%20!=0&&s.fastWorld==world)return s.fastOpen;
    s.fastWorld=world;s.fastOpen=false;
    U gi=m.P(world+0x170),owner=Mem::Heap(gi)?m.P(gi+0x1ed8):0,save=Mem::Heap(owner)?m.P(owner+0x100):0;
    if(!Mem::Heap(save))return false;
    const string from=s.story.story==8?"DLC_08_03001":"DLC_07_02002";const int phase=s.story.story==8?0:5;
    const U at=save+progress::CurrentQuest(s.story.story);const string now=progress::Name(m,m.P(at));
    return s.fastOpen=now.rfind("DLC_0",0)==0&&(now>from||(now==from&&int(m.D(at+8))>=phase));
}
static void collect(Instance& s,Frame& f,const Mem& m,const vector<Slot>& slots,const int* types,double px,double py){
    f.here=home(s.area);f.dlc=s.story.story;f.sel=max(0,f.here);
    f.zone=s.map>=0?kMaps[s.map].name:"";
    U instance=m.P(s.currentWorld+0x170),owner=Mem::Heap(instance)?m.P(instance+0x1ed8):0;
    s.atlas.save=Mem::Heap(owner)?m.P(owner+0x100):0;
    readArea(f,m,s.atlas.save);
    for(int j=0;j<kSlots;j++){
        auto& sl=slots[j];int type=types[j];
        if(!sl.on||type<=0||type>=medalType)continue;
        if(f.here>=0){
            auto& r=f.area[dest[f.here].area];
            r.bits|=type==24?1:type==26?2:type==28?4:0;
        }
        double distance=hypot(px-sl.x,py-sl.y);
        if(!isfinite(distance)||distance>5000000)continue;
        if(any_of(f.pins.begin(),f.pins.end(),[&](const Pin& p){return type==p.type&&hypot(sl.x-p.x,sl.y-p.y)<500;}))continue;
        f.pins.push_back({type,int(lround(distance/91.44)),sl.x,sl.y,sl.title});
    }
    medalPins(s,m,s.atlas.save,f,px,py);
    for(auto& p:f.pins)if(p.type==33||p.type==60)f.hasMemory=true;
    sort(f.pins.begin(),f.pins.end(),[](auto& a,auto& b){return a.yd<b.yd;});
}
// Areas with a substory to start or to go on with, one bit each. Cheap until the story moves.
unsigned substoryAreas(Instance& s,const Mem& m,U world){
    auto& al=s.alerts;
    U instance=m.P(world+0x170),owner=Mem::Heap(instance)?m.P(instance+0x1ed8):0,save=Mem::Heap(owner)?m.P(owner+0x100):0;
    if(!Mem::Heap(save)||s.story.story){al.seen={};return al.areas=0;}
    if(s.ticks%30!=0&&al.seen[0]==save)return al.areas;
    std::array<U,6> state{save,m.D(save+0x508a0),m.D(save+0x508b0),m.D(save+0xcb420+0xd0),m.P(save+0x51458),m.P(save+0x51460)};
    if(state==al.seen&&s.ticks%600!=0)return al.areas;
    al.seen=state;al.areas=0;
    Frame f;readArea(f,m,save);
    for(int i=1;i<=19;++i)if((f.area[i].bits&2)&&!f.area[i].locked){al.areas|=1u<<i;al.subs[size_t(i)]=f.area[i].subs;}
    // An open Area info page follows the change.
    if(s.atlas.f.mode)for(int i=1;i<41;++i){
        auto& now=f.area[i];auto& r=s.atlas.f.area[i];
        if(r.subs==now.subs&&r.sub==now.sub)continue;
        r.bits=(r.bits&~2)|(now.bits&2);r.subs=now.subs;r.sub=now.sub;r.sideLevel=now.sideLevel;s.atlas.dirty=true;
    }
    return al.areas;
}
// Compose only on a view change. Text, destination portraits and icons come from the game's paks.
struct Paint {
 kk::Library& lib;kk::Image& img;
 static constexpr int brown=0x492516,dark=0x30170e,gold=0xffdf48,line=0xeab665;
 void rect(int x,int y,int w,int h,int color,int r=0){
    for(int j=0;j<h;++j){
        if(y+j<0||y+j>=img.h)continue;
        int dy=max(0,r-min(j,h-1-j));
        int cut=r-int(sqrt(double(r*r-dy*dy)));
        for(int i=max(0,x+cut);i<min(img.w,x+w-cut);++i){
            auto p=img.rgba.data()+4*((y+j)*img.w+i);
            p[0]=uint8_t(color>>16);p[1]=uint8_t(color>>8);p[2]=uint8_t(color);p[3]=255;
        }
    }
 }
 void paste(int x,int y,const kk::Image& a,bool circle=false){
    for(int j=0;j<a.h;j++)for(int i=0;i<a.w;i++){
        if(i+x<0||j+y<0||i+x>=img.w||j+y>=img.h)continue;
        if(circle&&hypot(i-a.w*.5,j-a.h*.5)>a.w*.5)continue;
        auto q=&a.rgba[4*(a.w*j+i)];if(!q[3])continue;
        auto p=&img.rgba[4*((y+j)*img.w+x+i)];
        for(int k=0;k<3;k++)p[k]=uint8_t((q[k]*q[3]+p[k]*(255-q[3]))/255);
    }
 }
 void label(int x,int y,int w,string s,int px=36,string color="FFF4D6",char align='c',bool outline=false){
    kk::Image t;
    for(char& c:s)if(c==':'||c=='\n')c=' ';
    if(lib.Load("kk:t:"+to_string(w)+":78:"+to_string(px)+":"+align+":"+color+(outline?":O271308:":":-:")+s,t))paste(x,y-39,t);
 }
 // Smooth shapes in the look of companion/chrome.py: a gradient from top to bottom inside a convex outline.
 struct P{float x,y;};
 void poly(const vector<P>& p,int top,int bottom,float alpha=1){
    float y0=1e9f,y1=-1e9f;for(auto& a:p){y0=min(y0,a.y);y1=max(y1,a.y);}
    vector<float> cover(size_t(img.w));
    for(int y=max(0,int(floor(y0)));y<min(img.h,int(ceil(y1)));++y){
        fill(cover.begin(),cover.end(),0.f);
        for(int k=0;k<4;++k){
            const float yy=y+(k+.5f)/4;float l=1e9f,h=-1e9f;
            for(size_t i=0;i<p.size();++i){
                const P a=p[i],b=p[(i+1)%p.size()];
                if((a.y<=yy)==(b.y<=yy))continue;
                const float x=a.x+(yy-a.y)*(b.x-a.x)/(b.y-a.y);l=min(l,x);h=max(h,x);
            }
            if(h<=l)continue;
            for(int x=max(0,int(l));x<min(img.w,int(ceil(h)));++x)cover[size_t(x)]+=max(0.f,min(h,x+1.f)-max(l,float(x)))/4;
        }
        const float t=clamp((y+.5f-y0)/max(1.f,y1-y0),0.f,1.f);
        for(int x=0;x<img.w;++x)if(cover[size_t(x)]>0){
            const float a=min(1.f,cover[size_t(x)])*alpha;auto q=&img.rgba[4*(size_t(y)*img.w+x)];
            for(int c=0;c<3;++c){const int sh=16-8*c;const float v=float(top>>sh&255)*(1-t)+float(bottom>>sh&255)*t;q[c]=uint8_t(lround(q[c]+(v-q[c])*a));}
            q[3]=255;
        }
    }
 }
 void box(float x,float y,float w,float h,int top,int bottom,float alpha=1){poly({{x,y},{x+w,y},{x+w,y+h},{x,y+h}},top,bottom,alpha);}
 void disc(float cx,float cy,float r,int color,float alpha=1){
    for(int y=max(0,int(cy-r-1));y<min(img.h,int(cy+r+2));++y)for(int x=max(0,int(cx-r-1));x<min(img.w,int(cx+r+2));++x){
        const float a=clamp(r+.5f-hypot(x+.5f-cx,y+.5f-cy),0.f,1.f)*alpha;if(a<=0)continue;
        auto q=&img.rgba[4*(size_t(y)*img.w+x)];for(int c=0;c<3;++c)q[c]=uint8_t(lround(q[c]+(float(color>>(16-8*c)&255)-q[c])*a));q[3]=255;
    }
 }
 void hexa(float x,float y,float w,float h,int edge,int top,int bottom,float t=4){
    const float k=min(26.f,h*.28f);
    auto pts=[&](float n,float dy){return vector<P>{{x+k+n*.7f,y+n+dy},{x+w-k-n*.7f,y+n+dy},{x+w-n*1.6f,y+h/2+dy},{x+w-k-n*.7f,y+h-n+dy},{x+k+n*.7f,y+h-n+dy},{x+n*1.6f,y+h/2+dy}};};
    poly(pts(0,4),0x1d0a04,0x1d0a04,.6f);poly(pts(0,0),edge,edge);poly(pts(t,0),top,bottom);
    box(x+k+6,y+t+1,w-2*k-12,2,0xffffff,0xffffff,.45f);
 }
 void button(int x,int y,int w,string s,bool hot=false,bool off=false){
    if(hot&&!off)hexa(x,y,w,85,0xfffbd0,0xfff27a,0xf6b91a);
    else if(off)hexa(x,y,w,85,0x8b7466,0x5b4a42,0x3f322c);
    else hexa(x,y,w,85,0xf28a3e,0x7a3014,0x4b1b0b);
    label(x+16,y+42,w-32,s,33,off?"C9B8AA":hot?"4A2A02":"FFF6DD");
 }
 void row(int x,int y,int w,int h){box(x,y,w,h,0x1d0a04,0x1d0a04,.5f);box(x,y,w,h-3,0xc65f18,0xae4e10);box(x,y,w,2,0xffb45e,0xffb45e,.6f);}
 void sheet(int x,int y,int w,int h){box(x,y,w,h,0x7d2c0b,0x7d2c0b);box(x+2,y+2,w-4,h-4,0xee6a2c,0xee6a2c);box(x+6,y+6,w-12,h-12,0x4e3a31,0x6b574b);}
 void dim(int y,int h,int color,float a){box(0,y,1240,h,color,color,a);}
 void field(){  // the warm dark field of the other pages, with light from the middle
    for(int y=0;y<img.h;++y)for(int x=0;x<img.w;++x){
        const float t=min(1.f,hypot((x-860)/900.f,(y-430)/760.f));auto q=&img.rgba[4*(size_t(y)*img.w+x)];
        q[0]=uint8_t(122-85*t);q[1]=uint8_t(44-32*t);q[2]=uint8_t(18-11*t);q[3]=255;
    }
 }
 void head(){
    box(0,0,1240,118,0xe9642b,0xc9480f);box(0,118,1240,7,0x33200c,0x33200c);
    kk::Image c;if(lib.Load("kk:x:Xcmn_Cloud04:=430,199",c))paste(-205,-92,c);
 }
 // Where you are, on the left of the head.
 void place(string small,string big,int w){
    kk::Image a;if(lib.Load("kk:x:Micon20:=62,62",a))paste(158,30,a);
    if(big.size()>20){label(228,60,w,big,34,"FFF9EA",'l',true);return;}   // two lines, no room for more
    label(228,33,w,small,25,"FFE9A8",'l',true);label(228,78,w,big,40,"FFF9EA",'l',true);
 }
 void icon(int x,int y,int num,int size=54){
    kk::Image a;
    if(lib.Load("kk:x:Micon"+string(num<10?"0":"")+to_string(num)+":="+to_string(size)+","+to_string(size),a))paste(x-size/2,y-size/2,a);
 }
 // A round picture in the frame of the game's World Map.
 void portrait(int x,int y,const string& key,int size,bool selected,bool dark=false){
    if(selected)for(int i=0;i<8;++i)disc(x,y,size/2+22-i*1.5f,0xfff02a,.10f);
    disc(x,y+4,size/2+10,0x1d0a04,.45f);disc(x,y,size/2+9,0x2b1206);disc(x,y,size/2+6,selected?0xfff02a:0xf2d79c);
    kk::Image a;const int n=size+4;
    if(!lib.Load("kk:x:"+key+":="+to_string(n)+","+to_string(n),a))return;
    for(int j=0;j<n;++j)for(int i=0;i<n;++i){
        const int X=x-n/2+i,Y=y-n/2+j;if(X<0||Y<0||X>=img.w||Y>=img.h)continue;
        auto q=&a.rgba[4*(size_t(n)*j+i)];const float v=clamp(size/2+.5f-hypot(X+.5f-x,Y+.5f-y),0.f,1.f)*q[3]/255.f;if(v<=0)continue;
        auto p=&img.rgba[4*(size_t(Y)*img.w+X)];const float g=dark?(q[0]+q[1]+q[2])/3.f*.45f:0;
        for(int k=0;k<3;++k)p[k]=uint8_t(lround(p[k]+((dark?g:q[k])-p[k])*v));
    }
 }
 void face(int x,int y,int i,int size,bool selected,bool dark=false){portrait(x,y,"AT/Content/Art/UI/Map_World/Tex_Icon/Icon_Area"+string(dest[i].icon)+"_00",size,selected,dark);}
 void marks(int x,int y,int bits){
    for(int i=0;i<3;i++)if(bits&(1<<i)){icon(x,y,i==0?23:i==1?25:27,53);x+=49;}
 }
 string zone(int area){
    string key="Area_"+string(area<10?"0":"")+to_string(area);
    auto t=lib.Text(key);return t.empty()?"":t;
 }
 // Pages: the middle is a counter, not a button.
 void pager(int page,int pages){
    if(pages<2)return;
    button(30,814,374,"Previous");
    label(433,858,374,"Page "+to_string(page)+" of "+to_string(pages),32,"FFE98A");
    button(836,814,374,"Next");
 }
 void footer(){sheet(16,764,1208,156);}
 bool draw(const Frame& f){
    img.w=1240;img.h=926;img.rgba.assign(1240*926*4,255);
    const int mode=f.mode,i=f.sel;
    auto& z=dest[i];auto& r=f.area[z.area];
    string regionName=zone(z.area);
    field();head();
    if(mode==4){
        place("Around you","Nearby",500);
        button(753,17,251,"Area info");button(1017,17,198,"Close");
        const int count=int(f.pins.size());
        for(int k=0;k<5&&k+f.page*5<count;k++){
            const int j=f.page*5+k,y=144+k*128;
            row(30,y,1180,116);
            auto& p=f.pins[j];if(p.type>=medalType){kk::Image coin;if(lib.Load(medalIcon.substr(7)+":=80,80",coin))paste(72,y+18,coin);}else icon(112,y+58,p.type==32||p.type==36?p.type:p.type-1,75);
            auto desc=p.type>=medalType?p.title:lib.Text(p.title);label(201,y+58,531,desc.empty()?"Map pin":desc,37,"FFF9EA",'l',true);
            label(752,y+58,192,to_string(p.yd)+" yd",32,"FFE98A",'r');
            button(980,y+14,204,"Track",true);
        }
        if(!count)label(80,412,1080,"Nothing nearby");
        pager(f.page+1,max(1,(count+4)/5));
    }else{
        const string big=!f.zone.empty()?lib.Text(f.zone):regionName.empty()?z.name:regionName;
        place(f.dlc?"Current story":i==f.here?"You are in":r.locked?"Not unlocked yet":z.name,big,500);
        button(753,17,251,"Nearby");button(1017,17,198,"Close");
        auto quest=[&](int y,int num,string key,int level,bool shown){
            row(32,y,1176,112);icon(96,y+55,num,74);
            auto text=key.empty()?string{}:lib.Text(key);
            if(num==25&&!text.empty()&&r.subs>1)text+="   +"+to_string(r.subs-1)+" more";
            label(165,y+55,840,text.empty()?(shown?(num==23?"Main story objective":"Substory marker"):"No "+string(num==23?"main story here":"substory here")):text,35,shown?"FFF9EA":"E8CDB0",'l',shown);
            if(level>0)label(1010,y+55,170,"Lv. "+to_string(level),31,"FFE98A",'r');
        };
        sheet(32,146,1176,154);
        if(f.dlc){
            kk::Image logo;if(StoryLogo(lib,"kk:story:"+to_string(f.dlc),logo)){kk::Image mini;mini.w=220;mini.h=120;mini.rgba.resize(220*120*4);for(int y=0;y<120;y++)for(int x=0;x<220;x++)memcpy(&mini.rgba[(y*220+x)*4],&logo.rgba[(y*5500+5*x)*4],4);paste(56,162,mini);}
        }else face(130,222,i,112,i==f.here);
        label(300,192,850,big,42,"FFE12A",'l',true);
        label(300,252,800,f.dlc?"Current story":i==f.here?"Current area":r.locked?"Not unlocked yet":"Area overview",30,"FFE9C0",'l');
        if(r.bits&4)icon(1130,222,27,76);
        quest(318,23,r.main,r.level,r.bits&1);quest(440,25,r.sub,r.sideLevel,r.bits&2);
        auto stat=[&](int x,string name,int got,int total){
            sheet(x,568,573,196);box(x+6,574,561,56,0xf37a35,0xe4581f);label(x+27,602,513,name,33,"471A07",'l');
            label(x+27,674,513,total?to_string(got)+" / "+to_string(total):"Not counted here",38,got==total&&total?"BEF972":"FFF9EA",'l',true);
            if(total){box(x+27,718,518,22,0xf1dfa6,0xf1dfa6);box(x+30,721,512,16,0x1d120c,0x1d120c);if(got)box(x+30,721,512.f*got/total,16,0xffe98a,0xf7a51a);}
        };
        stat(32,"D Medals",r.medals,r.total);stat(635,"Memories",r.found,r.mem);
        button(30,814,374,"Places visited");button(433,814,374,"Find memory",false,!f.hasMemory);
        button(836,814,374,"Find D Medal",f.hasMedal,!f.hasMedal);
    }
    return true;
 }
};
void sample(Instance& s,const Mem& m,const vector<Slot>& slots,const int* types,double px,double py,bool page,U world,U field,int state){
    auto& a=s.atlas;auto& f=a.f;auto h=m.h;int cmd=exchange(a.command,0);
    const bool pad=page&&Mem::Heap(field)&&Mem::Heap(world)&&!s.story.cinematic&&!I(h,"pc.top")&&
        I(h,"fight.count")==0&&NoFoe(h)&&I(h,"ue.pawn")>0;
    if(!pad||(a.world&&(a.world!=world||a.field!=field))){a.close();cmd=0;}
    auto track=[&](const Pin& p){
        s.track={p.x,p.y,p.type};s.tracked=0;s.pulses=64;s.focusing=false;
        if(p.type>=medalType)s.medalSave=a.save;
        for(int i=0;i<kSlots;i++)if(slots[i].on&&types[i]==p.type&&hypot(slots[i].x-p.x,slots[i].y-p.y)<500){
            s.track={p.x,p.y,p.type};s.tracked=i;break;
        }
        a.close();
    };
    const int index=cmd-10;
    if(cmd==3||(f.mode&&state!=1&&state!=4))a.close();
    else if(cmd==2){
        s.endHunt();s.placing=false;s.key_open=false;s.selected=kNone;s.toast_ticks=0;
        a.close();a.world=world;a.field=field;
        collect(s,f,m,slots,types,px,py);
        f.mode=8;a.dirty=true;
    }else if(f.mode&&cmd){
        a.dirty=true;
        if(cmd==4){f.mode=f.mode==4?8:4;f.page=0;}
        else if(f.mode==4){
            const int count=int(f.pins.size()),n=max(1,(count+4)/5);
            if(cmd==30||cmd==32)f.page=(f.page+(cmd==30?n-1:1))%n;
            else if(index>=0&&index<5&&f.page*5+index<count){const Pin p=f.pins[size_t(f.page*5+index)];track(p);}
        }
        else if(cmd==30){s.sheet=2;s.key_open=true;a.close();}
        else if(cmd==32){
            for(const Pin& p:f.pins)if(p.type>=medalType){const Pin q=p;track(q);break;}
        }else if(cmd==31&&f.hasMemory){
            for(const Pin& p:f.pins)if(p.type==33||p.type==60){const Pin q=p;track(q);break;}
        }
    }
    if(f.mode&&a.dirty){
        lock_guard lock(s.mu);
        s.atFrame=f;
        a.key="module:kk:atlas:"+to_string(++s.atSerial);
        a.dirty=false;
    }
    PubI(h,"kk.at",f.mode);
    PubT(h,"kk.atImage",f.mode?a.key:"");
}
} // atlas
