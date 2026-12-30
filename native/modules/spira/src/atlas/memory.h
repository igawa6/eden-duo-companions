#pragma once
#include "chart.h"
#include <cstdio>

namespace spira::atlas {
// These are DSMod's own persistent flags. The package has no file access
// and no guest-write hook. The host restores them before the first sample.
class Memory {
    using Host=EdenDsmodHostApi;
    Visits stored[2]{};
    bool loaded=false;
    static void key(char (&out)[48],int title,int word){
        std::snprintf(out,sizeof(out),"@flag:spira.atlas.%d.%d",title+1,word);
    }
public:
    void attach(){loaded=false;}
    void restore(const Host& h,Chart (&charts)[2]){
        if(loaded||!h.get_i64)return;
        for(int t=0;t<2;t++)for(int w=0;w<Visits::words;w++){
            char id[48];key(id,t,w);
            const auto value=h.get_i64(h.userdata,id,0);
            auto& bits=stored[t].data[w];
            bits=value>=0&&value<(INT64_C(1)<<Visits::bits)?std::uint64_t(value):0;
            // Ignore stale, unknown or alias bits from an incompatible
            // index. They cannot create a phantom chart with no markers.
            for(int b=0;b<Visits::bits&&bits;++b){
                const auto bit=UINT64_C(1)<<b;
                if(!(bits&bit))continue;
                int room=w*Visits::bits+b;
                int r,i;
                if(!locate(t,room,r,i)||region(t,r)->places[i].room!=room)bits&=~bit;
            }
            if(bits&~charts[t].saved.data[w]){
                charts[t].saved.data[w]|=bits;
                ++charts[t].revision;
            }
        }
        loaded=true;
    }
    bool publish(const Host& h,const Chart (&charts)[2],bool sync=false,bool mirror=false){
        if(loaded&&h.get_i64){
            for(int t=0;t<2;++t)for(int w=0;w<Visits::words;++w){
                auto& seen=stored[t].data[w];
                const auto word=charts[t].saved.data[w];
                if(word==seen)continue;
                // Only revisit an unacknowledged word. A restored map never
                // schedules a write, nor do zooming and browsing the map.
                char id[48];key(id,t,w);
                if(h.get_i64(h.userdata,id,-1)==static_cast<std::int64_t>(word))seen=word;
                else sync=true;
            }
        }
        h.publish_i64(h.userdata,"spira.atlas.sync",sync);
        if(sync||mirror){
            for(int t=0;t<2;++t)for(int w=0;w<Visits::words;++w){
                char id[48];key(id,t,w);
                h.publish_i64(h.userdata,id+6,static_cast<std::int64_t>(charts[t].saved.data[w]));
            }
        }
        return sync||mirror;
    }
};
} // namespace spira::atlas
