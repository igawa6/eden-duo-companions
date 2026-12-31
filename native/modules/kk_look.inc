// Pictures put together from the game's own art for the 1.35 look.
namespace look {
void blit(const kk::Image& a,kk::Image& img,int x,int y){
    for(int j=0;j<a.h;++j){
        if(y+j<0||y+j>=img.h)continue;
        for(int i=std::max(0,-x);i<a.w&&x+i<img.w;++i){
            auto q=&a.rgba[4*(size_t(a.w)*j+i)];auto p=&img.rgba[4*(size_t(img.w)*(y+j)+x+i)];
            const float s=q[3]/255.f,d=p[3]/255.f,o=s+d*(1-s);if(o<=0)continue;
            for(int k=0;k<3;++k)p[k]=uint8_t(std::lround((q[k]*s+p[k]*d*(1-s))/o));
            p[3]=uint8_t(std::lround(o*255));
        }
    }
}
// kk:p:<side>:<texture>  A face for a round frame: circle centre 56 % down, radius 43 % of the side
// (chrome.disk draws the frame). Ev_ is the sharp head and shoulders, F_ the leader picture, D_ a small round one.
// kk:cn:<side>:<cell>:<icon>  A coin of the skill tree (cell 2 gold, 0 grey) with a skill's sign on it.
bool draw(kk::Library& lib,const std::string& key,kk::Image& img){
    int side=0,used=0,cell=0,icon=0;
    if(std::sscanf(key.c_str(),"kk:cn:%d:%d:%d",&side,&cell,&icon)==3){
        if(side<24||side>300||cell<0||cell>4||icon<0||icon>5)return false;
        const auto fit=[](int n){return ":="+std::to_string(n)+","+std::to_string(n);};
        const int glyph=side*62/100;kk::Image sign;
        if(!lib.Load("kk:x:Panel_Base:@"+std::to_string(cell*112)+",0,112,112"+fit(side),img)||
           !lib.Load("kk:x:Icon_Skill00:@"+std::to_string(icon%3*100)+","+std::to_string(icon/3*100)+",100,100"+fit(glyph),sign))return false;
        blit(sign,img,(side-glyph)/2,(side-glyph)/2);
        // The coin's own thin gold edge is lost on the orange rows: the cream ring and dark edge of the portraits.
        for(int y=0;y<side;++y)for(int x=0;x<side;++x){
            const double r=std::hypot(x+.5-side*.5,y+.5-side*.5);auto q=&img.rgba[4*(size_t(side)*y+x)];
            const auto over=[&](int k){return std::clamp(side*k/1000.+.5-r,0.,1.);};
            const double coin=over(395),cream=over(443),edge=over(482);   // how much of the pixel lies inside each circle
            const int light[]={255,240,192},dark[]={58,23,10};
            for(int k=0;k<3;++k)q[k]=uint8_t(std::lround(q[k]*coin+(light[k]*cream+dark[k]*(1-cream))*(1-coin)));
            q[3]=uint8_t(std::lround(255*edge));
        }
        return true;
    }
    if(std::sscanf(key.c_str(),"kk:p:%d:%n",&side,&used)!=1||!used||side<24||side>512)return false;
    std::string stem=key.substr(size_t(used));
    double size=.72,cy=.5;bool round=false;   // any other picture: inside the circle
    if(stem.size()==13&&(stem[0]=='D'||stem[0]=='F')&&stem[1]=='_'){
        // The same outfit and form first. Every size puts the face at the same scale.
        const std::string part=stem.substr(1);round=true;
        if(lib.Has("Ev"+part)){stem="Ev"+part;size=1.6;cy=.731;}
        else if(lib.Has("F"+part)){stem="F"+part;size=1.8;cy=.673;}
        else if(lib.Has("Ev"+part.substr(0,10)+"00")){stem="Ev"+part.substr(0,10)+"00";size=1.6;cy=.731;}
        else{stem="D"+part;size=.956;}
    }
    const int n=int(std::lround(side*size));kk::Image a;
    if(!lib.Load("kk:x:"+stem+":="+std::to_string(n)+","+std::to_string(n),a))return false;
    img.w=img.h=side;img.rgba.assign(size_t(side)*side*4,0);
    blit(a,img,int(std::lround(side*.5-n*.5)),int(std::lround(side*.56-n*cy)));
    if(round)for(int y=0;y<side;++y)for(int x=0;x<side;++x){
        const double in=std::clamp(side*.43+.5-std::hypot(x+.5-side*.5,y+.5-side*.56),0.,1.);
        auto& a=img.rgba[4*(size_t(side)*y+x)+3];a=uint8_t(a*in);
    }
    return true;
}
}
