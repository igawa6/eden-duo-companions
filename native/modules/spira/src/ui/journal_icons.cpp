// Adapted from Tabler Icons v3.34.1, copyright (c) 2020-2024 Paweł Kuna.
// MIT license and permission notice in dualscreen/licenses/Tabler-MIT.txt.
// Source SVGs: https://github.com/tabler/tabler-icons/tree/v3.34.1/icons/outline
#include "journal_icons.h"
#include <initializer_list>

namespace spira::ui {
namespace {
// Draw the paths in their original 24-unit view box. Keeping the rounded
// strokes as vectors lets the same artwork fit the tabs and the larger rows.
struct Pen {
    Canvas& c;
    float x,y,scale;
    Color color;
    float width;
    void path(std::initializer_list<Pt> points)const{
        auto last=*points.begin();
        for(auto it=points.begin()+1;it!=points.end();++it){
            c.line(x+scale*last.x,y+scale*last.y,x+scale*it->x,y+scale*it->y,width,color);
            last=*it;
        }
    }
    void arc(float cx,float cy,float r,float from=0,float to=360)const{
        c.arc(x+scale*cx,y+scale*cy,scale*r,scale*r,from,to,width,color);
    }
    void curve(Pt a,Pt b,Pt d,Pt e)const{
        auto at=[&](Pt p){return Pt{x+scale*p.x,y+scale*p.y};};
        c.curve(at(a),at(b),at(d),at(e),width,color);
    }
};

enum class Icon { Book, Route, Language, Swords, Monument, Memory, Target, Search,
                  Trophy, Shirt, Movie, Flag, Upgrade, Wand };

void paint(const Pen& p,Icon icon){
    switch(icon){
    case Icon::Book: // book
        for(int i:{6,19}){
            p.arc(7.5f,i+7.794f,9,240,300);
            p.arc(16.5f,i+7.794f,9,240,300);
        }
        for(float x:{3,12,21})p.path({{x,6},{x,19}});
        break;
    case Icon::Route: // route
        p.arc(5,19,2);p.arc(19,5,2);
        p.path({{11,19},{16.5f,19}});
        p.arc(16.5f,15.5f,3.5f,-90,90);
        p.path({{16.5f,12},{8.5f,12}});
        p.arc(8.5f,8.5f,3.5f,90,270);
        p.path({{8.5f,5},{13,5}});
        break;
    case Icon::Language: // language
        p.curve({9,6.37f},{9,10.79f},{6.76f,13},{4,13});
        p.path({{4,6.37f},{11,6.37f}});
        p.curve({5,9},{5,11.14f},{7.25f,12.91f},{11,13});
        p.path({{12,20},{16,11},{20,20}});
        p.path({{19.1f,18},{12.9f,18}});
        p.path({{6.69f,3},{7.49f,3.58f}});
        break;
    case Icon::Swords: // swords
        p.path({{21,3},{21,8},{10,17},{6,21},{3,18},{7,14},{16,3},{21,3}});
        p.path({{5,13},{11,19}});
        p.path({{14.32f,17.32f},{18,21},{21,18},{17.64f,14.64f}});
        p.path({{10,5.5f},{8,3},{3,3},{3,8},{6,10.5f}});
        break;
    case Icon::Monument: // building-monument
        p.path({{8,18},{10,5},{12,3},{14,5},{16,18}});
        p.path({{5,21},{5,18},{19,18},{19,21}});
        p.path({{3,21},{21,21}});
        break;
    case Icon::Memory: // crystal-ball
        p.arc(12,11,8,131,409);
        p.arc(7,19,2,90,270);p.arc(17,19,2,-90,90);
        for(float y:{17,21})p.path({{7,y},{17,y}});
        p.arc(11,10,3,180,270);
        break;
    case Icon::Target: // target
        for(int r:{1,5,9})p.arc(12,12,r);
        break;
    case Icon::Search: // map-search
        p.path({{11,18},{9,17},{3,20},{3,7},{9,4},{15,7},{21,4},{21,11.5f}});
        p.path({{9,4},{9,17}});p.path({{15,7},{15,12}});
        p.arc(18,18,3);
        p.path({{20.2f,20.2f},{22,22}});
        break;
    case Icon::Trophy: // trophy
        p.path({{8,21},{16,21}});p.path({{12,17},{12,21}});
        p.path({{7,12},{7,4},{17,4},{17,12}});
        p.arc(12,12,5,0,180);
        p.arc(5,9,2);p.arc(19,9,2);
        break;
    case Icon::Shirt: // shirt
        p.path({{15,4},{21,6},{21,11},{18,11},{18,19}});
        p.arc(17,19,1,0,90);
        p.path({{17,20},{7,20}});
        p.arc(7,19,1,90,180);
        p.path({{6,19},{6,11},{3,11},{3,6},{9,4}});
        p.arc(12,4,3,0,180);
        break;
    case Icon::Movie: // movie
        p.arc(6,6,2,180,270);p.arc(18,6,2,270,360);
        p.arc(6,18,2,90,180);p.arc(18,18,2,0,90);
        for(float y:{4,20})p.path({{6,y},{18,y}});
        for(float x:{4,20})p.path({{x,6},{x,18}});
        for(float x:{8,16})p.path({{x,4},{x,20}});
        for(float y:{8,16}){
            p.path({{4,y},{8,y}});p.path({{16,y},{20,y}});
        }
        p.path({{4,12},{20,12}});
        break;
    case Icon::Flag: // flag
        p.path({{5,21},{5,5}});p.path({{19,5},{19,14}});
        for(float y:{5,14}){
            p.arc(8.5f,y+3.57f,5,225.57f,314.43f);
            p.arc(15.5f,y-3.57f,5,45.57f,134.43f);
        }
        break;
    case Icon::Upgrade: // chart-arrows-vertical
        p.path({{3,21},{21,21}});
        for(Pt end: {Pt{6,3},Pt{12,12},Pt{18,7}}){
            p.path({{end.x,21},end});
            p.path({{end.x-3,end.y+3},end,{end.x+3,end.y+3}});
        }
        break;
    case Icon::Wand: // wand
        p.path({{6,21},{21,6},{18,3},{3,18},{6,21}});
        p.path({{15,6},{18,9}});
        for(Pt a:{Pt{9,5},Pt{19,15}}){
            p.arc(a.x+2,a.y-2,2,90,180);p.arc(a.x+2,a.y+2,2,180,270);
            p.arc(a.x-2,a.y+2,2,270,360);p.arc(a.x-2,a.y-2,2,0,90);
        }
        break;
    }
}
}

void journal_icon(Canvas& canvas,int x,int y,int radius,bool sequel,int group,Color tint){
    if(radius<=0||group< -1||group>7)return;
    static constexpr Icon groups[2][8]={
        {Icon::Route,Icon::Language,Icon::Swords,Icon::Monument,Icon::Memory,Icon::Target,Icon::Search,Icon::Trophy},
        {Icon::Route,Icon::Shirt,Icon::Movie,Icon::Search,Icon::Flag,Icon::Upgrade,Icon::Wand,Icon::Trophy}
    };
    const auto icon=group<0?Icon::Book:groups[sequel][group];
    const float s=radius/12.f;
    const float left=x-12*s,top=y-12*s;
    // A light bevel above a dark keyline reads over both games' menu patterns.
    paint({canvas,left,top+1.5f,s,blend(ink,tint,35),2.35f*s},icon);
    paint({canvas,left,top,s,tint,1.82f*s},icon);
}
}
