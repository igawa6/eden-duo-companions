#include "art.h"

namespace spira::ui {
namespace {
// A fixed seed gives the same spray after every refresh.
struct Scatter {
    uint32_t n = 19473;
    unsigned pick(unsigned max) {
        n=n*1664525u+1013904223u;
        return (n>>8)%max;
    }
};
}
void backdrop(Canvas& c,bool x2) {
    const auto p=Palette::for_game(x2);
    Scatter rnd;
    c.grad(0,0,W,245,p.sky,p.horizon);
    c.grad(0,245,W,545,p.horizon,p.field);
    c.grad(0,790,W,290,p.field,p.abyss);
    c.disc(220,444,650,p.bloom,165,true);
    c.disc(915,160,555,x2?0xfb85b8:0x41e9f5,165,true);
    c.disc(990,109,292,x2?0xf8c89e:0xb9ffff,118,true);
    c.disc(420,874,635,x2?0xef86ec:0x72baf3,105,true);
    // Lines of light reflected in the sea, behind the menus.
    for(int j=0;j<152;j++){
        float y=150+j*4.6f;
        float distance=y-130;
        float centre=913+distance*.28f;
        float dx=distance*.45f+94;
        int x=int(centre+(int(rnd.pick(120))-60)*dx/50);
        int len=18+rnd.pick(70);
        c.hgrad(x-len,y,len,1+rnd.pick(3),white,p.mist,0,70-j/3);
        c.hgrad(x,y,len,2,p.mist,white,70-j/3,0);
    }
    for(int i=0;i<14;i++){
        float x=430+rnd.pick(750);
        float w=rnd.pick(64)+7;
        for(int j=0;j<w;j++)
            c.line(x+j,-80,x+j-319,580,2,p.mist,2+int(6*std::sin(pi*j/w)));
    }
    // The two sweeping tides and the orbital paths are original vector artwork.
    for(int i=0;i<26;i++){
        float d=i*2.5f;
        c.curve({-70,650+d},{182,1315-d},{1089,409+d},{1311,822-4*d},1.5f,p.edge,12+i%5*3);
        c.curve({-85,319+d*.4f},{391,58+d},{977,522-2*d},{1471,65+d},1,p.mist,8+i%4*3);
    }
    for(int i=0;i<4;i++){
        c.arc(1088,318,453+i*13,453+i*13,102,268,1.6f,p.mist,45);
        c.arc(100,638,325+i*13,325+i*13,-84,94,1.5f,p.mist,33);
    }
    for(int i=0;i<112;i++){
        int x=rnd.pick(W),y=rnd.pick(H),r=rnd.pick(34)+4;
        c.disc(x,y,r,p.mist,20+rnd.pick(42),true);
        if(i%3==0)c.arc(x,y,r*.77f,r*.77f,-157,-30,1.4f,white,52);
    }
    for(int i=0;i<260;i++){
        int x=rnd.pick(W),y=rnd.pick(H);
        c.disc(x,y,.7f+rnd.pick(6)*.32f,white,35+rnd.pick(145));
        if(i%17==0)c.sparkle(x,y,4+rnd.pick(6),p.mist,165);
    }
    c.grad(0,0,W,105,ink,ink,108,0);
    c.hgrad(0,0,618,190,p.abyss,p.abyss,140,0);
    c.grad(0,925,W,155,p.abyss,p.abyss,0,226);
    for(int i=0;i<100;i++){
        float y=H*i/99.f;
        int m=rnd.pick(2);
        c.line(0,y,W,y,.7,white,2+m);
    }
}
void crest(Canvas& c,int x,int y,float r,Color col,int a) {
    // Petals around a suspended drop, drawn at the requested scale.
    auto pt=[&](float u,float v)->Pt{return {x+u*r,y+v*r};};
    c.arc(x,y,r*.92f,r*.92f,191,349,r*.027f,col,a*3/4);
    c.arc(x,y,r*.82f,r*.82f,30,150,r*.034f,col,a*3/4);
    for(float s:{-1.f,1.f}){
        c.curve(pt(0,.73),pt(.74*s,.63),pt(.56*s,-.3),pt(.83*s,-.37),r*.087f,col,a,r*.015f);
        c.curve(pt(0,.52),pt(.48*s,.07),pt(.04*s,-.45),pt(0,-.79),r*.055f,col,a,r*.011f);
        c.curve(pt(0,.71),pt(.34*s,.22),pt(.89*s,.39),pt(s,.03),r*.066f,col,a,r*.014f);
        c.curve(pt(.18*s,.25),pt(.2*s,.07),pt(.37*s,-.1),pt(.54*s,-.51),r*.049f,col,a,r*.01f);
        c.gem(x+s*r*.41f,y-r*.46f,std::max(1,int(r*.037)),std::max(1,int(r*.09)),col,a);
    }
    c.gem(x,y+r*.01f,std::max(1,int(r*.08)),std::max(1,int(r*.235)),col,a);
    c.gem(x,y+r*.79f,std::max(1,int(r*.067)),std::max(1,int(r*.226)),col,a);
    c.sparkle(x,y-r*.91f,std::max(1,int(r*.22)),col,a);
}
void orb(Canvas& c,int x,int y,int r,Color s) {
    c.disc(x,y,r*1.35f,s,110,true);
    c.disc(x,y+3,r+1,ink,215);
    c.disc(x,y,r-1,blend(s,ink,183));
    c.disc(x+r*.14f,y+r*.24f,r*.85f,s,187,true);
    c.disc(x-r*.3f,y-r*.42f,r*.6f,white,120,true);
    c.ring(x,y,r,1.6f,blend(s,white,135),240);
    c.ring(x,y,r-4,1.f,s,190);
    c.arc(x,y,r-6,r-6,201,283,2.7f,white,171);
    c.arc(x,y,r-6,r-6,25,100,3.f,s,210);
    c.disc(x-r*.52f,y-r*.54f,r*.08f,white,215);
}
void arrow(Canvas& c,int x,int y,int s,int r,Color col) {
    for(int off:{3,0}){
        auto color=off?ink:col;
        c.line(x-r*s*.52f,y-r+off,x+r*s*.5f,y+off,4.3f,color);
        c.line(x-r*s*.52f,y+r+off,x+r*s*.5f,y+off,4.3f,color);
    }
}
// Each symbol uses its own strokes. Types 0-2 identify the three main pages.
void emblem(Canvas& c,int x,int y,int r,int type,Color col,int a) {
    auto ln=[&](float l,float t,float d,float b,float w=.105f){
        c.line(x+r*l,y+r*t,x+r*d,y+r*b,r*w,col,a);
    };
    auto circle=[&](float l,float t,float rad,float w=.09f){c.ring(x+r*l,y+r*t,r*rad,r*w,col,a);};
    auto dot=[&](float l,float t,float rad){c.disc(x+r*l,y+r*t,r*rad,col,a);};
    switch(type){
    case 0:
        for(int d:{-1,1}){
            dot(d*.58f,-.18f,.19f);
            c.arc(x+d*.58f*r,y+.55f*r,.32f*r,.4f*r,180,360,.11f*r,col,a);
        }
        dot(0,-.41f,.27f);
        c.arc(x,y+.65f*r,.46f*r,.56f*r,180,360,.16f*r,col,a);
        ln(-.45f,.64f,.45f,.64f);
        break;
    case 1:
        ln(-.78,-.66,-.78,.48);ln(.78,-.66,.78,.48);
        for(float s:{-1.f,1.f}){
            ln(0,-.44,.39f*s,-.66);ln(.39f*s,-.66,.78f*s,-.66);
            ln(0,.73,.39f*s,.50);ln(.39f*s,.50,.78f*s,.50);
            ln(.2f*s,-.22,.57f*s,-.38,.065);ln(.2f*s,.14,.57f*s,-.02,.065);
        }
        ln(0,-.43,0,.72);
        break;
    case 2:
        circle(0,-.06,.49);c.arc(x,y,r*.86f,r*.78f,-69,111,.085f*r,col,a);
        c.arc(x,y,r*.86f,r*.78f,118,263,.085f*r,col,a);
        c.gem(x,y-r*.06f,r*.18f,r*.34f,col,a);dot(.77,.32,.16);
        break;
    case 3: // blade
        ln(-.54,.54,.46,-.46,.18);ln(-.73,.72,-.5,.5,.13);
        ln(-.78,.08,-.08,.78,.105);ln(-.39,.12,.26,-.55);
        ln(.26,-.55,.74,-.74);ln(.74,-.74,.54,-.27);ln(.54,-.27,-.12,.39);
        break;
    case 4: // staff
        ln(-.43,.83,.16,-.27,.13);circle(.22,-.36,.38);
        dot(.22,-.36,.117);ln(-.08,.39,-.27,.25);
        break;
    case 5: // sphere
        circle(0,0,.73);ln(-.5,-.47,.51,.48);
        c.arc(x-r*.62f,y+r*.64f,r*.79f,r*.79f,266,365,r*.085f,col,a);
        c.arc(x+r*.62f,y-r*.64f,r*.79f,r*.79f,90,185,r*.085f,col,a);
        break;
    case 6:
        for(float s:{-1.f,1.f}){
            ln(0,-.81,s*.61,.35);ln(s*.61,.35,0,.78);ln(s*.61,.35,0,-.09);ln(s*.48,-.4,s*.83,-.64);
        }
        ln(0,-.81,0,.78);break;
    case 7:
        circle(0,0,.7);circle(0,0,.42);
        for(int j=0;j<6;j++){float z=pi*j/3;ln(.45f*std::cos(z),.45f*std::sin(z),.84f*std::cos(z),.84f*std::sin(z));}break;
    case 8: // key
        circle(.35,-.35,.33);ln(.14,-.13,-.68,.69,.17);ln(-.47,.49,-.20,.77);ln(-.25,.25,-.10,.42);break;
    case 9:
        ln(0,.8,0,-.6,.15);ln(-.42,-.8,-.42,-.1,.15);ln(.42,-.48,.42,.1,.15);
        ln(-.42,-.1,0,-.1,.15);ln(.42,.1,0,.1,.15);ln(-.55,.8,.55,.8);break;
    case 10:
        for(float s:{-1.f,1.f}){ln(0,.66,s*.76,-.57,.14);ln(0,.16,s*.37,-.75,.12);ln(0,.66,s*.45,.48);ln(s*.45,.48,s*.78,.02);}
        break;
    case 12: // conversation
        ln(-.78,-.61,.78,-.61);ln(.78,-.61,.78,.37);
        ln(.78,.37,.07,.37);ln(.07,.37,-.38,.77);
        ln(-.38,.77,-.38,.37);ln(-.38,.37,-.78,.37);
        ln(-.78,.37,-.78,-.61);
        for(float d:{-.37f,0.f,.37f})dot(d,-.11,.08);
        break;
    default:crest(c,x,y,r,col,a);
    }
}
void badge(Canvas& c,int x,int y,Color s) {
    c.disc(x,y,19,s,190,true);c.disc(x,y,7,s);c.disc(x-1.5f,y-2,2.6f,white,212);
}
void panel(Canvas& c,const Palette& p,int x,int y,int w,int h,bool selected,bool lite) {
    c.fill(x+2,y+4,w,h,0x090b24,96);
    c.grad(x,y,w,h,selected?p.bloom:p.field,p.abyss,lite?160:217,lite?182:236);
    c.grad(x+1,y+1,w-2,h/2,p.dusk,p.bloom,selected?144:86,10);
    if(selected)c.hgrad(x+1,y+1,w-2,h-2,p.hot,p.spark,53,0);
    c.grad(x,y+1,w,6,p.mist,p.edge,56,0);
    c.fill(x,y,w,1,selected?gold:p.edge,212);
    c.fill(x,y+h-2,w,1,p.mist,105);
    c.fill(x,y+1,1,h-2,p.mist,152);c.fill(x+w-1,y+1,1,h-2,p.mist,131);
    if(selected)c.fill(x,y,4,h,gold);
}
void bar(Canvas& c,int x,int y,int w,int h,float f,Color s) {
    c.fill(x-2,y-2,w+4,h+4,pale,149);c.fill(x-1,y-1,w+2,h+2,0x11112c);
    c.grad(x,y,w,h,0x202045,0x4c4575,210);
    int v=int(w*std::clamp(f,0.f,1.f)+.5f);
    c.grad(x,y,v,h,blend(s,white,110),blend(s,ink,91));
    c.fill(x,y,v,1,white,190);
    if(v>2)c.fill(x+v-2,y,2,h,white,215);
}
} // namespace spira::ui
