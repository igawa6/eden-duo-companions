// Prints b3_pins.inc for the archives in argv[1] (a romfs folder).
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
using u8=uint8_t;using u64=uint64_t;
static u64 Hash(const u8*p,size_t n){u64 h=0xcbf29ce484222325ull;for(;n>=8;n-=8,p+=8){u64 v;memcpy(&v,p,8);h=(h^v)*0x100000001b3ull;h^=h>>29;}for(;n;--n,++p)h=(h^*p)*0x100000001b3ull;return h;}
int main(int,char**v){const char*W[][2]={{"ui_000.pkz","ui/ui_core_us.dat"},{"ui_000.pkz","ui/ui_core_us.dtt"},{"ui_000.pkz","ui/ui_hud_us.dat"},{"ui_000.pkz","ui/ui_hud_us.dtt"},{"ui_000.pkz","ui/ui_menu_us.dat"},{"ui_000.pkz","ui/ui_menu_us.dtt"},{"ui_000.pkz","ui/ui_title_us.dat"},{"ui_000.pkz","ui/ui_title_us.dtt"},{"font_000.pkz","font/font_02.dat"},{"font_000.pkz","font/font_02.dtt"},{"Text_000.pkz","Text/UI/core_name_USen.bin"},{"Text_000.pkz","Text/UI/core_pln_USen.bin"}};
for(auto&w:W){FILE*f=fopen((std::string(v[1])+"/"+w[0]).c_str(),"rb");u8 h[32];fread(h,1,32,f);uint32_t n,eo,nl;memcpy(&n,h+16,4);memcpy(&eo,h+20,4);memcpy(&nl,h+24,4);std::vector<u8>t(n*32+nl);fseeko(f,eo,0);fread(t.data(),1,t.size(),f);
for(uint32_t i=0;i<n;i++){uint32_t no;u64 off,cs;memcpy(&no,&t[i*32],4);memcpy(&off,&t[i*32+16],8);memcpy(&cs,&t[i*32+24],8);if(strcmp((char*)&t[n*32+no],w[1]))continue;std::vector<u8>b(cs);fseeko(f,off,0);fread(b.data(),1,cs,f);printf("    {\"%s\", 0x%016llxull},\n",w[1],(unsigned long long)Hash(b.data(),cs));}fclose(f);}}
