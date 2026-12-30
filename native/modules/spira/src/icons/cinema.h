#pragma once
#include "splash.h"
#include <memory>

namespace spira::icons {
inline constexpr int scenes=6;
// Only the video access units needed to display the selected second or two.
// No file handles, pointers into the host, audio tracks or on-disk caches.
using Bytes=std::vector<uint8_t>;
struct Clip {
    struct Packet {unsigned offset,size;int pts;};
    Bytes headers, payload;
    std::vector<Packet> packets;
    int first=0, center=640, span=0;
    int length() const {return span+1;}
    int target(int frame) const {return first+frame;}
};
bool demux(const EdenDsmodHostApi&,int game,int scene,Clip&);

struct Decoder {
    // A slow codec may need several short pumps. No panel, guest sample
    // or pointer from the source callback is held while it catches up.
    bool pending=false;
    int channel=0;
    virtual ~Decoder()=default;
    virtual bool frame(Clip&,int index,Photo&)=0;
};
enum class Playback { Idle, Waiting, Showing, Missing };
struct Movie {
#if !defined(__ANDROID__)
    // Desktop tools may install a local video decoder. Normal host tests
    // and the no-dependency preview can render without any media framework.
    static inline std::unique_ptr<Decoder> (*factory)()=nullptr;
#endif
    std::unique_ptr<Decoder> decoder;
    Clip clip;
    Photo still;
    Playback playback=Playback::Idle;
    int selection=-1,previous=-1;
    int length=0;
    const Photo* show(const EdenDsmodHostApi*,int game,int scene,int frame,int channel=0);
};
}
