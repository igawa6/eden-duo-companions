// ATSaveGame.Item.DragonballItems: seven DragonballItem records, distinct
// from DLC5 and the pre-replay backup. Num is zero-based, -1 before unlock.
unsigned DragonBalls(const game::Mem& m,game::U save) {
    struct Record { int32_t number,area; uint8_t spawned,pad[23]; };
    static_assert(sizeof(Record)==32);
    Record items[7]{};
    bool valid=game::Mem::Heap(save)&&m.Read(save+0x4f8f0,items);
    unsigned mask=0;
    if(valid)for(const auto& item:items){
        if(item.number<0||item.number>=7||item.area!=-1||item.spawned)continue;
        mask|=1u<<item.number;
    }
    for(int i=0;i<7;++i){
        int collected=(mask>>i)&1;
        PubI(m.h,"db.ball"+std::to_string(i),collected);
    }
    return valid?mask:128;
}

// Native art is composed on demand, then cached by the host.
bool BallImage(kk::Library& lib,const std::string& key,kk::Image& img){
    int index=0,on=0,size=54;  // an optional last part is the size
    if(std::sscanf(key.c_str(),"kk:ball:%d:%d:%d",&index,&on,&size)<2||index<0||index>=7||size<54||size>128)return false;
    const int inner=size*8/9,rim=(size-inner)/2;
    const auto fit=[](int n){return ":="+std::to_string(n)+","+std::to_string(n);};
    kk::Image stars,shine;
    if(!lib.Load(std::string("kk:x:DB01_Base0")+(on?"0":"1")+fit(size),img)||
       !lib.Load("kk:x:DB01_Star0"+std::to_string(index)+fit(inner),stars)||
       !lib.Load("kk:x:DB01_Hlight00"+fit(size),shine))return false;
    for(int y=0;y<size;++y)for(int x=0;x<size;++x){
        int pos=4*(y*size+x);
        auto* pixel=img.rgba.data()+pos;
        double edge=std::clamp(size/2.-.4-std::hypot(x-(size-1)/2.,y-(size-1)/2.),0.,1.);
        auto* star=(x>=rim&&x<rim+inner&&y>=rim&&y<rim+inner)?stars.rgba.data()+4*((y-rim)*inner+x-rim):nullptr;
        double a=star?star[3]/255.:0.;
        for(int c=0;c<3;++c){
            double value=pixel[c];
            if(star)value+=(double(on?star[c]:34)-value)*a;
            if(on)value+=(255-value)*shine.rgba[pos+3]/255.;
            pixel[c]=uint8_t(value);
        }
        pixel[3]=uint8_t(edge*255);
    }
    return true;
}
