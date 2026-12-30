#include "dsmod_module_extensions.h"
#include "ui/motion.h"
#include "atlas/memory.h"
#include "atlas/field.h"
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
        a.max_hp==b.max_hp && a.max_mp==b.max_mp && a.gauge==b.gauge && a.active==b.active &&
        a.level==b.level;
}
bool visible_delta(const Journal& a,const Journal& b) {
    if((a.launcher()||a.launch.opening||b.launch.opening)&&a.launch.changed(b.launch))return true;
    if((a.launcher()||a.tab==Tab::Home)&&a.reduced_motion!=b.reduced_motion)return true;
    if(a.program!=b.program||a.tab!=b.tab||a.list!=b.list||a.x2!=b.x2||a.slot()!=b.slot()||a.offset()!=b.offset()||
       a.active()!=b.active()||a.frame.game!=b.frame.game)return true;
    if(a.goal().code()!=b.goal().code())return true;
    if(a.collecting())return a.fiends!=b.fiends || a.frame.location!=b.frame.location ||
        a.frame.chapter!=b.frame.chapter || a.frame.progress_percent!=b.frame.progress_percent ||
        a.frame.arena!=b.frame.arena ||
        a.frame.creator!=b.frame.creator;
    if(a.tab==Tab::Map)return a.chart().revision!=b.chart().revision||
        (a.chart().inside()&&(a.marker!=b.marker||!(a.scene==b.scene)));
    if(a.tab==Tab::Loadout)return loadout_changed(a,b);
    if(a.tab==Tab::Dialogue){
        if(a.follow!=b.follow||a.conversation!=b.conversation||
           a.book().revision!=b.book().revision||a.book().older!=b.book().older)return true;
    }
    if(a.tab==Tab::Dialogue || (a.x2 && a.group()==tracker::dressphere_group)){
        // A pinned conversation or the outfit list can outlast a costume change.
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
    if(a.tab==Tab::Home){
        if(a.follow!=b.follow||a.frame.location!=b.frame.location||
           a.chart().revision!=b.chart().revision||a.chart().saved.count()!=b.chart().saved.count()||
           a.book().saved_count()!=b.book().saved_count()||
           a.reports[a.x2].latest.revision!=b.reports[b.x2].latest.revision)return true;
    }else if(a.tab!=Tab::Party)return false;
    if(!a.active())return false;
    const auto& x=a.frame;const auto& y=b.frame;
    if(a.profile.open()&&a.profile.changed(x,y))return true;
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
struct Page {Journal journal;uint64_t version=0,content=0;int phase=Motion::end;};
struct State {
    x::Reader xreader;
    x2::Reader yreader;
    Journal now, painted;
    View art;
    Motion motion;
    uint64_t content=0;
    int phase=Motion::end;
    std::chrono::steady_clock::time_point entered{};
    atlas::Camera camera;
    atlas::Memory visits;
    // The host uses a single write gate. Always publish the complete group
    // when a visit or goal changes, so saving one never clears the other.
    static constexpr const char* goal_keys[]={"@flag:spira.goal.1","@flag:spira.goal.2"};
    bool goals_loaded=false;
    int stored_goal[2]{};
    void restore_goals(const Host& h){
        if(goals_loaded||!h.get_i64)return;
        for(int i=0;i<2;i++){
            now.goals[i]=Goal::decode(i,h.get_i64(h.userdata,goal_keys[i],0));
            stored_goal[i]=now.goals[i].code();
        }
        goals_loaded=true;
    }
    void publish_flags(const Host& h){
        bool dirty=false;
        if(goals_loaded&&h.get_i64)for(int i=0;i<2;i++){
            int value=now.goals[i].code();
            if(value==stored_goal[i])continue;
            if(h.get_i64(h.userdata,goal_keys[i],-1)==value)stored_goal[i]=value;
            else dirty=true;
        }
        // Controller focus is latched after the module tick. A focus change
        // can also open the shared flag gate while the two guides are visible.
        if(visits.publish(h,now.charts,dirty,now.launcher()))
            for(int i=0;i<2;i++)h.publish_i64(h.userdata,goal_keys[i]+6,now.goals[i].code());
    }
    atlas::Field field;
    atlas::Markers visible;
    std::chrono::steady_clock::time_point last_position{};
    std::vector<Key> keys;
    std::chrono::steady_clock::time_point last{}, last_flags{};
    uint64_t sequence=0, required=0;
    std::atomic<uint64_t> delivered{0};
    std::atomic<int> displayed_shift{0};
    std::atomic<icons::Playback> playback{icons::Playback::Idle};
    unsigned stale=0, missing=0, settle=0;
    bool moving=false;
    Tab tapped=Tab::Collection;
    // The host retains the last frame while the worker rasterizes its successor.
    // The hit targets must not point at a different checklist under those pixels.
    // After the worker copies an image, leave a tick for Peanuts to drain its queue.
    bool ready() const {return !moving&&!settle;}
    bool accept(const char* op,int64_t arg){
        if(!op||now.launch.opening||(!ready()&&std::strcmp(op,"tab")))return false;
        if(!std::strcmp(op,"launch")){
            if(!now.launcher())return false;
            const auto x=uint64_t(arg)>>32,y=uint64_t(uint32_t(arg));
            if(x>=W||y>=H)return false;
            op="browse";
            arg=Launch::side(int(x),int(y),displayed_shift.load())-1;
        }
        if(now.launcher()&&std::strcmp(op,"browse"))return false;
        // A new subtitle can shift all three ribbons between sample and
        // publish. Never bookmark a different speaker under the held image.
        if(!std::strcmp(op,"history")&&arg>=4&&
           (now.book().revision!=painted.book().revision||now.book().older!=painted.book().older))
            return false;
        if(!std::strcmp(op,"outfit")){
            if(now.tab!=Tab::Loadout||!now.loadout.pick(now,arg))return false;
            moving=true;
            return true;
        }
        if(now.tab==Tab::Map&&now.chart().inside()&&!now.chart().confirm&&
           (!std::strcmp(op,"pin")||(!std::strcmp(op,"chart")&&(arg==4||arg==5)))){
            std::lock_guard<std::mutex> guard(lock);
            if(visible.matches(now.chart())){
                int id=!std::strcmp(op,"pin")?visible.pick(arg,camera):
                    visible.step(now.marker,arg==4?-1:1);
                if(id<0)return false;
                now.marker=id;
                if(!std::strcmp(op,"chart")){
                    const int target=visible.index(id);
                    if(target>=0&&!camera.shows(visible.items[target].center))++now.chart().reset;
                }
                return true;
            }
        }
        if(!std::strcmp(op,"pin")){
            if(now.tab!=Tab::Map||!now.chart().pick(arg,camera))return false;
            moving=true;
            return true;
        }
        if(arg< -1||arg>60)return false;
        const int n=int(arg);
        const auto old_tab=now.tab;
        const auto old_slot=now.slot();
        const int old_row=now.selected();
        const bool name=now.name_open,hint=now.hint_open,list=now.list_open;
        const bool game=now.x2;
        if(!now.act(op,n,camera))return false;
        // A second tap can undo a pin before the previous write is acknowledged.
        // Always compare against the host again, even when back at the old code.
        if(!std::strcmp(op,"goal")&&n==0)stored_goal[now.x2]=-1;
        tapped=!std::strcmp(op,"tab")&&old_tab!=now.tab?now.tab:Tab::Collection;
        moving=moving||!std::strcmp(op,"goal")||!std::strcmp(op,"fiends")||now.tab==Tab::Dialogue||now.tab==Tab::Map||now.tab==Tab::Loadout||old_tab!=now.tab||old_slot!=now.slot()||old_row!=now.selected()||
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
        visits.restore(h,now.charts);
        restore_goals(h);
        const int current=now.slot();
        const bool full=flags_page!=current;
        if(full || ((now.group()>=0||now.launcher()||now.tab==Tab::Home) && t-last_flags>=std::chrono::milliseconds(90))){
            last_flags=t;
            flags_page=current;
            if(full||now.group()>=0)read_flags(h,full);
            if(h.get_i64&&(full||now.launcher()||now.tab==Tab::Home))
                now.reduced_motion=h.get_i64(h.userdata,"@flag:spira.reduce_motion",0)>0;
        }
        // The position is lighter than the party and dialogue readers.
        // Stop it completely outside the active, visible floor.
        const auto position=[&]{
            const auto& chart=now.chart();
            if(stale||now.tab!=Tab::Map||!now.active()||!chart.inside()||
                chart.raw_room()!=now.frame.location||
                now.frame.mode==Mode::Battle){
                field.reset();
                now.scene={};
                last_position={};
                return;
            }
            // Keep the last valid floor behind a modal. An actual room
            // change or battle still invalidates that position above.
            if(chart.confirm||t-last_position<std::chrono::milliseconds(80))return;
            last_position=t;
            atlas::Markers layout;
            {
                std::lock_guard<std::mutex> guard(lock);
                if(visible.matches(chart))layout=visible;
            }
            // If the last completed paint had to use Region, do not keep
            // reading positions that cannot be plotted on this visit.
            if(ready()&&painted.tab==Tab::Map&&painted.x2==now.x2&&painted.chart().inside()&&
               painted.chart().raw_room()==chart.raw_room()&&!layout.matches(chart)){
                field.reset();
                now.scene={};
                return;
            }
            field.sample(h,now.x2?yreader.program():xreader.program(),now.frame,now.scene,&layout);
        };
        if(t-last<std::chrono::milliseconds(now.program==Game::Unknown?60:185)){position();return;}
        const bool gap=stale||t-last>std::chrono::milliseconds(700);
        last=t;
        Frame f{};
        const bool inventory=(now.profile.open()&&now.profile.panel==PartyFocus::Panel::Status)||
                             (now.tab==Tab::Loadout&&now.loadout.section!=2);
        // A verified game may spend minutes on its own title screen
        // before it has a party. Only an absent program returns to the
        // collection. Ignore brief gaps during loads on either screen.
        Game loaded=Game::Unknown;
        const auto sample=[&](auto& reader,Game game,const NroData* previous=nullptr){
            const bool ok=reader.sample(h,f,inventory,previous,now.needs_captures());
            if(reader.program_loaded())loaded=game;
            return ok;
        };
        const bool sequel=now.program==Game::X2;
        bool ok=sequel?sample(yreader,Game::X2):sample(xreader,Game::X);
        // Never probe a different title just because the party is missing.
        // On an actual unload, the replacement may already be mapped.
        if(loaded==Game::Unknown){
            ok=sequel?sample(xreader,Game::X,&yreader.program()):
                sample(yreader,Game::X2,now.program==Game::X?&xreader.program():nullptr);
        }
        if(loaded!=Game::Unknown){
            missing=0;
            now.set_program(loaded);
        }else if(missing<3&&++missing==3)now.set_program(Game::Unknown);
        if(ok&&f.count>0&&f.count<=10&&f.game!=Game::Unknown){
            stale=0;now.observe(f,gap);
        }else{
            now.frame.loadout={};
            if(stale<3&&++stale==3&&now.frame.game!=Game::Unknown)now.observe({});
        }
        position();
    }
    using Clock=std::chrono::steady_clock;
    void publish(const Host& h,Clock::time_point clock=Clock::now()) {
        const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(clock.time_since_epoch()).count();
        const auto game_fps=[&]{
            return h.get_f64?h.get_f64(h.userdata,"@perf.fps",-1):-1.;
        };
        if(now.launcher()){
            const auto value=[&](const char* key){
                return h.get_i64?h.get_i64(h.userdata,key,0):0;
            };
            auto focus=value("@flag:spira.pad");
            // Runtime 25 exposes the current contact on a pan_zoom target.
            // Its zoom is fixed at 1. A lift still triggers one normal tap.
            if(value("@view_touch_down:spira-launch")){
                auto x=value("@view_touch_x:spira-launch");
                auto y=value("@view_touch_y:spira-launch");
                focus=x<0||x>=W||y<0||y>=H?0:
                    Launch::side(int(x),int(y),displayed_shift.load());
            }
            auto& page=now.launch;
            if(page.shot>=0&&painted.launcher()&&painted.launch.shot>=0&&
               playback.load()==icons::Playback::Missing)page.blocked=true;
            page.tick(focus==1||focus==2?int(focus):0,ms,now.reduced_motion,game_fps());
        }else if(!now.reduced_motion&&sequence&&painted.launcher()&&now.program!=Game::Unknown){
            // Only the checked program can confirm a launch. Guide taps,
            // guessed button mappings and temporary empty parties cannot.
            now.launch=painted.launch;
            now.launch.choose(now.program==Game::X2?2:1,ms);
        }else if(now.launch.opening){
            if(now.reduced_motion)now.launch={};
            else now.launch.advance(ms,game_fps(),painted.launch.opening);
        }
        // The asset worker cannot query view state. Sample the same camera
        // the runtime uses for its image transform, leaving pinch/pan to it.
        if(now.tab==Tab::Map&&h.get_f64){
            camera.zoom=h.get_f64(h.userdata,"@view_zoom:spira-chart",1);
            camera.x=h.get_f64(h.userdata,"@view_pan_x:spira-chart",0);
            camera.y=h.get_f64(h.userdata,"@view_pan_y:spira-chart",0);
        }
        // Coalesce motion while a local frame is still in flight. In
        // particular the first frame of a different room must have been
        // delivered before its crop and gesture target can become visible.
        const bool same_floor=now.tab==Tab::Map&&painted.tab==Tab::Map&&
            now.x2==painted.x2&&now.chart().inside()&&painted.chart().inside()&&
            now.chart().revision==painted.chart().revision;
        // The host drains images before tick(), then looks up the source
        // on a separate redraw. Present the most recent completed picture
        // while the same redraw asks the worker for its successor.
        const uint64_t ready_frame=delivered.load(std::memory_order_acquire);
        const bool launch=(now.launcher()&&painted.launcher())||
                          (now.launch.opening&&painted.launch.opening);
        const bool drawing=(same_floor||launch)&&(settle||ready_frame<sequence);
        const bool change=sequence==0||moving||(!drawing&&visible_delta(now,painted));
        // At most one cosmetic frame in flight. Skip missed frames on a slow
        // device, and never let an effect delay a touch or a live update.
        int next=phase;
        if(change&&sequence&&tapped==now.tab&&now.tab!=painted.tab&&now.program==painted.program&&
           !now.reduced_motion&&!now.launcher()){
            next=0;
            entered=clock;
        }else if(change||now.reduced_motion){
            next=Motion::end;
        }else if(phase<Motion::end&&delivered.load(std::memory_order_acquire)>=sequence){
            auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(clock-entered);
            next=int(std::min<int64_t>(Motion::end,elapsed.count()/Motion::interval));
        }
        if(change||next!=phase){
            phase=next;tapped=Tab::Collection;
            const uint64_t id=++sequence;
            if(moving||id==1||(!now.launch.opening&&painted.launch.opening)||now.program!=painted.program||now.slot()!=painted.slot()||now.x2!=painted.x2||
               (now.tab==Tab::Dialogue&&now.book().revision!=painted.book().revision)||
               (now.tab==Tab::Map&&now.chart().revision!=painted.chart().revision)||
               (now.group()>=0&&now.automatic(now.group())!=painted.automatic(now.group()))){
                required=id;settle=2;moving=false;
            }
            if(change){painted=now;content=id;}
            {
                std::lock_guard<std::mutex> guard(lock);
                pending[id%pending.size()]={painted,id,content,phase};
            }
            std::snprintf(token,sizeof(token),"module:spira:%llu",static_cast<unsigned long long>(id));
        }
        if(settle&&delivered.load(std::memory_order_acquire)>=required)--settle;
        const bool interactive=ready()&&!now.launch.opening;
        auto d=h.userdata;
        h.begin_output(d);
        const bool prefetch=launch&&ready_frame>=required&&ready_frame&&ready_frame<sequence;
        if(prefetch){
            char shown[64];
            std::snprintf(shown,sizeof(shown),"module:spira:%llu",static_cast<unsigned long long>(ready_frame));
            h.publish_text(d,"spira.frame",shown);
            h.publish_text(d,"spira.next",token);
        }else h.publish_text(d,"spira.frame",token);
        h.publish_i64(d,"spira.prefetch",prefetch);
        h.publish_i64(d,"spira.animating",phase<Motion::end);
        h.publish_i64(d,"spira.members",interactive&&now.tab==Tab::Party&&now.active()?
                      now.profile.gate(now.frame,now.party_page):0);
        const bool profile=interactive&&now.tab==Tab::Party&&now.active()&&now.profile.detail(now.frame);
        h.publish_i64(d,"spira.profile",profile);
        h.publish_i64(d,"spira.modes",profile&&now.profile.panel==PartyFocus::Panel::Modes);
        h.publish_i64(d,"spira.guidehome",interactive&&now.tab==Tab::Home&&!now.active());
        h.publish_i64(d,"spira.sequel",now.x2);
        h.publish_i64(d,"spira.hub",interactive&&now.tab==Tab::Home);
        h.publish_i64(d,"spira.launcher",interactive&&now.launcher());
        h.publish_i64(d,"spira.navigation",!now.launcher()&&!now.launch.opening);
        h.publish_i64(d,"spira.opening",now.launch.opening);
        h.publish_i64(d,"spira.switch_game",interactive&&now.can_switch_game());
        h.publish_i64(d,"spira.waiting",interactive&&now.slot()==2);
        h.publish_i64(d,"spira.overview",interactive&&now.slot()==3);
        h.publish_i64(d,"spira.fiends",interactive&&now.collecting()?int(now.fiends.page):0);
        h.publish_i64(d,"spira.back",interactive&&now.group()>=0);
        publish_flags(h);
        const auto& chart=now.chart();
        const bool map=now.tab==Tab::Map;
        const bool controls=interactive&&map&&!chart.confirm;
        atlas::Markers pins;
        if(map&&chart.inside()){
            std::lock_guard<std::mutex> guard(lock);
            pins=visible;
        }
        const bool floor=pins.matches(chart);
        h.publish_i64(d,"spira.floor",controls&&chart.can_enter()&&h.read_romfs&&
                      (!chart.inside()||floor));
        h.publish_i64(d,"spira.map",controls);
        h.publish_i64(d,"spira.service",controls&&!floor&&chart.can_cycle_service());
        // The full frame still drives image delivery. Keep the native
        // gesture target off the held image until its replacement arrives.
        h.publish_i64(d,"spira.picture",controls&&!chart.empty());
        h.publish_i64(d,"spira.local",controls&&!chart.empty());
        h.publish_i64(d,"spira.open",controls&&!chart.empty()&&chart.area()<0);
        h.publish_i64(d,"spira.here",controls&&chart.live());
        h.publish_i64(d,"spira.memory",controls&&(chart.has_memory()||chart.recalled));
        h.publish_i64(d,"spira.confirm",interactive&&map&&chart.confirm);
        h.publish_i64(d,"spira.step",controls&&(floor?pins.count>1:chart.count()>1));
        if(map){
            h.publish_i64(d,"spira.home",1);
            h.publish_i64(d,"spira.reset",2LL*chart.reset+now.x2);
            const int target=floor?std::max(0,pins.index(now.marker)):-1;
            const auto centre=floor?(pins.count?pins.items[target].center:
                                  atlas::Point{atlas::width/2,atlas::height/2}):chart.anchor();
            if(h.publish_f64){
                h.publish_f64(d,"spira.cx",double(centre.x)/atlas::width);
                h.publish_f64(d,"spira.cy",double(centre.y)/atlas::height);
            }
        }
        const bool gear=interactive&&now.tab==Tab::Loadout;
        h.publish_i64(d,"spira.loadout",gear);
        h.publish_i64(d,"spira.outfit",gear&&now.loadout.section==1&&now.active()&&
                      now.frame.loadout.gear_known);
        h.publish_i64(d,"spira.fight",gear&&now.loadout.can_switch(now));
        h.publish_i64(d,"spira.older",gear&&now.loadout.can_recall(now,1));
        h.publish_i64(d,"spira.newer",gear&&now.loadout.can_recall(now,-1));
        h.publish_i64(d,"spira.gearrows",gear?now.loadout.rows(now):0);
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
    if(p){
        auto& state=*static_cast<State*>(p);
        state.flags_page=-1;
        state.visits.attach();
        state.goals_loaded=false;
    }
}
void destroy(void* p){delete static_cast<State*>(p);}
void sample(void* p,const Host* api){static_cast<State*>(p)->poll(*api);}
void tick(void* p,const Host* api){static_cast<State*>(p)->publish(*api);}
EdenDsmodBool action(void* p,const char* op,int64_t number){
    return p&&static_cast<State*>(p)->accept(op,number);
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
    Page snap;
    {
        std::lock_guard<std::mutex> guard(state.lock);
        const auto& item=state.pending[version%state.pending.size()];
        if(item.version!=version)return false;
        snap=item;
    }
    const auto& pixels=state.motion.frame(state.art,snap.journal,host,snap.content,snap.phase).pixels;
    sink(receiver,W,H,reinterpret_cast<const uint8_t*>(pixels.data()),pixels.size()*4);
    // A late request for an old image never acknowledges a newer page.
    {
        std::lock_guard<std::mutex> guard(state.lock);
        if(version>state.delivered.load(std::memory_order_relaxed)){
            state.displayed_shift.store(snap.journal.launcher()?snap.journal.launch.shift:0);
            state.playback.store(state.art.playback());
            state.visible=state.art.markers();
            state.delivered.store(version,std::memory_order_release);
        }
    }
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
