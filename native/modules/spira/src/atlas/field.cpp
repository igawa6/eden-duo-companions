#include "field.h"
#include "workers.h"
#include "x/reader.h"
#include "x2/reader.h"

namespace spira::atlas {
bool Field::sample(const EdenDsmodHostApi& h,const NroData& data,const Frame& f,Scene& result,
                   const Markers* layout){
    using namespace field;
    auto clear=[&]{reset();result={};return false;};
    if((f.game!=Game::X&&f.game!=Game::X2)||f.location<=0||f.mode==Mode::Battle||
       f.count<=0||f.count>10)return clear();
    const bool x2game=f.game==Game::X2;
    // The collection's main ID alone says nothing about the loaded field
    // program. Validate its mapped size and complete ID again on fast ticks.
    if(x2game){
        if(data.image_bytes()!=x2::detail::kImageSize||
           data.end()-data.begin()!=x2::detail::kWritableSize||
           !data.matches(h,x2::detail::kModuleBuild))return clear();
    }else if(data.image_bytes()!=x::image_size||data.end()-data.begin()!=x::data_size||
              !data.matches(h,x::program_id))return clear();
    const auto location=data.begin()+(x2game?
        x2::detail::kLiveHealth-x2::detail::kHealth:x::live_offset);
    Workers w(h,data.begin(),data.end(),x2game);
    auto same_room=[&]{
        Byte room[2];
        return w.read(location,room,2)&&half(room)==unsigned(f.location);
    };
    if(!same_room()||!w.open())return clear();
    Scene next;
    next.location=f.location;next.sequel=x2game;
    next.player.sign=Sign::Player;
    if(!w.position(w.player,next.player,&next.yaw))return clear();
    const bool scan=!pending||prior!=w.root()||table!=w.row(0)||shape!=w.shape()||
                    !result.valid(f.location,x2game)||result.player.id!=w.player;
    Contacts active;
    contact_detail::Scene controller;
    const bool interactive=contacts(w,active,scan,&actors,&controller);
    // Never retain old coordinates, service flags or interaction eligibility.
    // Only the IDs to recheck may be carried between discovery passes.
    w.guide_points(next);
    const Scene guide=next;
    // A counter can be a point trigger with no character model. Check
    // only workers named by this visit's event, never every invisible
    // point on the map. Recheck their active flags on each fast tick.
    if(interactive&&layout&&layout->location==f.location&&layout->sequel==x2game&&
       layout->trigger_count>0&&layout->trigger_count<=int(layout->triggers.size())){
        for(int i=0;i<layout->trigger_count;++i){
            const int id=layout->triggers[i];
            Actor point,check;
            if(id!=w.player&&w.position(id,point,nullptr,false,true)&&
               w.position(id,check,nullptr,false,true)&&point==check)next.insert(point);
        }
    }
    for(int k=0;k<active.count;k++){
        Actor point;
        const int id=active.rows[k];
        if(!w.position(id,point,nullptr,false))continue;
        switch(active.kinds[k]){
        case Save:point.sign=Sign::Save;break;
        case Shop:point.sign=Sign::Shop;break;
        case Inn:point.sign=Sign::Inn;break;
        case Transport:point.sign=Sign::Travel;break;
        default:point.sign=id==active.target?Sign::Talk:Sign::Person;break;
        }
        next.insert(point);
    }
    contact_detail::Scene after;
    if(interactive&&(!contact_detail::scene(w,after)||!(controller==after))){
        next=guide;
        active={};
        pending=0;
    }else if(!interactive){
        pending=0;
    }else{
        pending=scan?3:pending-1;
    }
    if(!w.unchanged()||!same_room())return clear();
    table=w.row(0);shape=w.shape();prior=w.root();
    actors=active;
    result=next;
    return true;
}
} // namespace spira::atlas
