#pragma once
#include "dsmod_module_abi.h"
#include <array>
#include <cstdint>
#include <vector>

namespace spira::icons {
// Top-down RGBA. Only the two clean portions of the collection's own
// artwork survive decoding. Nothing is written to the package or disk.
struct Photo {
    int width=0, height=0, center=0;
    std::vector<uint32_t> pixels;
    void resize(int w,int h){width=w;height=h;pixels.resize(w*h);}
    explicit operator bool()const{return !pixels.empty();}
};
using Covers=std::array<Photo,2>;
bool splash(const EdenDsmodHostApi&,Covers&);
// Opening logos use premultiplied RGBA for smooth resizing over a light sky.
bool title_art(const EdenDsmodHostApi&,bool sequel,Photo&);
}
