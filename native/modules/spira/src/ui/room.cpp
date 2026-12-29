#include "room.h"
#include <algorithm>
#include <cmath>

namespace spira::ui {
namespace {
using namespace atlas;

// Fill one union of triangles. A shared internal edge is invisible even if
// adjacent triangles have different winding or meet at a T junction.
void triangle(std::vector<int>& mask,Point a,Point b,Point c){
    if(a.y>b.y)std::swap(a,b);
    if(b.y>c.y)std::swap(b,c);
    if(a.y>b.y)std::swap(a,b);
    if(a.y==c.y)return;
    for(int y=a.y;y<c.y;y++){
        const auto edge=[&](Point u,Point v){
            return u.x+(v.x-u.x)*(y+.5f-u.y)/float(v.y-u.y);
        };
        float x=edge(a,c),z=y<b.y?edge(a,b):edge(b,c);
        if(x>z)std::swap(x,z);
        for(int i=int(x+.5f);i<int(z+.5f);i++)mask[y*width+i]=1;
    }
}

// A two-pass distance field lets the shore, soft shadow and thin rim share
// exactly the same outline. Distances use thirds of a pixel.
void distance(const std::vector<int>& mask,std::vector<int>& value){
    auto pass=[&](int dx){
        for(int v=1;v<height-1;v++){
            int y=dx==1?v:height-1-v;
            for(int u=1;u<width-1;u++){
                int i=y*width+(dx==1?u:width-1-u);
                int off=i-dx*width;
                if(mask[i]!=mask[i-dx]||mask[i]!=mask[off])value[i]=1;
                else value[i]=std::min({value[i],value[i-dx]+3,value[off]+3,
                                        value[off-1]+4,value[off+1]+4});
            }
        }
    };
    pass(1);pass(-1);
}
} // namespace

atlas::Point RoomArt::project(atlas::FloorPoint p)const{
    return {int(std::lround(offset_x+p.x*zoom)),int(std::lround(offset_y+p.y*zoom))};
}
void RoomArt::build(Canvas& c,bool sequel){
    int l=1000,t=1000,r=0,b=0;
    for(int i=0;i<plan.count;++i){
        const auto& f=plan.triangles[i];
        for(auto p:{f.a,f.b,f.c}){
            l=std::min(l,p.x);t=std::min(t,p.y);r=std::max(r,p.x);b=std::max(b,p.y);
        }
    }
    // A single uniform scale is critical. A wide street and a tall one
    // must both agree with the heading in world space.
    zoom=std::min((width-124.f)/std::max(1,r-l),(height-116.f)/std::max(1,b-t));
    offset_x=(width-(l+r)*zoom)*.5f;
    offset_y=(height-(t+b)*zoom)*.5f+5.f;
    std::vector<int> mask(width*height),delta(mask.size(),160);
    for(int i=0;i<plan.count;++i){
        const auto& tri=plan.triangles[i];
        triangle(mask,project(tri.a),project(tri.b),project(tri.c));
    }
    distance(mask,delta);
    const auto deep=sequel?0x111521:0x0b1539,sea=sequel?0x334972:0x235478;
    const auto low=sequel?0x515769:0x2b617e,high=sequel?0xe3dabb:0x8ccfcf;
    const auto edge=sequel?0xffe6a8:0xd6fff6,foam=sequel?0xd9b77a:0x7fcfef;
    // The player's top-down geometry sits on a dark menu-coloured panel.
    // Fine survey lines fade toward the sides and never represent exits.
    for(int y=0;y<height;++y){
        auto* dest=c.pixels.data()+(top+y)*W+left;
        for(int x=0;x<width;++x){
            const int i=y*width+x,d=delta[i];
            const float u=float(x-width/2)/(width/2),v=float(y-height/2)/(height/2);
            int light=int(237-146*u*u-126*v*v);
            unsigned grain=unsigned(i)*0x36fdbaaf;
            grain^=grain>>16;
            light+=int(grain&15)-8;
            auto hue=blend(deep,sea,light);
            if(mask[i]){
                hue=blend(low,high,50+light/3+std::min(55,d/2)+int(grain%11));
                if(d<34)hue=blend(hue,deep,(34-d)*4);
                if(d<7)hue=blend(hue,edge,248-d*12);
            }else{
                if(d<135)hue=blend(hue,foam,(135-d)*(135-d)/288);
                if(d<55)hue=blend(hue,0x030617,(55-d)*3);
                if(d<6)hue=blend(hue,edge,260-d*41);
                if(d>=36&&d<=38)hue=blend(hue,foam,54);
            }
            const int dx=std::abs(x-width/2),dy=std::abs(y-height/2);
            if(dx%48==0||dy%48==0)hue=blend(hue,edge,mask[i]?22:18);
            if(dx%192==0||dy%192==0){
                const bool tick=(dx%192==0?(dy+5)%48:(dx+5)%48)<=10;
                hue=blend(hue,edge,tick?66:19);
            }
            dest[x]=pixel(hue);
        }
    }
    for(int i=0;i<plan.count;++i){
        const auto& f=plan.triangles[i];
        auto stroke=[&](int bit,FloorPoint a,FloorPoint b){
            if(!(f.edges&bit))return;
            const auto v=project(a),w=project(b);
            c.line(left+v.x,top+v.y,left+w.x,top+w.y,1.8f,edge,217);
        };
        stroke(1,f.a,f.b);stroke(2,f.b,f.c);stroke(4,f.c,f.a);
    }
    // Keep antialias coverage inside the cached tile. The first and
    // subsequent paints must leave the surrounding menu identical.
    for(int x=left+24;x<left+width;x+=24)for(int sign:{-1,1}){
        const int y=top+(sign>0?0:height-1);
        c.line(x,y+sign,x,y+sign*(x%96==left%96?9:4),1.3f,edge,147);
    }
    for(int y=top+18;y<top+height;y+=24)for(int sign:{-1,1}){
        const int x=left+(sign>0?0:width-1);
        c.line(x+sign,y,x+sign*4,y,1.3f,edge,147);
    }
    ground.resize(width*height);
    for(int y=0;y<height;y++)
        std::copy_n(&c.pixels[(top+y)*W+left],width,&ground[y*width]);
}
bool RoomArt::draw(Canvas& c,const Chart& m,const Scene& scene,
                   const EdenDsmodHostApi* host,Markers& pins){
    pins={};
    if(!m.inside()||!plan.load(host,m.x2(),m.raw_room())){
        if(m.inside())cached=-1;
        return false;
    }
    const int key=2*m.raw_room()+int(m.x2());
    if(cached!=key){
        build(c,m.x2());
        cached=key;
    }else{
        for(int y=0;y<height;y++)
            std::copy_n(&ground[y*width],width,&c.pixels[(top+y)*W+left]);
    }
    pins.sequel=m.x2();pins.location=m.raw_room();
    pins.trigger_count=std::min(plan.service_trigger_count(),int(pins.triggers.size()));
    for(int i=0;i<pins.trigger_count;++i)pins.triggers[i]=plan.service_trigger(i);
    if(!scene.valid(m.raw_room(),m.x2()))return true;
    auto place=[&](Actor a){
        FloorPoint uv;
        if(a.id<0||!plan.project(a.x,a.z,uv))return;
        const auto pt=project(uv);
        if(pt.x<28||pt.x>width-28||pt.y<28||pt.y>height-28)return;
        const unsigned services=a.sign==Sign::Door?m.doorway(plan.destination(a.id)):0;
        if(a.sign==Sign::Person||a.sign==Sign::Talk){
            if(plan.shop_worker(a.id))a.sign=Sign::Shop;
            else if(plan.inn_worker(a.id))a.sign=Sign::Inn;
            else if(a.stationary)return;
        }
        if(services&Shop)a.sign=Sign::Shop;
        else if(services&Inn)a.sign=Sign::Inn;
        else if(services&Save)a.sign=Sign::Save;
        pins.items[pins.count++]={pt,a.id,a.sign,services};
    };
    place(scene.player);
    if(!pins.count)return true;
    for(int i=0;i<scene.count&&i<Scene::capacity;++i)place(scene.points[i]);
    pins.arrange();
    return true;
}
} // namespace spira::ui
