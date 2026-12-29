#pragma once
#include "live.h"
#include <algorithm>
#include <cstring>
#include <string>

namespace spira::ui {
// Use the same counters on Home and Party, even before a save supplies them.
inline std::string status_amount(int64_t n) {
    if(n<0)return "--";
    std::string s=std::to_string(n);
    for(int i=int(s.size())-3;i>0;i-=3)s.insert(i,",");
    return s;
}
inline std::string play_time_text(int seconds) {
    if(seconds<0)return "--:--";
    auto pad=[](int n){return (n<10?"0":"")+std::to_string(n);};
    return pad(seconds/3600)+":"+pad(seconds/60%60);
}

// The formation index is local to a reading. Keep the same ally selected
// through a substitution or dress change, and close if that ally leaves.
struct PartyFocus {
    enum class Panel { Status, Growth, Modes };
    static constexpr int per_page=6;
    static constexpr int mode_pages=(x::Progress::modes+per_page-1)/per_page;
    int index=-1;
    Panel panel=Panel::Status;
    int mode_page=0;
    bool detail(const Frame& f)const{
        return f.game==Game::X&&open()&&f.count<=10&&index<f.count&&f.party[index].growth.present();
    }
    int slot(const Frame& f)const{
        // Distinguish every set of touch targets until its image is on screen.
        if(!detail(f))return 600+index;
        return 610+index+10*(int(panel)+mode_page);
    }
    bool open()const{return index>=0;}
    int gate(const Frame& f,int page)const{
        if(f.count<1||f.count>10)return 0;
        if(open())return index<f.count?4:0;
        return page<0||page>(f.count-1)/3?0:std::min(3,f.count-page*3);
    }
    bool act(const Frame& f,int& page,const char* op,int value){
        const int visible=gate(f,page);
        if(!visible)return false;
        if(!std::strcmp(op,"profile")){
            if(!detail(f)||value<0||value>int(Panel::Modes)||panel==Panel(value))return false;
            panel=Panel(value);
            mode_page=0;
            return true;
        }
        if(!std::strcmp(op,"modes")){
            if(!detail(f)||panel!=Panel::Modes||(value!=1&&value!=-1))return false;
            mode_page=(mode_page+mode_pages+value)%mode_pages;
            return true;
        }
        if(!std::strcmp(op,"turn")){
            if(!open()||f.count<2||(value!=1&&value!=-1))return false;
            index=(index+f.count+value)%f.count;
            page=index/3;
            if(!detail(f)){panel=Panel::Status;mode_page=0;}
            return true;
        }
        if(std::strcmp(op,"member"))return false;
        if(open()){
            if(value!=-1)return false;
            *this={};
        }else{
            if(value<0||value>=visible)return false;
            index=3*page+value;
        }
        return true;
    }
    void sync(const Frame& from,const Frame& to,int& page){
        if(!open())return;
        const auto prior=*this;
        const int previous=index;
        *this={};
        if(from.game!=to.game||from.count>10||previous>=from.count||to.count>10||
           to.play_seconds<from.play_seconds)return;
        const char* name=from.party[previous].name;
        if(!name||!*name||std::strchr(name,'?'))return;
        for(int i=0;i<to.count;i++){
            if(!to.party[i].name||std::strcmp(name,to.party[i].name))continue;
            if(index!=-1){index=-1;return;}
            index=i;
        }
        if(open())page=index/3;
        if(detail(to)){panel=prior.panel;mode_page=prior.mode_page;}
    }
    bool changed(const Frame& a,const Frame& b)const{
        if(detail(a)!=detail(b))return true;
        if(detail(a)){
            const auto& left=a.party[index].growth;
            const auto& right=b.party[index].growth;
            if(panel!=Panel::Status)return left!=right;
            if(left.drive!=right.drive)return true;
        }
        return a.loadout!=b.loadout;
    }
};
} // namespace spira::ui
