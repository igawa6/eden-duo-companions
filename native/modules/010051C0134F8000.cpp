// DRAGON BALL Z KAKAROT (v1.70) Thor companion: native module.
//
// Field community edits and reversible minimap visibility use bounded host writes.
//   * load_image: decodes art, the UI fonts and English text from the player's own game paks
//     (kk_assets.cpp), so the package ships no game art, fonts or text.
//   * sample / on_action: the Map tab. The map picture, the icons and the story markers are the
//     ones the game's own minimap holds (kk_game.inc); the player is the data points, read by the module since 0.9.8
//     (kk_points.inc; the shipped dualscreen/E99DFFA39354B606.json has none).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kk_assets.h"

#include <set>
#include <memory>
#include <algorithm>
#include <chrono>
#include <array>
#include <atomic>
#include <thread>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <mutex>
#include <random>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

namespace {

#define LAP(x)

constexpr char kBuild[] = "E99DFFA39354B6068F8E7C984C77BC8400000000000000000000000000000000";
constexpr uint64_t kTitle = 0x010051C0134F8000ull;

void Log(const EdenDsmodHostApi* host, uint32_t level, const std::string& msg) {
    if (host && host->log) host->log(host->userdata, level, ("KK: " + msg).c_str());
}

#include "kk_pages.inc"
#include "kk_points.inc"
#include "kk_game.inc"
#include "kk_areas.inc"
#include "kk_fog.inc"

// MapParam rows with a map picture (companion/field.py from MapParam numbers): row name, map key
// (the manifest's map area), field area number, name message row.
struct MapRow { const char* row; int key, field; const char* name; double lx, ly, rx, ry; };
constexpr MapRow kMaps[] = {
#include "kk_maps_gen.inc"
};
// MapParam landmarks: field area, world centre in cm, name message row.
struct Landmark { int area; double x, y; const char* name; };
constexpr Landmark kLandmarks[] = {
#include "kk_landmarks_gen.inc"
};

// EMapIcon (the game's enum) -> its picture, Micon<n>. One less than the type up to the player's marker,
// then the stories sold separately brought pictures in an order of their own.
int IconPicture(int t) {
    if(t<=30)return t-1;
    if(t>=37&&t<=47)return t+1;
    switch(t){
        case 48:return 40;case 58:return 17;case 59:case 60:case 61:case 62:return t-1;case 63:return 69;
        case 64:return 30;case 65:return 64;case 66:return 67;case 67:return 66;
        default:return t;
    }
}
// EMapIcon -> the game's own name for it.
const char* IconName(int t) {
    switch (t) {
        case 41: return "Minimap_Mapicon_DroneCommander";
        case 42: return "Minimap_Mapicon_Researcher";
        case 43: return "Minimap_Mapicon_Submarine";
        case 44: return "Minimap_Mapicon_GatheringSpot";
        case 45: return "Minimap_Mapicon_MedicalRoom";
        case 47: return "Minimap_Mapicon_Cpl003C";
        case 49: case 52: return "Minimap_Mapicon_Villains";
        case 50: return "Minimap_Mapicon_BigVillains";
        case 51: case 54: case 55: return "Minimap_Mapicon_FoodStall";
        case 53: return "Minimap_Mapicon_Flashback";
        case 56: return "Minimap_Mapicon_VillainMissions";
        case 59: return "Minimap_Mapicon_DLC6_ExtraEpisode";
        case 60: return "Minimap_Mapicon_FieldMemory_battle";
        case 61: return "minimap_Mapicon_FieldMemoriesInfo";
        case 62: return "Minimap_Mapicon_FastTravelPlatform";
        case 68: return "Minimap_Mapicon_VolcanrockTrader";
        case 69: return "Npc_ex1101";
        case 46: return "Minimap_Mapicon_StoryReplay";
        case 57: return "Minimap_Mapicon_ReturnToMain";
        case 58: return "Minimap_Mapicon_Restaurant";
        case 64: return "Minimap_Mapicon_Bonfire";
        case 65: return "Minimap_Mapicon_DLC7_FieldMemory";
        case 66: return "Minimap_Mapicon_DriveInn";
        case 67: return "Minimap_Mapicon_FloatingIsland";
        case 1: return "Minimap_Mapicon_FoodStuff";
        case 2: return "Minimap_Mapicon_Lunch";
        case 3: return "Minimap_Mapicon_Material";
        case 5: return "Minimap_Mapicon_Fishing";
        case 6: return "Minimap_Mapicon_Collecting";
        case 7: return "Minimap_Mapicon_Hunting";
        case 8: return "Minimap_Mapicon_Ore";
        case 10: return "Minimap_Mapicon_Infomation_Store";
        case 12: return "Minimap_Mapicon_MiniGame_Baseball";
        case 13: return "Minimap_Mapicon_MiniGame_Race";
        case 48: return "Minimap_Mapicon_ClearPlay";
        case 15: case 16: return "Minimap_Mapicon_Training";
        case 17: return "Minimap_Mapicon_Development";
        case 18: return "Minimap_Mapicon_Cooking";
        case 19: return "Minimap_Mapicon_Timemachine";
        case 24: return "Minimap_Mapicon_MainQuest";
        case 25: return "Minimap_Mapicon_Training_Room";
        case 26: return "Minimap_Mapicon_SubQuest";
        case 27: return "Minimap_Mapicon_Learning";
        case 28: return "Minimap_Mapicon_Dragon_Ball";
        case 30: case 31: case 34: case 35: return "Minimap_Mapicon_EvilEnemy";
        case 32: case 36: return "Minimap_Mapicon_EnemyBase";
        case 33: return "Minimap_Mapicon_FieldMemory";
        case 37: return "C_Minimap_Mapicon_CardGame";
        case 38: return "Minimap_Mapicon_Crowd";
        case 39: return "Minimap_Mapicon_CrowdTraining";
        case 40: return "Minimap_Mapicon_Freezer";
        default: return nullptr;
    }
}

// Marker slots, one index space for the map's marker groups (tap payload = slot).
constexpr int kFlag = 0, kPlaces = 1, kNumPlaces = 8, kIcons = 9, kNumIcons = 96, kQuests = kIcons + kNumIcons, kNumQuests = 4;
constexpr int kMedal = kQuests + kNumQuests, kSlots = kMedal+1;
constexpr int64_t kNone = -1;
// Legend groups (bit numbers): 1 your marker, 2 landmarks, 3 facilities, 4 story.
constexpr int kFilters = 18;                        // rows of the filter list (companion/field.py)
constexpr double kMapHeight = 936;                  // the map on the canvas
constexpr int kPinSizes[] = {48, 62, 78, 94};       // markers grow as you zoom in (groups pins, p1..p3 in companion/field.py)
enum Group { GFlag = 1, GPlace = 2, GIcon = 3, GQuest = 4 };

struct Slot {
    bool on = false;
    double x = 0, y = 0;  // world, cm (y grows south, as in the game)
    int group = 0;
    std::string icon, title, body;  // image keys and message rows
};

// Community boards: tap a spot or a member, look at the result, then confirm (kk_community.inc).
struct CommunityState {
    enum Mode {Idle,Spot,Pick,Card,Move,Replace,Remove,Link};
    struct Grid {int board=-1,grid[32]{};};
    struct Step {int id=0,spot=0,board=-1;};                       // board: he is on that one now
    struct Bond {int link=0,state=0,delta=0,net=0;std::vector<Step> plan;std::string foot;std::vector<int> mates,marks;};
    int board=-1,mode=Idle,back=Idle;
    int spot=-1,pick=0,first=0,who=0,home=-1,cur=0,lit=0;                  // lit: the spots of the link just made
    int bond=-1;                                                   // the link that is open (row of links[])
    std::vector<Step> plan;std::vector<Bond> bonds;game::U bondKey=0;
    int panel=0,bank=-1,request=0,layoutRequest=0;                 // layouts; request: 1 confirm, 3 undo
    Grid layouts[7][2]{},baseline{};
    std::vector<Grid> before,after;                                // the last change, for Undo
    int rose=0;                                                    // the rank the last change reached, 0 if it did not rise
    bool stats=false,blocked=false,ready=false;
    int hover=-1,dragged=0,drop=-1,dropId=0;
    int potential[160]{},best[160]{},worth[160][32]{};
    int ids[7][32]{},level[7]{},points[160]{};
    game::U widget=0,save=0;
    std::map<game::U,int> serial;
    std::vector<int> pool,order;
    bool dirty=true,bad=false;                                     // bad: the note is a refusal
    std::string note,noteKey;                                      // noteKey: a ready text image instead
    void hush(){note.clear();noteKey.clear();bad=false;}
    void say(const std::string& t,bool refusal=false){hush();note=t;bad=refusal;}
    void clear(){mode=back=Idle;spot=home=bond=-1;pick=who=cur=lit=0;plan.clear();panel=request=layoutRequest=0;bank=-1;stats=false;drop=-1;dropId=0;hush();dirty=true;}
    int count=0;                                                   // spots of the open board
    int at(int id)const{if(id>0&&board>=0)for(int t=0;t<count;++t)if(ids[board][t]==id)return t;return -1;}
    void open(int id){lit=0;mode=Card;who=id;home=at(id);spot=-1;pick=bond=0;bond=-1;plan.clear();}
    bool tapSpot(int j){
        if(j<0||j>=count)return false;
        const int id=ids[board][j];
        hush();lit=0;dirty=true;
        if(mode==Pick||mode==Move){
            if(!j){say("The leader always stays in this spot");return true;}
            if(mode==Move&&j==home){mode=Card;return true;}
            spot=j;return true;
        }
        if(mode==Link&&cur>=0&&cur<int(plan.size())){
            if(!j){say("The leader always stays in this spot");return true;}
            for(auto& p:plan)if(p.spot==j)p.spot=plan[size_t(cur)].spot;
            plan[size_t(cur)].spot=j;return true;
        }
        if((mode==Spot&&j==spot)||(mode==Card&&j==home)){clear();return true;}
        const bool replace=mode==Replace;
        clear();
        if(id){open(id);(void)replace;}
        else{mode=Spot;spot=j;}
        return true;
    }
    bool tapMember(int id){
        if(std::find(pool.begin(),pool.end(),id)==pool.end())return false;
        hush();lit=0;dirty=true;
        if(mode==Spot||mode==Replace){pick=id;return true;}
        if(mode!=Pick)first=id;                                    // the short list starts with the member you chose
        mode=Pick;pick=id;spot=best[id];return true;
    }
    bool select(int arg){
        if(board<0)return false;
        dirty=true;
        if(arg==-1){clear();return true;}
        if(arg==-2){                                               // the arrow: one step back
            hush();lit=0;
            if(mode==Link||mode==Move||mode==Replace||mode==Remove){open(who);return true;}
            if(mode==Card&&back==Pick&&home<0){const int id=who;clear();return tapMember(id);}
            clear();return true;
        }
        if(arg>=0&&arg<700)return arg/100==board&&!panel&&tapSpot(arg%100);
        if(arg==705){const bool view=!stats;clear();stats=view;return true;}
        if(arg==800){if(request)return false;request=1;return true;}
        if(mode==Card&&home>0&&arg>=801&&arg<=803){
            hush();lit=0;mode=arg==801?Move:arg==802?Replace:Remove;spot=arg==801?-1:home;pick=0;return true;
        }
        if(arg==804&&mode==Pick){back=Pick;const int id=pick;open(id);return true;}
        if(arg>=900&&arg<950&&mode==Card&&arg-900<int(bonds.size())){
            auto& b=bonds[size_t(arg-900)];
            hush();lit=0;mode=Link;bond=b.link;plan=b.plan;cur=0;return true;
        }
        if(arg>=950&&arg<960&&mode==Link){                          // a member of the open link: place him next
            for(auto& b:bonds)if(b.link==bond&&arg-950<int(b.mates.size()))
                for(size_t k=0;k<plan.size();++k)if(plan[k].id==b.mates[size_t(arg-950)]&&at(plan[k].id)!=plan[k].spot){hush();cur=int(k);return true;}
            return false;
        }
        return false;
    }
};
#include "kk_radar.inc"
#include "kk_worldmap.inc"
#include "kk_veil.inc"
#include "kk_shortcuts.inc"
// Only open a destination from the field. No input is sent inside the
// item list or skill tree. Never retry Select if the game doesn't respond.
struct OpenMenu {
    int goal=0,step=0,age=0,stable=0;
    bool finished=false,leaving=false,locked=false;  // locked: the story does not let the lineup change
    game::U world=0,actor=0,top=0;
    // Party changes run through the game's own picker. Never write actor pointers
    // or the saved lineup. Match every cursor transition before the next pulse.
    using U=game::U;
    U widget=0,rows=0;
    int count=0,cursor=0,previous=-1,slotCursor=0,choice=-1,command=0,routeGoal=0,redirect=-1,dragSource=0;
    U intended=0;
    bool join(int target,int index){
        if(step!=5||command||choice!=-1||target<0||target>2||index<1||index>12)return false;
        int j=rowIndex(index-1);
        if(j<0||!roster[j]||roster[j]==original[target])return false;
        if(target==goal-4){choice=j;command=16;}
        else{intended=roster[j];redirect=target;command=15;}
        return true;
    }
    std::array<U,13> roster{};
    std::array<unsigned,3> original{};
    static int portrait(unsigned id){
        switch(id){
          case 1:case 2:return 2;
          case 3:return 3;case 4:return 4;case 5:case 6:case 7:return 13;
          case 8:case 9:case 10:return 5;
          case 21:return 6;case 22:return 7;case 23:return 9;case 24:return 12;
          case 25:return 1;case 42:return 8;case 43:return 14;case 47:return 11;case 52:return 10;
          default:return 0;
        }
    }
    int option(int i)const{
        if(i<0||i>=count)return 0;
        unsigned id=unsigned(roster[i]);
        if(!id)return i==count-1&&roster[i]==(U(1)<<40)&&goal>4&&original[goal-4]?15:0;
        if(roster[i]>>32||original[goal-4]==id)return 0;
        if(goal==4&&id!=25&&id!=42&&id>10&&id<100)return 0;
        // As a support the leader would leave his own slot empty, and the game then keeps its menu open.
        if(goal>4&&id==original[0])return 0;
        return portrait(id)?portrait(id):id>=100?16:0;  // 16: from a story sold separately
    }
    int rowIndex(int visible)const{
        for(int i=0;i<count;++i)if(option(i)>0&&option(i)!=15&&visible--==0)return i;
        return -1;
    }
    bool select(int cmd){
        if(step!=5||command)return false;
        if(cmd>=1&&cmd<=12&&rowIndex(cmd-1)>=0)choice=rowIndex(cmd-1);
        else if(cmd==17&&option(count-1)==15)choice=count-1;
        else if(cmd==14)choice=-1;
        else if(cmd==15||(cmd==16&&choice>=0))command=cmd;
        else return false;
        return true;
    }
    int tick(const game::Mem& m,int request,bool party,game::U partyPtr) {
        const auto h=m.h;
        auto value=[&](const char* k){return h->get_i64(h->userdata,k,-1);};
        auto page=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
        auto w=game::U(value("ue.world")),who=game::U(value("ue.pawn"));
        auto menu=game::U(value("pc.top"));
        if(!request){*this={};return 0;}
        int source=request/10;request%=10;
        if(finished)return 0;
        auto stop=[&](){*this={};finished=true;return 0;};
        // A leader change replaces the pawn and briefly tears down the HUD.
        // Wait for the same main menu and the expected new leader before closing.
        if(step==8){
            if(!page||(std::strcmp(page,"lineup")&&!leaving)||request!=routeGoal||world!=w||++age>300||
               (menu&&menu!=top)||value("fight.count")>0)return stop();
            if(!menu||party||value("pc.topVis")!=3||!game::Mem::Heap(who)||
               game::U(value("fight.hero"))!=who||game::U(value("fight.world"))!=w||
               value("fight.enemyVisibility")!=1){stable=0;return 0;}
            uint8_t entry=0;
            if(m.ObjName(m.P(menu+16))!="Start_Top_C"||m.D(menu+0x4ec)!=1||
               !m.Read(menu+0x601,entry)||entry!=3){stable=0;return 0;}
            unsigned expected=goal==4&&command==16&&choice>=0?unsigned(roster[choice]):original[0];
            if(!expected||m.D(who+0x658)!=expected){stable=0;return 0;}
            if(++stable<72)return 0;
            stop();return 5;
        }
        // Another tab was opened while the game's party menu was up: finish what was confirmed, or cancel, and close it.
        if(page&&goal>=4&&std::strcmp(page,"lineup"))leaving=true;
        if(leaving&&step==5&&!command){command=15;choice=redirect=-1;}
        if(!page||request<1||request>6||(!leaving&&std::strcmp(page,request==1?"items":request==3?"tree":"lineup"))||
           !game::Mem::Heap(w)||!game::Mem::Heap(who)||game::U(value("fight.hero"))!=who||
           game::U(value("fight.world"))!=w||value("fight.count")!=0||value("fight.enemyVisibility")!=1)return stop();
        if(!goal){
            if(menu)return stop();
            if(request>=4){
                for(int i=0;i<3;++i){
                    U pawn=U(value(i==0?"fight.hero":i==1?"fight.ally0":"fight.ally1"));
                    if(game::Mem::Heap(pawn)&&pawn!=0&&(i==0||pawn!=who))original[i]=m.D(pawn+0x658);
                }
            }
            if(source){
                int t=request-4;
                if(t<0||t>=3||source<1||source>3||source==t+1||!original[source-1])return stop();
                if(source==1){
                    if(!original[t])return stop();
                    intended=original[t];goal=4;
                }else{intended=original[source-1];goal=request;}
            }else goal=request;
            world=w;actor=who;routeGoal=request;step=1;
            return 1; // Plus
        }
        if(routeGoal!=request||world!=w||actor!=who||++age>320)return stop();
        if(!menu)return top?stop():0;
        if(age<28)return 0; // allow the menu to finish constructing its cursor
        if(!game::Mem::Heap(menu)||(top&&top!=menu)||m.ObjName(m.P(menu+16))!="Start_Top_C")return stop();
        top=menu;
        if(goal>=4&&step>=3){
            const int target=goal-4;
            if(!party||!game::Mem::Heap(partyPtr)){
                if(widget)return stop();
                stable=0;return 0;
            }
            if(widget&&widget!=partyPtr)return stop();
            widget=partyPtr;
            unsigned slot,mode,row;
            if(!m.Read(widget+0x428,slot)||!m.Read(widget+0x4fc,mode)||
               !m.Read(widget+0x4dc,row)||slot>2||mode>1)return stop();
            auto advance=[&](int next,int button){step=next;age=stable=0;return button;};
            if(step==3){
                if(mode)return stop();
                if(int(slot)!=slotCursor){stable=0;return 0;}
                if(++stable<(slotCursor?18:46))return 0;
                // "Cannot Edit" on every fighter in the list: nothing can be chosen here. Close the menu again.
                if(!slotCursor){
                    std::array<U,13> list{};
                    const U at=m.P(widget+0x4e0);const int n=int(m.D(widget+0x4e8));
                    if(game::Mem::Heap(at)&&n>0&&n<=13&&h->read_memory(h->userdata,at,list.data(),n*8)){
                        int fighters=0,open=0;
                        for(int i=0;i<n;++i)if(unsigned(list[i])){++fighters;if(!(list[i]>>32))++open;}
                        if(fighters&&!open){locked=true;return advance(8,5);}
                    }
                }
                if(int(slot)>target){--slotCursor;return advance(3,6);}
                if(int(slot)<target){++slotCursor;return advance(3,2);}
                return advance(4,3);
            }
            if(int(slot)!=target)return stop();
            if(step==7||step==9){
                if(mode){stable=0;return 0;}
                if(++stable<32)return 0;
                if(step==9&&redirect>=0){
                    goal=4+redirect;redirect=-1;command=0;choice=-1;slotCursor=int(slot);
                    return advance(3,0);
                }
                return advance(8,5);
            }
            // While the player chooses on the bottom screen the hidden menu waits one step back, with no list open:
            // there a stray A only opens the list. In the list it would put the fighter under the cursor in the party.
            if(step==10){
                if(mode){stable=0;return 0;}
                if(++stable<15)return 0;
                return advance(5,0);
            }
            if(step==5){
                if(mode)return stop();
                age=0;
                if(command==15)return advance(9,0);
                if(command!=16)return 0;
                if(!option(choice))return stop();
                return advance(11,3);
            }
            if(!mode){
                if(step!=4&&step!=11)return stop();
                if(step==4&&age>150){locked=true;return advance(8,5);}  // this slot does not open
                stable=0;return 0;
            }
            if(step==11){
                if(++stable<30)return 0;
                rows=m.P(widget+0x4e0);cursor=int(row);
                return advance(6,0);
            }
            if(step==4){
                if(++stable<30)return 0;
                rows=m.P(widget+0x4e0);count=int(m.D(widget+0x4e8));
                if(!game::Mem::Heap(rows)||count<1||count>13||int(row)>=count||
                   !h->read_memory(h->userdata,rows,roster.data(),count*8))return stop();
                cursor=int(row);
                if(intended){
                    int found=-1;
                    for(int j=0;j<count;++j)if(option(j)&&roster[j]==intended)found=found==-1?j:-2;
                    command=found>=0?16:15;choice=found>=0?found:-1;intended=0;
                    return found>=0?advance(6,0):advance(9,5);
                }
                return advance(10,5);
            }
            std::array<U,13> live{};
            if(m.P(widget+0x4e0)!=rows||int(m.D(widget+0x4e8))!=count||
               !h->read_memory(h->userdata,rows,live.data(),count*8)||live!=roster)return stop();
            if(step!=6||!option(choice))return stop();
            if(int(row)!=cursor){
                if(int(row)!=previous)return stop();
                stable=0;return 0;
            }
            if(++stable<8)return 0;
            if(cursor==choice)return advance(7,3);
            // The list wraps round: go the short way.
            previous=cursor;
            const bool down=(choice-cursor+count)%count<=count/2;
            cursor=(cursor+(down?1:count-1))%count;
            return advance(6,down?2:6);
        }
        if(step==3){
            if(goal!=3)return stop();
            if(!party){stable=0;return 0;}
            if(++stable<44)return 0;
            stop();return 4; // X from the Party screen only
        }
        if(value("pc.topVis")!=3){stable=0;return 0;}
        auto cursor=m.D(menu+0x4ec);
        uint8_t entry=0;
        if(!m.Read(menu+0x601,entry))return stop();
        if(step==2&&cursor==0)return 0;
                if(cursor!=unsigned(step-1)||entry!=step+1){if(!stable&&age<130&&cursor==unsigned(step-1))return 0;return stop();}
        if(++stable<(step==1?40:28))return 0;
        stable=0;
        if(step==1&&goal!=1){step=2;return 2;} // Items -> Party
        step=3;return 3; // Enter validated Items or Party
    }
};
struct QuickPalette {
    using U=game::U;
    struct Choice { U id; int source; std::string label; };
    U base=0,owner=0,world=0,table=0;
    int statusTicks=0;
    int slot=0,page=0,selected=-1,request=0;
    std::array<U,8> before{};
    std::vector<Choice> choices;
    std::string status;
    bool tap(int cmd){
        if(!base||request||cmd<1||cmd>11)return false;
        request=cmd;return true;
    }
};
struct TouchTree {
    struct View {
        int pick=0;
        bool fit=false;
        double x=0,y=0,span=550,oldX=0,oldY=0,oldSpan=550;
        double lastX=0,lastY=0,lastSpan=0;
    } views[40];
    game::U save=0;
    int actor=-1,command=0,pick=0,reset=0,first=0,list=0,role=-1;
    // What the map shows now. A new view waits for cmd.wake, so its pan resets on the same tick.
    int shownActor=-1,wait=0;
    double shownX=0,shownY=0,shownSpan=0;
    bool roster=false,active=false,dirty=true;
    int64_t seq=-1;
    struct Badge {int state=1,icon=0;};
    std::map<int,Badge> badges;
    std::vector<int> ready;
    int targets[4]{};
};
struct TreePurchase {
    int stages[25]{},stagePage=-1,stageActor=-1;
    game::U stageSave=0;
    using U=game::U;
    struct List {U data;uint32_t count,capacity;};
    struct Quote {
        U world=0,pawn=0,save=0,base=0,key=0;
        List open{},learned{};
        std::vector<U> options,owned;
        std::array<uint32_t,6> wallet{};
        int purse=0;
        unsigned level=0;
        bool operator==(const Quote& q)const{
            return world==q.world&&pawn==q.pawn&&save==q.save&&base==q.base&&key==q.key&&
                owned==q.owned&&wallet==q.wallet&&purse==q.purse&&level==q.level;
        }
    } quote;
    std::vector<Quote> plan; int goal=0,result=0;
    int command=0,lastPick=-1,lastActor=-1; U lastSave=0;
    int feedback=0,feedbackPick=-1,feedbackActor=-1;
    U feedbackSave=0;
    bool success=false,reviewing=false,blocked=false;
};
#include "kk_alerts.inc"
#include "kk_press.inc"
#include "kk_motion.inc"
struct TreeEquip {
    int outcome=0,age=0;               // of the last equip, for the touch feedback
    game::U base=0,owner=0,world=0,key=0;
    std::array<game::U,4> slots{};
    int pick=-1,cmd=0,slot=-1;
    bool open=false,buy=false;
    TreePurchase::Quote quote;
};
// Counts down the note after a purchase found no room in the game's lists.
struct SkillRoom {int failed=0;};
struct Recovery {
    using U=game::U;
    struct Snapshot {
        U world=0,pawn=0,save=0,life=0,display=0,status=0;
        unsigned hp=0,maximum=0,bonus=0;
        int who=0,purse=0,slot=0;unsigned count=0;  // whose bag, which item in it, how many
        bool operator==(const Snapshot& o)const{
            return world==o.world&&pawn==o.pawn&&who==o.who&&save==o.save&&life==o.life&&display==o.display&&
                status==o.status&&hp==o.hp&&maximum==o.maximum&&bonus==o.bonus&&purse==o.purse&&slot==o.slot&&count==o.count;
        }
    } quote;

    int command=0,selected=0,notice=0,slot=0;
    std::string feedback;
    bool blocked=false;
};
#include "kk_atlas.h"
#include "kk_purse.inc"
struct Instance {
    atlas::State atlas;
    atlas::Frame atFrame;
    unsigned atSerial=0;std::atomic<unsigned> atShown{0};   // last World Map picture asked for, and drawn
    game::U medalSave=0;
    fog::State fog;                                                // the covered parts of the DAIMA maps
    Turns turns;
    int pinSize = 0;                                               // which of kPinSizes the zoom asks for
    std::array<int8_t,kSlots> pinAt{};                             // where each marker was drawn last
    struct Recap {
        game::U world=0,save=0,exp=0;
        unsigned cash=0;
        int actor=-1,tab=1;
        bool valid=false,active=false,engaged=false,fused=false,show=false,opened=false,dismiss=false,pending=false;int kind=0;
        std::chrono::steady_clock::time_point since{};
        // What a win brought: a name (a text row of the game when row is set), an icon and the amount.
        struct Row { std::string word,row;int icon;game::U amount;std::chrono::steady_clock::time_point at; };
        std::vector<Row> rows;
        std::vector<unsigned> bag;
        unsigned orbs[6]{};int more=0,read=0;
        game::U hero=0;bool held=false;std::string face[3],nick[3];   // the picture is taken once: the story can change leaders
        // The leader and the supports, as they were when the fight began.
        struct Fighter { int slot=-1;game::U exp=0,now=0,from=0,to=0;unsigned level=0,after=0;std::string code;int old=0,full=0;bool bar=false; } team[3];
    } recap;
    double cooldown[2]{};
    int formGlow[4]{};
    game::U blockedForm[4]{};
    int swapFrom=0,swapTo=0;
    int teamTicks=0;                                // how long the Z Combo prompt has been drawn
    game::U lastTarget=0;
    double hpTrail=0;
    int lineRequest=0,lineAge=0,targetPulse=0,readyTicks[4]{};
    bool kiLow[4]{};
    int itemId[4]{},lastQty[4]{},flash[4]{},itemWait[4]{};
    struct Journal {
        game::U save=0;
        std::string id,caption,shown,amount;
        int seen=0,phase=0,source=0,request=0;
        bool sub=false,toggle=false;
        std::string pick;int pickMode=-1,choose=-1;   // quest shown on Story, from the list on its left
        int go=0;  // ticks left to open the Map tab after pinning or tracking from Story
    } journal;
    bool focusing=false,storyJump=false,focusedLast=false;
    bool listFold=false;   // the quest list on the Map tab is rolled up
    int pulses=0;
    struct {
        int command=0,set=0,age=0;
        bool drop=false,blocked=false;   // drop: a tap empties the slot
    } bagEdit;
    Shortcuts shortcuts;
    bool fastOpen=false;game::U fastWorld=0;
    int idle=0,rest=0,faults=0;   // ticks without Sample, ticks to wait after an error
    int bagGroup=-1,bagPick=0,bagHave=0;
    // Items tab: what the bag is good for (kk_cookbook.inc).
    struct Cook {
        int tab=0,view=0,part=0,lead=0,pin=0,area=0,lack=0,rows=0;   // view: 1 = what can be cooked
        bool shown=false,keep=false,fold=false,fresh=true,go=false,ok[5]{};
        std::vector<int> targets;            // marker kinds the big button looks for
        std::array<int,80> near{};           // yards to the nearest marker of each kind, -1 none here
        std::map<std::string,std::string> text;
        Cook(){near.fill(-1);}
    } cook;
    bool bagDirty=true;
    std::map<std::string,std::string> questText;   // list on the Story page, published only there
    std::map<std::string,int> questNumbers;
    std::map<std::string,std::string> bagText;
    std::map<std::string,int> bagNumbers;
    Recovery recovery;
    TreeEquip equip;
    SkillRoom room;
    std::string face[3];
    unsigned faceId[3]{};
    Alerts alerts;
    Press press;
    Motion motion;
    double foeHealth=-1;   // of the locked enemy, straight from its status, see FoeHealth
    game::U sparking=0;std::string sparkId;   // current transformation of the leader
    std::map<unsigned,std::string> rosterFace;  // from the game's party screen while it is open
    std::string foeFace,foeName;
    int introTicks=0,introTail=0,lastCmd=0;double tapKi=0;  // see kk.intro and kk.took
    game::U foe=0;
    TouchTree touch;
    TreePurchase purchase;
    OpenMenu route;
    int partyNotice=0;
    MenuVeil veil;
    QuickPalette quick;
    std::map<game::U,game::U> passives;
    std::map<std::string,std::string> passiveTitles;
    int64_t menuTop=0;int menuShown=0;
    int awayTicks=1000,waitBalls[7]{0,1,2,3,4,5,6};  // the balls on the waiting screen
    int loadTicks=0;                                // with a player already there, see kk.loading
    struct Fighter {game::U actor=0,save=0;unsigned type=0,at=0;int slot=-1;} fighter[3];
    std::map<unsigned,std::string> typeCode;        // type number -> "001H", from fighters met so far
    std::map<std::string,int> role; game::U roleRows=0; unsigned roleNext=0; bool roleDone=false;   // see Roles
    std::map<std::string,std::string> fighterName;  // "001H" -> "Goku"
    std::map<std::string,game::U> moveKey;          // "C001H_G_SKL001" -> its row in the skill table
    std::map<game::U,std::string> skillId;          // FName -> "C001H_G_SKL008_2"
    std::map<game::U,std::string> skillRow;         // skill -> text row with the name, "-" without one
    game::U passiveRows=0;
    game::U formsBase=0;
    bool learnedForm=false;
    struct StoryScreen {
        int story=0;
        bool loading=false;int arriving=0;     // a load is over, but the player has no control yet
        bool armed=false,soft=false;int quiet=0;float height=0;       // the player walked, then lost control with nothing else open
        bool holding=false;int talk=0,free=0,lost=0;  // a scene runs until the player has control again
        bool after=false;int fought=0,before=0;         // a fight of the story is over and its scene has yet to start; before: from a scene into a fight
        // Who gets the buttons: the controller's own list of named inputs, each with an on/off byte.
        struct Inputs { game::U pc=0,move=0,field=0,talk=0,event=0,demo=0,menu=0,common=0,fade=0;std::vector<game::U> own;std::vector<std::pair<std::string,game::U>> all;int age=0; } in;   // own: menus, minigames, windows
        int paused=0,pausing=0,prompt=0;                // 1 a fight is paused, 2 the game's menu is open
        bool cinematic=false,encounter=false;  // encounter: the camera flies to the enemies
        void Update(const game::Mem&,const game::State&,game::U,int);
    } story;
    RadarVisibility radar,questHud{true},notice{true,"CompZ_Navi_C"};
    game::Ref objectiveRef{-1,0};
    std::string objective;
    EdenDsmodHostApi sampleHost{};
    Pages pages;
    kkpoints::Reader points;        // the data points (kk_points.inc), published first every tick
    CommunityState community;
    std::map<std::string,std::string> progressText;
    std::map<std::string,int> progressInts; std::string progressPage;
    game::U skillRows=0; unsigned skillCount=0; std::vector<game::U> skillImage,passiveImage;  // the tables as last read, see Costs
    unsigned skillAt=0,passiveAt=0; game::U skillWorld=0;
    std::map<game::U,game::U> costs;
    std::mutex mu;                  // guards lib (load_image runs on the asset worker)
    kk::Library lib;
    bool opened = false;
    EdenDsmodHostApi host{};        // copy for the worker's reads

    // Page state, tick thread only.
    game::State game;
    unsigned ticks = 0, menuSearch = 0, mapSearch = 0;
    game::U currentWorld = 0;
    std::vector<game::Search> ranges,retired;
    std::vector<AreaQuest> areaQuests;              // the running quests when the search areas were last looked at
    std::map<game::U,std::string> questNames;
    std::map<std::string,AreaSet> areaSets;
    int lastHeading=-1;
    // The player arrow is one picture per 5 degrees. The host draws nothing for a map marker
    // while its picture decodes, so an arrow that is already loaded stays underneath (kk.me0)
    // until the current one (kk.me1) has been drawn. warmed counts headings loaded in advance.
    std::array<std::atomic<unsigned>,72> arrowLoads{};
    std::array<unsigned,72> arrowSeen{},arrowAt{};
    int arrowUnder=-1,arrowNow=-1,warmed=0;
    unsigned arrowSince=0,arrowTick=0;
    int scale=0,focusScale=0,lastZoomCmd=0;
    int worldStep=0,worldWait=0;
    DirectWorldMap direct;
    game::U travelWorld=0,travelField=0;
    bool destinations=false;
    std::vector<game::Icon> icons;
    std::vector<game::Quest> quests;
    std::vector<game::Mark> marks;
    std::string map_row;
    int area = -1, map = -1;
    bool placing = false;
    bool has_flag = false;
    int flag_map = -1;
    double flag_x = 0, flag_y = 0;
    int64_t selected = kNone, tracked = kNone;
    game::U visitSave=0;
    int64_t tap_seq = -2;
    bool key_open = false;
    int sheet=0;
    // The filters list the kinds of markers this area really has, by their name in the game.
    struct Kind { std::string key, icon; int order=0, total=0, seen=0; };
    std::vector<Kind> kinds;
    std::set<std::string> off;                 // switched off, in every area
    std::string only;                          // the one kind the visits list picked
    struct Location {double x,y;int type;};
    Location pick{},track{},savedTrack{};
    bool hunting=false,hadTrack=false,offerBall=false;
    unsigned balls=128,lastBalls=128;
    int huntScale=0;
    void endHunt(){
        if(!hunting)return;
        hunting=false;offerBall=false;selected=kNone;scale=huntScale;
        track=savedTrack;tracked=hadTrack?0:kNone;
    }
    std::array<Location,kSlots> shown{};
    std::map<int,std::vector<Location>> visited;
    bool unvisited=false;
    std::string toast;
    int toast_ticks = 0;
    int grace = 0;
    double good_x = 0, good_y = 0, good_yaw = 0;
    unsigned probe_ticks = 0;

    void CopyHost(const EdenDsmodHostApi* h) {
        std::memset(static_cast<void*>(&host), 0, sizeof host);
        const size_t n = h->struct_size < sizeof host ? h->struct_size : sizeof host;
        std::memcpy(static_cast<void*>(&host), h, n);
    }
    void EnsureOpen() {
        if (opened) return;
        opened = true;
        const EdenDsmodHostApi* h = &host;
        kk::Reader read = [h](const std::string& path, uint64_t off, void* out, size_t n) -> size_t {
            if (!h->read_romfs) return 0;
            return h->read_romfs(h->userdata, ("romfs:" + path).c_str(), off, out, n);
        };
        std::string log;
        const int n = lib.Open(read, &log);
        Log(&host, n ? EDEN_DSMOD_LOG_INFO : EDEN_DSMOD_LOG_WARNING, std::to_string(n) + " paks\n" + log);
    }
};


EdenDsmodBool SupportsBuild(const char* build) {
    return build && std::strcmp(build, kBuild) == 0 ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;   // all 32 bytes
}

void* Create(const EdenDsmodHostApi* host, const char*) {
    if (!host || host->abi_version != EDEN_DSMOD_MODULE_ABI_VERSION || host->abi_hash != EDEN_DSMOD_MODULE_ABI_HASH) return nullptr;
    char id[65]{};
    for (size_t i = 0; i < 32; ++i) std::snprintf(id + 2 * i, 3, "%02X", unsigned(host->build_id[i]));
    if (!SupportsBuild(id)) return nullptr;
    try {
        auto inst = std::make_unique<Instance>();
        inst->CopyHost(host);
        inst->sampleHost=inst->host;
        Log(host, EDEN_DSMOD_LOG_INFO, "module ready");
        return inst.release();
    } catch (...) {
        return nullptr;
    }
}

// Everything of the game's own screen that the companion hides comes back: at the end, after an error
// in here, and while the second screen is gone (Sample does not run then, Tick does).
void Uncover(Instance& s){
    const game::Mem mem{&s.sampleHost,s.sampleHost.main_base};
    if(s.radar.slate)s.radar.Update(s.game,mem,false);
    if(s.questHud.slate)s.questHud.Update(s.game,mem,false);
    if(s.notice.slate)s.notice.Update(s.game,mem,false);
    s.veil.Off(mem);
    s.direct.Restore(mem);
}
void Destroy(void* p) {
    auto* s=static_cast<Instance*>(p);
    if(!s)return;
    try{Uncover(*s);}catch(...){}
    delete s;
}

double F(const EdenDsmodHostApi* h, const char* name, double def = NAN) {
    return h->get_f64 ? h->get_f64(h->userdata, name, def) : def;
}
int64_t I(const EdenDsmodHostApi* h, const char* name) { return h->get_i64 ? h->get_i64(h->userdata, name, -1) : -1; }
// The enemy gauge of a new area counts as shown until the first fight there, with nobody in it.
bool NoFoe(const EdenDsmodHostApi* h){
    const auto shown=I(h,"fight.enemyVisibility");
    return shown==1||(shown==3&&I(h,"fight.count")==0&&I(h,"fight.target")==0&&F(h,"fight.enemyMax")==0);
}
std::string LastObjective(const game::Mem& m,game::U save,int story);   // kk_objective.inc
bool HasPalette(Instance& s,const game::Mem& m,game::U records,int record);   // kk_quick.inc
// The fighter whose pages are shown: 0 the leader, 1 and 2 the supports. The choice outlives the support it
// was made for (a new part of the story, an intermission), and then the leader counts, as pc.choice in party.py does.
int Chosen(const EdenDsmodHostApi* h){
    const int w=int(I(h,"@flag:fighter"));
    if(w!=1&&w!=2)return 0;
    const auto ally=I(h,w==1?"fight.ally0":"fight.ally1");
    return ally>0&&ally!=I(h,"fight.hero")?w:0;
}
void PubI(const EdenDsmodHostApi* h, const std::string& n, int64_t v) { h->publish_i64(h->userdata, n.c_str(), v); }
void PubF(const EdenDsmodHostApi* h, const std::string& n, double v) { h->publish_f64(h->userdata, n.c_str(), v); }
void PubT(const EdenDsmodHostApi* h, const std::string& n, const std::string& v) { h->publish_text(h->userdata, n.c_str(), v.c_str()); }

// Text keys for the module's game-font renderer (kk_assets.cpp RenderText).
std::string Text(int w, int h, int px, char align, const char* fill, const char* fx, const std::string& s) {
    char b[96];
    std::snprintf(b, sizeof b, "module:kk:t:%d:%d:%d:%c:%s:%s:", w, h, px, align, fill, fx);
    return b + s;
}
std::string Msg(int w, int h, int px, char align, const char* fill, const char* fx, const std::string& id) {
    char b[96];
    std::snprintf(b, sizeof b, "module:kk:s:%d:%d:%d:%c:%s:%s:", w, h, px, align, fill, fx);
    return b + id;
}
std::string MiconKey(int n, int size) {
    char b[48];
    std::snprintf(b, sizeof b, "module:kk:x:Micon%02d:=%d,%d", n, size, size);
    return b;
}

// The player's field area from the declarative points (live.py): the world's FName must read
// "AreaNN_P" and the controlled pawn's collision root must be the one the points followed.
int AreaFromPoints(const EdenDsmodHostApi* h) {
    if (I(h, "ue.prefix") != 0x61657241 || I(h, "ue.suffix") != 0x505F) return -1;  // "Area", "_P"
    if (I(h, "ue.pawn") <= 0 || I(h, "ue.pawn") != I(h, "ue.character") || I(h, "ue.players") != 1) return -1;
    if (I(h, "ue.root") <= 0 || I(h, "ue.root") != I(h, "ue.capsule") || I(h, "ue.owner") != I(h, "ue.pawn")) return -1;
    const int64_t t = I(h, "ue.tens"), o = I(h, "ue.ones");
    if (t < '0' || t > '9' || o < '0' || o > '9') return -1;
    for (const char* a : {"ue.x", "ue.y", "ue.z"}) {
        const double v = F(h, a);
        if (!std::isfinite(v) || std::fabs(v) >= 1600000) return -1;
    }
    return int(t - '0') * 10 + int(o - '0');
}

// The map to show: the game's own minimap row when it belongs to the player's field area,
// otherwise the field area's own map.
// A story sold separately can have its own picture for an area ("Area03_P_DLC5").
int PickMap(const std::string& row, int area, int story) {
    auto same = [](const std::string& a, const char* b) {
        size_t i = 0;
        for (; i < a.size() && b[i]; ++i)
            if (std::tolower(uint8_t(a[i])) != std::tolower(uint8_t(b[i]))) return false;
        return i == a.size() && !b[i];
    };
    char field[32];
    std::snprintf(field, sizeof field, "Area%02d_P", area);
    const std::string own = story > 0 ? "_DLC" + std::to_string(story) : "";
    for (const auto& key : {row.empty() ? row : row + own, row, field + own, std::string(field)})
        for (const auto& m : kMaps)
            // A name's spelling is the one the game happened to load first: "Area0201" or "area0201".
            if (!key.empty() && m.field == area && same(key, m.row)) return int(&m - kMaps);
    // The game keeps some pictures under the story's number only.
    for (const auto& m : kMaps)
        if (m.field == area && std::strncmp(m.row, field, 8) == 0) return int(&m - kMaps);
    return -1;
}

#include "kk_balls.inc"
#include "kk_look.inc"
#include "kk_progress.inc"
#include "kk_palette.inc"
#include "kk_objective.inc"
#include "kk_story_screen.inc"
#include "kk_atlas.inc"
#include "kk_tree_draw.inc"

// Last in every sample, whichever way it returns: it needs the result of a purchase.
void PressSample(Instance& s,const EdenDsmodHostApi* h){
    static const auto zero=std::chrono::steady_clock::now();
    double now=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-zero).count();
    auto& buy=s.purchase;
    s.press.step(h->get_text?h->get_text(h->userdata,"__page"):nullptr,now,[&](int id,double& x,double& y){
        auto k=std::to_string(id);
        if(I(h,("@view_touch_down:b"+k).c_str())!=1)return false;
        x=F(h,("@view_touch_x:b"+k).c_str());y=F(h,("@view_touch_y:b"+k).c_str());return true;
    },[&](const std::string& k,int v){PubI(h,k,v);},buy.command||s.equip.cmd?0:buy.feedback?(buy.success?1:2):0,s.equip.cmd?0:s.equip.outcome);
    if(s.equip.age>0&&!--s.equip.age)s.equip.outcome=0;
    // Everything this sample published can be read back here.
    auto text=[&](const char* k){auto p=h->get_text?h->get_text(h->userdata,k):nullptr;return std::string(p?p:"");};
    auto yes=[&](const char* k){return I(h,k)>0;};
    const std::string page=text("__page");
    Motion::Input in;in.page=page.c_str();
    const bool map=page=="live",tree=page=="tree";
    in.card=map&&yes("kk.card");in.toastOn=map&&yes("kk.toastOn");in.toast=text("kk.toast");in.sheet=map&&yes("kk.keyOpen");
    in.atlas=map&&yes("kk.at");in.drawn=s.atShown>=s.atSerial;in.chip=map&&(yes("kk.chipOn")||yes("kk.nextOn"));
    if(map){in.zone=text("kk.zone");in.quest=yes("kk.hasObjective")?text("kk.mapObjective"):"";}
    else{in.zone=s.motion.zone;in.quest=s.motion.quest;}
    const auto pick=I(h,"kk.tPick");
    in.window=tree&&(pick>=10000||yes("kk.eOpen"));in.panel=tree&&pick>0&&pick<10000;
    in.world=yes("ue.world")&&yes("ue.pawn")&&!yes("kk.loading")&&I(h,"kk.scene")!=1;
    in.dot=yes("kk.subDot")||yes("kk.awayDot");in.skills=int(std::max<int64_t>(0,I(h,"kk.skills")));
    in.balls=unsigned(s.balls);
    in.hero=game::U(std::max<int64_t>(0,I(h,"fight.hero")));
    in.foe=I(h,"fight.enemyVisibility")==3?game::U(std::max<int64_t>(0,I(h,"fight.target"))):0;
    in.health=in.foe?s.foeHealth>=0?s.foeHealth:F(h,"fight.enemy",-1):-1;in.top=F(h,"fight.enemyMax",0);in.hp=double(I(h,"kk.pHp"));in.ki=double(I(h,"kk.pKi"));
    if(!(in.health>=0&&in.health<=in.top))in.health=-1;
    if(!(in.hp>0))in.hp=0;
    if(!(in.ki>0))in.ki=0;
    in.cool[0]=yes("kk.cool0");in.cool[1]=yes("kk.cool1");
    in.form=s.sparking;const auto& id=s.sparkId;
    in.color=id=="C001A_S_SKL005"||id=="C001A_S_SKL014"||id=="C003A_S_SKL013"?1:id=="C001A_S_SKL015"||id=="C003A_S_SKL014"?2:id.rfind("C011A",0)==0?3:0;
    s.motion.step(in,now,[&](const std::string& k,int v){PubI(h,k,v);},[&](const char* k,double v){PubI(h,k,std::llround(v));});  // bars read integers
}

void Sample(void* p, const EdenDsmodHostApi* h) {
    auto* s = static_cast<Instance*>(p);
    s->points.Sample(h);  // before anything below asks get_i64 / get_f64 for a point
    // Starting another story leaves the game with a main menu that was never shown. It is no open menu.
    if(auto top=I(h,"pc.top");top>0){
        if(top!=s->menuTop){s->menuTop=top;s->menuShown=0;}
        if(s->menuShown<6)s->menuShown=I(h,"pc.topVis")==3?s->menuShown+1:0;
        if(s->menuShown<6)PubI(h,"pc.top",0);
    }else s->menuTop=0;
    struct Feedback { Instance* s;const EdenDsmodHostApi* h; ~Feedback(){PressSample(*s,h);} } feedback{s,h};
    LAP("points");
    // The game's map state: a slice of the object scan every tick, the lists every 6 ticks.
    const game::Mem mem{h, h->main_base};
    const bool was = s->game.ok;
    progress::CommunityPad(*s,mem);
    Loadout(mem,*s);
    LAP("community+loadout");
    auto world=game::U(I(h,"ue.world"));
    if (game::Mem::Heap(world) && world!=s->currentWorld) {
        s->endHunt();s->currentWorld=world;
        s->ranges.clear(); s->icons.clear(); s->quests.clear(); s->marks.clear(); s->map_row.clear();s->retired.clear();s->areaQuests.clear();s->areaSets.clear();s->lastHeading=-1;s->destinations=false;s->scale=s->focusScale=0;
        s->game.points.clear(); s->game.points_scan.clear();
        s->game.chests.clear(); s->game.chests_scan.clear();
        s->game.fires.clear(); s->game.fires_scan.clear();
        s->game.icons.clear(); s->game.icons_scan.clear();
        s->game.navi.clear(); s->game.navi_scan.clear();
        s->game.map=s->game.map_scan={-1,0}; s->game.k_map=0; s->game.cursor=0;
        s->tracked=s->selected=kNone; s->grace=0; s->mapSearch=100;
    }
    {
        const bool fight=I(h,"fight.active")==1||I(h,"fight.count")>0,menu=I(h,"pc.top")>0;
        if((fight&&!s->game.fought)||(menu&&!s->game.menu))s->game.dull.clear();
        s->game.fought=fight;s->game.menu=menu;
    }
    s->game.Step(mem);
    if (s->mapSearch && AreaFromPoints(h)>=0) {
        --s->mapSearch;
        for(int i=0;i<4;++i) s->game.Step(mem,true);
    }
    LAP("scan");
    s->story.Update(mem,s->game,world,s->ticks);
    {
        // The player exists before the loading screen goes away, at times in the wrong place.
        // Never wait longer than 20 seconds for it.
        const bool on=s->game.ok&&s->game.Loading(mem);
        s->loadTicks=on?s->loadTicks+(I(h,"ue.pawn")>0):0;
        const bool loading=on&&s->loadTicks<1200;
        s->story.loading=loading;
        PubI(h,"kk.loading",loading||s->story.arriving>0);
        // All seven Dragon Balls, in a new order for every wait and every scene. It stays until that is over.
        if(loading||s->story.cinematic||!(world>0&&I(h,"ue.pawn")>0)){
            if(s->awayTicks>60){
                std::random_device seed;
                for(int i=0;i<7;++i)std::swap(s->waitBalls[i],s->waitBalls[i+int(seed()%unsigned(7-i))]);
            }
            s->awayTicks=0;
        }else ++s->awayTicks;
        for(int i=0;i<7;++i)PubT(h,"kk.waitBall"+std::to_string(i),"module:kk:ball:"+std::to_string(s->waitBalls[i])+":1:96");
    }
    LAP("story");
    // The field manager owns the displayed radar. The object scan can also
    // find a detached copy from the last cutscene, even in the same world.
    auto field=game::U(I(h,"pc.field"));
    auto manager=game::Mem::Heap(field)?mem.P(field+0x5f0):0;
    if(s->game.ok&&game::Mem::Heap(manager)&&mem.P(manager+32)==field){
        auto widget=mem.P(manager+0x98);
        if(game::Mem::Heap(widget)&&widget!=s->game.map.ptr){
            game::Ref current{int(mem.D(widget+12)),widget};
            auto cls=mem.P(widget+16);
            if(current.index>=0&&current.index<8000000&&s->game.Alive(mem,current)&&
               game::Mem::Heap(cls)&&mem.ObjName(cls)=="Map_MS_C"&&!(mem.D(widget+8)&0x30)){
                s->game.map=current;s->game.k_map=cls;
            }
        }
    }
    LAP("radar find");
    const bool editing = PaletteSample(*s,mem);

    LAP("palette");
    // A newly opened menu can allocate its objects anywhere in the table.
    // Limit the faster search to a short interval after each screen change.
    if (editing || I(h,"pc.top")<=0 || I(h,"pc.topVis")!=1) s->menuSearch=0;
    else if (s->menuSearch<100) {
        ++s->menuSearch;
        for (int i=0;i<5;++i) s->game.Step(mem,true);
    }
    if (s->game.ok != was || (!s->game.ok && s->game.retry == 300)) Log(h, EDEN_DSMOD_LOG_INFO, "game map " + std::string(s->game.ok ? "found: " : "not found: ") + s->game.why);
    LAP("menu scan");
    if (++s->ticks % 6 == 0) {
        auto prior=s->ranges;
        s->ranges.clear(); s->icons.clear();
        s->quests.clear();
        s->marks.clear();
        if (s->game.ok) {
            s->map_row = s->game.MapRow(mem);
            s->game.Icons(mem, game::Mem::Heap(manager)&&mem.P(manager+32)==field?manager:0, s->icons,s->ranges);
            s->game.Quests(mem, s->quests);
            auto save=world;
            for(int off:{0x170,0x1ed8,0x100})save=game::Mem::Heap(save)?mem.P(save+off):0;
            s->fog.Read(mem,save,s->area);
            if(game::Mem::Heap(save)){
                // ATSaveGameArea.AreaLockedStatus, EWMapAreaId 01..14.
                uint8_t locks[14]{};
                int unlocked=0;
                if(mem.Read(save+0xc5850,locks))for(auto x:locks){
                    if(x>3){unlocked=0;break;}
                    if(x==1||x==2)++unlocked;
                }
                s->destinations=unlocked>=1;   // one: the first trip of the story, to Lucca Village
                // The game leaves the marker of a search area switched on when the quest is past it. Each area
                // goes with its own step, so the others of the same quest stay.
                std::vector<AreaQuest> running;
                auto add=[&](game::U key,int step){
                    if(!unsigned(key))return;
                    auto& name=s->questNames[unsigned(key)];
                    if(name.empty()){
                        name=mem.Name(unsigned(key));
                        const auto at=name.find("_EVT_MAIN_");
                        if(at!=std::string::npos)name.erase(at,9);
                    }
                    if(!name.empty())running.push_back({name,step});
                };
                const auto at=save+progress::CurrentQuest(s->story.story);
                add(mem.P(at),int(mem.D(at+8)));
                const auto list=mem.P(save+0x508a8);const unsigned count=mem.D(save+0x508b0);
                static thread_local std::vector<uint8_t> raw;
                if(count<=1024)raw.resize(count*0x48);
                if(count<=1024&&(!count||(game::Mem::Heap(list)&&h->read_memory(h->userdata,list,raw.data(),raw.size())))){
                    for(unsigned i=0;i<count;++i){
                        game::U key;int step;std::memcpy(&key,&raw[i*0x48],8);std::memcpy(&step,&raw[i*0x48+8],4);
                        add(key,step);
                    }
                    auto same=[](const game::Search& a,const game::Search& b){return a.x==b.x&&a.y==b.y&&a.radius==b.radius&&a.owner==b.owner;};
                    auto in=[&](const auto& v,const game::Search& a){return std::any_of(v.begin(),v.end(),[&](auto& b){return same(a,b);});};
                    auto& old=s->retired;auto& current=s->ranges;
                    const auto& before=s->areaQuests;
                    old.erase(std::remove_if(old.begin(),old.end(),[&](auto& a){return !in(current,a);}),old.end());
                    // A marker whose name gives its step is judged anew each time, the others once.
                    if(!before.empty())for(auto& a:current){
                        const AreaQuest* quest;
                        if(AreaStep(a.owner,running,quest)<0&&!in(old,a)&&!(a.side&&s->game.Marked(mem,a.actor))&&AreaOver(a.owner,a.side,in(prior,a),before,running))old.push_back(a);
                    }
                    std::map<std::string,int> sets;     // 1: one of its areas has a marker, 2: all are over
                    for(auto& a:current){
                        const auto set=AreaSetName(a.owner);
                        if(!set.empty())sets[set]|=int(s->game.Marked(mem,a.actor));
                    }
                    for(auto i=s->areaSets.begin();i!=s->areaSets.end();)i=sets.count(i->first)?std::next(i):s->areaSets.erase(i);
                    for(auto& [name,state]:sets)if(AreaSetOver(s->areaSets[name],name,state==1,running))state=2;
                    auto unmarked=[&](const game::Search& a){
                        const auto set=sets.find(AreaSetName(a.owner));
                        return set!=sets.end()&&(set->second==2||(set->second==1&&!s->game.Marked(mem,a.actor)));
                    };
                    current.erase(std::remove_if(current.begin(),current.end(),[&](auto& a){
                        return unmarked(a)||in(old,a)||AreaOver(a.owner,a.side,false,before,running)||s->game.Found(mem,a);}),current.end());
                    s->areaQuests.swap(running);
                }
            }
            // Landmark pictures: the panel of the map the game is on, a town's own one too.
            if (s->map >= 0) {
                const MapRow& r = kMaps[s->map];
                s->game.Marks(mem, r.lx, r.ly, r.rx, r.ry, s->marks);
            }
        }
    }

    LAP("map lists");
    // The game moves the player while these points are read, so a single sample can fail a check.
    // Keep the last good area and position for half a second before showing the waiting state.
    int area = AreaFromPoints(h);
    double px = F(h, "ue.x", 0), py = F(h, "ue.y", 0), yaw = F(h, "ue.yaw", 0);
    if (area >= 0) {
        s->grace = 30; s->good_x = px; s->good_y = py; s->good_yaw = yaw;
    } else if (s->grace > 0 && s->area >= 0) {
        --s->grace; area = s->area; px = s->good_x; py = s->good_y; yaw = s->good_yaw;
    }
    const int map = area >= 0 ? PickMap(s->map_row, area, s->story.story) : -1;
    if (area != s->area || map != s->map) {
        // Into a town and out again it is still the same place: what is tracked stays tracked.
        if (area != s->area) { s->endHunt();s->tracked=kNone;s->only.clear();s->unvisited=false; }
        s->sheet=0;s->key_open=false;s->kinds.clear();
        s->area = area;
        s->map = map;
        s->selected = kNone;
        s->placing = false;
    }
    const bool live = map >= 0;
    const char* page=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
    bool viewing=live && !s->story.cinematic && page && !std::strcmp(page,"live") && I(h,"__aux_present")!=0 &&
        I(h,"pc.top")==0 && I(h,"fight.count")<=0 && (I(h,"fight.enemyVisibility")!=3||NoFoe(h));
    s->radar.Update(s->game,mem,viewing);

    PubI(h,"kk.radarHidden",s->radar.slate!=0);
    PubI(h, "kk.ready", live ? 1 : 0);
    // Keep a single sharpened texture bound during a gesture. Older hosts don't
    // publish their pinch factor and switching area keys can reset the pan.
    PubI(h,"kk.area",live?kMaps[map].key+1000:-1);
    bool mapPage=page&&!std::strcmp(page,"live");
    int zoomCmd=int(I(h,"@flag:cmd.zoom"));
    if(mapPage&&live&&zoomCmd>0&&zoomCmd!=s->lastZoomCmd){
        int& scale=s->focusing?s->focusScale:s->scale;
        double pinch=F(h,"@view_zoom:kk_map",1);
        int steps=pinch>=.44&&pinch<=4.51?int(std::round(std::log(pinch)/std::log(1.35))):0;
        scale=zoomCmd==3?0:std::clamp(scale+steps+(zoomCmd==1?1:-1),-4,7);
        if(zoomCmd==3){s->focusing=false;s->scale=0;}
    }
    s->lastZoomCmd=zoomCmd;
    PubI(h,"kk.zoomAck",zoomCmd>0);
    // Minus opens either the world directly or the area map. Only send X
    // after the field manager reports a visible, stable area map.
    int state=game::Mem::Heap(manager)?int(mem.D(manager+0x8c)):0;
    int travel=int(I(h,"@flag:cmd.world")),pulse=0;
    // ATWorldMapInfo.AreaMoveState (0 closed, 1 prohibited, 2 open) is what the
    // game's own area map asks before it offers the world map.
    auto worldInfo=game::Mem::Heap(world)?mem.P(mem.P(world+0x170)+0x20e0):0;
    const bool worldOpen=game::Mem::Heap(worldInfo)&&(mem.D(worldInfo+0x2c)&255)==2;
    PubI(h,"kk.worldOpen",worldOpen);
    // The World Map and Fast Travel buttons, on the Map and the Story tab, only open the game's own map on the
    // first screen: Minus, then X once the area map is up. Everything after that is the player's.
    const bool tripPage=mapPage||(page&&!std::strcmp(page,"story"));
    bool safe=tripPage&&worldOpen&&s->destinations&&s->game.ok&&world==s->currentWorld&&
        game::Mem::Heap(world)&&game::Mem::Heap(manager)&&mem.P(manager+32)==field&&
        I(h,"pc.top")==0&&I(h,"fight.count")==0&&NoFoe(h)&&
        I(h,"fight.hero")==I(h,"ue.pawn")&&F(h,"fight.hp")>0&&!I(h,"@flag:cmd.open");
    const bool plain=!mapPage||(!s->placing&&!s->key_open);
    bool available=safe&&(state==1||state==4)&&plain;
    // The stories sold separately travel on the game's own map: the World Map, or Fast Travel in the Demon Realm.
    const bool demon=(s->story.story>=7?!worldOpen&&atlas::fastOpen(*s,mem,world):s->story.story>0&&worldOpen)&&tripPage&&s->game.ok&&world==s->currentWorld&&
        game::Mem::Heap(world)&&game::Mem::Heap(manager)&&mem.P(manager+32)==field&&I(h,"pc.top")==0&&
        I(h,"fight.count")==0&&F(h,"fight.hp")>0&&!I(h,"@flag:cmd.open")&&plain;
    const auto fast=game::Mem::Heap(field)?mem.P(field+0x860):0;
    const bool shop=game::Mem::Heap(fast)&&mem.ObjName(mem.P(fast+16))=="Shop_Fasttravel_C"&&((mem.D(fast+0xc0)>>24)&255)==3;   // Fast Travel is up
    PubI(h,"kk.fastTravel",demon&&(state==1||state==4||(state==2&&!shop)));
    const bool realm=s->story.story>=7,up=DirectWorldMap::Open(mem,manager),   // the World Map is up, opened from the field
        ready=(realm?demon:safe&&plain)&&(state==1||state==2||state==4)&&!up;
    const auto areaMap=game::Mem::Heap(manager)?mem.P(manager+0xa0):0;
    const unsigned phase=game::Mem::Heap(areaMap)?mem.D(areaMap+0xba0):0;
    const bool starting=ready&&travel>220&&!s->story.cinematic&&!s->worldStep;
    PubI(h,"kk.worldReady",available&&!up&&travel<=0);
    if(travel<=0){s->worldStep=s->worldWait=0;}
    else if((!safe&&!demon)||(s->worldStep&&(s->travelWorld!=world||s->travelField!=field))||state==3)s->worldStep=-1;
    else if(!s->worldStep){
        if(starting){
            s->travelField=field;s->travelWorld=world;s->worldStep=1;s->worldWait=0;
            if(state!=2){pulse=1;if(!realm&&s->direct.Begin(mem,world,manager))s->worldStep=3;}else if(shop)s->worldStep=-1;   // the area map is open already
        }else s->worldStep=-1;
    }else if(s->worldStep==1){
        // The area map (AT_UIMapM) takes buttons from the moment +0xba0 is 2: 1 opening, 3 closing after a button.
        // At 3 somebody pressed X or B already, then there is nothing left to press.
        if(phase==3)s->worldStep=-1;
        else if(state==2&&phase==2&&!shop){if(++s->worldWait>=3){pulse=2;s->worldStep=2;s->worldWait=0;}}
        else s->worldWait=0;
    }else if(s->worldStep==2){   // the map still waits half a second later: the X was missed, once more
        if(state!=2||shop||phase!=2)s->worldStep=-1;
        else if(++s->worldWait>=30){pulse=2;s->worldStep=-1;}
    }
    else if(s->worldStep==3&&(up||state!=1||++s->worldWait>=60))s->worldStep=-1;   // straight to the World Map
    if(s->worldStep==1&&up)s->worldStep=-1;
    if(s->worldStep!=3)s->direct.Restore(mem);
    PubI(h,"kk.worldPulse",pulse);
    PubI(h,"kk.worldDone",s->worldStep<0);
    PubT(h, "kk.zone", live ? Msg(560, 64, 36, 'l', "2A1000", "-", kMaps[map].name) : "");
    char name[16];
    std::snprintf(name, sizeof name, "Area_%02d", area < 0 ? 0 : area);
    const std::string area_row = live ? kMaps[map].name : name;
    PubF(h, "kk.px", px);
    PubF(h, "kk.py", -py);  // the map widget's y grows upward
    // Heading clockwise from north (map up = -Y); yaw is clockwise from +X. 5-degree steps match
    // the preloaded arrow pictures.
    double degrees=std::isfinite(yaw)?std::remainder(yaw+90,360.0):std::max(0,s->lastHeading);
    if(s->lastHeading<0||std::abs(std::remainder(degrees-s->lastHeading,360.0))>3.5)
        s->lastHeading=(int(std::lround(degrees/5))*5+360)%360;
    {
        auto src=[](int i){return "module:kk:x:Micon20:=70,70:r"+std::to_string(i*5);};
        const unsigned now=++s->arrowTick;
        for(int i=0;i<72;++i){
            unsigned n=s->arrowLoads[size_t(i)].load();
            if(n!=s->arrowSeen[size_t(i)]){s->arrowSeen[size_t(i)]=n;s->arrowAt[size_t(i)]=now;}
        }
        auto loaded=[&](int i){return i>=0&&s->arrowSeen[size_t(i)]&&now-s->arrowAt[size_t(i)]>=4;};
        const int arrow=s->lastHeading/5%72;
        if(arrow!=s->arrowNow){
            if(loaded(s->arrowNow)||s->arrowUnder<0)s->arrowUnder=s->arrowNow;
            s->arrowNow=arrow;s->arrowSince=now;
        }
        if(s->arrowUnder<0||(loaded(arrow)&&now-s->arrowSince>=4))s->arrowUnder=arrow;
        PubT(h,"kk.me0",live?src(s->arrowUnder):"");
        PubT(h,"kk.me1",live?src(arrow):"");
        if(live&&s->warmed<72&&now%3==0){
            while(s->warmed<72&&s->arrowSeen[size_t(s->warmed)])++s->warmed;
        }
        PubT(h,"kk.meWarm",live&&s->warmed<72?src(s->warmed):"");
    }
    LAP("travel+arrow");
    // Follow window around the player for the default view (Recenter returns here); a town map
    // is small, so its window is too. Kame House is a speck in the middle of its map.
    const bool town = live && std::strncmp(kMaps[map].row, "area", 4) == 0;
    const double r = live ? (kMaps[map].rx-kMaps[map].lx)*(!town ? 0.39 : kMaps[map].key == 2 ? 0.14 : 0.48) : 280000;
    const size_t activeRanges=live ? s->ranges.size() : 0;
    PubI(h,"kk.searchCount",activeRanges);
    for(size_t i=0;i<16;++i){
        if(i>=activeRanges){
            const auto key="kk.s"+std::to_string(i);
            for(int b=0;b<4;++b)PubI(h,key+"b"+std::to_string(b),-1);
            continue;
        }
        const auto& range=s->ranges[i];
        const auto key="kk.s"+std::to_string(i);
        int bin=0,span=10000;
        while(bin<3 && range.radius*2>span){++bin;span*=4;}
        for(int b=0;b<4;++b)PubI(h,key+"b"+std::to_string(b),b==bin?1:-1);
        PubF(h,key+"x",range.x);
        PubF(h,key+"y",-range.y);
        const int radius=std::clamp(int(std::lround(256*range.radius/span)),1,128);
        // Runtime 17 has world-sized icons but no marker animation.
        // Cycle a bounded set of cached opacities without varying the radius.
        const int phase=int((s->ticks/4)%24);
        PubT(h,key+"src","module:kk:search:"+std::to_string(radius)+":"+std::to_string(std::abs(phase-12)));
    }
    PubI(h,"kk.poiCount",s->icons.size());
    double tx=0,ty=0,pad=r*.19;
    int targets=0,mainIndex=-1;
    if(live)for(size_t z=0;z<s->quests.size()&&z<kNumQuests;++z){
        auto& q=s->quests[z];if(!q.main)continue;
        tx=q.x;ty=q.y;mainIndex=int(z);++targets;
    }
    if(!targets&&activeRanges==1){
        tx=s->ranges[0].x;ty=s->ranges[0].y;pad=std::max(pad,1.4*s->ranges[0].radius);targets=1;
    }
    bool canFocus=targets==1&&std::isfinite(tx+ty+pad)&&r>0;
    ReadObjective(*s,mem,viewing,canFocus?int(std::round(std::hypot(tx-px,ty-py)/457.2))*5:-1);
    bool onMap=page&&!std::strcmp(page,"live");
    if(!onMap&&s->hunting)s->endHunt();
    if(onMap&&s->storyJump)s->focusing=true;
    if(!onMap||!canFocus)s->focusing=false;
    s->storyJump=page&&!std::strcmp(page,"story")&&!I(h,"@flag:questView")&&canFocus;
    PubI(h,"kk.canFocus",canFocus);PubI(h,"kk.focusing",s->focusing);
    if(!s->focusing)s->focusScale=0;
    double half=(std::max(std::abs(px-tx)*.68,std::abs(py-ty)*.92)+pad)*std::pow(1.35,-s->focusScale);
    double cx=(px+tx)*.5,cy=-(py+ty)*.5;
    PubF(h,"kk.fx0",cx-half);PubF(h,"kk.fx1",cx+half);
    PubF(h,"kk.fy0",cy-half);PubF(h,"kk.fy1",cy+half);
    double span=r*std::pow(1.35,-s->scale);
    double mx=s->focusing?cx:px,my=s->focusing?cy:-py;if(s->focusing)span=half;
    // The later stories' pictures end in a hard edge. Show little beyond it, but keep the player
    // clear of the buttons at the bottom.
    if(live&&!s->focusing&&kMaps[map].key>=23){
        auto keep=[](double at,double lo,double hi){return lo>hi?(lo+hi)*.5:std::clamp(at,lo,hi);};
        mx=keep(mx,kMaps[map].lx+span*1.3,kMaps[map].rx-span*1.3);
        my=keep(my,-kMaps[map].ry+span*.72,-kMaps[map].ly-span*.9);
    }
    // The island of Kame House fits into the view: keep all of it there, clear of the quest strips at the top.
    if(live&&!s->focusing&&kMaps[map].key==2){
        const double ix=45200,iy=71900,w=.75*std::clamp((9000-std::hypot(mx-ix,my-iy))/4000,0.,1.);
        mx+=(ix-mx)*w;my+=(iy+span*.22-my)*w;
    }
    PubF(h,"kk.vx0",mx-span);PubF(h,"kk.vx1",mx+span);
    PubF(h,"kk.vy0",my-span);PubF(h,"kk.vy1",my+span);

    // Map taps place your marker while placing. The sequence is missing until the first tap.
    const int64_t seq = I(h, "@map_tap_seq");
    if (s->tap_seq == -2) s->tap_seq = seq;
    if (seq != s->tap_seq) {
        if (seq >= 0 && mapPage && s->placing && live) {
            const double fx = F(h, "@map_tap_x"), fy = -F(h, "@map_tap_y");
            if (std::isfinite(fx) && std::isfinite(fy)) {
                s->has_flag = true; s->flag_map = map; s->flag_x = fx; s->flag_y = fy;
                s->placing = false; s->pick={fx,fy,-1};s->selected = kFlag; s->toast_ticks = 0;
            }
        }
        s->tap_seq = seq;
    }

    LAP("window");
    // Marker slots.
    std::vector<Slot> slots(kSlots);
    int types[kSlots]{};
    types[kFlag]=-1;
    for(int p=kPlaces;p<kIcons;++p)types[p]=-2;
    auto inside=[&](double x,double y){
        const auto& b=kMaps[map];
        return !town||(x>=b.lx&&x<=b.rx&&y>=b.ly&&y<=b.ry);
    };
    // Outside a town's own map only what the player is after: the tracked marker, Dragon Balls on the hunt.
    auto after=[&](double x,double y,int type){
        return (s->hunting&&type==28)||(s->tracked>=0&&s->track.type==type&&std::hypot(s->track.x-x,s->track.y-y)<500);
    };
    if (live && s->has_flag && s->flag_map>=0 && kMaps[s->flag_map].field == kMaps[map].field &&
        (inside(s->flag_x,s->flag_y) || after(s->flag_x,s->flag_y,-1))) {
        slots[kFlag] = {true, s->flag_x, s->flag_y, GFlag, "module:kk:x:Micon28:=64,64",
                        "Minimap_Mapicon_Player_Navi", area_row};
    }
    // Landmark pictures, named after the nearest MapParam landmark or town of this area.
    auto place_name = [&](double x, double y) -> std::string {
        std::string best;
        double bd = 45000;  // 450 m
        for (const auto& l : kLandmarks)
            if (l.area == area && std::hypot(l.x - x, l.y - y) < bd) { bd = std::hypot(l.x - x, l.y - y); best = l.name; }
        for (const auto& m : kMaps) {
            if (m.key >= 23 || m.field != area || std::strncmp(m.row, "area", 4) != 0) continue;
            const double d = std::hypot((m.lx + m.rx) / 2 - x, (m.ly + m.ry) / 2 - y);
            if (d < bd) { bd = d; best = m.name; }
        }
        return best;
    };
    const double extent = live ? std::max(kMaps[map].rx - kMaps[map].lx, 1.0) : 1e6;
    for (size_t i = 0; i < s->marks.size() && i < size_t(kNumPlaces) && live; ++i) {
        const auto& mk = s->marks[i];
        char key[160];
        std::snprintf(key, sizeof key, "module:kk:Q:256:%d:kk:x:%s:=%d,%d", town ? 100 : int(std::lround(extent / 1e4)),
                      mk.tex.c_str(), int(std::lround(mk.w)), int(std::lround(mk.h)));
        if(s->fog.Covered(mk.x,mk.y,kMaps[map].lx,kMaps[map].ly,kMaps[map].rx,kMaps[map].ry))continue;
        slots[size_t(kPlaces) + i] = {true, mk.x, mk.y, GPlace, key, place_name(mk.x, mk.y), area_row};
    }
    for (size_t i = 0; i < s->icons.size() && i < size_t(kNumIcons) && live; ++i) {
        const auto& ic = s->icons[i];
        const auto& bounds=kMaps[map];
        if(!inside(ic.x,ic.y)&&!after(ic.x,ic.y,ic.type)) continue;
        if(s->fog.Covered(ic.x,ic.y,bounds.lx,bounds.ly,bounds.rx,bounds.ry))continue;
        types[kIcons+i]=ic.type;
        const char* row = IconName(ic.type);
        slots[size_t(kIcons) + i] = {true, ic.x, ic.y, GIcon, MiconKey(IconPicture(ic.type), 80), row ? row : "", area_row};
    }
    for (size_t i = 0; i < s->quests.size() && i < size_t(kNumQuests) && live; ++i) {
        const auto& q = s->quests[i];
        types[kQuests+i]=q.main?24:26;
        slots[size_t(kQuests) + i] = {true, q.x, q.y, GQuest, MiconKey(q.main ? 23 : 25, 80),
                                      q.main ? "Minimap_Mapicon_MainQuest" : "Minimap_Mapicon_SubQuest", area_row};
    }
    if(live&&s->track.type>=atlas::medalType&&s->tracked>=0){
        int index=s->track.type-atlas::medalType;uint8_t taken=1;
        auto instance=mem.P(world+0x170),owner=game::Mem::Heap(instance)?mem.P(instance+0x1ed8):0;
        if(index<360&&game::Mem::Heap(owner)&&game::Mem::Heap(s->medalSave)&&mem.P(owner+0x100)==s->medalSave&&
           atlas::medals[index]==area&&mem.Read(s->medalSave+0x51ee8+index,taken)&&!taken){
            slots[kMedal]={true,s->track.x,s->track.y,GIcon,atlas::medalIcon+":=64,64","MSG_TrainingField_DMedal",area_row};
            types[kMedal]=s->track.type;
        }
    }
    // Preserve a pin by game type and location, never by its transient slot.
    auto resolve=[&](int64_t& index,Instance::Location& pin){
        if(index<0)return;
        double nearest=500;index=kNone;
        for(int i=0;i<kSlots;++i)if(slots[i].on&&types[i]==pin.type){
            double d=std::hypot(slots[i].x-pin.x,slots[i].y-pin.y);
            if(d<nearest){nearest=d;index=i;}
        }
        if(index>=0){pin.x=slots[size_t(index)].x;pin.y=slots[size_t(index)].y;}   // dinosaurs walk about
    };
    const bool wasTracked=live&&s->tracked>=0;
    resolve(s->selected,s->pick);resolve(s->tracked,s->track);
    auto nearestSlot=[&](int type){
        int best=-1;double d=1e12;
        if(live&&type>0)for(int i=0;i<kSlots;++i)if(slots[i].on&&types[i]==type){
            double dist=std::hypot(slots[i].x-px,slots[i].y-py);
            if(dist<d){best=i;d=dist;}
        }
        return best;
    };
    // Arrived at a tracked marker: stop tracking it and offer the nearest other one of its kind.
    {
        auto& al=s->alerts;
        const bool own=!s->hunting&&s->track.type<atlas::medalType;
        bool here=false;
        if(own&&live&&s->tracked>=0){
            al.follow(s->track.type,s->track.x,s->track.y);
            here=al.reached(px,py);
        }else if(own&&wasTracked&&al.target==s->track.type&&al.armed&&al.last<=30*Alerts::yd)here=true; // picked up
        else if(!live||s->hunting)al.offer=0;
        if(here){
            const int type=s->track.type;
            al.arrive();s->tracked=kNone;s->pulses=0;
            s->toast="You've arrived!";s->toast_ticks=150;
            if(type!=-1&&type!=24&&type!=26){
                double best=1e12;
                for(int i=0;i<kSlots;++i)if(slots[i].on&&types[i]==type&&!al.visited(slots[i].x,slots[i].y)){
                    double d=std::hypot(slots[i].x-px,slots[i].y-py);
                    if(d<best){best=d;al.next={slots[i].x,slots[i].y};}
                }
                if(best<1e12)al.offer=Alerts::offerTicks;
            }
        }
        if(s->tracked>=0||s->selected>=0||s->key_open||s->placing)al.offer=0;
    }
    if(s->hunting){
        if(s->balls<128&&s->lastBalls<128&&(s->balls&~s->lastBalls)){
            unsigned got=s->balls&~s->lastBalls;
            int star=1;while(!(got&1)){got>>=1;++star;}
            s->toast=s->balls==127?"All seven Dragon Balls collected!":got==1?std::to_string(star)+"-Star Ball collected!":"Dragon Balls collected!";
            s->toast_ticks=125;s->tracked=s->selected=kNone;s->offerBall=true;
            if(s->balls==127)s->endHunt();
        }
        if(s->balls<128)s->lastBalls=s->balls;
        int candidate=nearestSlot(28);
        if(s->hunting&&s->offerBall&&s->tracked<0&&s->selected<0&&candidate>=0&&s->toast_ticks<80){
            s->pick={slots[candidate].x,slots[candidate].y,28};
            s->selected=candidate;s->offerBall=false;s->pulses=64;
        }
    }
    PubI(h,"kk.hunt",s->hunting);
    PubT(h,"kk.huntText",Text(366,94,30,'c',"FFDA57","-",s->tracked>=0?"Tracking ball":nearestSlot(28)<0?"None in this area":"Find nearest"));
    int nearby=nearestSlot(26),source=nearestSlot(s->journal.source);
    s->cook.area=live?area:0;
    for(int k:{1,2,3,5,6,7,8,17,18,64}){
        const int i=nearestSlot(k);
        s->cook.near[size_t(k)]=i<0?-1:int(std::round(std::hypot(slots[i].x-px,slots[i].y-py)/914.4))*10;
    }
    PubI(h,"kk.hasSource",source>=0?s->journal.source:0);
    PubI(h,"kk.nearby",nearby>=0);
    // A blue marker here or a substory in progress puts the dot on the Story tab.
    if(nearby>=0)s->alerts.questHold=120;else if(s->alerts.questHold>0)--s->alerts.questHold;
    {
        unsigned away=atlas::substoryAreas(*s,mem,world),local=0;
        if(int here=atlas::home(s->area);here>=0)local=away&(1u<<atlas::dest[here].area);
        away&=~local;
        PubI(h,"kk.subDot",live&&(s->alerts.questHold>0||s->alerts.quests>0||local));
        PubI(h,"kk.subHere",local!=0);
        PubI(h,"kk.away",away!=0);
        if(page&&!std::strcmp(page,"story")){   // where the other side quests are, the first three areas
            int n=0,more=0;
            for(int i=1;i<20;++i)if(away&(1u<<i)){
                const int at=atlas::home(i);if(at<0)continue;
                if(n==3){++more;continue;}
                const auto k=std::to_string(n++);
                PubT(h,"kk.wn"+k,Text(330,44,27,'l',"FFF9EA","s1d0b04",atlas::dest[at].name));
                PubT(h,"kk.wc"+k,Text(60,44,29,'r',"8FDCFF","s1d0b04",std::to_string(std::max(1,s->alerts.subs[size_t(i)]))));
            }
            PubI(h,"kk.wRows",n);
            PubT(h,"kk.wMore",Text(400,36,22,'l',"FFE9C0","-",more?"and "+std::to_string(more)+(more==1?" more area":" more areas"):""));
        }
        PubI(h,"kk.awayDot",away&&worldOpen);
    }
    if(nearby>=0){
        auto& sl=slots[nearby];
        int yards=int(std::round(std::hypot(sl.x-px,sl.y-py)/914.4))*10;
        PubT(h,"kk.nearText",Text(560,60,30,'l',"FFF9EA","-","Nearest substory   "+std::to_string(yards)+" yd"));
    }
    int dest=s->journal.request==1?nearby:s->journal.request==2?source:-1;
    if(std::exchange(s->cook.go,false)&&!s->cook.targets.empty())dest=nearestSlot(s->cook.targets[0]);
    if(dest>=0){
        s->track={slots[dest].x,slots[dest].y,types[dest]};s->tracked=dest;
        s->selected=kNone;s->focusing=false;s->key_open=false;s->placing=false;s->pulses=64;
        s->journal.go=40;
    }
    s->journal.request=0;
    PubI(h,"kk.onQuest",nearby>=0&&s->tracked==nearby);
    PubI(h,"kk.onSource",source>=0&&s->tracked==source);
    auto category=[](int type){
        if(type>=atlas::medalType)return 2;
        switch(type){
          case -1:return 0;
          case 24:case 26:case 47:case 53:case 59:return 1;
          case 6:case 7:case 8:case 33:case 60:case 65:return 2;
          case 30:case 31:case 32:case 34:case 35:case 36:case 40:case 41:case 49:case 50:case 52:return 3;
          case 1:case 2:case 3:case 10:case 17:case 18:case 51:case 54:case 55:case 58:case 64:case 66:case 68:case 69:return 4;
          case 28:return 5;
          case 5:return 6;
          case 15:case 16:case 25:case 27:case 39:case 48:return 7;
          default:return 8;
        }
    };
    LAP("slots");
    constexpr const char* kLand="@Landmarks";
    auto kind=[&](int i)->std::string{
        const int type=types[i];
        if(type==-1||type==24)return "";       // your marker and the main story always show
        if(type==-2)return kLand;
        if(type==57)return "@Main game";       // the game's words are too long for a row
        return slots[size_t(i)].title.empty()?"@Other places":slots[size_t(i)].title;
    };
    // The list keeps its order while it is open, so a row never moves under your finger.
    if(!s->key_open)s->kinds.clear();
    else for(auto& k:s->kinds)k.total=k.seen=0;
    if(s->community.save&&s->visitSave!=s->community.save){
        s->visited.clear();s->visitSave=s->community.save;
    }
    auto& visits=s->visited[map];
    for(int i=0;i<kSlots;++i){
        const Slot& sl=slots[i];
        const int type=types[i],g=category(type);
        bool found=false;
        if(sl.on && g){
            const auto name=kind(i);
            auto row=std::find_if(s->kinds.begin(),s->kinds.end(),[&](auto& k){return k.key==name;});
            if(!name.empty()&&row==s->kinds.end()&&s->kinds.size()<size_t(kFilters)){
                s->kinds.push_back({name,type==-2?MiconKey(3,50):type>=atlas::medalType?std::string(atlas::medalIcon)+":=50,50":MiconKey(IconPicture(type),50),
                                    type==26?0:type==-2?1000:type});
                row=std::prev(s->kinds.end());
            }
            if(!name.empty()&&row!=s->kinds.end())++row->total;else row=s->kinds.end();
            for(auto& v:visits)if(v.type==type&&std::hypot(v.x-sl.x,v.y-sl.y)<500){found=true;break;}
            if(!found&&live&&std::hypot(sl.x-px,sl.y-py)<=1828.8&&visits.size()<2048){
                visits.push_back({sl.x,sl.y,type});found=true;
            }
            if(found&&row!=s->kinds.end())++row->seen;
        }
        const auto name=sl.on&&g?kind(i):std::string();
        bool visible=s->only.empty()?!s->off.count(name):s->only==name;
        bool shown=sl.on&&(s->hunting?type==28:(!g||type==24||s->tracked==i||s->selected==i||(visible&&(!s->unvisited||!found))));
        s->shown[i]={sl.x,sl.y,shown?type:0};
    }
    if(!s->key_open)std::stable_sort(s->kinds.begin(),s->kinds.end(),[](auto& x,auto& y){return x.order<y.order;});
    // Markers on top of each other take turns. The one you picked or follow stays.
    {
        const double wide=std::max(1.,s->focusing?2*half:2*span);
        const double px=kMapHeight/wide*std::clamp(F(h,"@view_zoom:kk_map",1),.45,4.5);   // canvas pixels per cm
        // Larger when closer. A little slack, so a size does not flicker between two while you pinch.
        const double home=live&&kMaps[map].key==2?2.1*r:r;   // its default view is a close one already
        const double want=48*std::pow(std::max(1.,2*home/wide*std::clamp(F(h,"@view_zoom:kk_map",1),.45,4.5)),.62);
        while(s->pinSize<3&&want>(kPinSizes[s->pinSize]+kPinSizes[s->pinSize+1])/2.+2)++s->pinSize;
        while(s->pinSize>0&&want<(kPinSizes[s->pinSize]+kPinSizes[s->pinSize-1])/2.-2)--s->pinSize;
        const int pin=kPinSizes[s->pinSize];
        auto on=[&](int i){return s->shown[i].type&&slots[i].group!=GPlace;};
        s->turns.Sort(kSlots,on,
            [&](int i,int j){return std::hypot(slots[i].x-slots[j].x,slots[i].y-slots[j].y)*px<pin*.46;},
            [&](int i){return i==kFlag||s->tracked==i||s->selected==i;});
        const double now=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        for(int i=0;i<kSlots;++i){
            const Slot& sl=slots[i];
            const std::string k = "kk.m" + std::to_string(i);
            const bool shown=s->shown[i].type!=0;
            const int level=on(i)?s->turns.Level(i,now):8;
            PubF(h, k + ".x", sl.x);
            PubF(h, k + ".y", -sl.y);
            // One you stand on stays small, so your arrow shows around it.
            const int at=std::hypot(sl.x-s->good_x,sl.y-s->good_y)*px<pin*.55?0:s->pinSize;
            if(s->pinAt[size_t(i)]!=at){
                PubT(h,s->pinAt[size_t(i)]?k+".p"+std::to_string(s->pinAt[size_t(i)]):k+".pin","");
                s->pinAt[size_t(i)]=int8_t(at);
            }
            PubT(h, at?k+".p"+std::to_string(at):k + ".pin", !shown || sl.group == GPlace || !level ? "" :
                 level==8 ? sl.icon : "module:kk:f:"+std::to_string(level)+":"+sl.icon.substr(7));
            PubT(h, k + ".place", shown && sl.group == GPlace ? sl.icon : "");
            PubI(h, k + ".kind", shown && level ? sl.group : -1);
        }
        std::string cover[2];
        s->fog.Keys(cover);
        for(int i=0;i<2;++i)PubT(h,"kk.fog"+std::to_string(i),live?cover[i]:"");
        PubF(h,"kk.fogX",live?(kMaps[map].lx+kMaps[map].rx)/2:0);
        PubF(h,"kk.fogY",live?-(kMaps[map].ly+kMaps[map].ry)/2:0);
        for(int kind:{71,85})PubI(h,"kk.fog"+std::to_string(kind),live&&s->fog.kind==kind?1:-1);
    }
    LAP("markers");
    // Straight-line distance, in steps that keep the number of distinct text pictures low.
    auto meters = [&](const Slot& sl) {
        const double m = std::hypot(sl.x - px, sl.y - py) / 91.44;
        const double step = m < 100 ? 5 : m < 1000 ? 10 : 50;
        return int64_t(std::lround(m / step) * step);
    };
    auto title = [&](const Slot& sl) {
        return sl.title.empty() ? Text(623, 56, 40, 'l', "FFD056", "s2A1206", "Place")
                                : Msg(623, 56, 40, 'l', "FFD056", "s2A1206", sl.title);
    };

    atlas::sample(*s,mem,slots,types,px,py,mapPage,world,field,state);
    LAP("atlas");
    // Selection ring.
    const int64_t focus = s->focusing&&mainIndex>=0?kQuests+mainIndex:s->selected >= 0 ? s->selected : s->tracked;
    const Slot* fs = focus >= 0 && live ? &slots[size_t(focus)] : nullptr;
    PubI(h, "kk.ring", fs ? 0 : -1);
    if(s->focusing&&!s->focusedLast)s->pulses=64;
    s->focusedLast=s->focusing;
    if(s->pulses)--s->pulses;
    PubT(h,"kk.ringSrc","module:kk:ring:"+std::to_string(focus>=0?s->pinAt[size_t(focus)]:0)+":"+std::to_string((s->focusing||s->hunting)&&s->pulses?std::abs((s->pulses/4)%8-4):0));
    PubF(h, "kk.ring.x", fs ? fs->x : 0);
    PubF(h, "kk.ring.y", fs ? -fs->y : 0);

    // Tracking chip (image widget: it keeps its last picture while the next distance decodes).
    const bool chip = live && !s->placing && !s->key_open && !s->focusing && s->tracked >= 0 && s->selected < 0;
    PubI(h, "kk.chipOn", chip ? 1 : 0);
    if (chip) {
        const Slot& t = slots[size_t(s->tracked)];
        int bearing=int(std::lround(std::atan2(t.x-px,py-t.y)*36/3.141592653589793)+72)%72*5;
        PubT(h,"kk.direction","module:kk:x:Micon20:=70,70:r"+std::to_string(bearing));
        PubT(h, "kk.chip", Msg(580, 56, 30, 'c', "FFDD76", "-",
                               (t.title.empty() ? area_row : t.title) + "|   \xC2\xB7   " + std::to_string(meters(t)) + " yd"));
    }

    // "Arrived" bar with the next marker of the same kind.
    {
        auto& al=s->alerts;int nx=-1;
        if(al.offer>0&&live){
            if(mapPage)--al.offer;
            for(int i=0;i<kSlots;++i)if(slots[i].on&&types[i]==al.kind&&Alerts::gap(slots[i].x,slots[i].y,al.next.x,al.next.y)<500){nx=i;break;}
            if(nx<0)al.offer=0;
        }
        const bool bar=nx>=0&&!chip&&!s->focusing;
        PubI(h,"kk.nextOn",bar?1:0);
        if(bar)PubT(h,"kk.next",Msg(330,56,28,'l',"FFF4D6","-",(slots[nx].title.empty()?area_row:slots[nx].title)+"|   "+std::to_string(meters(slots[nx]))+" yd"));
    }

    // Detail card (design C).
    const bool card = s->selected >= 0 && live;
    PubI(h, "kk.card", card ? 1 : 0);
    if (card) {
        const Slot& sl = slots[size_t(s->selected)];
        std::string icon = sl.icon;
        if (sl.group == GPlace) icon = "module:" + icon.substr(icon.find("kk:x:")) ;
        PubT(h, "kk.card.icon", icon.substr(0, icon.rfind(':')) + ":=96,96");
        PubT(h, "kk.card.title", title(sl));
        PubT(h, "kk.card.body", Msg(623, 44, 28, 'l', "FFF9ED", "-", sl.body + "|   \xC2\xB7   " + std::to_string(meters(sl)) + " yd"));
        PubT(h, "kk.card.btn", Text(150, 50, 30, 'c', "291302", "-",
                                    s->selected == kFlag ? "Remove" : s->tracked == s->selected ? "Untrack" : "Track"));
    }
    PubI(h, "kk.placing", s->placing ? 1 : 0);
    PubI(h, "kk.keyOpen", s->key_open && !card ? 1 : 0);
    if (s->toast_ticks > 0) --s->toast_ticks;
    PubT(h, "kk.toast", s->toast_ticks > 0 ? Text(760, 64, 32, 'c', "FFDD76", "-", s->toast) : "");
    PubI(h, "kk.toastOn", s->toast_ticks > 0 && !chip && s->alerts.offer<=0 ? 1 : 0);
    PubI(h, "kk.gameMap", s->game.ok ? 1 : 0);
    int enabled=0;
    for(int i=0;i<kFilters;++i){
        const auto k=std::to_string(i+1);
        const bool here=live&&size_t(i)<s->kinds.size();
        const bool on=here&&(s->only.empty()?!s->off.count(s->kinds[size_t(i)].key):s->only==s->kinds[size_t(i)].key);
        enabled+=on;
        const bool open=here&&s->key_open&&!card;
        PubI(h,"kk.fr"+k,open);
        if(!open)continue;
        const auto& row=s->kinds[size_t(i)];
        const char* ink=on?"FFF4DF":"A8948A";
        PubI(h,"kk.filter"+k,on);
        PubT(h,"kk.fi"+k,row.icon);
        PubT(h,"kk.fn"+k,row.key[0]=='@'?Text(206,66,25,'l',ink,"-",row.key.substr(1)):Msg(206,66,25,'l',ink,"-",row.key));
        PubT(h,"kk.ft"+k,s->sheet==1?Text(80,66,25,'c',on?"A9FF75":"CEAA92","-",on?"On":"Off"):
            Text(80,66,24,'c',row.total&&row.seen==row.total?"AEFF77":"FFDA57","-",std::to_string(row.seen)+"/"+std::to_string(row.total)));
    }
    const int kindsHere=int(s->kinds.size());
    PubI(h,"kk.sheet",s->key_open?s->sheet:0);
    PubT(h,"kk.filterTitle",Text(366,94,33,'c',"FFF1D1","-",s->unvisited?"Unvisited":enabled==kindsHere?"Filters":"Filters   "+std::to_string(enabled)+" / "+std::to_string(kindsHere)));

}

// The ABI is C: nothing may be thrown out of a callback. After an error the game's screen is put back,
// and the next try waits a second.
void SampleSafe(void* p, const EdenDsmodHostApi* h) {
    auto* s = static_cast<Instance*>(p);
    s->idle = 0;
    if (s->rest > 0) { --s->rest; return; }
    try {
        { Pages::Sampling reading(s->pages,h); Sample(p,&s->pages.host); }
        LAP("rest");
    } catch (...) {
        s->rest = 60;
        if (!s->faults++) Log(h, EDEN_DSMOD_LOG_ERROR, "error while reading the game, trying again");
        try { Uncover(*s); } catch (...) {}
    }
}
void Tick(void* p, const EdenDsmodHostApi*) {
    auto* s = static_cast<Instance*>(p);
    if (++s->idle < 30) return;
    try { Uncover(*s); } catch (...) {}
}

void Configure(void*, const EdenDsmodHostExtensions*) {}

EdenDsmodBool OnAction(void* p, const char* action, int64_t arg) {
    auto* s = static_cast<Instance*>(p);
    const std::string a = action ? action : "";
    auto say = [&](const std::string& t) { s->toast = t; s->toast_ticks = 105; };
    if(a.size()==9&&a.rfind("kk.line.",0)==0&&a.back()>='0'&&a.back()<='2'&&arg>=1&&arg<=3&&!s->route.goal){
        int slot=a.back()-'0';
        if(arg==slot+1)return EDEN_DSMOD_FALSE;
        s->lineRequest=int(arg)*10000+4999+slot*1000;
        return EDEN_DSMOD_TRUE;
    }
    if(a.size()==9&&a.rfind("kk.join.",0)==0)return s->route.join(a.back()-'0',int(arg))?EDEN_DSMOD_TRUE:EDEN_DSMOD_FALSE;
    if(a=="kk.party")return s->route.select(int(arg))?EDEN_DSMOD_TRUE:EDEN_DSMOD_FALSE;
    if(a=="kk.assign"){
        if(((arg<1||arg>4)&&arg!=20)||s->bagEdit.command)return EDEN_DSMOD_FALSE;
        s->bagEdit.command=int(arg);return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.tab"){
        if(arg<0||arg>5)return EDEN_DSMOD_FALSE;
        s->cook.tab=int(arg);s->cook.part=0;s->bagDirty=true;return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.use"){   // a recipe or part from the list of uses
        if(s->bagGroup==2&&arg>0){s->cook.tab=1;s->cook.view=1;s->cook.keep=true;s->bagPick=s->cook.lead=int(arg);}
        else if(s->bagGroup==3&&arg>0)s->cook.part=int(arg);
        else return EDEN_DSMOD_FALSE;
        s->bagDirty=true;return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.cook"){
        auto& c=s->cook;s->bagDirty=true;
        switch(arg){
            case 1:case 2:c.view=int(arg)-1;c.lead=0;s->bagPick=0;return EDEN_DSMOD_TRUE;
            case 3:if(c.targets.empty())return EDEN_DSMOD_FALSE;c.go=true;return EDEN_DSMOD_TRUE;
            // One list open at a time: the recipe or the quest above it.
            case 4:c.pin=c.pin==s->bagPick?0:s->bagPick;c.fresh=true;c.fold=false;s->listFold=s->listFold||c.pin;return EDEN_DSMOD_TRUE;
            case 5:c.fold=!c.fold;s->listFold=s->listFold||!c.fold;return EDEN_DSMOD_TRUE;
            case 6:c.pin=0;return EDEN_DSMOD_TRUE;
            case 7:c.part=0;return EDEN_DSMOD_TRUE;
            case 8:c.view=1;c.lead=s->bagPick;return EDEN_DSMOD_TRUE;
            default:return EDEN_DSMOD_FALSE;
        }
    }
    if(a=="kk.bag"){
        if(arg<=0||s->bagGroup<0)return EDEN_DSMOD_FALSE;
        s->cook.part=0;s->bagPick=int(arg);s->bagDirty=true;s->recovery.notice=0;return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.tree"){
        if(arg<1||arg>15)return EDEN_DSMOD_FALSE;
        s->touch.command=int(arg);return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.next"){
        auto& al=s->alerts;
        if(al.offer<=0)return EDEN_DSMOD_FALSE;
        al.offer=0;
        if(arg==1){
            s->track={al.next.x,al.next.y,al.kind};s->tracked=0;s->selected=kNone;s->pulses=64;s->toast_ticks=0;
        }
        return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.quest"){
        if(arg<0||arg>=400)return EDEN_DSMOD_FALSE;
        s->journal.choose=int(arg);s->community.dirty=true;return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.home"){  // the Map tab while on the map: back to the plain map
        s->atlas.command=3;s->endHunt();
        s->key_open=s->placing=false;s->selected=kNone;s->toast_ticks=0;
        return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.at"||a=="kk.areaInfo"){
        s->atlas.command=a=="kk.areaInfo"?2:int(arg);return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.whyTravel"){
        say(s->story.story>=7&&!s->fastOpen?s->story.story==8?"Fast Travel opens after this story":"Fast Travel opens later in this story":s->story.story==1||s->story.story==2||s->story.story==4?"This story has no World Map":"Not possible right now");
        return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.pinQuest"){s->journal.toggle=true;s->community.dirty=true;return EDEN_DSMOD_TRUE;}
    if(a=="kk.nearQuest"){s->journal.request=int(arg);return EDEN_DSMOD_TRUE;}
    if(a=="kk.dismiss"){s->recap.dismiss=true;return EDEN_DSMOD_TRUE;}
    if(a=="kk.hunt"){
        if(s->hunting){s->endHunt();return EDEN_DSMOD_TRUE;}
        if(s->balls==127){say("All seven Dragon Balls collected!");return EDEN_DSMOD_TRUE;}
        if(s->map<0||s->balls==128)return EDEN_DSMOD_FALSE;
        s->hunting=true;s->lastBalls=s->balls;s->offerBall=true;s->huntScale=s->scale;
        s->hadTrack=s->tracked>=0;s->savedTrack=s->track;
        s->selected=s->tracked=kNone;s->focusing=s->key_open=s->placing=false;s->toast_ticks=0;
        return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.nearest"&&s->hunting){s->tracked=s->selected=kNone;s->offerBall=true;return EDEN_DSMOD_TRUE;}
    if(a=="kk.focus"){s->focusing=!s->focusing;return EDEN_DSMOD_TRUE;}
    if(a.rfind("kk.swap.",0)==0){
        int dest=0;
        auto group=[](int n){return n<=4?0:n<=8?1:2;};   // attacks, transformations, Support Attacks
        if(std::sscanf(a.c_str()+8,"%d",&dest)!=1||dest<1||dest>10||arg<1||arg>10||
           arg==dest||group(int(arg))!=group(dest)||s->swapFrom)return EDEN_DSMOD_FALSE;
        s->swapFrom=int(arg);s->swapTo=dest;return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.recover"){
        if(arg<1||arg>8||s->recovery.command)return EDEN_DSMOD_FALSE;
        s->recovery.command=int(arg);return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.equip"){
        if(arg<1||arg>9||s->equip.cmd)return EDEN_DSMOD_FALSE;
        s->equip.cmd=int(arg);return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.learn"){
        if(arg<1||arg>5||s->purchase.command)return EDEN_DSMOD_FALSE;
        s->purchase.command=int(arg);s->community.dirty=true;return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.quick")return s->quick.tap(int(arg))?EDEN_DSMOD_TRUE:EDEN_DSMOD_FALSE;
    if(a=="kk.layout"){
        auto& c=s->community;
        if(c.board<0||c.board>=7||c.drop>=0||c.request||arg<1||arg>7)return EDEN_DSMOD_FALSE;
        c.layoutRequest=int(arg);c.dirty=true;return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.undoSoul"){
        auto& c=s->community;
        if(c.after.empty()||c.drop>=0||c.request)return EDEN_DSMOD_FALSE;
        c.request=3;return EDEN_DSMOD_TRUE;
    }
    if(a.rfind("kk.drop.",0)==0){   // only members on the board can be dragged: to another spot, or off (99)
        auto& c=s->community;int v=-1;
        if(c.panel||c.board<0||c.board>=7||c.drop>=0||c.request||arg<=200||arg>=360||
           std::sscanf(a.c_str()+8,"%d",&v)!=1||v<0||v/100!=c.board||
           (v%100!=99&&(v%100<=0||v%100>=progress::boards[c.board].count)))return EDEN_DSMOD_FALSE;
        c.drop=v;c.dropId=int(arg);return EDEN_DSMOD_TRUE;
    }
    if(a=="kk.previewSoul")return s->community.board>=0&&arg>0&&arg<160&&s->community.tapMember(int(arg))?EDEN_DSMOD_TRUE:EDEN_DSMOD_FALSE;
    if(a=="kk.bond"||a=="kk.mate"){
        const int k=int(arg);
        return k>=0&&k<50&&s->community.select((a=="kk.bond"?900:950)+k)?EDEN_DSMOD_TRUE:EDEN_DSMOD_FALSE;
    }
    if(a=="kk.soul")return s->community.select(int(arg))?EDEN_DSMOD_TRUE:EDEN_DSMOD_FALSE;
    if (a == "kk.sel") {
        if (arg < 0 || arg >= kSlots || s->placing || s->key_open || !s->shown[arg].type) return EDEN_DSMOD_FALSE;
        s->pick=s->shown[arg];
        s->selected = s->selected == arg ? kNone : arg;
        s->key_open = false;
    } else if (a == "kk.close") {
        s->selected = kNone;
    } else if (a == "kk.track") {
        if (s->selected < 0) return EDEN_DSMOD_FALSE;
        if (s->selected == kFlag) {
            s->has_flag = false;
            if (s->tracked == kFlag) s->tracked = kNone;
            say("Marker removed");
        } else {
            s->track=s->pick;
            s->tracked = s->tracked == s->selected ? kNone : s->selected;
            say(s->tracked >= 0 ? "Tracking" : "Stopped tracking");
        }
        s->selected = kNone;
    } else if (a == "kk.place") {
        s->placing = !s->placing;
        s->selected = kNone;
        s->key_open = false;
        if (s->placing) say("Tap the map to place a marker");
        else s->toast_ticks = 0;
    } else if(a=="kk.key"||a=="kk.visitDone"){
        s->endHunt();s->key_open=!s->key_open;s->sheet=a=="kk.key"?1:2;
        s->selected=kNone;s->placing=false;s->toast_ticks=0;
    } else if(a=="kk.filter"&&s->key_open){
        if(arg==101||arg==102){s->off.clear();s->only.clear();s->unvisited=arg==102;s->key_open=false;}
        else if(arg>=1&&size_t(arg)<=s->kinds.size()){
            const auto key=s->kinds[size_t(arg-1)].key;
            if(s->sheet==2){s->only=key;s->unvisited=false;s->key_open=false;}
            else{
                if(!s->only.empty())for(auto& k:s->kinds)if(k.key!=s->only)s->off.insert(k.key);
                s->only.clear();s->unvisited=false;
                if(!s->off.erase(key))s->off.insert(key);
            }
        }else return EDEN_DSMOD_FALSE;
    } else if(a=="kk.listFold"){
        s->listFold=!s->listFold;
        if(!s->listFold)s->cook.fold=true;
    } else if(a=="kk.untrack"){
        s->tracked=kNone;
    } else if (a == "kk.maptap") {  // an empty map tap closes the card (placing is read in Sample)
        if (!s->placing) { s->selected = kNone; s->key_open = false; }
    } else if (a == "kk.me") {
        s->selected = kNone;
        s->placing = false;
        s->key_open = false;
    } else {
        return EDEN_DSMOD_FALSE;
    }
    return EDEN_DSMOD_TRUE;
}

EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    auto* s = static_cast<Instance*>(p);
    std::string k = key ? key : "";
    if (k.rfind("module:", 0) == 0) k.erase(0, 7);
    if (k.rfind("kk:", 0) != 0) return EDEN_DSMOD_FALSE;
    if (k.rfind("kk:search:",0)==0) {
        int r=0,level=0;
        if (std::sscanf(k.c_str(),"kk:search:%d:%d",&r,&level)!=2 || r<1 || r>128 || level<0 || level>12) return EDEN_DSMOD_FALSE;
        constexpr int n=256;
        std::vector<uint8_t> px(n*n*4,0);
        for(int y=0;y<n;++y)for(int x=0;x<n;++x){
            const double d=r-std::hypot(x-127.5,y-127.5);
            if(d<-.5)continue;
            const double edge=std::clamp(d+.5,0.,1.);
            const double width=std::max(1.,r*.032);
            const double rim=std::clamp(width-d,0.,1.);
            const double line=std::clamp(3*width-d,0.,1.);
            auto o=&px[(y*n+x)*4];
            o[0]=uint8_t((24+178*line)*(1-rim));
            o[1]=uint8_t(255-180*rim);
            o[2]=uint8_t(92+42*line-83*rim);
            const double opacity=76+5*level+(242-76-5*level)*line;
            o[3]=uint8_t((.57+.035*level)*edge*opacity);
        }
        sink(receiver,n,n,px.data(),px.size());
        return EDEN_DSMOD_TRUE;
    }
    if (int at=0,beat=0; std::sscanf(k.c_str(),"kk:ring:%d:%d",&at,&beat)==2 && at>=0 && at<4 && beat>=0 && beat<=4) {  // the companion's own selection ring (no game art)
        const int n = 150;
        const double edgeAt = std::min(n / 2.0, 52 + 8.0 * at);
        std::vector<uint8_t> px(size_t(n) * n * 4, 0);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const double d = std::hypot(x + .5 - n / 2.0, y + .5 - n / 2.0);
                const double edge = std::clamp(edgeAt - 3 - d + .5, 0.0, 1.0);
                const double line = std::clamp(2.5 - std::fabs(d - (edgeAt - 5 - beat * 4)), 0.0, 1.0);
                uint8_t* o = &px[(size_t(y) * n + x) * 4];
                const double a = std::max(line * .82, edge * .27);
                o[0] = 255; o[1] = uint8_t(181 + line * 66); o[2] = uint8_t(33 + line * 145);
                o[3] = uint8_t(std::lround(a * 255));
            }
        sink(receiver, n, n, px.data(), px.size());
        return EDEN_DSMOD_TRUE;
    }
    int fade=8;
    if(k.rfind("kk:f:",0)==0&&k.size()>7&&k[5]>='1'&&k[5]<='8'){fade=k[5]-'0';k="kk:"+k.substr(k.compare(7,3,"kk:")==0?10:7);}
    std::lock_guard lock(s->mu);
    if (host) s->CopyHost(host);  // the reader below goes through this copy
    s->EnsureOpen();
    kk::Image img;
    if(k.rfind("kk:tn:",0)==0||k.rfind("kk:tbg:",0)==0){
        if(!touch::draw(s->lib,k,img))return EDEN_DSMOD_FALSE;
    }else if(k.rfind("kk:p:",0)==0||k.rfind("kk:cn:",0)==0){
        if(!look::draw(s->lib,k,img))return EDEN_DSMOD_FALSE;
    }else if(k.rfind("kk:fog:",0)==0){
        if(!fog::Draw(s->lib,k,img))return EDEN_DSMOD_FALSE;
    }else if(k.rfind("kk:atlas:",0)==0){
        if(!atlas::Paint{s->lib,img}.draw(s->atFrame))return EDEN_DSMOD_FALSE;
    }else if (!(k.rfind("kk:story:",0)==0?StoryLogo(s->lib,k,img):k.rfind("kk:ball:",0)==0?BallImage(s->lib,k,img):progress::Draw(s->lib,k,img)) || img.Empty()) {
        Log(&s->host, EDEN_DSMOD_LOG_WARNING, "no image for " + k);
        return EDEN_DSMOD_FALSE;
    }
    constexpr char kArrow[]="kk:x:Micon20:=70,70:r";
    const bool arrow=k.rfind(kArrow,0)==0;
    if(fade<8)for(size_t i=3;i<img.rgba.size();i+=4)img.rgba[i]=uint8_t(img.rgba[i]*fade/8);
    sink(receiver, uint32_t(img.w), uint32_t(img.h), img.rgba.data(), img.rgba.size());
    if(k.rfind("kk:fog:",0)==0)s->fog.Loaded(k);
    if(k.rfind("kk:atlas:",0)==0)s->atShown=unsigned(std::atoi(k.c_str()+9));
    if(arrow)s->arrowLoads[size_t(std::atoi(k.c_str()+sizeof(kArrow)-1)/5%72)]++;
    return EDEN_DSMOD_TRUE;
}

EdenDsmodBool OnActionSafe(void* p, const char* action, int64_t arg) {
    try { return OnAction(p, action, arg); } catch (...) { return EDEN_DSMOD_FALSE; }
}
EdenDsmodBool LoadImageSafe(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    try { return LoadImage(p, host, key, receiver, sink); } catch (...) { return EDEN_DSMOD_FALSE; }
}

const EdenDsmodModuleApi kApi = {
    EDEN_DSMOD_MODULE_ABI_VERSION,
    sizeof(EdenDsmodModuleApi),
    0,
    EDEN_DSMOD_MODULE_ABI_HASH,
    kTitle,
    "Kakarot companion",
    EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_EXTENSIONS,
    SupportsBuild,
    Create,
    Destroy,
    SampleSafe,
    Tick,
};

const EdenDsmodModuleExtensions kExt = {
    EDEN_DSMOD_EXT_VERSION,
    sizeof(EdenDsmodModuleExtensions),
    EDEN_DSMOD_EXT_HASH,
    Configure,
    OnActionSafe,
    LoadImageSafe,
};

}  // namespace

#ifdef _WIN32
#define KK_EXPORT __declspec(dllexport)
#else
#define KK_EXPORT __attribute__((visibility("default")))
#endif
extern "C" {
KK_EXPORT const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t version, uint64_t hash) {
    return version == EDEN_DSMOD_MODULE_ABI_VERSION && hash == EDEN_DSMOD_MODULE_ABI_HASH ? &kApi : nullptr;
}
KK_EXPORT const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(uint32_t version, uint64_t hash) {
    return version == EDEN_DSMOD_EXT_VERSION && hash == EDEN_DSMOD_EXT_HASH ? &kExt : nullptr;
}
}
