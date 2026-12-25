#include "dsmod_module_extensions.h"
#include "ui/view.h"
#include "x/reader.h"
#include "x2/reader.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <new>
#include <string>
#include <vector>

namespace spira {
namespace {
using namespace ui;
using Host=EdenDsmodHostApi;
constexpr uint64_t title=UINT64_C(0x0100BC300CB48000);
constexpr char build[]="1CE9F39DDB8A1A93D95309C346E66D9D00000000000000000000000000000000";

bool same_member(const Member& a,const Member& b) {
    return a.name==b.name && a.status==b.status && a.hp==b.hp && a.mp==b.mp &&
        a.max_hp==b.max_hp && a.max_mp==b.max_mp && a.gauge==b.gauge && a.active==b.active;
}
bool visible_delta(const Journal& a,const Journal& b) {
    if(a.tab!=b.tab||a.list!=b.list||a.x2!=b.x2||a.slot()!=b.slot()||a.offset()!=b.offset()||
       a.active()!=b.active()||a.frame.game!=b.frame.game)return true;
    if(a.tab==Tab::Dialogue){
        if(a.follow!=b.follow||a.conversation!=b.conversation||
           a.book().revision!=b.book().revision||a.book().older!=b.book().older)return true;
        // A pinned conversation can outlast a party or costume change.
        if(a.active()){
            if(a.frame.count!=b.frame.count)return true;
            for(int i=0;i<a.frame.count;i++){
                const auto& left=a.frame.party[i];const auto& right=b.frame.party[i];
                if(left.name!=right.name||left.status!=right.status)return true;
            }
        }
    }
    if(a.list_open!=b.list_open||a.name_open!=b.name_open||a.hint_open!=b.hint_open)return true;
    if(a.group()>=0&&a.focus[a.x2][a.group()]!=b.focus[b.x2][b.group()])return true;
    for(int i=0;i<tracker::groups(a.x2);i++){
        if(a.marks(i)!=b.marks(i)||a.automatic(i)!=b.automatic(i))return true;
    }
    if(a.tab!=Tab::Party||!a.active())return false;
    const auto& x=a.frame;const auto& y=b.frame;
    if(x.mode!=y.mode||x.count!=y.count||x.gil!=y.gil||x.play_seconds/60!=y.play_seconds/60||
       x.chapter!=y.chapter||x.progress_percent!=y.progress_percent)return true;
    if((a.x2?x.dresspheres:x.primers)!=(b.x2?y.dresspheres:y.primers))return true;
    for(int i=0;i<x.count;i++){
        if(x.party[i].active!=y.party[i].active)return true;
        if(i/3!=a.party_page)continue;
        if(!same_member(x.party[i],y.party[i])||
           a.recent[i].hp.amount!=b.recent[i].hp.amount||
           a.recent[i].mp.amount!=b.recent[i].mp.amount)return true;
    }
    return false;
}
struct Key {int game,group,bit;std::string bind;};
struct Page {Journal journal;uint64_t version=0;};
struct State {
    x::Reader xreader;
    x2::Reader yreader;
    Journal now, painted;
    View art;
    std::vector<Key> keys;
    std::chrono::steady_clock::time_point last{}, last_flags{};
    uint64_t sequence=0, required=0;
    std::atomic<uint64_t> delivered{0};
    unsigned stale=0, settle=0;
    bool moving=false;
    // The host retains the last frame while the worker rasterizes its successor.
    // The hit targets must not point at a different checklist under those pixels.
    // After the worker copies an image, leave a tick for Peanuts to drain its queue.
    bool ready() const {return !moving&&!settle;}
    bool accept(const char* op,int n){
        if(!op||(!ready()&&std::strcmp(op,"tab")&&std::strcmp(op,"game")))return false;
        const auto old_tab=now.tab;
        const auto old_slot=now.slot();
        const int old_row=now.selected();
        const bool name=now.name_open,hint=now.hint_open,list=now.list_open;
        const bool game=now.x2;
        if(!now.act(op,n))return false;
        moving=moving||old_tab!=now.tab||old_slot!=now.slot()||old_row!=now.selected()||
               name!=now.name_open||hint!=now.hint_open||list!=now.list_open||game!=now.x2;
        return true;
    }
    std::mutex lock;
    std::array<Page,4> pending{};
    char token[64]{};

    State(){
        for(int game=0;game<=1;game++)for(int g=0;g<tracker::groups(game);g++){
            for(int i=0;i<tracker::group(game,g).size;i++)
                keys.push_back({game,g,i,"@flag:"+flag_key(game,g,i)});
        }
    }
    int flags_page=-1;
    void read_flags(const Host& h,bool full) {
        if(!h.get_i64)return;
        for(auto& k:keys){
            if(!full&&(k.game!=int(now.x2)||k.group!=now.group()||k.bit/rows!=now.offset()))continue;
            auto& word=now.flags[k.game][k.group];
            uint64_t bit=uint64_t(1)<<k.bit;
            if(h.get_i64(h.userdata,k.bind.c_str(),0)>0)word|=bit;
            else word&=~bit;
        }
    }
    void poll(const Host& h) {
        auto t=std::chrono::steady_clock::now();
        // Shared flags change only when a checklist row is tapped. Refresh
        // the full set at attachment and page changes, then only visible rows.
        const int current=now.slot();
        const bool full=flags_page!=current;
        if(full || (now.group()>=0 && t-last_flags>=std::chrono::milliseconds(90))){
            last_flags=t;
            flags_page=current;
            read_flags(h,full);
        }
        if(t-last<std::chrono::milliseconds(185))return;
        const bool gap=stale||t-last>std::chrono::milliseconds(700);
        last=t;
        Frame f{};
        bool ok;
        if(now.frame.game==Game::X2)ok=yreader.sample(h,f);
        else if(now.frame.game==Game::X)ok=xreader.sample(h,f);
        else ok=xreader.sample(h,f)||yreader.sample(h,f);
        if(ok&&f.count>0&&f.count<=10&&f.game!=Game::Unknown){
            stale=0;now.observe(f,gap);
        }else if(stale<3&&++stale==3){
            now.observe({});
        }
    }
    void publish(const Host& h) {
        if(sequence==0||moving||visible_delta(now,painted)){
            const uint64_t id=++sequence;
            if(moving||id==1||now.slot()!=painted.slot()||now.x2!=painted.x2||
               (now.group()>=0&&now.automatic(now.group())!=painted.automatic(now.group()))){
                required=id;settle=2;moving=false;
            }
            painted=now;
            {
                std::lock_guard<std::mutex> guard(lock);
                pending[id%pending.size()]={now,id};
            }
            std::snprintf(token,sizeof(token),"module:spira:%llu",static_cast<unsigned long long>(id));
        }
        if(settle&&delivered.load(std::memory_order_acquire)>=required)--settle;
        const bool interactive=ready();
        auto d=h.userdata;
        h.begin_output(d);
        h.publish_text(d,"spira.frame",token);
        h.publish_i64(d,"spira.waiting",interactive&&now.slot()==2);
        h.publish_i64(d,"spira.overview",interactive&&now.slot()==3);
        h.publish_i64(d,"spira.back",interactive&&now.group()>0);
        h.publish_i64(d,"spira.paged",interactive&&now.pages()>1);
        h.publish_i64(d,"spira.history",interactive&&now.tab==Tab::Dialogue);
        h.publish_i64(d,"spira.earlier",interactive&&now.tab==Tab::Dialogue && now.book().previous());
        h.publish_i64(d,"spira.later",interactive&&now.tab==Tab::Dialogue && !now.book().following());
        int g=now.group();
        h.publish_i64(d,"spira.guide",interactive&&g>=0);
        for(int i=0;i<rows;i++){
            int at=now.offset()*rows+i;
            bool visible=interactive&&g>=0 && at<tracker::group(now.x2,g).size;
            bool manual=visible&&!(now.automatic(g)&(uint64_t(1)<<at));
            const char* labels[]={"spira.note.0","spira.note.1","spira.note.2","spira.note.3","spira.note.4","spira.note.5"};
            const char* checks[]={"spira.row.0","spira.row.1","spira.row.2","spira.row.3","spira.row.4","spira.row.5"};
            h.publish_i64(d,labels[i],visible);
            h.publish_i64(d,checks[i],manual?(1+int(now.x2))*10000+g*100+at:0);
        }
        h.end_output(d);
    }
};
EdenDsmodBool supported(const char* id) {
    return id&&!std::strcmp(id,build);
}
void* create(const Host* h,const char*){
    if(!h||h->title_id!=title||!h->read_memory||!h->publish_i64||
       !h->publish_text||!h->begin_output||!h->end_output)return nullptr;
    return new(std::nothrow) State{};
}
// This extension has no guest mailbox. Refresh the flags when the host attaches the panel.
void configure(void* p,const EdenDsmodHostExtensions*) {
    if(p) static_cast<State*>(p)->flags_page=-1;
}
void destroy(void* p){delete static_cast<State*>(p);}
void sample(void* p,const Host* api){static_cast<State*>(p)->poll(*api);}
void tick(void* p,const Host* api){static_cast<State*>(p)->publish(*api);}
EdenDsmodBool action(void* p,const char* op,int64_t number){
    if(!p||number< -1||number>60)return false;
    return static_cast<State*>(p)->accept(op,int(number));
}
EdenDsmodBool image(void* p,const Host* host,const char* key,void* receiver,EdenDsmodImageSink sink){
    if(!p||!key||!sink||std::strncmp(key,"module:spira:",13))return false;
    uint64_t version=0;
    for(const char* q=key+13;*q;q++){
        if(*q<'0'||*q>'9'||version>UINT64_MAX/10-1)return false;
        version=10*version+unsigned(*q-'0');
    }
    if(!version)return false;
    auto& state=*static_cast<State*>(p);
    Journal snap;
    {
        std::lock_guard<std::mutex> guard(state.lock);
        const auto& item=state.pending[version%state.pending.size()];
        if(item.version!=version)return false;
        snap=item.journal;
    }
    const auto& pixels=state.art.paint(snap,host).pixels;
    sink(receiver,W,H,reinterpret_cast<const uint8_t*>(pixels.data()),pixels.size()*4);
    // A late request for an old image never acknowledges a newer page.
    if(version>state.delivered.load(std::memory_order_relaxed))
        state.delivered.store(version,std::memory_order_release);
    return true;
}
constexpr EdenDsmodModuleApi api{EDEN_DSMOD_MODULE_ABI_VERSION,sizeof(EdenDsmodModuleApi),0,
    EDEN_DSMOD_MODULE_ABI_HASH,title,"Spira",EDEN_DSMOD_CAP_ROMFS_READ|EDEN_DSMOD_CAP_EXTENSIONS|EDEN_DSMOD_CAP_NO_TICK_WHEN_HIDDEN,
    supported,create,destroy,sample,tick};
constexpr EdenDsmodModuleExtensions ext{EDEN_DSMOD_EXT_VERSION,sizeof(EdenDsmodModuleExtensions),
    EDEN_DSMOD_EXT_HASH,configure,action,image};
} // namespace
} // namespace spira

extern "C" __attribute__((visibility("default"))) const EdenDsmodModuleApi*
eden_dsmod_get_module(uint32_t v,uint64_t hash){
    return v==EDEN_DSMOD_MODULE_ABI_VERSION&&hash==EDEN_DSMOD_MODULE_ABI_HASH?&spira::api:nullptr;
}
extern "C" __attribute__((visibility("default"))) const EdenDsmodModuleExtensions*
eden_dsmod_get_extensions(uint32_t v,uint64_t hash){
    return v==EDEN_DSMOD_EXT_VERSION&&hash==EDEN_DSMOD_EXT_HASH?&spira::ext:nullptr;
}
