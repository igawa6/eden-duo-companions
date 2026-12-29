#include "cartography.h"
#include <array>
#include <cmath>
#include <string_view>

namespace spira::ui {
namespace {
using namespace atlas;
// Original relief drawing in chart coordinates. The lines are navigation
// guides, never collision geometry or guessed coordinates for a game entity.
enum class Land { World, Coast, Forest, Harbour, Deck, Desert, Ice, Ruins };
Land landscape(const Chart& m){
    if(m.area()<0)return Land::World;
    const std::string_view s=region(m.x2(),m.area())->name;
    auto has=[&](std::string_view word){return s.find(word)!=s.npos;};
    if(has("Celsius")||has("Ship")||has("Airship")||has("S.S."))return Land::Deck;
    if(has("Bikanel")||has("Home")||has("Desert"))return Land::Desert;
    if(has("Gagazet")||has("Macalania")||has("Zanarkand Ruins"))return Land::Ice;
    if(has("Ruins")||has("Sin")||has("Farplane")||has("Baaj"))return Land::Ruins;
    if(has("Luca")||has("Bevelle")||s=="Zanarkand")return Land::Harbour;
    if(has("Moonflow")||has("Woods")||has("Guado")||has("Calm")||has("Plains"))return Land::Forest;
    return Land::Coast;
}
float unit(float t){return std::clamp(t,0.f,1.f);}
float smooth(float t){t=unit(t);return t*t*(3-2*t);}
float mix(float a,float b,float t){return a+t*(b-a);}
uint32_t scatter(uint32_t a){
    a^=a>>16;a*=0x7feb352du;a^=a>>15;a*=0x846ca68bu;
    return a^(a>>16);
}
float noise(float x,float y){
    const int i=int(std::floor(x)),j=int(std::floor(y));
    auto at=[](int a,int b){
        return (scatter(uint32_t(a)*0x9e3779b9u+uint32_t(b)*0x47c2da15u)&65535)/32768.f-1;
    };
    const float tx=smooth(x-i),ty=smooth(y-j);
    return mix(mix(at(i,j),at(i+1,j),tx),mix(at(i,j+1),at(i+1,j+1),tx),ty);
}

// Generate continuous terrain and fog on a small field. The lighting, shore
// contours and grain use full pixel resolution. No random state, files or IO.
struct Sample {float land=-150, open=-150, vapour=0, fine=0;};
struct Field {
    static constexpr int w=width/2+2,h=height/2+2;
    std::vector<Sample> cells=std::vector<Sample>(w*h);
    void shore(float x,float y,float rx,float ry, bool visible=false){
        const float depth=std::min(rx,ry);
        // Include the full coast and cloud falloff, even where the noise
        // displaces an edge. A short fringe cuts the mist into rectangles.
        const float fringe=visible?116:96;
        const float u=1+fringe/depth;
        const int l=std::max(0,int((x-u*rx)*.5f)),r=std::min(w-1,int((x+u*rx)*.5f)+1);
        for(int j=std::max(0,int((y-u*ry)*.5f));j<h&&j*2<=y+u*ry+2;++j){
            const float dy=(j*2-y)/ry;
            for(int i=l;i<=r;++i){
                auto& s=cells[j*w+i];
                auto& v=visible?s.open:s.land;
                if(v>=depth)continue;
                const float dx=(i*2-x)/rx;
                const float d=depth*(1-std::sqrt(dx*dx+dy*dy));
                v=std::max(v,d);
            }
        }
    }
    void ridge(float x,float y,float tx,float ty,float from,float to,bool visible=false){
        int steps=std::max(1,int(std::hypot(tx-x,ty-y)/9.f));
        for(int b=0;b<=steps;++b){
            const float t=b/float(steps),size=mix(from,to,t);
            shore(mix(x,tx,t),mix(y,ty,t),size,size,visible);
        }
    }
    void world(){
        // A broad northern ridge, the lake and a southern cape. Islands and
        // the sunken coast sit apart. No shipping routes are implied.
        ridge(563,84,642,126,44,71);
        ridge(632,132,521,198,64,61);
        ridge(618,172,687,211,62,11);
        ridge(558,173,456,135,58,46);
        ridge(456,147,422,232,52,48);
        ridge(391,205,324,175,41,34);
        ridge(468,189,494,268,57,33);
        ridge(449,236,382,309,46,47);
        ridge(388,293,307,299,39,17);
        ridge(384,304,350,348,35,30);
        ridge(356,342,402,390,32,25);
        ridge(399,381,467,365,26,3);
        shore(159,237,54,53);
        ridge(163,235,202,191,47,30);
        shore(205,187,29,37);
        shore(204,399,21,13);
        shore(395,478,38,24);
        shore(484,445,24,26);
        shore(509,436,19,15);
        shore(410,455,7,10);
        shore(799,240,31,19);
        shore(775,268,11,15);
        shore(485,68,14,19);
        shore(249,329,14,8);
        shore(456,420,7,5);
        // Negative relief across the lake and the river valley.
        for(int j=0;j<h;++j)for(int i=0;i<w;++i){
            const float u=i*2,v=j*2;
            const float lake=std::hypot((u-347)*.7f,v-153)-17;
            float& z=cells[j*w+i].land;
            z=std::min(z,lake);
            if(u>424&&u<590)z=std::min(z,std::fabs(v-268-(u-472)*.18f)-4+std::max(0.f,459-u));
        }
    }
    void draw_path(const Chart& m,Land type){
        const bool globe=type==Land::World;
        if(globe)world();
        const bool single=m.count()==1;
        const auto* a=globe?nullptr:region(m.x2(),m.area());
        if(a){
            for(int k=0;k<a->link_count;++k){
                auto link=a->links[k];
                if(!m.shown(link.a)||!m.shown(link.b))continue;
                const auto p=m.position(link.a),q=m.position(link.b);
                const float r=type==Land::Harbour||type==Land::Deck?27:55;
                ridge(p.x,p.y,q.x,q.y,r+6,r);
                ridge(p.x,p.y,q.x,q.y,120,114,true);
            }
        }
        for(int i=0;i<m.size();++i)if(m.shown(i)){
            const auto p=m.position(i);
            if(globe){
                if(region(m.x2(),i)->x>=0)shore(p.x,p.y,107,74,true);
                continue;
            }
            const auto k=scatter(unsigned(i+1));
            float rx=single?198.f:72.f+(k&31),ry=single?130.f:56.f+(k>>8&23);
            if(type==Land::Deck)rx*=1.45f;
            shore(p.x,p.y,rx,ry);
            shore(p.x,p.y,single?335:196,single?185:125,true);
            if(type!=Land::Deck){
                shore(p.x-int(rx*.72f),p.y+int(ry*.38f),rx*.62f,ry*.64f);
                shore(p.x+int(rx*.83f),p.y-int(ry*.42f),rx*.48f,ry*.52f);
            }
        }
    }
    void weather(Land type,unsigned seed){
        const auto offset=seed%191;
        const float rugged=type==Land::World?1.f:type==Land::Deck?.06f:1.65f;
        for(int j=0;j<h;++j)for(int i=0;i<w;++i){
            auto& s=cells[j*w+i];
            const float x=i*2+offset,y=j*2;
            const float a=noise(x/111,y/62),b=noise(x/56,y/34);
            const float d=noise(x/25+b*.6f,y/16+a*.5f);
            const float e=noise(x/11,y/8),f=noise(x/5,y/4);
            s.fine=.64f*d+.33f*e+.25f*f;
            s.vapour=.65f*a+.32f*b+.28f*d+.12f*e+.066f*f;
            s.open+=s.vapour*48+e*5;
            s.land+=(b*13+d*10+e*5+f*2.8f)*rugged;
        }
    }
};
Color tone(Color c,int light){
    return rgb(int(c>>16)+light,int((c>>8)&255)+light,int(c&255)+light);
}
Color earth(float z,float shade,float detail,Land kind,float x,float y){
    if(kind==Land::World){
        if(x<244&&y<310)kind=Land::Desert;
        else if(y<123||(x<411&&y<184))kind=Land::Ice;
    }
    Color base,high;
    switch(kind){
    case Land::Ice:base=0x719bab;high=0xd3efff;break;
    case Land::Harbour:base=0x518998;high=0xb7c8b9;break;
    case Land::Deck:base=0x637088;high=0xc0c6d4;break;
    case Land::Desert:base=0xca9257;high=0xffdeb0;break;
    case Land::Forest:base=0x438779;high=0xa7c37c;break;
    case Land::Ruins:base=0x44708c;high=0xc0becf;break;
    default:base=0x438d80;high=0xc4c87d;break;
    }
    const float k=unit(z/48+detail*.26f);
    Color land=blend(base,high,int(k*235));
    land=blend(land,kind==Land::Ice?0xc4edfb:0xf9dfa0,int(214*smooth((8-z)*.16f)));
    // Broken contour strokes, lit from the north-west.
    float line=std::min(1.f,std::fabs(std::remainder(z+3,13.f)));
    return tone(land,int(28*shade+(line-1)*18+detail*17));
}
void paint(Canvas& c,const Chart& m){
    const Land kind=landscape(m);
    const bool world=kind==Land::World;
    Field field;
    field.draw_path(m,kind);
    field.weather(kind,world?0u:scatter(unsigned(m.area()+1)));
    const bool sequel=m.x2();
    const Color sea=sequel?0x172452:0x0d315b;
    const Color mid=sequel?0x25588e:0x1c709d;
    const Color shoal=sequel?0x86bad7:0x63ddda;
    const Color dark=sequel?0x283452:0x304671;
    const Color mist=sequel?0xc7c9c8:0xb8cbdc;
    for(int j=0;j<height;++j){
        auto* row=c.pixels.data()+(j+top)*W+left;
        const auto* base=field.cells.data()+j/2*Field::w;
        for(int i=0;i<width;++i){
            const auto* t=base+i/2;
            const auto& a=t[0];const auto& b=t[1];
            const auto& d=t[Field::w];const auto& e=t[Field::w+1];
            const float u=(i&1)*.5f,v=(j&1)*.5f;
            auto read=[&](float Sample::*f){return mix(mix(a.*f,b.*f,u),mix(d.*f,e.*f,u),v);};
            float z=read(&Sample::land),cover=smooth((34-read(&Sample::open))*.014f);
            float cloud=read(&Sample::vapour),fine=read(&Sample::fine);
            const int grain=int(scatter(j*width+i)&15)-8;
            const float shade=std::clamp((e.land-a.land)*.25f,-1.f,1.f);
            const float edge=unit((z+39)/39.f);
            auto water=blend(sea,mid,int(130+cloud*71+fine*64+edge*92));
            water=blend(water,shoal,int(edge*edge*237));
            if(z<0&&z> -26){
                float w=std::fabs(std::remainder(z,6.4f));
                if(w<.7f)water=blend(water,0xc0ffff,int(74*(1-w/.7f)));
            }
            Color color=water;
            if(z>=0){
                color=earth(z,shade,fine,kind,float(i),float(j));
                if(sequel)color=blend(color,0xecc580,31);
            }
            if(std::fabs(z)<1.2f)color=blend(color,0xfff0c8,int((1.2f-std::fabs(z))*176));
            // Cloud banks never contain undiscovered map labels, facility
            // markers or roads, even if their edges happen to be translucent.
            if(cover>0){
                const float billow=smooth(.56f+.68f*cloud+.17f*fine);
                const float rim=std::clamp((e.vapour-a.vapour)*4,-1.f,1.f);
                const auto cloud_color=tone(blend(dark,mist,int(231*billow)),int(11*rim+9*fine));
                color=blend(color,cloud_color,int(cover*255));
            }
            const float vignette=unit(std::min({i,width-1-i,j,height-1-j})/55.f);
            row[i]=pixel(tone(color,grain/2-int((1-vignette)*(1-vignette)*33)));
        }
    }
}

void compass(Canvas& c,int x,int y,int r,Color brass){
    c.disc(x,y,r+11,ink,108,true);
    c.ring(x,y,r+2,1.1f,brass,162);
    c.ring(x,y,r-4,1.3f,brass,170);
    c.ring(x,y,r*.56f,1,brass,126);
    for(int k=0;k<48;++k){
        float theta=k*pi/24;
        float ux=std::cos(theta),uy=std::sin(theta);
        c.line(x+ux*(r-3),y+uy*(r-3),x+ux*(r+(k%3?-1:3)),y+uy*(r+(k%3?-1:3)),
               1,brass,198);
        if(k%6)continue;
        const float z=k%12?r*.63f:r*1.14f;
        auto ray=[&](float t,float v,Color hue,int alpha){
            c.line(x-uy*v,y+ux*v,x+ux*z*t,y+uy*z*t,1.3f,hue,alpha);
        };
        for(int q=0;q<7;++q)ray(1,q,brass,210);
        ray(1,-6,brass,205);ray(1,0,white,207);
    }
    orb(c,x,y,6,0x60dbe8);
    c.line(x-4,y-r-9,x-4,y-r-20,2,brass);
    c.line(x-4,y-r-20,x+4,y-r-9,2,brass);
    c.line(x+4,y-r-9,x+4,y-r-20,2,brass);
}
void engrave(Canvas& c,bool world,const Palette& p){
    const int l=left,t=top,r=l+width-1,b=t+height-1;
    const Color line=p.sequel?0xffe4b2:0xb4edff;
    for(int i=1;i<16;++i)c.fill(l+width*i/16,t,1,height,line,i%4?28:48);
    for(int j=1;j<8;++j)c.fill(l,t+height*j/8,width,1,line,j%4?29:51);
    for(int x=l+10;x<r;x+=14){
        int tick=(x-l-10)%70?4:8;
        c.fill(x,t,1,tick,p.mist,166);c.fill(x,b-tick,1,tick,p.mist,166);
    }
    for(int y=t+12;y<b;y+=14){
        int tick=(y-t-12)%70?4:8;
        c.fill(l,y,tick,1,p.mist,166);c.fill(r-tick,y,tick,1,p.mist,166);
    }
    const int cx=l+81,cy=b-77;
    for(int i=1;i<8;++i){
        float theta=i*pi/16;
        float dx=std::cos(theta),dy=std::sin(theta);
        // Stop before an antialiased endpoint can touch the menu
        // outside the part of the chart retained in the cache.
        float len=std::min((r-cx-1)/dx,(cy-t-1)/dy);
        c.line(cx,cy,cx+len*dx,cy-len*dy,.8f,gold,47);
    }
    for(int k=0;k<4;++k){
        float z=96+94*k;
        c.arc(cx,cy,z,z,-89,0,1,p.edge,40);
    }
    const int radius=world?43:36;
    if(p.sequel){
        for(int k=0;k<4;++k){
            c.arc(cx,cy,radius+7,radius+7,k*90+9,k*90+81,2.6f,0x1c202b,168);
            c.arc(cx,cy,radius+7,radius+7,k*90+9,k*90+81,1.2f,0xffdc8b,217);
        }
    }
    compass(c,cx,cy,radius,p.sequel?0xffdb8e:0xffedc0);
}
void route(Canvas& c,Point a,Point b,bool city){
    // Muted links stay in the background. The gold route is drawn after
    // this cache is restored because the player's selection can change.
    const float ax=left+a.x,ay=top+a.y,bx=left+b.x,by=top+b.y;
    c.line(ax,ay+1.5f,bx,by+1.5f,9.f,0x081b36,111);
    c.line(ax,ay,bx,by,7.f,city?0x153450:0x29344b,244);
    c.line(ax,ay,bx,by,3.3f,city?0x91fff6:0xbdd1ee,183);
    c.line(ax,ay-.7f,bx,by-.7f,1.f,0xeaffff,138);
}

void district(Canvas& c,Point a,Land type,int id,bool single,std::string_view name){
    const int x=left+a.x,y=top+a.y;
    const auto seed=scatter(unsigned(id+1));
    const bool city=type==Land::Harbour||type==Land::Deck;
    if(!city){
        // Interrupted contour highlights on the outer side of the slope.
        const float start=float(seed%360);
        for(int k=0;k<2;++k){
            const float r=(single?84:34)+10*k;
            c.arc(x,y,r*1.45f,r,start+14*k,start+96,1.2f,0xfff2b1,90);
            c.arc(x,y,r*1.45f,r,start+179,start+260-14*k,1.2f,0x123358,78);
        }
        return;
    }
    const float scale=single?1.64f:1.f;
    auto stroke=[&](float ax,float ay,float bx,float by,float w,Color hue,int alpha){
        c.line(x+ax*scale,y+ay*scale,x+bx*scale,y+by*scale,w*scale,hue,alpha);
    };
    if(name=="Stadium"||(name=="Stadium gate"&&single)){
        // Swept pearl terraces and the water inside the arena.
        for(int k=45;k>0;--k)c.arc(x,y,k*1.44f*scale,k*scale,0,360,2*scale,
            blend(0x72eaec,0x1b547d,k*5),188);
        for(int v=0;v<4;++v){
            float t=v*90+5;
            for(int n=0;n<2;++n){
                const float r=(37.f+8*n)*scale;
                c.arc(x,y+3,1.44f*r,r,t,t+80,8*scale,0x163856,166);
                c.arc(x,y,1.44f*r,r,t,t+80,6*scale,0xffedbd,217);
                c.arc(x,y,1.44f*r,r,t,t+80,2*scale,0x9ebebb,228);
            }
        }
        return;
    }
    if(name.find("Dock")!=name.npos){
        // Short timber piers on the visited side of the port.
        const int dir=x<left+width/2?-1:1;
        for(int i=0;i<3;i++){
            float u=dir*(43.f+int((seed>>(i*5))&15)),v=(i-1)*12.f;
            stroke(12*dir,v+3,u,v+3,10,0x102844,128);
            stroke(12*dir,v,u,v,8,0x735641,198);
            stroke(12*dir,v-1,u,v-1,5,0xffde9c,193);
            for(int n=18;n<std::abs(u);n+=6)stroke(n*dir,v-3,n*dir,v+3,1,0x673a37,172);
        }
        return;
    }
    // Small offset roofs indicate an inhabited district, never a shop.
    const int direction=seed&1?1:-1;
    for(int k=0;k<6;k++){
        const unsigned bit=scatter(seed+k);
        const float dx=direction*(19+int(bit%33)),dy=-30.f+10*k;
        const float roof=6+int(bit>>8&9);
        stroke(dx,dy+2,dx+roof,dy-2,7.f,0x1b3b59,94);
        stroke(dx,dy,dx+roof,dy-4,6.f,0xf5e6c5,183);
        stroke(dx,dy+1,dx+roof,dy-3,2.f,0x7a94a5,163);
    }
}

void finish(Canvas& c,const Chart& m){
    const auto p=Palette::for_game(m.x2());
    const bool globe=m.area()<0;
    engrave(c,globe,p);
    if(globe){
        bool more=false;
        for(int i=0;i<m.size();++i)more|=m.shown(i)&&region(m.x2(),i)->x<0;
        if(more){
            const int x=left+924;
            c.hgrad(x,top+8,219,height-16,ink,p.abyss,106,201);
            c.fill(x,top+8,1,height-16,gold,151);
            for(int y:{top+13,top+height-13})c.gem(x,y,3,5,gold);
        }
        return;
    }
    const auto land=landscape(m);
    const auto& section=*region(m.x2(),m.area());
    const bool solo=m.count()==1;
    for(int i=0;i<section.count;++i)if(m.shown(i))district(c,m.position(i),land,i,solo,m.name(i));
    for(int k=0;k<section.link_count;k++){
        const auto link=section.links[k];
        if(!m.shown(link.a)||!m.shown(link.b))continue;
        route(c,m.position(link.a),m.position(link.b),land==Land::Harbour||land==Land::Deck);
    }
}
} // namespace

void MapArt::draw(Canvas& c,const atlas::Chart& m){
    using namespace atlas;
    const int area_key=2*(1+m.area())+int(m.x2());
    uint64_t visible=0;
    for(int i=0;i<m.size()&&i<64;++i)if(m.shown(i))visible|=uint64_t(1)<<i;
    if(area_key!=key||discovered!=visible){
        paint(c,m);
        finish(c,m);
        key=area_key;discovered=visible;
        paper.resize(width*height);
        for(int y=0;y<height;++y)
            std::copy_n(c.pixels.data()+(y+top)*W+left,width,paper.data()+y*width);
    }else{
        for(int y=0;y<height;++y)
            std::copy_n(paper.data()+y*width,width,c.pixels.data()+(y+top)*W+left);
    }
}
} // namespace spira::ui
