#include "launch.h"

namespace spira::ui {
namespace {
constexpr int horizon=359;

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
    c.disc(611,260,622,0xbff7fd,249,true);
    c.disc(528,241,434,white,182,true);

    mist(c);
    c.disc(675,330,326,0xfff9d4,171,true);
    c.disc(629,362,102,white,249,true);
    for(int i=0;i<2;i++){
        float r=290+i*13.f;
        c.arc(620,346,r,r,197,343,i?1:2,white,i?91:172);
    }
    for(int k=0;k<=64;k++){
        float a=(206+128*k/64.f)*float(pi/180);
        float l=k%4?5:12;
        c.line(620+294*std::cos(a),346+294*std::sin(a),
               620+(294+l)*std::cos(a),346+(294+l)*std::sin(a),1.5f,white,129);
    }
    for(int i=0;i<7;i++){
        float s=i*5.f;
        c.curve({0,184+s},{296,-60+s},{850,290-s},{1240,-59+s},
                i?1:2,white,i?61:158);
    }
    c.sparkle(620,50,22,white);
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
    c.grad(0,horizon,W,460-horizon,0x42c2cf,0x035688);
    c.grad(0,460,W,340,0x035688,0x0b3f71);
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
    c.disc(620,horizon,129,0xffebad,169,true);
    c.disc(620,horizon,62,white,226,true);
    for(int i=0;i<540;i++){
        int y=wave.next(272),w=26+y+wave.next(33);
        int left=wave.next(w),right=wave.next(w);
        int x=620+(left-right)/2;
        int width=2+wave.next(19),height=1+wave.next(3);
        c.fill(x,horizon+y*y/103,width,height,white,233-y*3/4);
    }
}

void title(Canvas& c){
    // The wordmark has its own letterforms and needs no mounted font.
    constexpr Color dye=0x043558;
    constexpr int top=107,foot=259;
    auto serif=[&](float x,int y,int width,int reach,float d){
        c.fill(x-reach,y-1,2*reach,2,dye);
        for(int side:{-1,1}){
            float a=x+(width-1)*side;
            c.curve({a,y+d*16},{a,y+d*2},{a+4*side,y+d},
                    {x+reach*side,float(y)},3,dye,255,1.7f);
        }
    };
    auto stem=[&](int x){
        c.fill(x-8,top,16,foot-top,dye);
        serif(x,top,8,23,1);
        serif(x,foot,8,23,-1);
    };
    auto bowl=[&](float x){
        c.curve({x,float(top)},{x+41,float(top)},{x+66,top-4.f},
                {x+66,top+37.f},2.3f,dye,255,15);
        c.curve({x+66,top+37.f},{x+66,top+70.f},{x+42,top+79.f},
                {x+4,top+76.f},15,dye,255,2);
    };
    c.curve({396,138},{391,91},{323,94},{323,136},3,dye,255,9);
    c.curve({323,136},{323,168},{388,176},{388,214},9,dye,255,17);
    c.curve({388,214},{388,279},{313,273},{311,223},17,dye,255,3);
    c.line(311,223,311,255,2,dye);
    c.line(396,138,396,106,2,dye);
    stem(456);bowl(456);
    stem(592);
    stem(678);bowl(678);
    c.curve({700,183},{717,183},{716,191},{727,206},2,dye,255,16);
    c.curve({727,206},{746,237},{758,258},{780,259},16,dye,255,2);
    c.line(828,259,880,105,4,dye);
    // The two stems meet at a sharp apex. Clip the wide stem to the
    // inside edge of the narrow one and retain partial-pixel coverage.
    for(int y=104;y<259;y++){
        float right=881+(y-104)*.36f,left=std::max(879-(y-104)*.34f,right-17);
        c.dot(int(left),y,dye,int((int(left)+1-left)*255));
        c.fill(int(left)+1,y,int(right)-int(left)-1,1,dye);
        c.dot(int(right),y,dye,int((right-int(right))*255));
    }
    c.line(848,206,906,206,3,dye);
    c.fill(810,258,36,2,dye);
    c.fill(903,258,48,2,dye);
    c.type(strong26,620,314,"FINAL FANTASY X / X-2 HD REMASTER",dye,Center,4,255,false);
}

void seal(Canvas& c,bool sequel,int x,int y,Color edge){
    c.disc(x,y,59,ink,165,true);
    c.ring(x,y,47,1.4f,edge,182);
    c.ring(x,y,43,1.f,edge,100);
    for(int d:{-1,1}){
        c.gem(x+47*d,y,6,3,white);
        c.gem(x,y+47*d,3,6,white);
    }
    // A sunburst for X, a crescent cradling a star for X-2.
    if(sequel){
        c.arc(x,y,31,31,8,263,3,white);
        for(int i=0;i<30;i++){
            float u=i/29.f,r=31-u*6;
            c.arc(x+u*9,y-u*9,r,r,8+u*28,263-u*28,1.7f,edge);
        }
        c.sparkle(x+11,y-12,18,white);
        c.sparkle(x+25,y+1,7,white);
    }else{
        c.ring(x,y,18,2,white);
        for(int k=0;k<16;k++){
            auto a=k*float(pi/8);
            float dx=std::cos(a),dy=std::sin(a),r=k%2?29:37;
            c.line(x+22*dx,y+22*dy,x+r*dx,y+r*dy,2.3f,edge);
            if(!(k%2))c.disc(x+22*dx,y+22*dy,2.6f,white);
        }
        c.sparkle(x,y,14,white);
    }
}

void pyreflies(Canvas& c){
    Spray rnd{833};
    for(int i=0;i<156;i++){
        int x=rnd.next(W),y=350+rnd.next(H-390);
        if(x>344&&x<896&&y<480)continue;
        if(x>400&&x<840&&y>831&&y<961)continue;
        const auto hue=i%3==2?0x8cfffb:i%3==1?0xffffb4:0xf1bdff;
        int r=i%4?1+rnd.next(2):3+rnd.next(4);
        c.disc(x,y,r*6,hue,73,true);
        c.disc(x,y,r*3,hue,152,true);
        c.disc(x,y,r*.7f,white,228);
        if(i%10==0)c.sparkle(x,y,4*r,hue);
    }
}

void guide(Canvas& c,bool sequel){
    int y=sequel?658:480;
    const Color edge=sequel?0xffc2da:0x95efff;
    const Color jewel=sequel?0xb93b73:0x007eb3;
    const Color dark=sequel?0x311b41:0x0d2850;
    // Clip the glass and both bevels to the same 984 by 148 touch region.
    for(int row=-74;row<74;row++){
        int cut=std::max(0,std::abs(row)-43),yy=y+74+row;
        Color shade=blend(dark,ink,row+92);
        c.fill(128+cut,yy,984-2*cut,1,shade,243);
        c.hgrad(128+cut,yy,350,1,jewel,jewel,183,0);
        c.hgrad(844,yy,268-cut,1,jewel,jewel,0,113);
        if(row<0)c.fill(129+cut,yy,982-2*cut,1,white,-row*39/74);
        if(row==-74||row==73||row==-69||row==68)
            c.fill(128+cut,yy,984-2*cut,1,edge,row<0?174:98);
        for(int dir:{-1,1}){
            c.fill((dir<0?128+cut:1110-cut),yy,2,1,edge,164);
            if(row>=-69&&row<=68)c.fill(620+dir*(486-cut),yy,1,1,edge,70);
        }
    }
    c.fill(281,y+28,1,92,edge,112);
    seal(c,sequel,208,y+74,edge);
    c.type(strong54,632,y+93,sequel?"FINAL FANTASY X-2":"FINAL FANTASY X",white,Center,5);
    c.disc(1039,y+74,64,jewel,111,true);
    for(int k=0;k<44;k++){
        int w=17-k*17/44,gap=std::max(0,17-5*k/4);
        c.fill(1015+k,y+74-w,1,w-gap+1,0xfff8cf);
        c.fill(1015+k,y+74+gap,1,w-gap+1,0xecad46);
    }
    c.line(1015,y+57,1059,y+74,1.5f,white);
    c.line(1015,y+91,1059,y+74,1.5f,gold);
}

} // namespace

void launch_options(Canvas& c,bool reduced){
    c.hgrad(296,865,324,80,0x001e3f,0x001e3f,0,210);
    c.hgrad(620,865,324,80,0x001e3f,0x001e3f,210,0);
    for(int y:{864,944}){
        c.hgrad(225,y,395,1,0x7ebee0,white,0,222);
        c.hgrad(620,y,395,1,white,0x7ebee0,222,0);
    }
    c.type(strong36,552,917,"Transitions",white,Center,1);
    c.gem(681,905,5,9,0xafd9ea);
    c.type(strong36,751,917,reduced?"Off":"On",reduced?pale:gold,Center,1);
}

void launch_scene(Canvas& c){
    sky(c);
    island(c,313,horizon,.24f,1,0x9ccfd2);
    island(c,250,horizon,.49f,1,0x6fa9bd);
    island(c,931,horizon,.26f,-1,0xa1ced2);
    island(c,977,horizon,.42f,-1,0x7ab6c6);
    island(c,1121,horizon,.75f,-1,0x32859d);
    island(c,88,horizon,.96f,1,0x206684);
    // Distant birds skim the morning haze.
    for(Pt p:{Pt{219,152},Pt{195,133},Pt{1049,230}}){
        c.curve(p,{p.x-3,p.y-6},{p.x-5,p.y-6},{p.x-15,p.y-7},3,0x175277,225,.5f);
        c.curve(p,{p.x+5,p.y-5},{p.x+9,p.y-3},{p.x+15,p.y-3},3,0x175277,225,.5f);
    }
    c.grad(0,285,W,horizon-285,0xd4faff,0xb7f1ee,0,80);
    water(c);
    title(c);
    c.grad(0,382,W,56,0x043460,0x032647,0,210);
    c.grad(0,438,W,132,0x032647,0x01254c,210,0);
    pyreflies(c);
    c.type(strong32,620,445,"BROWSE GUIDES",white,Center,5);
    c.hgrad(200,432,240,1,pale,white,0,230);
    c.hgrad(800,432,240,1,white,pale,230,0);
    c.gem(440,432,8,4,gold);
    c.gem(800,432,8,4,gold);
    guide(c,false);guide(c,true);
}

} // namespace spira::ui
