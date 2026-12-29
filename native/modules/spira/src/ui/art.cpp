#include "art.h"
#include "icons/backdrop.h"

namespace spira::ui {
void formation_strip(Canvas& c,int x,int y,int w,int h,int seam,int slope,bool reserve) {
    if(w<56||h<4)return;
    const int right=x+w;
    c.fill(x+2,y+3,w,h,0x101128,113);
    for(int row=0;row<h;++row){
        const int v=row*255/(h-1), shine=255-std::abs(255-2*v);
        const Color violet=reserve?blend(0x242542,0x121327,v):
                                    blend(0x373869,0x171935,v);
        const Color silver=reserve?blend(0x2a2d4f,0x414467,shine):
                                    blend(0xb4b9d1,0xe5e7f2,shine);
        const int edge=std::clamp(seam+slope*row/(h-1),x+12,right-38);
        const int yy=y+row;
        // Let the menu paper show through each plate. Two thin, parallel
        // bevels follow the same diagonal even where the row is compact.
        c.fill(x,yy,edge-x,1,violet,reserve?218:184);
        c.hgrad(edge-10,yy,10,1,pale,pale,0,68);
        c.fill(edge,yy,3,1,pale,140);
        c.fill(edge+3,yy,9,1,blend(violet,silver,128),224);
        c.fill(edge+12,yy,2,1,white,139);
        c.hgrad(edge+14,yy,17,1,blend(silver,white,58),silver,237,230);
        c.fill(edge+31,yy,right-edge-31,1,silver,230);
    }
    c.grad(x,y,w,4,white,white,reserve?64:100,0);
    c.fill(x,y,1,h,pale,131);
    c.fill(right-1,y,1,h,ink,126);
    c.fill(x,y+h-2,w,1,ink,122);
    c.fill(x,y+h-1,w,1,ink,236);
}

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
void backdrop(Canvas& c,bool x2,bool textured,const EdenDsmodHostApi* host) {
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
    // X-2's menu paper stays visible beneath the dial. Keep all decoration
    // on the cached layer, including the edge of the sphere at lower right.
    if(!textured){
        c.grad(0,0,W,H,0x989991,0x53545c);
        for(int i=0;i<2600;i++){
            int x=rnd.pick(W),y=rnd.pick(H);
            c.disc(x,y,5+rnd.pick(48),i%2?white:ink,4+rnd.pick(9),true);
        }
    }
    c.grad(0,0,W,H,0x474854,0x151b2b,100,185);
    const auto mounted=icons::scenery(host,c.pixels.data(),W,H);
    if(!mounted.dial){
        constexpr int cx=428,cy=68;
        for(int r:{121,130,195,222,229,330,334})
            c.ring(cx,cy,r,2,0x121522,64);
        for(int k=0;k<120;k++){
            const float angle=k*pi/60;
            const float u=std::cos(angle),v=std::sin(angle);
            const int inner=k%5?211:196;
            c.line(cx+inner*u,cy+inner*v,cx+221*u,cy+221*v,k%5?1.5f:3.f,0x131826,73);
            if(k%10==0)c.gem(cx+168*u,cy+168*v,4,6,p.mist,80);
        }
    }
    if(!mounted.globe){
        c.disc(1060,878,487,0x0c224b,211);
        c.disc(940,685,360,0x3e76b0,138,true);
        c.arc(1060,878,485,485,180,294,4,0xb2d9f7,131);
        c.arc(1060,878,477,477,180,294,8,0x709fd2,75);
    }
    c.grad(0,0,W,240,0x12131d,0x12131d,100,0);
    c.hgrad(0,0,590,148,0x11141f,0x11141f,162,0);
    c.grad(0,807,W,H-807,p.abyss,p.abyss,0,207);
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
// X-2 commands have a polished left bevel and a dark face for pale type.
// The underlying paper shows through the translucent mineral bands.
void stone(Canvas& c,int x,int y,int w,int h,bool focus) {
    const Color light=focus?0xffedb0:0xd3c9a4;
    const int lip=std::min(w*2/5,156);
    c.fill(x+3,y+4,w,h,0x060608,190);
    c.grad(x,y,w,h,focus?0x968658:0x6c6a58,focus?0x52462e:0x37362e,207,228);
    c.hgrad(x,y,lip,h,light,light,focus?191:133,0);
    c.hgrad(x+w-lip,y,lip,h,0x141510,0x12120d,0,111);
    c.grad(x,y,w,h/3,light,light,focus?115:84,0);
    c.grad(x,y+h-11,w,10,0x100f0a,0x100f0a,0,87);
    // Vary the grain with the block's origin, never with time or selection.
    Scatter grain{unsigned(31*x+719*y)};
    for(int i=0;i<w/9;i++){
        int u=x+5+grain.pick(w-10),v=y+4+grain.pick(h-8);
        int length=std::min({u-x-3,y+h-v-3,8+int(grain.pick(65))});
        int bend=int(grain.pick(7))-3;
        Color tint=i%3?0x0f0e08:light;
        c.line(u,v,u-length/2+bend,v+length/2,1+grain.pick(6),tint,17);
        c.line(u-length/2+bend,v+length/2,u-length,v+length,2,tint,14);
    }
    c.fill(x,y,w,2,light,focus?255:167);
    c.fill(x,y+2,w-2,1,white,focus?142:68);
    c.fill(x,y,3,h,light,184);
    c.fill(x+w-3,y+2,3,h-2,0x171612,210);
    c.fill(x+1,y+h-3,w-2,2,0x090906,219);
    c.fill(x,y+h-1,w,1,light,focus?235:125);
    if(focus)c.fill(x+4,y+4,w-8,1,light,86);
}

// A folded gold pointer with a recessed center, mirrored for previous.
void quill(Canvas& c,int x,int y,int dir,bool compact){
    const int w=compact?34:56,h=compact?10:16;
    for(int i=0;i<=w;i++){
        const int u=x+dir*(i-w/2),edge=h-i*h/w,cut=std::max(0,h-3*i*h/w);
        for(int s:{-1,1}){
            const int start=s>0?cut:-edge;
            c.fill(u,y+start+2,1,edge-cut+1,0x0c0a0d,222);
            c.grad(u,y+start,1,edge-cut+1,s>0?0xffdb86:0xffffe8,s>0?0x805011:0xb97720);
        }
    }
    c.line(x-dir*w/2,y-h,x+dir*w/2,y,1.4f,0xfffad7);
    c.line(x-dir*w/2,y+h,x+dir*w/2,y,1.4f,0xf1cd7b);
}
void window(Canvas& c,const Palette& p,int x,int y,int w,int h) {
    if(p.sequel){
        c.fill(x+3,y+5,w,h,0x080911,145);
        c.grad(x,y,w,h,0x3c3d39,0x171923,171,196);
        c.hgrad(x,y,std::min(w,202),h,0xb6a671,0xb6a671,64,0);
        c.hgrad(x,y,w,2,p.mist,p.edge,200,75);
        c.fill(x,y,2,h,p.edge,161);
        c.fill(x,y+h-2,w,2,0x0d0d0c,212);
        c.fill(x+w-2,y,2,h,0x0d0d0c,169);
        return;
    }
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
    if(p.sequel){stone(c,x,y,w,h,selected);return;}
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
