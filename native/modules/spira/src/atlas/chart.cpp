#include "chart.h"
#include "floor.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace spira::atlas {
namespace {
double origin(double pan,int span,double zoom){
    return std::clamp(pan,0.,span*(1.-1./zoom));
}
bool valid(const Camera& view){
    return std::isfinite(view.x)&&std::isfinite(view.y)&&
           std::isfinite(view.zoom)&&view.zoom>=1&&view.zoom<=4.001;
}
} // namespace
bool Camera::project(std::int64_t payload,Point& out) const {
    // DSMod's $tap is widget-relative and packs x in the high word.
    if(payload<0||!valid(*this))return false;
    const auto tx=std::uint32_t(payload>>32),ty=std::uint32_t(payload);
    if(tx>=width||ty>=height)return false;
    const auto axis=[&](double pan,int span,int pixel){
        return int(origin(pan,span,zoom)+pixel/zoom);
    };
    out={axis(x,width,int(tx)),axis(y,height,int(ty))};
    return true;
}
bool Camera::shows(Point at,int margin) const{
    if(margin<0||!valid(*this))return false;
    const auto inside=[&](int point,double pan,int span){
        const double pos=point-origin(pan,span,zoom);
        return pos>=margin&&pos<span/zoom&&pos+margin<=span/zoom;
    };
    return inside(at.x,x,width)&&inside(at.y,y,height);
}

bool Visits::has(int room) const {
    return room>0&&room<capacity&&((data[room/bits]>>(room%bits))&1);
}
bool Visits::record(int room) {
    if(room<=0||room>=capacity||has(room))return false;
    data[room/bits]|=std::uint64_t(1)<<(room%bits);
    return true;
}
int Visits::count() const {
    int n=0;
    for(auto w:data)while(w){w&=w-1;++n;}
    return n;
}
bool Visits::beyond(const Visits& other) const {
    for(int i=0;i<words;++i)if(data[i]&~other.data[i])return true;
    return false;
}

bool Chart::known(int r,int i) const {
    const Region* a=region(sequel,r);
    return a&&i>=0&&i<a->count&&(recalled?saved:journey).has(a->places[i].room);
}
int Chart::first(int r) const {
    const Region* a=region(sequel,r);
    if(a)for(int i=0;i<a->count;++i)if(known(r,i))return i;
    return -1;
}
unsigned Chart::facilities(int r,int i) const {
    if(!known(r,i))return 0;
    return services(sequel,region(sequel,r)->places[i].room,story,chapter);
}
namespace {
// Each connection costs one step. The chart describes regional links,
// including lifts and boats. It cannot say whether a door is open.
struct Connections {
    static constexpr int capacity=int(Route{}.stops.size());
    std::array<int,capacity> parent{},distance{};
    explicit Connections(const Chart& m){
        parent.fill(-1);
        distance.fill(capacity);
        const auto* area=region(m.x2(),m.area());
        if(!area||area->count>capacity||!m.shown(m.here()))return;
        std::array<int,capacity> queue{};
        int end=0;
        queue[end++]=m.here();
        distance[m.here()]=0;
        for(int i=0;i<end;++i){
            const int from=queue[i];
            for(int k=0;k<area->link_count;++k){
                const Link link=area->links[k];
                const int to=link.a==from?link.b:link.b==from?link.a:-1;
                if(to<0||!m.shown(to)||distance[to]!=capacity)continue;
                parent[to]=from;
                distance[to]=distance[from]+1;
                queue[end++]=to;
            }
        }
    }
};
} // namespace
Route Chart::route() const{
    Route result;
    if(area()<0||!shown(here())||!shown(node)||size()>Connections::capacity)return result;
    const Connections paths(*this);
    if(paths.distance[node]==Connections::capacity)return result;
    result.count=paths.distance[node]+1;
    for(int i=node;i>=0;i=paths.parent[i])result.stops[paths.distance[i]]=i;
    return result;
}
int Chart::next_service() const{
    if(confirm||area()<0||!shown(node)||size()>Connections::capacity)return -1;
    // Cycle in increasing link distance, with unconnected stops last.
    // Recheck chapter/story conditions and the spoiler cover on each tap.
    const Connections paths(*this);
    auto rank=[&](int i){return paths.distance[i]*Connections::capacity+i;};
    auto service=[&](int i){return facilities(selected,i)&(Save|Shop|Inn|Transport);};
    const int cursor=service(node)?rank(node):-1;
    int first=-1,next=-1;
    for(int i=0;i<size();++i)if(i!=node&&service(i)){
        if(first<0||rank(i)<rank(first))first=i;
        if(rank(i)>cursor&&(next<0||rank(i)<rank(next)))next=i;
    }
    return next<0?first:next;
}
unsigned Chart::doorway(int destination)const{
    // The current room has a visible door. Only describe a public service
    // at the other end. This grants no visit, name, route or objective.
    int r=-1,i=-1;
    if(!inside()||destination==raw||!locate(sequel,destination,r,i)||r!=current)return 0;
    return services(sequel,destination,story,chapter)&(Save|Shop|Inn);
}
int Chart::size() const {
    if(!local)return region_count(sequel);
    const auto* a=region(sequel,selected);
    return a?a->count:0;
}
bool Chart::shown(int i) const {
    return local?known(selected,i):visited(i);
}
bool Chart::past(int i) const {
    // Hidden stops must be indistinguishable from unvisited ones. A world
    // area belongs to this run if any of its rooms has been seen this time.
    if(!recalled||!shown(i))return false;
    const auto* a=region(sequel,local?selected:i);
    if(local)return !journey.has(a->places[i].room);
    for(int k=0;k<a->count;++k)if(journey.has(a->places[k].room))return false;
    return true;
}
int Chart::count() const {
    int n=0;
    for(int i=0;i<size();++i)n+=shown(i);
    return n;
}
const char* Chart::name(int i) const {
    if(!shown(i))return "";
    return local?region(sequel,selected)->places[i].name:region(sequel,i)->name;
}
Point Chart::position(int i) const {
    if(!shown(i))return {-1,-1};
    if(local){
        const auto& p=region(sequel,selected)->places[i];
        // A first visit should fill the chart without advertising which
        // edge will lead somewhere. Expand the projection as the route grows.
        int l=p.x,r=p.x,t=p.y,b=p.y;
        const Region& a=*region(sequel,selected);
        for(int j=0;j<a.count;++j)if(known(selected,j)){
            const auto& q=a.places[j];
            l=std::min(l,q.x);r=std::max(r,q.x);
            t=std::min(t,q.y);b=std::max(b,q.y);
        }
        // Regional stops form a route diagram. Give their captions some
        // horizontal breathing space on the wide canvas. Only a Local
        // floor is in field coordinates and uses a single uniform scale.
        const double sx=std::min(1.9,832./std::max(1,r-l));
        const double sy=std::min(1.9,380./std::max(1,b-t));
        return {width/2+int(0.5*(2*p.x-l-r)*std::min(sx,1.8*sy)),
                height/2+int(0.5*(2*p.y-t-b)*std::min(sy,1.25*sx))};
    }
    const auto* a=region(sequel,i);
    // Ships and other unplaced scenes have their own chart margin. Avoid
    // assigning a world location to them or exposing the number still hidden.
    if(a->x<0||a->y<0){
        int n=0;
        for(int j=0;j<i;++j)if(visited(j)&&region(sequel,j)->x<0)++n;
        return {949,78+(n%8)*62};
    }
    return {76+(a->x*808)/1000,53+(a->y*458)/1000};
}
Point Chart::anchor() const {
    return shown(focus())?position(focus()):Point{width/2,height/2};
}
bool Chart::can_enter()const{
    return live()&&FloorPlan::can_load(sequel,raw);
}
void Chart::choose(int r,int i,bool detail){
    if(interior)++reset;
    interior=false;
    if(!known(r,i)){r=i=-1;detail=false;}
    if(local!=detail||(detail&&r!=selected))++reset;
    local=detail;
    selected=r;
    node=i;
    ++revision;
}
void Chart::open(){
    inspecting=false;
    confirm=false;
    if(live()){choose(current,at,true);interior=can_enter();}
    else if(known(selected,node))choose(selected,node,false);
    else {
        for(int r=0;r<region_count(sequel);++r){
            if(visited(r)){choose(r,first(r),false);++reset;return;}
        }
        choose(-1,-1,false);
    }
    ++reset;
}
void Chart::detach(){
    if(current>=0||candidate>=0||confirm)++revision;
    if(interior)++reset;
    detached=true;
    candidate=current=at=raw=-1;
    interior=false;
    confirm=false;
}
void Chart::start_over(){
    journey={};
    recalled=inspecting=false;
    detach();
    choose(-1,-1,false);
    ++reset;
}
void Chart::observe(const Frame& f,bool gap){
    if(f.game!=(sequel?Game::X2:Game::X)||f.count<=0||f.count>10)return;
    // There is no stable cross-save identifier. A different save can have
    // a longer clock despite being earlier in the story. Check a regression
    // on reattachment too, avoiding transient story changes in the field.
    // One failed sample is a gap, not a confirmed detach.
    const bool rewind=last_time>=0&&f.play_seconds>=0&&f.play_seconds<last_time;
    const bool earlier=sequel?(f.chapter>0&&f.chapter<chapter)
                              :(f.story>=0&&f.story<story);
    if(rewind||(detached&&earlier))start_over();
    detached=false;
    if(f.play_seconds>=0)last_time=f.play_seconds;
    if(story!=f.story||chapter!=f.chapter){
        story=f.story;chapter=f.chapter;
        ++revision;
    }
    int r=-1,i=-1;
    if(!locate(sequel,f.location,r,i)){
        if(current!=-1){
            if(interior)++reset;
            interior=false;current=at=raw=-1;++revision;
        }
        candidate=-1;
        return;
    }
    // Room slots briefly hold intermediary scene IDs while loading. Require
    // two consecutive validated samples before they can uncover anything.
    if(gap||candidate!=f.location){
        candidate=f.location;
        if(current!=r||at!=i||raw!=f.location){
            if(interior)++reset;
            interior=false;current=at=raw=-1;++revision;
        }
        return;
    }
    if(current==r&&at==i&&raw==f.location)return;
    const auto* a=region(sequel,r);
    if(!a||i<0||i>=a->count)return;
    const int id=a->places[i].room;
    if(id<=0||id>=Visits::capacity)return;
    // The player may be inspecting another region or following a route.
    // Keep that selection while the live origin changes beneath it.
    const bool browsing=inspecting&&known(selected,node);
    const auto before=browsing?anchor():Point{};
    journey.record(id);
    saved.record(id);
    current=r;at=i;raw=f.location;
    if(!has_memory())recalled=confirm=false;
    if(browsing){
        // A discovery can rescale the route diagram. Restore the full map
        // only if the target moved in the new projection.
        const auto after=anchor();
        if(after.x!=before.x||after.y!=before.y)++reset;
        ++revision;
        return;
    }
    const bool new_area=r!=selected;
    // A new room can change the projection of *all* visited rooms. A
    // close-up of the old layout could otherwise show no markers at all.
    if(local&&!new_area)++reset;
    choose(r,i,local||new_area);
    interior=local&&can_enter();
    confirm=false;
}
bool Chart::act(int cmd,const Camera& camera){
    if(confirm){
        if(cmd!=6&&cmd!=7)return false;
        confirm=false;
        if(cmd==7&&has_memory()){
            recalled=true;
            ++reset;
            if(!known(selected,node))open();
        }
        ++revision;
        return true;
    }
    switch(cmd){
    case 0: // World
        if(local)choose(selected,node,false);
        inspecting=known(selected,node);
        return true;
    case 1: // Regional routes
        if(!known(selected,node))return false;
        inspecting=true;
        choose(selected,node,true);return true;
    case 8: // Actual layout of the current room
        if(!can_enter())return false;
        open();return true;
    case 9: {
        const int stop=next_service();
        if(stop<0)return false;
        // Local marker gestures are handled on the delivered floor. A
        // regional gesture may be using an unavailable floor's fallback.
        inspecting=true;interior=false;
        choose(selected,stop,true);
        if(!camera.shows(anchor()))++reset;
        return true;
    }
    case 2: // Here
        if(!live())return false;
        open();return true;
    case 3: // Past visits
        if(recalled){recalled=false;open();}
        else if(has_memory()){confirm=true;++revision;}
        else return false;
        return true;
    case 4: case 5: { // Step only through known places, including close pairs.
        const int n=size(),step=cmd==4?-1:1;
        for(int k=1;k<n;++k){
            int i=(focus()+n+k*step)%n;
            if(!shown(i))continue;
            inspecting=true;interior=false;
            if(local)choose(selected,i,true);
            else choose(i,i==current?at:first(i),false);
            if(!camera.shows(anchor()))++reset;
            return true;
        }
        return false;
    }
    default:return false;
    }
}
Labels Chart::labels() const {
    // The drawing and touch paths use the same layout. Give the selection
    // and the live marker first choice of space, then fill the remaining
    // gaps. The arrows still reach every unlabelled, visible marker.
    Labels boxes{},pins{};
    const int n=std::min(size(),int(boxes.size()));
    bool inset=false;
    for(int i=0;i<n;++i)if(shown(i)){
        auto p=position(i);
        const int radius=local?32:(i==focus()||i==here()?26:20);
        if(!local&&region(sequel,i)->x<0){
            inset=true;boxes[i]={p.x+20,p.y-21,173,42};continue;
        }
        const int flag=i==here()?std::max(0,40-radius):0;
        pins[i]={p.x-radius,p.y-radius-flag,radius*2+1,radius*2+1+flag};
    }
    auto place=[&](int k){
        if(k<0||k>=n||!pins[k].w||boxes[k].w)return;
        const auto point=position(k);
        const int x=point.x,y=point.y;
        int estimate=26;
        for(const char* c=name(k);*c;++c){
            if(std::strchr("ilIjt .,'",*c))estimate+=7;
            else if(std::strchr("MWmw",*c))estimate+=16;
            else estimate+=12;
        }
        const int w=std::clamp(estimate,80,277);
        const int h=37,dist=local?37:29;
        const int edge=inset?918:width-10;
        auto fits=[&](Box b){
            if(b.x<10||b.x+b.w>edge||b.y<10||b.y+b.h>height-10)return false;
            if(b.intersects({0,0,303,54})||b.intersects({10,height-144,141,135}))return false;
            for(int j=0;j<n;++j)if(b.intersects(pins[j])||b.intersects(boxes[j]))return false;
            return true;
        };
        const int above=k==here()?45:dist;
        for(int dx:{-w/2,8-w,-8}){
            for(int dy:{dist,-h-above}){
                Box b{x+dx,y+dy,w,h};
                if(fits(b)){boxes[k]=b;return;}
            }
            if(dx==-w/2)for(int side:{dist,-w-dist}){
                Box b{x+side,y-h/2,w,h};
                if(fits(b)){boxes[k]=b;return;}
            }
        }
        if(!local)return;
        // A short leader can reach a free gap on either side of a cluster.
        for(int dy:{-h-19,19,-h-37,37})for(int dx:{dist,-w-dist}){
            Box b{x+dx,y+dy,w,h};
            if(fits(b)){boxes[k]=b;return;}
        }
    };
    place(focus());place(here());
    for(int k=0;k<n;++k)place(k);
    return boxes;
}
bool Chart::pick(std::int64_t payload,const Camera& view){
    Point hit{};
    if(confirm||!view.project(payload,hit))return false;
    const int radius=std::max(29,int(52/view.zoom));
    int best=-1, distance=radius*radius+1;
    for(int i=0;i<size();++i){
        if(!shown(i))continue;
        const auto p=position(i);
        const int dx=p.x-hit.x,dy=p.y-hit.y,d=dx*dx+dy*dy;
        if(d<distance){distance=d;best=i;}
    }
    if(distance>29*29){
        const auto used=labels();
        for(int i=0;i<int(used.size());++i)if(used[i].includes(hit)){best=i;break;}
    }
    if(best<0)return false;
    inspecting=true;interior=false;
    if(local)choose(selected,best,true);
    else choose(best,best==current?at:best==selected?node:first(best),true);
    return true;
}
} // namespace spira::atlas
