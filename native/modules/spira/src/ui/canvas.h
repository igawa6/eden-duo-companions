#pragma once
#include "glyphs.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace spira::ui {
using Color = uint32_t; // RGB, alpha is a separate parameter
constexpr int W=1240, H=1080;
constexpr double pi=3.141592653589793;
constexpr Color white=0xfffefa, ink=0x0c0c30, gold=0xffe492, pale=0xd7e7ff;
enum Align { Left, Center, Right };
inline int limit(int a){return std::clamp(a,0,255);}
inline Color rgb(int r,int g,int b){return (limit(r)<<16)|(limit(g)<<8)|limit(b);}
inline Color blend(Color a,Color b,int t) {
    t=limit(t);
    int u=256-t;
    return (((a&0xff00ff)*u+(b&0xff00ff)*t)&0xff00ff00u)>>8 |
           (((a&0xff00)*u+(b&0xff00)*t)&0xff0000u)>>8;
}
inline uint32_t pixel(Color c){return 0xff000000u|((c&255)<<16)|(c&0xff00)|((c>>16)&255);}
struct Pt {float x,y;};
struct Canvas {
    std::vector<uint32_t> pixels;
    Canvas():pixels(W*H,0xff000000u){}
    static void mix(uint32_t& p,uint32_t c,int a) {
        if(a>=255) p=c;
        else if(a>0) p=blend(p,c,a)|0xff000000u;
    }
    void dot(int x,int y,Color color,int opacity=255) {
        if(unsigned(x)<W && unsigned(y)<H)mix(pixels[y*W+x],pixel(color),opacity);
    }
    void fill(int x,int y,int w,int h,Color color,int a=255){
        int l=std::max(x,0), r=std::min(x+w,W);
        if(l>=r)return;
        auto p=pixel(color);
        for(int j=std::max(y,0);j<std::min(y+h,H);j++){
            auto first=&pixels[j*W+l];
            if(a>=255)std::fill_n(first,r-l,p);
            else for(int i=0;i<r-l;i++)mix(first[i],p,a);
        }
    }
    void grad(int x,int y,int w,int h,Color top,Color bottom,int a=255, int a2=-1){
        if(a2<0)a2=a;
        for(int i=0;i<h;i++)fill(x,y+i,w,1,blend(top,bottom,i*255/h),a+(a2-a)*i/h);
    }
    void hgrad(int x,int y,int w,int h,Color c,Color c2,int a=255,int a2=-1){
        if(a2<0)a2=a;
        for(int i=0;i<w;i++)fill(x+i,y,1,h,blend(c,c2,i*255/w),a+(a2-a)*i/w);
    }
    // Coverage is evaluated at pixel centers. A radial falloff also draws the soft haloes.
    void disc(float x,float y,float r,Color c,int a=255,bool glow=false) {
        auto col=pixel(c);
        if(r<=0)return;
        for(int j=std::max(0,int(y-r-1));j<=std::min(H-1,int(y+r+1));j++){
            float v=(j+.5f-y)*(j+.5f-y);
            if(v>(r+1)*(r+1))continue;
            int dx=int(std::sqrt((r+1)*(r+1)-v)+1);
            for(int i=std::max(0,int(x)-dx);i<=std::min(W-1,int(x)+dx);i++){
                float d=(i+.5f-x)*(i+.5f-x)+v;
                if(glow) {
                    float t=std::max(0.f,1.f-d/(r*r));
                    mix(pixels[j*W+i],col,int(a*t*t));
                }else mix(pixels[j*W+i],col,int(a*std::min(1.f,r+.5f-std::sqrt(d))));
            }
        }
    }
    void line(float x0,float y0,float x1,float y1,float width,Color c,int alpha=255){
        float dx=x1-x0,dy=y1-y0;
        const float l2=dx*dx+dy*dy;
        if(l2<0.0001f){disc(x0,y0,width*.5f,c,alpha);return;}
        // Step along the major axis, limiting coverage calculations to the stroke.
        bool flip=std::fabs(dy)>std::fabs(dx);
        if(flip){std::swap(x0,y0);std::swap(x1,y1);std::swap(dx,dy);}
        float r=width*.5f+.5f;
        int end=std::min((flip?H:W)-1,int(std::max(x0,x1)+r+1));
        for(int i=std::max(0,int(std::min(x0,x1)-r-1));i<=end;i++){
            float u=i+.5f-x0;
            float cy=y0+std::clamp(u/dx,0.f,1.f)*dy;
            for(int j=int(cy-1.5f*r-1);j<=int(cy+1.5f*r+1);j++){
                float v=j+.5f-y0,k=std::clamp((dx*u+dy*v)/l2,0.f,1.f);
                float px=u-k*dx,py=v-k*dy;
                float a=r-std::sqrt(px*px+py*py);
                if(a>0)dot(flip?j:i,flip?i:j,c,int(alpha*std::min(1.f,a)));
            }
        }
    }
    void arc(float x,float y,float rx,float ry,float a,float b,float width,Color c,int alpha=255){
        float first=a*float(pi/180.), n=(b-a)*float(pi/180.);
        int count=std::clamp(int(std::fabs(n)*std::sqrt(std::max(rx,ry))*1.4f),5,280);
        Pt last{x+rx*std::cos(first),y+ry*std::sin(first)};
        for(int i=1;i<=count;i++){
            float q=first+n*i/count;
            Pt p{x+rx*std::cos(q),y+ry*std::sin(q)};
            line(last.x,last.y,p.x,p.y,width,c,alpha);last=p;
        }
    }
    void ring(float x,float y,float r,float width,Color c,int alpha=255){arc(x,y,r,r,0,360,width,c,alpha);}
    void curve(Pt a,Pt b,Pt d,Pt e,float thick,Color c,int alpha=255,float end=-1){
        if(end<0)end=thick;
        Pt last=a;
        for(int i=1;i<=42;i++){
            float t=i/42.f,u=1-t;
            auto bez=[&](float l,float m,float n,float o){return u*u*u*l+3*u*u*t*m+3*u*t*t*n+t*t*t*o;};
            Pt p{bez(a.x,b.x,d.x,e.x),bez(a.y,b.y,d.y,e.y)};
            line(last.x,last.y,p.x,p.y,thick*u+end*t,c,alpha);last=p;
        }
    }
    void gem(int x,int y,int rx,int ry,Color color,int a=255){
        for(int j=-ry;j<=ry;j++){
            int v=int(rx*(1.f-std::abs(j)/float(ry)));
            fill(x-v,y+j,1+2*v,1,color,a);
        }
    }
    void sparkle(int x,int y,int n,Color c,int a=230){
        disc(x,y,n*1.8f,c,a*3/8,true);
        gem(x,y,std::max(1,n/5),n,c,a);gem(x,y,n*4/5,std::max(1,n/6),c,a);
    }
    static const Glyph& glyph(const Face& f,unsigned char c){return f.glyphs[c>=32&&c<127?c-32:'?'-32];}
    static int width(const Face& f,const std::string& t,int spacing=0){
        int w=0;
        for(unsigned char c:t)w+=glyph(f,c).advance+spacing*64;
        return t.empty()?0:((w+32)>>6)-spacing;
    }
    void type(const Face& f,int x,int y,const std::string& t,Color color=white,Align align=Left,int spacing=0,int a=255,bool shade=true){
        int len=width(f,t,spacing);
        x-=align==Right?len:align==Center?len/2:0;
        for(int sh=shade?1:0;sh>=0;sh--){
            int pen=x*64;
            uint32_t col=pixel(sh?0x050620:color);
            for(unsigned char c:t){
                const auto& g=glyph(f,c);
                int left=((pen+32)>>6)+g.x+sh,top=y+g.y+sh*(1+f.size/32);
                for(int v=0;v<g.h;v++){
                    if(unsigned(top+v)>=H)continue;
                    int start=std::max(-left,0),stop=std::min(g.w,W-left);
                    for(int j=start;j<stop;j++){
                        int coverage_alpha=coverage[g.offset+g.w*v+j];
                        if(coverage_alpha)mix(pixels[(top+v)*W+left+j],col,(coverage_alpha*(sh?a*4/5:a)+127)/255);
                    }
                }
                pen+=g.advance+spacing*64;
            }
        }
    }
};
} // namespace spira::ui
