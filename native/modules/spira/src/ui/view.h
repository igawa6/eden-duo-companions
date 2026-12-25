#pragma once
#include "journal.h"
#include "icons/portraits.h"
#include "art.h"

namespace spira::ui {
// This canvas belongs to the asset worker. Only the small state value crosses threads.
class View {
    using Host=EdenDsmodHostApi;
    icons::Portraits portraits;
    Canvas c;
    Canvas scene;
    Palette p{};
    int painted=-1;
    void heading(const Journal&,const char*);
    void tabs(const Journal&);
    void groups(const Journal&);
    void list(const Journal&);
    void page_number(const Journal&);
    void party(const Journal&,const Host*);
    void waiting(const Journal&);
    void dialogue(const Journal&,const Host*);
    void member(const Member&,const Recent&,int,int,int,bool,const Host*);
public:
    const Canvas& paint(const Journal&,const Host* host=nullptr);
};
} // namespace spira::ui
