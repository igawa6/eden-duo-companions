"""Offline checks for the actual v1.23 field/battle transitions, with synthetic observations."""
from pathlib import Path
kk=Path("native/kk")
def chunk(name,a,b):
 s=(kk/name).read_text()
 i=s.index(a)
 return s[i:s.index(b,i)]
out=r"""
#include <string>
#include <vector>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <map>
#include <set>
using namespace std;
using U=uint64_t;
namespace game {using U=uint64_t;}
"""+(kk/'kk_purse.inc').read_text()+r"""
namespace progress {}
struct Instance {
 struct Ref{int index;U ptr;};
 struct { std::map<string,Ref> expTables;template<class M>bool Alive(const M&,const Ref&)const{return true;} } game;
"""+chunk('kk_module.cpp','    struct Recap {','    int swapFrom')+r"""
 struct { int go=0; } journal;
 struct { int story=0; } story;
};
string page;
struct Host {
 void* userdata=nullptr;
 const char* (*get_text)(void*,const char*)=[](void*,const char*){return page.c_str();};
 bool (*read_memory)(void*,U,void*,size_t)=nullptr;
}host;
U expNow=1000,supportNow=500;unsigned levelNow=3,orbsNow=0,itemsNow=0;map<string,int> num;map<string,string> txt;
int enemies=0,hp=100,nav=0,gauge=0,scene=0,after=0;U hero=11,area=123;
bool field=true;
string reward;
U I(Host*,string k){return k=="ue.world"?area:k=="fight.enemyVisibility"?gauge:k=="kk.scene"?scene:k=="kk.after"?after:k=="fight.hero"?hero:k=="fight.count"?enemies:0;}
double F(Host*,string){return hp;}
void PubI(Host*,string k,long long value){num[k]=int(value);if(k=="kk.nav")nav=int(value);}
void PubT(Host*,string k,string value){txt[k]=value;if(k=="kk.ve0")reward=value;}
string Msg(int,int,int,char,const char*,const char*,string s){return s;}
string BagArt(int n,int){return "i"+std::to_string(n);}
string Text(int,int,int,char,const char*,const char*,string s){return s;}
struct {int group,slot,id,icon;} bagItems[]={{0,1,11001,33}};
namespace game {
struct Mem {
 Host* h=&host;
 static bool Heap(U v){return v!=0;}
 // The save is at 100: record 0 leads, record 5 supports. A made-up list of EXP is at 9000: 500 for each level.
 template<class T>bool Read(U,T& v)const{memset(&v,0,sizeof v);return true;}
 bool Read(U at,U& v)const{v=at==100+0x100+5*0x300+0x2c8?supportNow:expNow;return true;}
 bool Read(U at,unsigned& v)const{v=at==100+0x100+0x2c0?levelNow:at==100+0x100+5*0x300+0x2c0?2:0;return true;}
 bool Read(U at,unsigned(&v)[6])const{for(auto& x:v)x=0;if(at==100+0x54)v[1]=orbsNow;return true;}
 bool Read(U at,unsigned(&v)[5][768])const{return false;}
 bool Read(U at,unsigned(&v)[768])const{memset(v,0,sizeof v);if(at==OrbsAt(0,0)*0+BagAt(100,0))v[3]=itemsNow;return true;}
 static unsigned D(U at){return at==8000+56?20:at>=7000&&at<8000?500:0;}
 static U P(U at){return at==8000+48?9000:0;}
};
}
using game::Mem;
bool FieldReady(const game::Mem&,U){return field;}
std::string FighterCode(const game::Mem&,U){return "001A";}
std::string Grouped(uint64_t n){return std::to_string(n);}
"""+(kk/'kk_recap.inc').read_text()+r"""
int main(){
 Instance s;game::Mem m;int ally=-1;
 host.read_memory=[](void*,U at,void* out,size_t n){auto* row=static_cast<U*>(out);for(size_t i=0;i<n/24;++i){row[3*i]=i;row[3*i+1]=7000+i;row[3*i+2]=0;}return at==9000;};
 s.game.expTables["ExpTable_Cpl001"]={1,8000};
 auto run=[&](string p,int wait=0){
  page=p;s.recap.since-=chrono::milliseconds(wait);
  num.clear();txt.clear();Recap(s,m,100,0,ally);return nav;
 };
 auto start=[&](){run("community");enemies=1;run("fight");enemies=0;run("live");};
 start();expNow+=240;
 assert(run("live",400)==7&&reward.find("+240")!=string::npos);
 assert(run("victory",6050)==6);
 start();assert(run("live",1000)==6);
 start();hp=0;expNow+=11;assert(run("live",440)!=7);hp=100;
 start();expNow+=22;run("fight",500);assert(!nav);
 run("live");field=false;assert(run("live",2600)!=7);field=true;
 start();expNow+=33;assert(run("live",400)==7);s.recap.dismiss=true;assert(run("victory")==6);
 // The page opens a few ticks after nav asks for it (1.23.0 to 1.26.1 gave up on the next tick).
 start();expNow+=44;assert(run("live",400)==7);assert(run("live",16)==7);assert(run("live",100)==7);
 assert(run("victory")==0);assert(run("victory",1000)==0);assert(run("victory",5200)==6);
 start();expNow+=55;assert(run("live",400)==7);assert(run("live",700)!=7);assert(run("live",16)!=7);
 // Pinning from Story asks for the Map tab until it is open, then lets go. A fight wins.
 run("live",5000);run("story");assert(!nav);
 s.journal.go=40;assert(run("story")==1);assert(run("story")==1);assert(run("live")==0);assert(!s.journal.go);assert(run("story")==0);
 s.journal.go=40;for(int i=0;i<40;++i)assert(run("story")==1);assert(run("story")==0);
 s.journal.go=40;enemies=1;assert(run("fight")==0);assert(!s.journal.go);enemies=0;
 // Level 3 runs from 1000 to 1500 EXP. Orbs and items come later than the EXP, in their own time.
 expNow=1100;levelNow=3;run("live",9000);start();expNow=1300;assert(run("live",400)==7);
 assert(num["kk.vTeam"]==0&&num["kk.vBar0"]==1&&num["kk.vo0"]==200&&num["kk.vb0"]==200&&num["kk.vRows"]==0&&num["kk.vUp"]==0);
 assert(txt["kk.vNext"]=="200 to Level 4"&&txt["kk.ve0"]=="+200 EXP"&&num["kk.vSec"]==6&&num["kk.vRing"]==24);
 orbsNow=70;itemsNow=2;for(int i=0;i<6;++i)run("victory",300);
 assert(num["kk.vRows"]==2&&txt["kk.wn0"]=="Red Orb"&&txt["kk.wq0"]=="+70"&&txt["kk.wn1"]=="Item_11001_Name"&&txt["kk.wq1"]=="+2"&&num["kk.vb0"]==600);
 for(int i=0;i<6;++i)run("victory",300);orbsNow=90;for(int i=0;i<6;++i)run("victory",16);assert(txt["kk.wq0"]=="+70");   // a find from the field
 assert(run("victory",5000)==6);
 // A level gained: the bar starts again. With a support: two bars, and the list as tiles.
 ally=5;orbsNow=itemsNow=0;run("live",9000);start();expNow=1600;supportNow=750;levelNow=4;assert(run("live",400)==7);
 assert(num["kk.vTeam"]==1&&num["kk.vUp"]==1&&num["kk.vUp0"]==1&&num["kk.vUp1"]==0&&num["kk.vo0"]==0&&txt["kk.vl0"]=="Level 4"&&txt["kk.vWas"]=="Level 3");
 run("victory",1600);assert(num["kk.vb0"]==200&&num["kk.vo1"]==0&&num["kk.vb1"]==500&&txt["kk.ve1"]=="+250 EXP");
 assert(run("victory",5000)==6);
 // A fight of the story: the count stays 0. The page stays up through the scene, another leader and another area.
 ally=-1;run("live",9000);levelNow=3;expNow=1100;run("live");gauge=3;run("fight");gauge=1;expNow=1300;run("live");assert(run("live",400)==7&&num["kk.vHold"]==1);
 run("victory",300);scene=1;hero=22;area=456;hp=0;assert(run("victory",2000)==0&&num["kk.vHold"]==1&&txt["kk.ve0"]=="+200 EXP");
 assert(run("victory",4000)==6&&num["kk.vHold"]==0);scene=0;hero=11;area=123;hp=100;gauge=0;
 // A scene follows: no Map before the page (kk.vHold stays 0 until it is open), names still filled in.
 run("live",9000);expNow=1300;run("live");gauge=3;run("fight");gauge=1;scene=after=1;expNow=1400;run("live");assert(run("live",400)>0);
 assert(num["kk.vHold"]==0);run("victory",100);assert(num["kk.vHold"]==1&&txt["kk.ve0"]=="+100 EXP");after=0;run("victory",7000);assert(num["kk.vHold"]==0);scene=0;gauge=0;run("live",9000);
 // EXP that does not belong to the list: no bar, no wrong promise.
 ally=-1;run("live",9000);start();expNow=99999;run("live",400);assert(num["kk.vBar0"]==0&&txt["kk.vNext"].empty());
 puts("Rewards, loss, new wave, transition, dismissal and prior tab verified.");
}
"""
Path("build/test_features.cpp").write_text(out)
