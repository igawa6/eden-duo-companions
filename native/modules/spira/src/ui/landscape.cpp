#include "launch.h"

namespace spira::ui {
namespace {
constexpr int horizon=467;

// A fixed seed holds the light on the water still when a setting changes.
struct Spray {
    uint32_t value=739;
    int next(int n){
        value=value*1664525u+1013904223u;
        return int((value>>8)%n);
    }
};

// Overlapping layers of sea mist recede towards the horizon. Interpolate one
// scanline at a time to keep the working set small on a handheld.
void mist(Canvas& c){
    for(int y=0;y<horizon;y++){
        int field[W]{};
        for(int w=128;w>=4;w/=2){
            int h=w/2,row=y/h,v=y%h;
            auto knot=[&](int u){
                auto noise=[&](int j){
                    uint32_t k=uint32_t(u)*129391u+uint32_t(j)*356933u+w;
                    k=(k^(k>>13))*2216970719u;
                    return int(k>>24)-128;
                };
                return (noise(row)*(h-v)+noise(row+1)*v)/h;
            };
            int a=knot(0);
            for(int x=0;x<W;x+=w){
                int b=knot(x/w+1);
                for(int p=0;p<std::min(w,W-x);p++)
                    field[x+p]+=(a*(w-p)+b*p)/128;
                a=b;
            }
        }
        for(int x=0;x<W;x++){
            int n=field[x];
            if(n>0)c.dot(x,y,white,std::min(175,2*n));
        }
    }
}

void sky(Canvas& c){
    c.grad(0,0,W,104,0x07448c,0x1c9cd0);
    c.grad(0,104,W,156,0x1c9cd0,0x86e4e8);
    c.grad(0,260,W,horizon-260,0x86e4e8,0xfff3cb);
    c.disc(381,279,620,0xbff7fd,249,true);
    c.disc(458,270,414,white,182,true);

    mist(c);
    c.disc(450,345,306,0xfff9d4,171,true);
    c.disc(429,411,180,white,249,true);
    for(int i=0;i<2;i++){
        float r=290+i*13.f;
        c.arc(410,420,r,r,197,343,i?1:2,white,i?91:172);
    }
    for(int k=0;k<=64;k++){
        float a=(206+128*k/64.f)*float(pi/180);
        float l=k%4?5:12;
        c.line(410+294*std::cos(a),420+294*std::sin(a),
               410+(294+l)*std::cos(a),420+(294+l)*std::sin(a),1.5f,white,129);
    }
    for(int i=0;i<7;i++){
        float s=i*5.f;
        c.curve({0,184+s},{296,-60+s},{850,290-s},{1240,-59+s},
                i?1:2,white,i?61:158);
    }
    c.disc(413,338,55,0xfff5c6);
}

// Crumbling causeways and their receding spans.
void island(Canvas& c,int x,int base,float scale,int direction,Color tone){
    auto pt=[&](float u,float v){return Pt{x+direction*u*scale,base-v*scale};};
    auto stroke=[&](Pt p,Pt q,float w,Color color,int a=255){
        c.line(p.x,p.y,q.x,q.y,w*scale,color,a);
    };
    Spray rnd{uint32_t(x+119)};
    for(int i=0;i<64;i++){
        float u=rnd.next(198)-94, v=1-std::abs(u)/120;
        auto p=pt(u,rnd.next(54)*v);
        c.disc(p.x,p.y,scale*(13+rnd.next(18))*v,tone);
    }
    c.fill(x-68*scale,base-int(18*scale),136*scale,int(18*scale),tone);
    for(int i=0;i<3;i++){
        float distance=i==0?0:i==1?107:177, size=i==0?1:i==1?.65f:.43f;
        float height=119*size,width=100*size;
        c.curve(pt(distance,0),pt(distance,height),pt(distance+width,height),
                pt(distance+width,0),scale*13*size,tone);
        stroke(pt(distance,height*.78f),pt(distance+width,height*.51f),8*size,tone);
        for(int k=0;k<6;k++){
            float u=distance+width*k/6.f,h=height*(.78f-.27f*k/6.f);
            stroke(pt(u,h),pt(u,h+5*size),3*size,tone);
            if(k==4)stroke(pt(u,h),pt(u,h-19*size),1*size,tone);
        }
    }
    auto pillar=[&](float u,float h,float w){
        stroke(pt(u,7),pt(u,h*.65f),w,tone);
        c.curve(pt(u,h*.48f),pt(u,h*.8f),pt(u+8,h*.85f),pt(u+14,h),
                w*scale,tone,255,.6f);
        stroke(pt(u-w*.74f,h*.6f),pt(u+w*.74f,h*.6f),4,tone);
        stroke(pt(u-w*.72f,h*.65f),pt(u+w*.72f,h*.65f),2,tone);
        stroke(pt(u+w*.31f,h*.6f),pt(u+w*.31f,h*.14f),3,0x83eeff,95);
        stroke(pt(u-w*.45f,h*.6f),pt(u-w*.45f,h*.14f),2,ink,100);
    };
    if(direction==1){
        pillar(-52,170,21);
        pillar(65,193,12);
        c.curve(pt(7,230),pt(54,171),pt(59,163),pt(76,183),2*scale,tone,168);
    }else{
        pillar(-93,99,11);
        pillar(-50,133,23);
        for(int i=0;i<15;i++){
            float u=-68-rnd.next(95);
            auto p=pt(u,2);
            c.disc(p.x,p.y,(10+rnd.next(24))*scale,tone);
        }
        c.curve(pt(-92,56),pt(-63,68),pt(-37,148),pt(4,167),6*scale,tone);
    }
    pillar(0,253,31);
    pillar(35,direction==1?153:128,17);
    pillar(100,116,12);
    pillar(172,79,8);
    c.curve(pt(9,223),pt(-22,253),pt(-33,211),pt(-101,246),10*scale,
            0xf6ffff,210,.5f);
    c.curve(pt(7,216),pt(-10,230),pt(-49,201),pt(-69,212),6*scale,
            0xf6ffff,180,.8f);
    c.curve(pt(9,201),pt(25,112),pt(74,105),pt(106,101),1.5f,tone,157);
    c.curve(pt(-48,147),pt(-31,108),pt(-11,116),pt(5,178),1.4f,tone,170);
    for(int i=0;i<65;i++){
        float u=rnd.next(158)-80;
        auto p=pt(u,rnd.next(25)+11.f);
        c.disc(p.x,p.y,scale*(2+rnd.next(11)),tone);
    }
}

void water(Canvas& c){
    c.grad(0,horizon,W,590-horizon,0x42c2cf,0x035688);
    c.grad(0,590,W,210,0x035688,0x0b3f71);
    c.grad(0,800,W,H-800,0x0b3f71,0x071535);
    // Break the reflected skyline into horizontal facets.
    Spray wave;
    // Even at the end of a reflection the source stays above the water.
    constexpr int depth=280;
    static_assert(depth*3/4+9+depth/8<horizon);
    for(int j=0;j<depth;j++){
        int y=horizon+j,shift=wave.next(9+j/4)-4-j/8;
        int src=horizon-1-j*3/4-wave.next(9+j/8);
        for(int x=0;x<W;){
            int w=3+wave.next(22+j/6);
            int k=std::clamp(x+shift+wave.next(8+j/3)-j/6,0,W-1);
            auto color=c.pixels[src*W+k];
            int a=(122+wave.next(90))*(depth-j)/depth;
            for(int u=x;u<std::min(W,x+w);u++)Canvas::mix(c.pixels[W*y+u],color,a);
            x+=w;
        }
    }
    for(int i=0;i<8000;i++){
        int x=wave.next(W),z=wave.next(1000),y=horizon+z*z*721/1000000;
        int len=3+wave.next(19+z*z/13500),a=wave.next(69);
        c.fill(x,y,len,1+wave.next(1+z/278),i%3?0x012141:0x58d3f0,a);
        if(i%3==0)c.fill(x+3,y-1,len*2/3,1,0x96f8ff,a);
    }
    c.fill(0,horizon,W,2,white,168);
    c.disc(413,horizon,129,0xffebad,169,true);
    c.disc(413,horizon,62,white,226,true);
    for(int i=0;i<540;i++){
        int y=wave.next(272),w=26+y+wave.next(33);
        int left=wave.next(w),right=wave.next(w);
        int x=413+(left-right)/2;
        int width=2+wave.next(19),height=1+wave.next(3);
        c.fill(x,horizon+y*y/103,width,height,white,233-y*3/4);
    }
}

// A second, independent landscape for a missing collection archive. The
// high clouds and tiny envelope share the rising arc of the two suns.
void evening(Canvas& c){
    c.grad(0,0,W,360,0x27144c,0xd5658b);
    c.grad(0,360,W,250,0xd5658b,0xffce91);
    c.grad(0,610,W,H-610,0xfb9b89,0x3a2253);
    mist(c);
    Spray wind{2251};
    c.disc(929,332,349,0xffb6a6,212,true);
    c.disc(929,332,141,0xffebc3);
    c.disc(929,332,142,0xfff9cd,110);
    for(auto r:{157,164,245})c.arc(929,332,r,r,112,380,1.5f,0xffdec9,154);
    c.disc(1071,200,24,0xffdbbf);
    for(int i=0;i<207;++i){
        auto x=wind.next(W),y=wind.next(360);
        c.disc(x,y,.4f+wind.next(16)/10.f,white,wind.next(185));
    }
    for(int i=0;i<43;++i){
        float x=wind.next(1280),y=237+wind.next(276),len=24+wind.next(390);
        c.curve({x,y},{x+len*.44f,y+17},{x+len*.62f,y},{x+len,y-17},
                1+wind.next(10),i%2?0xf7bae0:0xfff6cf,wind.next(105),.6f);
    }
    // Layered ridges. The peaks separate as they get closer to the viewer.
    for(int i=0;i<5;i++){
        Color tone=blend(0xd3728a,0x212148,i*59);
        for(int x=0;x<W;x++){
            double p=x+83*i;
            double k=std::sin(p*.024+i)+.45*std::cos(p*.04)+.19*std::sin(.111*p);
            int y=473+50*i+int(49*std::sin(p*.009)+21*k)+wind.next(6);
            c.fill(x,y,1,800-y,tone);
            c.fill(x,y,1,42,0xf39688,27);
        }
        c.grad(0,500+50*i,W,40,0xff9ca5,0xffc494,0,85-i*18);
    }
    // Tiny sailing ship under a long dirigible, silhouetted against the sun.
    const Color hull=0x362444;
    constexpr float x=928,y=320;
    for(int j=-41;j<=41;++j){
        float half=std::sqrt(1-j*j/1681.f);
        c.fill(x-113*half,y+j,226*half+1,1,blend(hull,0x9b5164,80-j*2));
    }
    for(int side:{-1,1}){
        float d=float(side);
        c.curve({x-112,y},{x-72,y+31*d},{x+40,y+36*d},{x+112,y},2,hull);
        c.line(x+d*58,y+23,x+d*34,y+58,2,hull);
        c.line(x+d*25,y+21,x+d*19,y+64,2,hull);
        c.line(x+d*44,y+41,x+d*17,y+75,2,hull);
        c.curve({x+75,y+13*d},{x+90,y+13*d},{x+110,y+47*d},{x+132,y+51*d},17,hull,255,3);
    }
    c.line(x-111,y,x+136,y,3,hull);
    for(int j=0;j<13;j++)c.fill(x-50+2*j,y+57+j,94-2*j,1,hull);
    c.fill(x-25,y+51,32,6,hull);
    c.line(x-68,y+50,x-36,y+60,4,hull);
    for(int i=0;i<7;i++)c.fill(x-32+8*i,y+59,3,3,0xffc189);
    for(int i=0;i<4;i++){
        float t=3*i;
        c.curve({x+45,y+65+t},{x+126,y+110+t},{1180,278+t},{1240,284+t},
                i?1.5f:3.f,0xfff7d8,i?78:189,.5f);
    }
}
} // namespace

void landscape(Canvas& c,icons::Covers& out){
    auto store=[&](int i){
        auto& photo=out[i];
        photo.resize(888,744);
        for(int y=0;y<photo.height;y++)std::copy_n(c.pixels.data()+y*W+(i?W-photo.width:0),
            photo.width,photo.pixels.data()+y*photo.width);
    };
    sky(c);
    island(c,602,horizon,.56f,-1,0x7bacc1);
    island(c,313,horizon,.35f,1,0x85bcd2);
    island(c,247,horizon,.67f,1,0x478fa6);
    island(c,89,horizon,1.12f,1,0x185b77);
    for(Pt p:{Pt{297,233},Pt{345,220},Pt{195,140}}){
        c.curve(p,{p.x-3,p.y-6},{p.x-5,p.y-6},{p.x-15,p.y-7},3,0x175277,225,.5f);
        c.curve(p,{p.x+5,p.y-5},{p.x+9,p.y-3},{p.x+15,p.y-3},3,0x175277,225,.5f);
    }
    c.grad(0,368,W,horizon-368,0xd4faff,0xb7f1ee,0,80);
    water(c);store(0);
    evening(c);store(1);
}
} // namespace spira::ui
