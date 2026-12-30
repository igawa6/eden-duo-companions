#include "cinema.h"
#if defined(__ANDROID__)
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <new>
#include <pthread.h>

namespace spira::icons {
namespace {
using Format=std::unique_ptr<AMediaFormat,decltype(&AMediaFormat_delete)>;
struct Avc {
    AMediaCodec* codec=nullptr;
    unsigned cursor=0;
    bool started=false,eos=false;
    ~Avc(){
        if(started)AMediaCodec_stop(codec);
        if(codec)AMediaCodec_delete(codec);
    }
    bool setup(const Clip& clip){
        // Prefer the platform software decoder. Do not take a hardware
        // surface away from the game. No audio decoder is ever created.
        for(auto name:{"c2.android.avc.decoder","OMX.google.h264.decoder"}){
            codec=AMediaCodec_createCodecByName(name);
            if(codec)break;
        }
        if(!codec)return false;
        Format fmt(AMediaFormat_new(),AMediaFormat_delete);
        if(!fmt)return false;
        auto* f=fmt.get();
        AMediaFormat_setString(f,"mime","video/avc");
        AMediaFormat_setInt32(f,"width",1280);
        AMediaFormat_setInt32(f,"height",720);
        AMediaFormat_setInt32(f,"color-format",19); // planar YUV420
        AMediaFormat_setInt32(f,"max-input-size",1024*1024);
        auto& h=clip.headers;
        // Parameter sets are separated by an Annex B start code. Internal
        // emulation prevention bytes keep it unique inside either unit.
        constexpr uint8_t prefix[]={0,0,0,1};
        auto split=std::search(h.begin()+5,h.end(),prefix,prefix+4);
        if(split==h.end())return false;
        size_t first=split-h.begin();
        AMediaFormat_setBuffer(f,"csd-0",h.data(),first);
        AMediaFormat_setBuffer(f,"csd-1",h.data()+first,h.size()-first);
        if(AMediaCodec_configure(codec,f,nullptr,nullptr,0)!=AMEDIA_OK)return false;
        started=AMediaCodec_start(codec)==AMEDIA_OK;
        return started;
    }
    bool copy(size_t index,const AMediaCodecBufferInfo& info,Photo& out){
        Format fmt(AMediaCodec_getOutputFormat(codec),AMediaFormat_delete);
        if(!fmt)return false;
        auto integer=[&](const char* key,int fallback=0){
            int32_t v;
            return AMediaFormat_getInt32(fmt.get(),key,&v)?v:fallback;
        };
        int format=integer("color-format");
        int stride=integer("stride",1280),rows=integer("slice-height",720);
        if(!rows)rows=720;
        if(integer("width")!=1280||integer("height")!=720||
           (format!=19&&format!=21)||stride<1280||stride>2048||rows<720||rows>1024||
           (stride&1)||(rows&1)||info.offset<0)return false;
        size_t n=0;
        const auto* buf=AMediaCodec_getOutputBuffer(codec,index,&n);
        const unsigned plane=stride*rows;
        if(!buf||unsigned(info.offset)>n||n-info.offset<plane*3/2)return false;
        const auto* y=buf+info.offset;
        const auto* u=y+plane;
        const auto* v=u+(format==19?plane/4:1);
        out.resize(1280,720);
        const auto sat=[](int a){return unsigned(std::clamp(a>>8,0,255));};
        const bool hd=integer("color-standard",1)==1;
        for(int row=0;row<720;++row){
            auto* dst=out.pixels.data()+row*1280;
            for(int x=0;x<1280;++x){
                int chroma=(row/2*(stride/2)+x/2)*(format==19?1:2);
                int a=int(u[chroma])-128,b=int(v[chroma])-128;
                int l=298*(int(y[row*stride+x])-16)+128;
                *dst++=0xff000000u|sat(l+(hd?459:409)*b)|
                    (sat(l-(hd?55:100)*a-(hd?136:208)*b)<<8)|(sat(l+(hd?541:516)*a)<<16);
            }
        }
        return true;
    }
    bool decode(const Clip& clip,int target,Photo& out,const std::atomic<bool>& stop){
        if(!started&&!setup(clip))return false;
        using Clock=std::chrono::steady_clock;
        auto last=Clock::now();
        while(!stop.load(std::memory_order_relaxed)){
            bool pushed=false;
            if(!eos){
                auto i=AMediaCodec_dequeueInputBuffer(codec,0);
                if(i>=0){
                    if(cursor==clip.packets.size()){
                        if(AMediaCodec_queueInputBuffer(codec,i,0,0,0,
                             AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)!=AMEDIA_OK)return false;
                        eos=true;
                    }else{
                        const auto& p=clip.packets[cursor++];
                        size_t n=0;
                        auto* data=AMediaCodec_getInputBuffer(codec,i,&n);
                        if(!data||p.size>n||p.pts<0)return false;
                        std::memcpy(data,clip.payload.data()+p.offset,p.size);
                        if(AMediaCodec_queueInputBuffer(codec,i,0,p.size,
                            int64_t(p.pts)*1001000/30,0)!=AMEDIA_OK)return false;
                    }
                    pushed=true;last=Clock::now();
                }else if(i!=AMEDIACODEC_INFO_TRY_AGAIN_LATER)return false;
            }
            AMediaCodecBufferInfo info{};
            auto i=AMediaCodec_dequeueOutputBuffer(codec,&info,pushed?0:1000);
            if(i>=0){
                last=Clock::now();
                const bool ready=info.size>0&&info.presentationTimeUs>=int64_t(target)*1001000/30;
                bool ok=ready&&copy(i,info,out);
                AMediaCodec_releaseOutputBuffer(codec,i,false);
                if(ready||info.flags&AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)return ok;
            }else if(i!=AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED&&
                     i!=AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED&&
                     i!=AMEDIACODEC_INFO_TRY_AGAIN_LATER)return false;
            if(Clock::now()-last>std::chrono::milliseconds(300))return false;
        }
        return false;
    }
};

// Each stream can prepare two frames ahead. Nothing here can call into
// the host. The packet bytes belong to the decoder until its thread exits.
// Late frames are dropped instead of slowing down the other panel.
struct Android final: Decoder {
    struct Slot {Photo picture;int frame=-1;};
    static constexpr int depth=3;
    Slot ring[depth];
    int read=0,count=0,wanted=0;
    std::mutex lock;
    std::condition_variable room;
    std::atomic<bool> stop{false};
    bool running=false,done=false;
    pthread_t thread{};
    Clip stream;
    ~Android(){
        if(!running)return;
        {
            std::lock_guard<std::mutex> guard(lock);
            stop=true;
        }
        room.notify_one();
        pthread_join(thread,nullptr);
    }
    void produce(){
        Avc codec;
        for(int k=0;k<stream.length();k++){
            std::unique_lock<std::mutex> guard(lock);
            room.wait(guard,[&]{return count<depth||stop.load();});
            if(stop)break;
            k=std::max(k,wanted);
            const int target=stream.target(k);
            auto& slot=ring[(read+count)%depth];
            guard.unlock();
            if(!codec.decode(stream,target,slot.picture,stop))break;
            guard.lock();
            slot.frame=k;
            ++count;
        }
        std::lock_guard<std::mutex> guard(lock);
        done=true;
    }
    bool frame(Clip& clip,int target,Photo& out) override{
        if(!running){
            stream=std::move(clip);
            wanted=target;
            auto run=[](void* data)->void*{
                static_cast<Android*>(data)->produce();
                return nullptr;
            };
            if(pthread_create(&thread,nullptr,run,this))return false;
            running=true;
        }
        std::unique_lock<std::mutex> guard(lock);
        wanted=target;
        if(!count||ring[read].frame>target){
            pending=!done||count>0;
            return false;
        }
        while(count>1&&ring[(read+1)%depth].frame<=target){
            read=(read+1)%depth;
            --count;
        }
        std::swap(out,ring[read].picture);
        read=(read+1)%depth;
        --count;
        pending=false;
        guard.unlock();
        room.notify_one();
        return true;
    }
};
}
std::unique_ptr<Decoder> android_decoder(){return std::unique_ptr<Decoder>(new(std::nothrow) Android);}
} // namespace spira::icons
#endif
