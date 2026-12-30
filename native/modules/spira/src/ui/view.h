#pragma once
#include "journal.h"
#include "growth.h"
#include "icons/portraits.h"
#include "icons/menu.h"
#include "icons/typeface.h"
#include "art.h"
#include "launch.h"
#include "cartography.h"
#include "room.h"
#include "loadout/names.h"

namespace spira::ui {
// This canvas belongs to the asset worker. Only the small state value crosses threads.
class View {
    using Host=EdenDsmodHostApi;
    icons::Portraits portraits;
    icons::Menu menu;
    icons::Typeface font;
    spira::loadout::Names gear_names;
    GrowthTable growth_table;
    MapArt map_art;
    RoomArt room_art;
    atlas::Markers pins;
    Canvas c;
    Canvas scene;
    LaunchArt collection;
    std::vector<Color> departing;
    Palette p{};
    int painted=-1;
    bool mounted=false;
    void label(const Host*,const Face&,int,int,const std::string&,int,Color=white,
               Align=Left,int=255,bool=true,int=0);
    void heading(const Journal&,const char*,const Host*);
    void tabs(const Journal&,const Host*);
    void block(const Host*,int x,int y,int w,int h,bool active=false);
    void groups(const Journal&,const Host*);
    void fiends(const Journal&,const Host*);
    void list(const Journal&,const Host*);
    void pointer(bool,const Host*,int,int,int,bool compact=false);
    void page_number(const Journal&,const Host*);
    void profile_header(const Journal&,const Host*);
    void status(const Journal&,const Host*);
    void growth(const Member&,const Host*);
    void modes(const Journal&,const Member&,const Host*);
    void home(const Journal&,const Host*);
    void party(const Journal&,const Host*);
    void waiting(const Journal&,const Host*);
    void dialogue(const Journal&,const Host*);
    void loadout(const Journal&,const Host*);
    void report(const Journal&,const Host*);
    void map(const Journal&,const Host*);
    void row_portrait(const Member&,int left,int bottom,int radius,const Host*);
    void member(const Member&,const Recent&,int,int,int,bool,bool,const Host*);
public:
    int clip(int game)const{return collection.reels[game].current();}
    icons::Playback playback()const{return collection.status;}
    const Canvas& last()const{return c;}
    const atlas::Markers& markers()const{return pins;}
    const Canvas& paint(const Journal&,const Host* host=nullptr);
};
} // namespace spira::ui
