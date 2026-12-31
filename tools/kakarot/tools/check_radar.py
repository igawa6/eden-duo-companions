"""Generate a small native test with synthetic v1.70 widget references."""
from pathlib import Path
root=Path(__file__).resolve().parents[1]
kk=root/'native/kk'
story=(kk/'kk_story_screen.inc').read_text().split('void Instance::')[0]
source=r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
using namespace std;
constexpr int EDEN_DSMOD_CAP_WRITE_MEMORY=1;
namespace game {
using U=uint64_t;
struct Ref {int index; U ptr;};
map<U,U> cells;
struct Host {
 int capabilities=1;void* userdata=nullptr;
 bool (*write_memory)(void*,U,const uint8_t*,int)=[](void*,U addr,const uint8_t* v,int n){
   assert(n==1);cells[addr]=*v;return true;};
 U get_i64(void*,const char*,int){return 456;}
} host;
struct Mem{
 Host* h=&host;
 static bool Heap(U p){return p>0;}
 U P(U a)const{return cells[a];}
 unsigned D(U a)const{return unsigned(cells[a]);}
 bool Read(U a,uint8_t& v)const{v=D(a);return true;}
 string ObjName(U)const{return "";}
};
struct State{
 bool ok=true;U k_map=123;Ref map;
 bool Alive(const Mem&,Ref r)const{return r.ptr&&cells[r.ptr+12]==unsigned(r.index);}
};
}
''' + story + (kk/'kk_radar.inc').read_text()+r'''
int main(){
 using namespace game;
 assert(StoryId("")==0&&StoryId("DLC_Beerus")==1&&StoryId("DLC_Freezer")==2&&StoryId("DLC_Trunks")==3);
 for(int i=4;i<=8;++i)assert(StoryId("DLC_Story_0"+to_string(i))==i);
 assert(StoryId("DLC_BGM")==0);
 State g;Mem m; RadarVisibility radar;
 auto attach=[&](int id,U w,U s,int visible){
   g.map={id,w};cells[w+12]=id;cells[w+16]=g.k_map;
   cells[w+0xd8]=s;cells[w+0xe0]=s-16;cells[s-8]=1;
   cells[s+8]=s;cells[s+16]=s-16;cells[w+0x810]=456;
   cells[s+0x1a0]=visible;
 };
 auto tick=[&](bool on=true){radar.Update(g,m,on);};
 constexpr U a=5000+0x1a0,b=12000+0x1a0;
 attach(1,1000,5000,17);tick();assert(cells[a]==4);
 tick(false);assert(cells[a]==17);
 attach(2,8000,12000,25);tick();assert(cells[b]==4);
 cells[b]=1;tick();assert(cells[b]==4);tick(false);assert(cells[b]==1);
 tick();attach(1,1000,5000,17);tick();assert(cells[a]==4&&cells[b]==1);
 cells[a]=2;tick();tick(false);assert(cells[a]==2);
 cells[a]=17;cells[1000+0x810]=999;tick();assert(cells[a]==17);
 puts("Story IDs, map recreation, visibility reset, ownership and restoration passed.");
}
'''
(root/'build/test_radar.cpp').write_text(source)
