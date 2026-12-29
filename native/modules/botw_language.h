// SPDX-License-Identifier: GPL-3.0-or-later
// The language the game itself runs in, and the companion's own wording in that language.
//
// Game text (items, quests, places) always comes from the player's message archive; this header
// only decides WHICH archive (Bootup_<lang>.pack). Wording that exists nowhere in the game
// ("Inventory unavailable", tracker and recipe captions) is translated once, where text leaves
// the module (Localize below), so readers, actions and comparisons keep working in English.
// English and every unknown case publish exactly the bytes they published before.
#pragma once
#include "botw_inventory_offsets.h"
#include "botw_pouch.h"
#include "botw_text_es.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace botw {
// 1.9.0 main: getRegionLanguage (main+0xEA51AC) loads this pointer, checks the initialised byte
// at +0x40 and returns the int32 at +0x20. Not located in 1.6.0, which therefore stays English.
inline constexpr uint64_t RegionLanguage190=0x1E340D8;

// The game's own RegionLanguageID order.
inline constexpr std::array<std::string_view,18> LanguageFolders{
  "JPja","USen","USes","USfr","USpt","EUen","EUes","EUfr","EUde",
  "EUit","EUpt","EUnl","EUru","KRko","CNzh","TWzh","EUpl","THth"};
inline constexpr int LanguageUSen=1;
// Font_US, the package's font, draws Latin text only: the others keep the English companion.
inline constexpr bool latin_language(int id) {
  return (id>=1&&id<=3)||(id>=5&&id<=9)||id==11;
}

inline std::atomic<int>& language_state() {static std::atomic<int> id{LanguageUSen};return id;}
inline int language() {return language_state().load(std::memory_order_relaxed);}
inline std::string_view language_folder() {return LanguageFolders[size_t(language())];}
inline bool english() {return language_folder().substr(2)=="en";}
inline std::string message_archive(std::string_view folder) {
  std::string path="romfs:/Pack/Bootup_";
  path+=folder;path+=".pack#Message/Msg_";path+=folder;path+=".product.ssarc#";
  return path;
}
inline std::string message_archive() {return message_archive(language_folder());}

// -1 until the game has initialised its language (or on a build where it is not located).
inline int read_language(const EdenDsmodHostApi& h) {
  if(!matches_build(h,InventoryBuild190)||h.main_size<RegionLanguage190+8||
     h.main_base>UINT64_MAX-h.main_size)return -1;
  uint64_t object{};uint8_t ready{};int32_t id{};
  if(!read(h,h.main_base+RegionLanguage190,object)||!object||object>UINT64_MAX-0x41||
     !read(h,object+0x40,ready)||ready!=1||!read(h,object+0x20,id))return -1;
  return id>=0&&id<int(LanguageFolders.size())?id:-1;
}
// Returns true once settled: the language cannot change while the game runs.
inline bool resolve_language(const EdenDsmodHostApi& h) {
  int id=read_language(h);
  if(id<0)return false;
  if(id!=LanguageUSen) {
    const auto probe=message_archive(LanguageFolders[size_t(id)])+"StaticMsg/SpecialStatus.msbt";
    if(!latin_language(id)||!h.read_romfs||!h.read_romfs(h.userdata,probe.c_str(),0,nullptr,0))id=LanguageUSen;
  }
  language_state().store(id,std::memory_order_relaxed);
  return true;
}

namespace text_es {
inline std::string translate(std::string_view s,int depth=0) {
  static const auto table=[]{std::unordered_map<std::string_view,std::string_view> t;for(const auto& p:Exact)t.emplace(p.en,p.es);return t;}();
  if(const auto it=table.find(s);it!=table.end())return std::string(it->second);
  if(depth>2||s.size()>220)return std::string(s);
  for(const auto& p:Patterns) {
    // Each '*' captures one non-empty run; captures are translated too.
    std::array<std::string_view,5> caps{};size_t n=0,pos=p.en.find('*'),at=pos+1;bool ok=true;
    if(s.substr(0,pos)!=p.en.substr(0,pos))continue;
    while(ok) {
      const size_t next=p.en.find('*',at);const bool last=next==std::string_view::npos;
      const auto literal=p.en.substr(at,last?next:next-at);
      size_t end=std::string_view::npos;
      if(!last)end=s.find(literal,pos);
      else if(s.size()>=pos+literal.size()&&s.substr(s.size()-literal.size())==literal)end=s.size()-literal.size();
      if(end==std::string_view::npos||end<=pos||n>=caps.size()){ok=false;break;}
      caps[n++]=s.substr(pos,end-pos);
      if(last)break;
      pos=end+literal.size();at=next+1;
    }
    if(!ok)continue;
    std::string out;size_t k=0;
    for(const char c:p.es) {if(c=='*'&&k<n)out+=translate(caps[k++],depth+1);else out+=c;}
    return out;
  }
  return std::string(s);
}
} // namespace text_es

// Companion wording in the current language (English for languages without a table).
inline std::string localize(std::string_view s) {
  return language_folder().substr(2)=="es"?text_es::translate(s):std::string(s);
}

namespace language_detail {
using PublishText=decltype(EdenDsmodHostApi::publish_text);
inline std::atomic<PublishText>& target() {static std::atomic<PublishText> p{};return p;}
inline void publish(void* userdata,const char* key,const char* value) {
  const auto real=target().load(std::memory_order_relaxed);
  // Image keys ("image:...", "module:...", "status-detail:...") are not wording.
  const std::string_view v(value?value:"");
  const auto colon=v.find(':');
  if(v.empty()||(colon!=std::string_view::npos&&colon+1<v.size()&&v[colon+1]!=' '&&
     std::all_of(v.begin(),v.begin()+std::ptrdiff_t(colon),[](unsigned char c){return std::islower(c)||c=='-'||c=='_';}))) {
    real(userdata,key,value);return;
  }
  static std::mutex lock;static std::unordered_map<std::string,std::string> cache;static int cached=-1;
  std::string out;
  {const std::lock_guard guard(lock);
   if(cached!=language()||cache.size()>8192){cache.clear();cached=language();}
   auto [it,fresh]=cache.try_emplace(std::string(v));if(fresh)it->second=localize(v);out=it->second;}
  real(userdata,key,out.c_str());
}
} // namespace language_detail

// The host API to publish through: `h` itself unless the companion has wording in this language.
inline const EdenDsmodHostApi* localized_host(const EdenDsmodHostApi* h,EdenDsmodHostApi& copy) {
  if(!h||!h->publish_text||h->publish_text==&language_detail::publish||language_folder().substr(2)!="es")return h;
  language_detail::target().store(h->publish_text,std::memory_order_relaxed);
  copy=*h;copy.publish_text=&language_detail::publish;return &copy;
}
} // namespace botw
