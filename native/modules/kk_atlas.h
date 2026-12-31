// SPDX-FileCopyrightText: Copyright 2026 bitesnake3
// SPDX-License-Identifier: GPL-3.0-or-later
// Read-only world index. Keys refer to assets in the mounted game, never bundled images.
namespace atlas {
using namespace std;
using game::Mem; using game::U;
struct Route {const char* id;int area,first,last;};
struct Memory {const char *id,*collection,*item,*condition;int area;double x,y;};
#include "kk_atlas_gen.inc"
struct Dest {int area,slot;const char *name,*icon;};
// Pnl_Icon_Map slots, v1.70 Earth layout. The game chooses the actual travel point.
constexpr Dest dest[]={
 {8,15,"Korin","08_00"},{10,18,"Darlinge Polynya","10_00"},{9,17,"Kodaiho Lands","09_00"},{1,0,"Olive Village","01_00"},
 {7,14,"West City","07_01"},{4,7,"Blake Bog","04_00"},{19,22,"Capsule Corporation","19_00"},{3,4,"Goku's House","03_00"},
 {6,12,"Nam's Village","06_01"},{14,16,"Kami's Lookout","14_00"},{5,9,"Papaya Town","05_00"},{2,2,"Kame House","02_00"},
 {13,19,"King Kai's Planet","13_00"},{16,20,"Land of the Kais","16_00"},{11,21,"New Namek","11_00"},
 {1,1,"Lucca Village","01_01"},{2,3,"Lacco Village","02_01"},{3,5,"Satan City","03_02"},{3,6,"Yamcha's Hideout","03_03"},
 {4,8,"Gizard Wasteland","04_01"},{5,10,"World Tournament Arena","05_01"},{6,11,"Aloe Outcrop","06_00"},
 {7,13,"Gingertown","07_00"},{8,23,"Korin Tower","20_00"}};
constexpr int N=sizeof(dest)/sizeof(*dest);
int region(int a){return a==20?8:a;}
int home(int area){for(int i=0;i<15;++i)if(dest[i].area==region(area))return i;return -1;}
struct Region {
 bool locked=false,fresh=false;int bits=0,medals=0,total=0,found=0,mem=0;
 string main,sub;int level=0,sideLevel=0,subs=0;
};
struct Pin {int type,yd;double x,y;string title;};
// mode 8: the area you are in, 4: what is around you.
struct Frame {
 int mode=0,sel=0,here=-1,page=0,dlc=0;
 bool hasMedal=false,hasMemory=false,valid=false;
 Region area[41]{};
 vector<Pin> pins;
 string zone;
};
struct State {
 Frame f;
 int command=0;
 U world=0,field=0,save=0;
 bool dirty=false;
 string key;unsigned serial=0;
 void close(){*this=State{};}
};
}
