#pragma once
#include "canvas.h"
#include "icons/menu.h"

namespace spira::ui::menu_labels {
using icons::MenuRect;
using icons::MenuSheet;

// Draw only fixed, non-story labels. The archive reader validates both the
// sheet's directory entry and its layout before any of these crops are used.
struct Label {
    MenuSheet sheet;
    MenuRect src;
    bool draw(Canvas& c,icons::Menu& menu,const EdenDsmodHostApi* host,int x,int y,int h)const{
        const int w=(src.w*h+src.h/2)/src.h;
        return menu.draw(host,sheet,src,c.pixels.data(),W,H,{x,y,w,h});
    }
};
inline constexpr Label stats[2][2]={
    {{MenuSheet::XWindow,{380,11,58,34}},{MenuSheet::XWindow,{507,11,62,33}}},
    {{MenuSheet::X2Battle2,{423,931,103,56}},{MenuSheet::X2Battle2,{549,931,106,56}}}
};
inline constexpr Label overdrive{MenuSheet::XBattle,{63,467,252,37}};
inline constexpr Label chapter{MenuSheet::X2MenuB,{712,651,190,48}};
inline constexpr Label gil{MenuSheet::X2Battle2,{767,868,82,55}};
inline constexpr Label level{MenuSheet::X2Battle2,{931,869,84,54}};
} // namespace spira::ui::menu_labels
