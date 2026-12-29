#pragma once
#include "report.h"

namespace spira::ui {
struct Journal;

// The same boxes drive the menu and its widget-relative taps. The roster
// includes joined reserves, even if neither slot currently holds a piece.
struct Outfit {
    struct Box {
        int x,y,w,h;
        bool contains(int px,int py) const {
            return px>=x&&px<x+w&&py>=y&&py<y+h;
        }
    };
    static constexpr Box body{43,253,1154,546};
    int people[10]{},size=0,wearer=-1;
    int worn[2]{-1,-1};
    int choices[256]{},count=0,focus=-1;
    Box face(int i) const {
        if(i<0||i>=size)return {};
        const int left=body.w*i/size;
        return {body.x+left,body.y,body.w*(i+1)/size-left,156};
    }
    static Box slot(int i){return {43,475+i*130,502,130};}
    static Box filter(int i){return i?Box{1012,419,185,56}:Box{877,419,135,56};}
    static Box row(int i){return {556,475+81*i,641,81};}
    static constexpr Box compare{556,419,321,56};
    static constexpr Box back{43,253,270,94};
    static constexpr Box previous{877,253,120,94};
    static constexpr Box next{1077,253,120,94};

    // Owned puts the equipped piece first. Only alternatives belong
    // in the comparison carousel, including separately worn copies.
    int first_alternative(int slot) const {
        return count&&choices[0]==worn[slot]?1:0;
    }
    int selected() const {return focus<0?-1:choices[focus];}
    int pages() const {return count?(count+3)/4:1;}
    int page() const {return focus<0?0:focus/4;}
    int visible() const {return count-page()*4<4?count-page()*4:4;}
};

// Compare effect IDs, even if duplicate effects occupy different slots.
// Empty sockets are counted separately and never treated as abilities.
struct AbilityPair {
    bool shared[2][4]{};
    int different[2]{},empty[2]{};
    AbilityPair(const loadout::Gear* equipped,const loadout::Gear& candidate);
};

// This is a local cursor. No inventory action changes a party member or save.
struct Loadout {
    int section=0; // 0 items, 1 equipment, 2 battle report
    int selection[2]{0,-1}; // Inventory indices, before equipment filters.
    int wearer=-1,slot=0;
    bool bag_only=false,comparing=false;
    int report_page=0;
    int report_age=0; // Zero is the latest completed fight.
    bool latest=false;

    Outfit outfit(const Journal&) const;
    bool pick(const Journal&,int64_t payload);
    bool can_switch(const Journal&) const;
    bool can_recall(const Journal&,int direction) const;
    const BattleReport* report(const Journal&) const;
    int pages(const Journal&) const;
    int page(const Journal&) const;
    int rows(const Journal&) const;
    int selected(const Journal&) const;
    bool act(const Journal&,const char* what,int value);
};

void observe_loadout(Journal&,const Frame&,bool gap);
bool loadout_changed(const Journal&,const Journal&);
} // namespace spira::ui
