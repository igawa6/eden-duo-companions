// SPDX-License-Identifier: GPL-3.0-or-later
// Game language detection, message archive choice and the companion's own wording.
#include "01007EF00011E000.cpp"
#include "botw_test_fixture.h"
#include <cassert>
#include <iostream>
#include <set>
static std::string published;
static void capture(void*,const char*,const char* v) {published=v;}
static size_t any_file(void*,const char*,uint64_t,void*,size_t) {return 1;}
static size_t no_file(void*,const char*,uint64_t,void*,size_t) {return 0;}
int main() {
  unsigned cases{};
  auto is=[&](std::string_view en,std::string_view want) {const auto got=botw::localize(en);if(got!=want)std::cerr<<en<<" -> "<<got<<"\n";assert(got==want);++cases;};
  const auto set=[](int id){botw::language_state()=id;};
  // Accented letters have their own width, not the half-cap fallback.
  assert(botw::MeasureTextPx("Varía según",5)==botw::MeasureTextPx("Varia segun",5)+botw::MeasureTextPx("í",5)-botw::MeasureTextPx("i",5));
  assert(botw::GlyphAdvancePx(U'ñ',23)==5.0*20&&botw::GlyphAdvancePx(U'ÿ',23)==5.0*18&&botw::GlyphAdvancePx(U'·',23)==5.0*11);
  // Unknown and English: the very same host, so the very same bytes.
  EdenDsmodHostApi h{},copy{};h.publish_text=capture;
  for(int id:{1,5}){set(id);assert(botw::localized_host(&h,copy)==&h&&botw::english());is("Hearts full","Hearts full");}
  // Latin languages without a table keep the English wording but read their own archive.
  set(7);assert(botw::localized_host(&h,copy)==&h&&!botw::english());is("Hearts full","Hearts full");
  assert(botw::BuildMsbtPath("botw_ArmorHead")=="romfs:/Pack/Bootup_EUfr.pack#Message/Msg_EUfr.product.ssarc#ActorType/ArmorHead.msbt");++cases;
  for(int id:{2,6}) {
    set(id);const auto* es=botw::localized_host(&h,copy);assert(es==&copy);
    assert(botw::localized_host(es,copy)==es); // never wrapped twice
    es->publish_text(nullptr,"k","Hearts full");assert(published=="Corazones llenos");
    es->publish_text(nullptr,"k","");assert(published.empty());
    es->publish_text(nullptr,"k","status-detail:Full");assert(published=="status-detail:Full");
    es->publish_text(nullptr,"k","01:15 PM");assert(published=="01:15 PM");
    es->publish_text(nullptr,"k","Sort: Type");assert(published=="Orden: tipo");cases+=5;
    is("12 available","12 disponibles");is("Need 2½","Faltan 2½");is("3 hearts · need 2","3 corazones · faltan 2");
    is("Puzzle: Rock Lift (Door)","Acertijo: Levantar roca (puerta)");is("Weapon_Sword_001","Weapon_Sword_001");is("*","*");
  }
  // Every table row has both sides, no duplicates, and as many captures as it consumes.
  std::set<std::string_view> seen;
  for(const auto* rows:{&botw::text_es::Exact[0],&botw::text_es::Patterns[0]}) {
    const size_t n=rows==&botw::text_es::Exact[0]?std::size(botw::text_es::Exact):std::size(botw::text_es::Patterns);
    for(size_t i=0;i<n;++i){const auto& r=rows[i];assert(!r.en.empty()&&!r.es.empty()&&seen.insert(r.en).second);
      assert(std::count(r.en.begin(),r.en.end(),'*')==std::count(r.es.begin(),r.es.end(),'*'));++cases;}
  }
  // Effect word placement, by the slot tag of the dish name.
  botw::PauseMessages m;
  assert(m.dish("Elixir","Spicy ","x")=="Spicy Elixir"&&m.dish("Medizin","Scharf","x")=="Scharfmedizin"&&m.dish("Medizin","Maxi-","x")=="Maxi-Medizin");
  assert(m.dish("Elixir","","x")=="Elixir"&&m.dish("","Spicy ","x").empty());cases+=5;
  // Live read: 1.9.0 only, only once initialised, only with a readable archive.
  constexpr uint64_t Object=0x9100000;
  auto live=[&](auto change,bool settled,int want) {
    Fixture f;f.h.read_romfs=any_file;
    const auto hex=[](char c){return c<='9'?c-'0':c-'A'+10;};
    for(unsigned i=0;i<32;++i)f.h.build_id[i]=uint8_t((hex(botw::InventoryBuild190[2*i])<<4)|hex(botw::InventoryBuild190[2*i+1]));
    f.put(Fixture::M+botw::RegionLanguage190,Object);f.put<uint8_t>(Object+0x40,uint8_t(1));f.put<int32_t>(Object+0x20,2);
    change(f);set(1);const bool ok=botw::resolve_language(f.h);if(ok!=settled||botw::language()!=want)std::cerr<<"live "<<cases<<": "<<ok<<" "<<botw::language()<<"\n";
    assert(ok==settled&&botw::language()==want);++cases;};
  using F=Fixture;
  live([](F&){},true,2);
  for(int id=0;id<18;++id)live([&](F& f){f.put<int32_t>(Object+0x20,id);},true,botw::latin_language(id)?id:1);
  for(int id:{-1,18,INT32_MAX})live([&](F& f){f.put<int32_t>(Object+0x20,id);},false,1);
  for(int ready:{0,2,255})live([&](F& f){f.put<uint8_t>(Object+0x40,uint8_t(ready));},false,1);
  live([](F& f){f.put<uint64_t>(F::M+botw::RegionLanguage190,0);},false,1);
  live([](F& f){f.put<uint64_t>(F::M+botw::RegionLanguage190,UINT64_MAX);},false,1);
  live([](F& f){f.h.build_id[0]^=1;},false,1);
  live([](F& f){f.h.main_size=botw::RegionLanguage190;},false,1);
  live([](F& f){f.h.read_romfs=no_file;},true,1);
  live([](F& f){f.h.read_romfs=nullptr;},true,1);
  set(2);
  is("Need Lv 2","Falta nv. 2");is("Lv 3 heat resistance","Nv. 3 de resistencia al calor");is("Lv 1 of 3","Nv. 1 de 3");
  is("Lv 2 \xC2\xB7 worn","Nv. 2 \xC2\xB7 puesto");is("Lv 2 \xC2\xB7 set bonus","Nv. 2 \xC2\xB7 conjunto");is("Armor planner","Plan de armaduras");
  std::cout<<"botw language: "<<cases<<" cases\n";
}
