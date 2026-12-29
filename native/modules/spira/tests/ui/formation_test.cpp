#include "ui/view.h"
#include <cassert>

using namespace spira;
using namespace spira::ui;

static void sequel_formation(View& view,int count){
    Frame f;
    f.game=Game::X2;
    f.mode=Mode::Field;
    f.chapter=1;
    f.count=count;
    f.party[0]={"Rikku","Thief",342,342,40,52,-1,true,8};
    f.party[1]={"Paine","Warrior",362,444,29,51,-1,true,9};
    f.party[2]={"Yuna","Songstress",0,99999,9999,9999,-1,true,99};
    Journal j;
    j.observe(f);
    j.act("tab",0);
    const auto field=view.paint(j).pixels;
    f.mode=Mode::Battle;
    j.observe(f);
    const auto& battle=view.paint(j).pixels;
    // The title changes. The entire formation, including portraits, roles,
    // levels, both gauges and the footer, stays put.
    assert(field!=battle);
    assert(std::equal(field.begin()+153*W,field.end(),battle.begin()+153*W));

    ++f.play_seconds;
    f.party[0].hp-=104;
    f.party[0].mp+=12;
    f.party[1].hp+=72;
    f.party[1].mp-=12;
    f.party[2].hp=99999;
    f.party[2].mp=0;
    j.observe(f);
    const auto changed=view.paint(j).pixels;
    for(int tick=0;tick<13;++tick)j.observe(f);
    const auto settled=view.paint(j).pixels;
    for(int row=0;row<count;++row){
        const int span=count==1?325:579;
        const int top=253+span*row/count,end=253+span*(row+1)/count;
        const int middle=(top+end)/2;
        int text[2]{},bar[2]{};
        for(int y=top;y<end;++y)for(int x=0;x<W;++x){
            const auto i=y*W+x;
            if(changed[i]==settled[i])continue;
            // Flashes cannot cover the labels, current values or limits.
            const int stat=y>=middle;
            const int baseline=middle+(stat?1:-1)*(count==3?41:53);
            if(y>=baseline+16){
                assert(y<baseline+29&&x>=548&&x<1155);
                ++bar[stat];
            }else{
                assert(y>=baseline-36&&y<baseline+10&&x>=623&&x<790);
                ++text[stat];
            }
        }
        assert(text[0]>100&&text[1]>100&&bar[0]>100&&bar[1]>100);
    }
    f.mode=Mode::Field;
    j.observe(f);
    const auto& returned=view.paint(j).pixels;
    assert(std::equal(settled.begin()+153*W,settled.end(),returned.begin()+153*W));
}

int main(){
    View view;
    Journal j;
    Frame f;
    f.game=Game::X;
    f.mode=Mode::Battle;
    f.count=3;
    f.party[0]={"Tidus",nullptr,99999,99999,999,999,83,true};
    f.party[1]={"Yuna",nullptr,123,456,30,40,0,true};
    f.party[2]={"Auron",nullptr,1,100,7,14,100,true};
    j.observe(f);
    EdenDsmodHostApi host{};
    host.get_i64=[](void*,const char*,int64_t)->int64_t{return 0;};
    host.read_romfs=[](void*,const char*,uint64_t,void*,size_t)->size_t{
        assert(false && "unmounted assets should not be requested");
        return 0;
    };
    const auto launcher=view.paint(Journal{},&host).pixels;
    for(auto game:{Game::X,Game::X2}){
        Journal waiting;
        waiting.set_program(game);
        waiting.act("tab",0);
        const auto& pixels=view.paint(waiting,&host).pixels;
        assert(pixels!=launcher);
        // Keep the space above the waiting text clear of the old bright crest.
        auto lettering=[&](int top,int bottom){
            for(int y=top;y<bottom;y++)for(int x=450;x<790;x++){
                const auto c=pixels[y*W+x];
                if((c&255)>170&&((c>>8)&255)>170&&((c>>16)&255)>170)return true;
            }
            return false;
        };
        assert(!lettering(210,340)&&lettering(350,420));
    }
    assert(view.paint(Journal{},&host).pixels==launcher);
    const auto original=view.paint(j,&host).pixels;
    assert(original==view.paint(j).pixels);
    // A change in one stat must not repaint the adjacent value or actor.
    for(int i=0;i<2;++i){
        Journal hit=j;
        auto next=f;
        if(i)next.party[0].mp=0;
        else next.party[0].hp=1;
        hit.observe(next);
        const auto& result=view.paint(hit).pixels;
        int changed=0;
        for(int y=0;y<H;++y)for(int x=0;x<W;++x){
            if(original[y*W+x]==result[y*W+x])continue;
            ++changed;
            assert(y>=253&&y<446);
            assert(x>=(i?860:530)&&x<(i?1197:860));
        }
        assert(changed>1000);
    }
    f.mode=Mode::Field;
    j.observe(f);
    assert(original!=view.paint(j).pixels);
    for(int count:{1,2,3})sequel_formation(view,count);
}
