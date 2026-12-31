namespace touch {
bool draw(kk::Library& lib,const string& key,kk::Image& img){
    int hero=0,status=0,icon=0,sel=0;
    atlas::Paint pen{lib,img};
    if(sscanf(key.c_str(),"kk:tbg:%d",&hero)==1&&hero>=0&&hero<40){
        if(!lib.Load("kk:x:Skilltree_Bg:=1536,1536",img))return false;
        for(auto l:links)if(l.actor==hero){
            int x=int((400+50*l.x)*img.w/2400.),y=int((400+50*l.y)*img.h/2400.);
            int dx=(l.x%2)?img.w/48:0,dy=(l.y%2)?img.h/48:0;
            for(int r:{4,2})pen.rect(x-dx-r,y-dy-r,2*(dx+r),2*(dy+r),r==4?0x713510:0xffda6a);
        }
        return true;
    }
    if(sscanf(key.c_str(),"kk:tn:%d:%d:%d",&status,&icon,&sel)!=3||status<1||status>5||icon<0||icon>5)return false;
    img.w=img.h=160;img.rgba.assign(160*160*4,0);
    auto disk=[&](int x,int y,int r,int col){pen.rect(x-r,y-r,r*2,r*2,col,r);};
    if(sel){disk(80,80,79,0x114760);disk(80,80,75,0x65efff);}
    disk(80,82,63,0x492219);disk(80,80,59,0xf7b94b);
    kk::Image art;
    int cell=status==1?0:status==2?3:status==4?1:2;  // the sheet has five cells across
    if(lib.Load("kk:x:Panel_Base:@"+to_string(cell*112)+",0,112,112:=116,116",art))pen.paste(22,22,art,true);
    if(status!=1){
        if(lib.Load("kk:x:Icon_Skill00:@"+to_string(icon%3*100)+","+to_string(icon/3*100)+",100,100:=76,76",art))pen.paste(42,42,art);
        disk(128,128,28,0x432116);disk(128,128,24,status==2?0xffbe86:status==3?0xaff155:status==4?0xffe339:0x84efff);
        if(status==3){
            for(int i=-12;i<=12;i++)disk(128+i,134-abs(i+4),4,0x301910);
        }else pen.label(107,127,42,status==4?"+":status==2?"!":"E",33,"301910");
    }
    return true;
}
}
