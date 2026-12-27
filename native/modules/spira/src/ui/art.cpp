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
void backdrop(Canvas& c,bool x2,bool textured) {
    const auto p=Palette::for_game(x2);
    Scatter rnd;
    if(!x2) {
        // Keep X's soft stone and indigo paper visible around the formation.
        // With no game mounted, a restrained mottled gradient fills the page.
        if(!textured){
            c.grad(0,0,W,H,0x585982,0x31335c);
            c.disc(861,414,988,0x98a4c1,176,true);
            for(int i=0;i<8500;i++){
                int x=rnd.pick(W),y=rnd.pick(H);
                c.disc(x,y,4+rnd.pick(36),i%2?white:ink,3+rnd.pick(5),true);
            }
        }
        c.grad(0,0,W,186,p.abyss,p.abyss,89,0);
        c.hgrad(0,0,W,141,p.abyss,p.abyss,118,0);
        c.grad(0,826,W,254,p.abyss,p.abyss,0,151);
        return;
    }
    // The neutral stipple is the original X-2 menu backing. Tint it in layers
    // to keep the grain visible behind the bright bands and quieter text.
    c.grad(0,0,W,204,p.sky,p.horizon,textured?211:255);
    c.grad(0,204,W,515,p.horizon,p.field,textured?211:255);
    c.grad(0,719,W,H-719,p.field,p.abyss,textured?211:255);
    c.disc(140,444,695,p.bloom,152,true);
    {
        // Loops, sweeping ribbons and a half-tone print from the sphere camera.
        c.disc(1010,113,642,0xff716e,222,true);
        c.disc(924,51,260,0xffdaa4,135,true);
        c.disc(27,868,500,0xe857ab,136,true);
        c.disc(1231,782,556,0x4387fc,159,true);
        for(int j=0;j<56;j++) {
            float t=j/55.f;
            c.curve({220,253-80*t},{516,142-80*t},{715,-128+190*t},{1290,32+203*t},
                    2.6f,blend(0xff4572,0xffd890,j*4),95,6);
            c.curve({-128,440+260*t},{380,1289-181*t},{746,664+273*t},{1274,903-423*t},
                    1.8f,blend(0xb759ed,0xff809e,j*4),48,4);
        }
        for(int i=0;i<7;i++) {
            const float r=174+double(i*i)*4.25;
            c.arc(913,126,r,r*.73f,69,284,i==3?6:1.6f,p.mist,i==3?44:111);
            c.arc(37,841,r+90,r*.67f,-66,129,1.8f,p.spark,99);
        }
        for(int k=0;k<44;k++) {
            float a=(k*6+85)*pi/180;
            float x=913+265*std::cos(a),y=126+194*std::sin(a);
            c.gem(int(x),int(y),k%3?4:6,k%3?4:9,p.mist,137);
        }
        for(int j=0;j<14;j++)for(int i=0;i<44;i++){
            c.disc(392+i*16+j%2*8,j*15-35-i*1.5f,3.6f-j*.22f,p.mist,55,true);
            if(i<13)c.disc(1190+i*13-j*4,467+j*14,1.7f+j*.22f,p.spark,73);
        }
        for(int i=0;i<16;i++){
            float s=i*1.5f;
            c.curve({434,194},{676,85+s},{685,-90+s},{1216,102-s},i==1?4:1.6f,p.mist,i==1?173:59);
        }
        for(int x:{492,636,710,860})c.sparkle(x,70+int(52*std::sin(x*.027f)),x==710?19:10,white);
    }
    for(int i=0;i<203;i++){
        int x=rnd.pick(W),y=rnd.pick(H);
        c.disc(x,y,.7f+rnd.pick(6)*.32f,white,35+rnd.pick(145));
        if(i%17==0)c.sparkle(x,y,4+rnd.pick(6),p.mist,181);
    }
    c.grad(0,0,W,108,ink,ink,85,0);
    c.hgrad(0,0,617,214,p.abyss,p.abyss,187,0);
    c.grad(0,925,W,155,p.abyss,p.abyss,0,226);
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
    case 15: // Home
        ln(-.88,-.07,0,-.83);ln(0,-.83,.88,-.07);
        for(float d:{-1.f,1.f}){
            ln(d*.68,-.23,d*.68,.75);ln(d*.68,.75,d*.21,.75);
            ln(d*.21,.75,d*.21,.13);
        }
        ln(-.21,.13,.21,.13);
        break;
    case 14: // Rolled travel log
        ln(-.48f,-.71f,.49f,-.71f);ln(-.48f,-.71f,-.48f,.4f);ln(.5f,-.38f,.5f,.47f);
        c.arc(x-.46f*r,y+.4f*r,r*.28f,r*.28f,0,270,.1f*r,col,a);
        c.arc(x+.51f*r,y-.5f*r,r*.22f,r*.22f,270,540,.1f*r,col,a);
        c.arc(x+.22f*r,y+.41f*r,r*.28f,r*.28f,0,90,.1f*r,col,a);
        ln(-.46f,.69f,.23f,.69f);ln(-.29f,-.31f,.15f,-.31f);
        ln(-.29f,-.08f,.27f,-.08f);ln(-.25f,.14f,.17f,.14f,.07f);
        break;
    case 13: // Two opposed compass needles
        circle(0,0,.79f,.08f);
        for(float d:{-1.f,1.f}){
            ln(d*.62f,d*-.66f,d*.23f,d*.21f);
            ln(d*.62f,d*-.66f,d*-.23f,d*-.21f);
            ln(0,d*.66f,0,d*.92f);ln(d*.66f,0,d*.91f,0);
        }
        dot(0,0,.13f);break;
    default:crest(c,x,y,r,col,a);
    }
}
void badge(Canvas& c,int x,int y,Color s) {
    c.disc(x,y,19,s,190,true);c.disc(x,y,7,s);c.disc(x-1.5f,y-2,2.6f,white,212);
}
void rail(Canvas& c,const Palette& p,int x,int y,int w) {
    c.fill(x,y+1,w,1,ink,221);
    c.hgrad(x,y,w/2,1,p.edge,p.mist,15,172);
    c.hgrad(x+w/2,y,w-w/2,1,p.mist,p.edge,172,26);
}
void window(Canvas& c,const Palette& p,int x,int y,int w,int h) {
    // One translucent field for the whole formation or list, with inlaid edges.
    c.fill(x+1,y+6,w,h,ink,114);
    c.grad(x,y,w,h,p.field,p.abyss,211,231);
    c.grad(x,y,w,75,p.dusk,p.dusk,107,0);
    c.hgrad(x,y,261,h,p.bloom,p.bloom,90,0);
    c.hgrad(x+w-184,y,184,h,p.dusk,p.dusk,0,51);
    for(int dir:{-1,1}){
        int u=dir==1?x:x+w-1;
        c.fill(u,y,1,h,p.edge,154);
        c.fill(u+3*dir,y,1,h,p.edge,53);
        c.line(u,y,u,y+49,2.2f,p.mist,207);
        c.line(u,y+h-49,u,y+h-1,2.2f,p.mist,207);
        for(int v:{y,y+h-1}) {
            c.line(u,v,u+dir*80,v,1.8f,p.mist,211);
            c.gem(u,v,4,5,p.mist);
            c.gem(u+dir*87,v,5,3,p.edge);
        }
    }
    for(int v:{y,y+h-1}){
        c.hgrad(x,v,w/2,1,p.mist,p.edge,243,117);
        c.hgrad(x+w/2,v,w-w/2,1,p.edge,p.mist,117,243);
    }
    c.grad(x+1,y+1,w-2,5,p.mist,p.edge,53,0);
}
void panel(Canvas& c,const Palette& p,int x,int y,int w,int h,bool selected,bool lite) {
    c.fill(x+1,y+3,w,h,ink,135);
    c.grad(x,y,w,h,selected?p.bloom:p.dusk,p.abyss,lite?206:228,237);
    c.grad(x+1,y+1,w-2,h/2,p.edge,p.bloom,selected?66:42,0);
    if(selected)c.hgrad(x+1,y+1,w-2,h-2,p.hot,p.spark,53,0);
    c.fill(x,y,w,2,selected?gold:p.edge,222);
    c.fill(x,y+h-1,w,1,p.mist,132);
    for(int i:{x,x+w-1})c.fill(i,y+1,1,h-2,p.mist,117);
    if(selected)c.gem(x+w/2,y,6,5,gold);
}
void bar(Canvas& c,int x,int y,int w,int h,float f,Color s) {
    c.fill(x-2,y-2,w+4,h+4,ink,253);
    c.fill(x-2,y+h+1,w+4,1,pale,166);
    c.grad(x,y,w,h,0x111337,0x514f7c,224);
    int v=int(w*std::clamp(f,0.f,1.f)+.5f);
    if(!v)return;
    c.grad(x,y,v,h,blend(s,white,74),blend(s,ink,124));
    c.grad(x,y,v,h/2,white,s,101,44);
    c.fill(x,y+1,v,1,white,153);
    c.fill(x,y+h-2,v,1,s,184);
    if(v>2) {
        c.fill(x+v-2,y,2,h,white,203);
        c.disc(x+v-1,y+h*.5f,h,s,145,true);
    }
}
} // namespace spira::ui
