#pragma once
#include "live.h"
#include <algorithm>
#include <cstring>

namespace spira::ui {
// The formation index is local to a reading. Keep the same ally selected
// through a substitution or dress change, and close if that ally leaves.
struct PartyFocus {
    int index=-1;
    bool open()const{return index>=0;}
    int gate(const Frame& f,int page)const{
        if(f.count<1||f.count>10)return 0;
        if(open())return index<f.count?4:0;
        return page<0||page>(f.count-1)/3?0:std::min(3,f.count-page*3);
    }
    bool act(const Frame& f,int& page,const char* op,int value){
        const int visible=gate(f,page);
        if(!visible)return false;
        if(!std::strcmp(op,"turn")){
            if(!open()||f.count<2||(value!=1&&value!=-1))return false;
            index=(index+f.count+value)%f.count;
            page=index/3;
            return true;
        }
        if(std::strcmp(op,"member"))return false;
        if(open()){
            if(value!=-1)return false;
            index=-1;
        }else{
            if(value<0||value>=visible)return false;
            index=3*page+value;
        }
        return true;
    }
    void sync(const Frame& from,const Frame& to,int& page){
        if(!open())return;
        const int previous=index;
        index=-1;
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
    }
    bool changed(const Frame& a,const Frame& b)const{
        return a.loadout!=b.loadout;
    }
};
} // namespace spira::ui
