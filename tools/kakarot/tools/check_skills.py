"""Generate an offline C++ test of the actual skill purchase logic using synthetic memory."""
from pathlib import Path
root=Path(__file__).resolve().parents[1]
kk=root/'native/kk'
def section(file,a,b):
    text=(kk/file).read_text()
    return text[text.index(a):text.index(b,text.index(a))]
source=r'''
#include <utility>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <array>
#include <map>
#include <algorithm>
#include <cstring>
#include <cassert>
#include <cstdio>
#include <chrono>
#include <functional>
using namespace std;
using U=uint64_t;
static std::string SkillRow(const std::string& id){return "MSG_"+id;}
namespace game {using U=uint64_t;}
'''+(kk/'kk_purse.inc').read_text() +section('kk_module.cpp','struct TreePurchase {','struct Recovery {')+section('kk_progress.inc','struct Node {','#include "kk_progress_gen.inc"')+r'''
struct Dependency {const char* parent;const char* child;int level;};
const Dependency successors[]={{"first","second",1},{"A_C002A_C_SKL001_LV02","A_C002A_C_SKL003_LV02",5}};
Node nodes[2];
string Text(int,int,int,char,const char*,const char*,string s){return s;}
string Msg(int,int,int,char,const char*,const char*,string s){return s;}
vector<unsigned char> bytes(400000);
U topMenu=0,openFlag=0,worldAt=1;
int writes,failAt;
bool rd(void*,U a,void* buf,size_t n){assert(a+n<=bytes.size());memcpy(buf,&bytes[a],n);return true;}
bool wr(void*,U a,const void* buf,size_t n){assert(a+n<=bytes.size());if(!n||n>64)return false;if(++writes==failAt)return false;memcpy(&bytes[a],buf,n);return true;}
template<class T>void put(U a,T v){memcpy(&bytes[a],&v,sizeof v);}
struct Host{const char* (*get_text)(void*,const char*)=[](void*,const char*){return "tree";};void* userdata=nullptr;decltype(&rd)read_memory=rd;decltype(&wr)write_memory=wr;} host;
struct Mem {
 Host* h=&host;
 static bool Heap(U a){return a&&a<bytes.size();}
 template<class T>bool Read(U a,T& v)const{return rd(nullptr,a,&v,sizeof v);}
 U P(U a)const{U v;Read(a,v);return v;}
 unsigned D(U a)const{unsigned v;Read(a,v);return v;}
 string ObjName(U a)const{return a==10?"ATSaveGame":a==71?"ATPlayerController":a==72?"SkillActivateSafetyInfoManager":"DT_SkillTree";}
} m;
string skill;
string Name(const Mem&,U k){return k==10?"A_C002A_C_SKL001_LV02":k==11?"A_C002A_C_SKL003_LV02":k==12?"C002A_C_SKL001":k==13?"C002A_C_SKL003":k==2?"first":k==3?"second":k==4?skill:k==20?"DLC_Story_08":k==21?"DLC_Story_07":"root";}
U I(Host*,const char* key){if(string(key)=="pc.top")return topMenu;if(string(key)=="@flag:cmd.open")return openFlag;if(string(key)=="ue.world")return worldAt;return string(key)=="fight.hero"?99:string(key)=="@flag:treePick"?1:string(key).find("ue.")==0;}
bool FieldReady(const Mem&,U){return true;}
vector<string> Names(const Mem& m,U addr){
 vector<string> result;
 for(unsigned i=0;i<m.D(addr+8);++i)result.push_back(Name(m,m.P(m.P(addr)+8*i)));
 return result;
}
namespace progress {}
namespace game {using Mem=::Mem;}
const char* attacks[]={"C001A_S_SKL001"};
bool FormNode(const Node&){return false;}
bool HasTree(int actor){return actor>=0&&actor<12;}
struct Instance{
 int ticks=0;
 struct {int pick=1;bool dirty=false;}touch;
 map<U,U> costs;
 TreeEquip equip;SkillRoom room;
 struct Game{struct Table{U ptr=5000;}treeTable;bool Alive(const Mem&,Table)const{return true;}} game;
 map<string,string> progressText;
 map<string,int> progressInts;
 struct {bool dirty=false;} community;
 TreePurchase purchase;
 struct {int story=0;} story;
 map<string,U> moveKey;
} s;
''' +(kk/'kk_plan.inc').read_text(encoding='utf-8').replace('#include "kk_room.inc"',(kk/'kk_room.inc').read_text())+'\n'+(kk/'kk_equip.inc').read_text()+r'''
// A fighter from a story sold separately pays with that story's own orbs, and only inside it.
void Separate(){
 const U save=40000,base=save+0x100+34*0x300,row=6000;skill="C001H_G_SKL001";
 Node n={34,0,0,"first","C001H_G_SKL001",2,10,{1,2,3,4,0,0},0,"title"};
 fill(bytes.begin(),bytes.end(),0);
 put(save+16,U(10));put(base+0x2c0,20u);
 put(base+0xf0,TreePurchase::List{8000,1,4});put(base+0x100,TreePurchase::List{9000,1,4});
 put(8000,U(2));put(9000,U(1));put(5048,U(5504));put(5056,1u);put(5504,U(2));put(5512,row);
 put(row+0x1c,U(4));put(row+0x24,2u);put(row+0x50,10u);put(row+0x28,U(1));put(row+0x84,U(20));
 int offsets[]={0x6c,0x68,0x70,0x74,0x78,0x7c};
 for(int i=0;i<6;++i){put(row+offsets[i],n.cost[i]);put(save+0x54+i*4,500u);put(save+0xe4+i*4,100u);}
 TreePurchase::Quote q;
 for(int story:{0,1,2,3,7}){s.story.story=story;assert(!QuoteSkill(s,m,save,n,q));}
 s.story.story=8;assert(QuoteSkill(s,m,save,n,q)&&q.purse==6);
 put(row+0x84,U(21));assert(!QuoteSkill(s,m,save,n,q));put(row+0x84,U(20));
 failAt=0;assert(QuoteSkill(s,m,save,n,q)&&CommitSkill(s,m,n,q));
 for(int i=0;i<6;++i)assert(m.D(save+0x54+i*4)==500&&m.D(save+0xe4+i*4)==unsigned(100-n.cost[i]));
 Node hero=n;hero.actor=0;assert(!QuoteSkill(s,m,save,hero,q));
 s.story.story=0;
 for(int a=0;a<7;++a)for(int b=0;b<a;++b)assert(BagAt(0,a)-BagAt(0,b)>=0x6c00u*unsigned(a-b));
 assert(OrbsAt(0,6)+0x18<=0x100&&ZeniAt(0,6)+4==OrbsAt(0,0));
 puts("Separate wallets of the stories verified.");
}
int main(){
 Separate();
 const U save=40000,base=save+256,row=6000;
 for(auto name:{"P_P01_SKL001","P_Z01_SKL001","C001A_S_SKL001"}){
  skill=name;
  Node n={0,0,0,"first",name,2,10,{1,2,3,4,5,6},0,"title"};
  fill(bytes.begin(),bytes.end(),0);
  put(save+16,U(10));put(base+0x2c0,20u);
  put(base+0xf0,TreePurchase::List{8000,2,4});put(base+0x100,TreePurchase::List{9000,1,4});
  put(8000,U(2));put(8008,U(3));put(9000,U(1));
  put(5048,U(5504));put(5056,1u);put(5504,U(2));put(5512,row);
  put(row+0x1c,U(4));put(row+0x24,2u);put(row+0x50,10u);put(row+0x28,U(1));
  int offsets[]={0x6c,0x68,0x70,0x74,0x78,0x7c};
  for(int i=0;i<6;++i){put(row+offsets[i],n.cost[i]);put(save+0x54+i*4,100u);}
  auto original=bytes;
  auto quote=[&](){TreePurchase::Quote q;return QuoteSkill(s,m,save,n,q);};
  assert(quote());
  if(skill=="C001A_S_SKL001"){
   nodes[0]=nodes[1]=n;nodes[1].id="root";nodes[1].level=1;nodes[1].cell=1;
   s.costs[4]=100;
   for(int mode:{0,1,2,3}){
    bytes=original;s.purchase={};s.equip={};s.purchase.lastPick=1;s.purchase.lastActor=0;
    assert(QuoteSkill(s,m,save,n,s.purchase.quote));
    auto act=[&](int cmd){s.equip.cmd=cmd;EquipTree(s,m,save,0,0);};
    act(0);assert(s.progressInts["kk.eCombo"]);act(8);act(2);assert(s.equip.open&&s.equip.slot==0);
    if(mode==0)act(7);
    if(mode==1)put(save+0x54,90u);
    if(mode==2)put(base+16,U(4));
    auto before=bytes;
    act(9);
    if(mode<3)assert(bytes==before);
    else {assert(m.P(base+8)==4&&m.D(base+0x108)==2&&m.D(save+0x54)==99);auto paid=bytes;act(9);assert(bytes==paid);}
   }
   bytes=original;s.purchase={};
   puts("Learn and equip, cancel, wallet change, slot change and repeat verified.");
  }
  put(row+0x28,U(9));assert(!quote());bytes=original;
  put(base+0xf8,1u);assert(quote());bytes=original;
  put(save+0x54,0u);assert(!quote());bytes=original;
  put(base+0x2c0,9u);assert(!quote());bytes=original;
  for(failAt=1;failAt<=6;++failAt){
   writes=0;TreePurchase::Quote q;assert(QuoteSkill(s,m,save,n,q));
   bool ok=CommitSkill(s,m,n,q);
   if(failAt<=5){assert(!ok);assert(bytes==original);assert(!s.purchase.blocked);}
   else{
    assert(ok);assert(m.P(9008)==2&&m.P(8000)==3&&m.D(base+0x108)==2&&m.D(base+0xf8)==1);
    for(int i=0;i<6;++i)assert(m.D(save+0x54+i*4)==99-i);
    assert(!quote());
   }
  }
  bytes=original;
  nodes[0]=n;nodes[1]=n;nodes[1].level=3;nodes[1].id="second";nodes[1].page=1;
  PathPlan path;path.visit(nodes[1],{"root"});
  assert(path.steps.size()==2&&path.steps[0]==nodes);
  put(5056,2u);put(5528,U(3));put(5536,U(6400));
  memcpy(&bytes[6400],&bytes[row],160);put(6400+0x24,3u);put(6400+0x28,U(2));
  auto start=bytes;
  auto show=[&](int cmd){s.purchase.command=cmd;Budget(s,m,save,nodes[1],path);};
  for(int test=0;test<=3;++test){
    bytes=start;writes=0;failAt=0;s.purchase={};show(0);
    assert(s.progressInts["kk.pathReady"]==2&&s.progressText["kk.left5"]=="88");
    if(test==0){put(save+0x54,1u);show(0);assert(!s.progressInts["kk.pathReady"]);show(4);assert(writes==0);}
    if(test==1){put(save+0x54,90u);show(4);assert(writes==0);}
    if(test==2){failAt=7;show(4);assert(s.purchase.result==2&&m.D(base+0x108)==2&&m.D(save+0x54)==99);}
    if(test==3){show(4);assert(s.purchase.result==3&&m.D(base+0x108)==3&&m.D(save+0x54)==98&&m.D(base+0xf8)==0);}
  }
  printf("%s checks passed\n",name);
 }
 // Level 6 Gohan, two learned parents, nine acquired skills. The child
 // is gated by this purchase, so it is missing from the open list.
 const U b=base+0x300,child=6400;
 fill(bytes.begin(),bytes.end(),0);s.purchase={};
 Node body={1,0,7,"A_C002A_C_SKL001_LV02","C002A_C_SKL001",2,5,{400,0,0,3,0,0},1,"Body Impact"};
 put(save+16,U(10));put(b+0x2c0,6u);put(save+0x54,444u);put(save+0x60,32u);
 put(b+0xf0,TreePurchase::List{8000,1,1});put(b+0x100,TreePurchase::List{9000,9,12});
 put(8000,U(10));for(int j=0;j<9;++j)put(9000+j*8,U(51+j));
 put(5048,U(5504));put(5056,2u);put(5504,U(10));put(5512,row);put(5528,U(11));put(5536,child);
 put(row+0x1c,U(12));put(row+0x24,2u);put(row+0x50,5u);put(row+0x28,U(51));put(row+0x30,U(52));
 put(row+0x6c,400u);put(row+0x74,3u);
 put(row+0x40,U(60));put(child+0x40,U(60));put(child+0x6c,400u);
 put(child+0x1c,U(13));put(child+0x24,2u);put(child+0x50,5u);put(child+0x28,U(10));
 auto initial=bytes;
 for(int i=1;i<=5;++i){
   bytes=initial;failAt=i;writes=0;TreePurchase::Quote q;
   assert(QuoteSkill(s,m,save,body,q));
   bool ok=CommitSkill(s,m,body,q);
   if(i<=4)assert(!ok&&bytes==initial);
   else assert(ok&&m.P(8000)==11&&m.P(9072)==10&&m.D(b+0x108)==10&&m.D(save+0x54)==44&&m.D(save+0x60)==29);
 }
 bytes=initial;put(row+0x28,U(7));{TreePurchase::Quote q;assert(!QuoteSkill(s,m,save,body,q));}
 // The next skill may wait for the story. That never blocks this purchase, and it is not listed early.
 for(auto off:{child+0x40,child+0x30,child+0x84}){
   bytes=initial;put(off,U(7));failAt=0;TreePurchase::Quote q;
   assert(QuoteSkill(s,m,save,body,q)&&CommitSkill(s,m,body,q));
   assert(m.D(b+0xf8)==0&&m.D(b+0x108)==10);
 }
 // A full learned list. 1: a skill list has room, 2: three-way trade, 3: nothing fits,
 // 4: the two idle engine lists, 5: only the small one.
 for(int mode:{1,2,3,4,5}){
   bytes=initial;s.purchase={};s.room={};failAt=0;worldAt=0;
   put(b+0x100,TreePurchase::List{9000,9,9});
   if(mode>=4)put(b+0x100,TreePurchase::List{9000,mode==4?3u:9u,mode==4?4u:9u});
   if(mode==4)put(b+0x108,4u);
   const U other=base+0xf0,third=base+0x100,keys=101000+0x450,scan=102000+0xc8;
   if(mode==1)put(other,TreePurchase::List{20000,3,24});
   if(mode==2){put(other,TreePurchase::List{20000,14,24});put(third,TreePurchase::List{22000,5,16});}
   if(mode==3)put(other,TreePurchase::List{20000,14,24});
   if(mode>=4){
     worldAt=100000;put(worldAt+0x170,U(100800));put(100800+0x38,U(100900));put(100900,U(100904));put(100904+0x30,U(101000));
     put(101000+16,U(71));put(keys,TreePurchase::List{24000,1,4});
     put(worldAt+0x128,U(103000));
     if(mode==4){put(103000+0x4d8,U(102000));put(102000+16,U(72));put(scan,TreePurchase::List{25000,7,24});}
   }
   for(int j=0;j<14;++j)put(20000+j*8,U(100+j));
   for(int j=0;j<5;++j)put(22000+j*8,U(200+j));
   for(int j=0;j<3;++j)put(24000+j*8,U(300+j));
   for(int j=0;j<21;++j)put(25000+j*4,unsigned(400+j));
   const unsigned count=m.D(b+0x108);
   auto full=bytes;
   if(mode!=3)for(int f=1;;++f){ // every interrupted trade is undone
     bytes=full;writes=0;failAt=f;
     if(EnsureRoom(s,m,save,1,1))break;
     assert(bytes==full&&!s.purchase.blocked&&f<40);
   }
   failAt=0;bytes=full;s.room={};
   bool room=EnsureRoom(s,m,save,1,1);
   assert(room==(mode!=3)&&(s.room.failed>0)==(mode==3));
   if(!room){assert(bytes==full);continue;}
   auto L=[&](U at,int j){return m.P(m.P(at)+8*j);};
   assert(m.D(b+0x10c)>count&&m.D(b+0x108)==count);
   for(unsigned j=0;j<count;++j)assert(L(b+0x100,j)==U(51+j));
   if(mode==1)for(int j=0;j<3;++j)assert(L(other,j)==U(100+j));
   if(mode==2){for(int j=0;j<14;++j)assert(L(other,j)==U(100+j));for(int j=0;j<5;++j)assert(L(third,j)==U(200+j));}
   if(mode>=4){assert(m.D(keys+8)==1&&m.D(keys+12)>=1);for(int j=0;j<3;++j)assert(L(keys,j)==U(300+j));}
   if(mode==4){assert(m.D(b+0x10c)==36&&m.P(keys)==9000&&m.P(scan)==24000&&m.D(scan+12)==8);for(int j=0;j<21;++j)assert(m.D(m.P(scan)+4*j)==unsigned(400+j));}
   if(mode==5)assert(m.D(b+0x10c)==12);
   if(mode!=4){TreePurchase::Quote q;assert(QuoteSkill(s,m,save,body,q)&&CommitSkill(s,m,body,q)&&m.D(b+0x108)==10&&L(b+0x100,9)==10);}
 }
 // Twenty open skills: the shifted list is longer than one host write.
 bytes=initial;worldAt=1;failAt=0;s.purchase={};s.room={};
 put(b+0xf0,TreePurchase::List{26000,20,24});for(int j=0;j<20;++j)put(26000+j*8,j==2?U(10):U(500+j));
 {TreePurchase::Quote q;assert(QuoteSkill(s,m,save,body,q)&&CommitSkill(s,m,body,q));
  assert(m.P(26000+16)==503&&m.P(26000+18*8)==519&&m.D(b+0x108)==10);}
 worldAt=1;
 puts("Story-gated next skill, full lists, trades and rollback verified.");
 puts("Body Impact level 2, successor, cost and rollback verified.");
}
'''
(root/'build/test_skills.cpp').write_text(source)

