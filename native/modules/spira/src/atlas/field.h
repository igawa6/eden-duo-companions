#pragma once
#include "scene.h"
#include "contacts.h"
#include "x/nro.h"

namespace spira::atlas {

// An active sampler is associated with one loaded program. The construction
// of a field cursor is deliberately separate from the image worker.
class Field {
    std::uint64_t prior=0,table=0,shape=0;
    Contacts actors;
    unsigned pending=0;
public:
    // Called only on the main companion thread, after an accepted roster
    // sample. Invalid or changing records clear both the position and icons.
    bool sample(const EdenDsmodHostApi&,const NroData&,const Frame&,Scene&,
                const Markers* layout=nullptr);
    void reset(){prior=table=shape=0;pending=0;actors={};}
};

} // namespace spira::atlas
