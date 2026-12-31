#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
#include "kk_areas.inc"
using V=std::vector<AreaQuest>;
int main(){
    for(size_t i=1;i<std::size(areaSteps);++i)assert(std::string(areaSteps[i-1].id)<areaSteps[i].id);
    auto over=[](const char* o,V a,V b,bool side=true){return AreaOver(o,side,true,a,b);};
    // Three areas of one quest: each goes with its own step.
    const char *a="Sub_Npc005_02_030_LightTower",*b="Sub_Npc005_02_090_LightTower",*c="Sub_Npc005_02_150_LightTower";
    V at4{{"Sub_Npc005_02",4}},at5{{"Sub_Npc005_02",5}},at13{{"Sub_Npc005_02",13}},at21{{"Sub_Npc005_02",21}},none{{"DLC_08_03001",15}};
    assert(!over(a,at4,at4)&&!over(b,at4,at4)&&!over(c,at4,at4));
    assert(over(a,at4,at5)&&!over(b,at4,at5)&&!over(c,at4,at5));
    assert(over(a,at13,at13)&&over(b,at13,at13)&&!over(c,at13,at13)&&over(c,at21,at21));
    assert(over(c,at21,none));
    // After a load, without a look before it.
    assert(AreaOver("Sub_Npc047_01_100_LightTower",true,false,{},{{"Sub_Npc047_01",17}}));
    // One small quest for each area: only the one that moved or ended.
    V kids{{"Sub_X_01",7},{"Sub_X_02",0},{"Sub_X_03",0}},two{{"Sub_X_01",7},{"Sub_X_03",0}},step{{"Sub_X_01",7},{"Sub_X_02",1},{"Sub_X_03",0}};
    assert(over("Sub_X_02_LightTower",kids,two)&&!over("Sub_X_03_LightTower",kids,two)&&!over("Sub_X_01_LightTower",kids,two));
    assert(over("Sub_X_02_LightTower",kids,step)&&!over("Sub_X_03_LightTower",kids,step));
    // Main quests, and markers without a quest in their name.
    assert(!over("C03_04005_020_LightTower",{{"C03_04005",0}},{{"C03_04005",0}},false)&&over("C03_04005_020_LightTower",{{"C03_04005",0}},{{"C03_04005",1}},false));
    assert(over("Marker_5",at4,at5)&&!over("Marker_5",at4,at5,false)&&!over("Marker_5",at4,at4)&&!over("Marker_5",at4,{{"Sub_Npc005_02",4},{"Sub_New",0}}));
    assert(!over("Sub_X_MapIcon_02",kids,two)&&!over("Sub_X_MapIcon_01",kids,step)&&over("Sub_X_MapIcon_01",kids,none));
    // Named after another quest than the one that runs (Collect parts from the space pod!): stays while that one's step does.
    V pod{{"C02_01002",9},{"Sub_A",1}},side{{"C02_01002",9},{"Sub_A",2}},done{{"C02_01002",10},{"Sub_A",2}};
    assert(!over("Sub_Npc004_03_MapIcon_01",pod,side,false)&&over("Sub_Npc004_03_MapIcon_01",side,done,false));
    // The fruits of Namek: three marked areas, fewer with every find. All gone with the last one, when the step is done.
    AreaSet fruit;V look{{"C02_06002",23},{"Sub_Cpl064_01_01",12}},talk{{"C02_06002",23},{"Sub_Cpl064_01_01",13}},more{{"C02_06002",24},{"Sub_Cpl064_01_01",12}};
    const std::string set=AreaSetName("Sub_Cpl064_01_MapIcon_02");assert(set=="Sub_Cpl064_01"&&AreaSetName("Marker_5").empty());
    assert(!AreaSetOver(fruit,set,false,look));                      // the markers come a little later
    assert(!AreaSetOver(fruit,set,true,look)&&!AreaSetOver(fruit,set,false,look)&&!AreaSetOver(fruit,set,false,more));
    assert(!AreaSetOver(fruit,set,true,talk)&&AreaSetOver(fruit,set,false,talk)&&AreaSetOver(fruit,set,false,none));
    puts("areas ok");
}
