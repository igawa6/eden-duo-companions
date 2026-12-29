#include "view.h"
#include "journal_icons.h"
#include "digits.h"
#include "menu_labels.h"
#include "overlay.h"

namespace spira::ui {
namespace {
using std::string;
using std::to_string;
int class_icon(const char* n) {
    if(!n)return 11;
    for(auto a: {std::pair<const char*,int>{"Yuna",4},{"Tidus",3},{"Wakka",5},{"Auron",3},
            {"Kimahri",6},{"Rikku",7},{"Lulu",11},{"Paine",3}})
        if(!std::strcmp(n,a.first))return a.second;
    return 2;
}
// Tint only the interval between the last two sampled values. Keep a
// signed amount even if the difference is smaller than a single pixel.
void recent_stat(Canvas& c,icons::Typeface& font,const EdenDsmodHostApi* host,bool x2,
                 int x,int y,int w,int h,uint32_t value,uint32_t maximum,int change) {
    if(!change||!maximum)return;
    auto position=[&](int n){return int((int64_t(w)*n+maximum/2)/maximum);};
    const int a=position(value),b=position(int(value)-change);
    if(a!=b)c.grad(x+std::min(a,b),y,std::abs(a-b),h,change<0?0xffc4ab:0xf1fff2,
                   change<0?0xd95348:0x6ffbba,219,211);
    const string delta=(change>0?"+":"")+to_string(change);
    const Color tint=change>0?0x9dffce:0xffb296;
    // X-2 leaves space after the HP/MP label even with five-digit HP.
    const int left=x2?x+88:x,base=x2?y-16:y+52;
    if(!font.draw(host,x2,c.pixels.data(),W,H,left,base,delta,x2?25:22,x2?145:121,tint))
        c.type(x2?strong32:strong29,left,base,delta,tint);
}

// X combat reads across the row, in the same order as the upper HUD.
// Maxima and last changes have their own baseline so digits never shift.
void battle_stat(Canvas& c,icons::Menu& menu,icons::Typeface& font,const EdenDsmodHostApi* host,
                 int i,int cy,uint32_t value,uint32_t maximum,int change) {
    const int left=i?884:551, right=left+270;
    const bool low=!i&&maximum&&value*4<maximum;
    const Color hue=low?0xff8779:i?0xc296ff:0x76edbf;
    if(!menu_labels::stats[0][i].draw(c,menu,host,left,cy-48,37))
        c.type(strong40,left,cy-16,i?"MP":"HP",hue);
    int size=52;
    while(size>24&&digit_width(false,value,size)>192)--size;
    if(!(value||maximum)||!digits(c,menu,host,false,value,right,cy-10,size))
        c.type(strong54,right,cy-15,maximum||value?to_string(value):"--",low?0xffada6:white,Right);

    const int w=right-left;
    bar(c,left,cy+3,w,10,maximum?float(value)/maximum:0,hue);
    recent_stat(c,font,host,false,left,cy+3,w,10,value,maximum,change);
    const string cap=maximum?"/ "+to_string(maximum):"/ --";
    if(!font.draw(host,false,c.pixels.data(),W,H,right,cy+55,cap,22,138,pale,Right))
        c.type(body31,right,cy+55,cap,pale,Right);
}

void field_stat(Canvas& c,icons::Menu& menu,icons::Typeface& font,const EdenDsmodHostApi* host,
                bool x2,bool reserve,int i,int y,uint32_t value,uint32_t maximum,int change) {
    const int x=x2?548:663,end=1155;
    const bool dark=x2||reserve;
    const float ratio=maximum?float(value)/maximum:0;
    const bool low=!i&&maximum&&ratio<.25f;
    const Color hue=i?(x2?0x85eaca:0xc296ff):low?0xff8c88:x2?0xffd563:0x76edbf;
    if(!menu_labels::stats[x2][i].draw(c,menu,host,x,y-28,35))
        c.type(strong36,x+1,y,i?"MP":"HP",
               dark?hue:i?0x56288d:low?0x942539:0x085041,Left,1,255,dark);
    auto amount=[&](uint32_t v,int right,int height,Color col,const Face& face){
        const string text=maximum||v?to_string(v):"--";
        if(x2&&maximum&&digits(c,menu,host,true,v,right,y+4,height))return;
        if(dark)col=low?0xffada6:white;
        if(!font.draw(host,x2,c.pixels.data(),W,H,right,y,text,height,154,col,Right,255,dark))
            c.type(face,right,y,text,col,Right,0,255,dark);
    };
    amount(value,965,36,low?0x942539:0x11142d,strong46);
    amount(maximum,end,30,0x343954,body38);
    c.line(987,y+4,1001,y-30,2.3f,dark?pale:0x353652,211);
    bar(c,x,y+16,end-x,13,ratio,hue);
    if(x2)recent_stat(c,font,host,true,x,y+16,end-x,13,value,maximum,change);
}

void character_trim(Canvas& c,const Palette& p,int x,int y,int r,bool x2,Color hue) {
    if(x2) {
        for(int j=0;j<3;j++){
            int d=r+6+j*4;
            c.arc(x,y,d,d,195+j*18,335+j*19,j==0?4:1.4f,j?gold:hue,184);
            c.arc(x,y,d,d,25+j*15,160+j*12,j==0?3:1.5f,j?hue:gold,176);
        }
        for(int i:{-1,1}) c.gem(x+i*(r+9),y,5,9,gold);
    }else{
        c.ring(x,y,r+6,2.2f,0x171831,197);
        c.arc(x,y,r+6,r+6,192,338,2,p.mist,189);
        c.arc(x,y,r+6,r+6,16,157,1.6f,hue,167);
    }
    if(x2)c.sparkle(x+int(.64f*r),y-int(.83f*r),11,white);
}

} // namespace

// Home and X's field and battle rows share the same unmasked face and
// fallback initial. Keep both anchored to the same square inside the row.
void View::row_portrait(const Member& m,int left,int bottom,int radius,const Host* host){
    const int cx=left+radius,cy=bottom-radius;
    if(!m.name||(p.sequel&&!m.status)||
       !portraits.draw(host,p.sequel,m.name,c.pixels.data(),W,H,cx,cy,radius,
                       m.status,icons::PortraitShape::Full)){
        label(host,display71,cx,cy+24,m.name?string(m.name,1):"?",110,white,Center);
    }
}

void View::member(const Member& m,const Recent& recent,int y,int h,int idx,bool x2,bool battle,const Host* host){
    const bool ko=m.hp==0&&m.max_hp!=0;
    const int cy=y+h/2;
    // X fills each row to the lower bevel, including the taller rows on
    // short rosters. X-2 reserves space for dressphere names beside the art.
    const int portrait=x2?std::min(129,(h-14)/2):(h-14)/2;
    const int edge=45+2*portrait,bottom=y+h-7;
    const int left=edge+(!x2&&h>226?15:24);
    if(x2){
        c.hgrad(45,y+6,2*portrait+78,h-13,ko?0xa74444:0xf1d593,0xc9b67f,98,0);
        c.hgrad(edge,cy-77,526-edge,56,0x141113,0x24221f,146,15);
        c.hgrad(edge,cy-21,526-edge,1,p.mist,p.edge,130,21);
        const int cx=45+portrait;
        if(!m.status||!portraits.draw(host,true,m.name,c.pixels.data(),W,H,cx,bottom-portrait,
                                      portrait,m.status,icons::PortraitShape::Full)){
            const int radius=h>300?108:h>226?91:75;
            const Color tint=ko?0xff898f:!m.active?p.edge:idx==1?p.spark:idx==2?0xdabaff:p.hot;
            orb(c,cx,cy,radius+2,tint);
            emblem(c,cx,cy,int(radius*.66f),class_icon(m.name),white);
            character_trim(c,p,cx,cy,radius,true,tint);
        }
    }else{
        const Color tint=ko?0xff9386:0x9feaff;
        c.hgrad(45,y+7,2*portrait+57,h-14,tint,tint,62,0);
        row_portrait(m,45,bottom,portrait,host);
    }
    const bool show_gauge=!x2&&m.gauge>=0;
    const bool stacked=show_gauge&&h>226;
    const int name_y=cy-(stacked?36:0);
    const string name=m.name?m.name:"Party member";
    const int width=513-left;
    const auto& face_font=Canvas::width(strong54,name)<=width?strong54:
                          Canvas::width(strong46,name)<=width?strong46:
                          Canvas::width(strong36,name)<=width?strong36:strong29;
    label(host,face_font,left,name_y-(show_gauge||x2?27:4),name,width,ko?0xffbab8:white);
    const char* sub=ko?"KO":m.status?m.status:m.active?"Front line":"Reserve";
    const auto& role=Canvas::width(body34,sub)<=width?body34:body28;
    label(host,role,left+1,name_y+(show_gauge||m.level>0?12:x2?24:42),sub,width,ko?0xffbeb6:p.mist);
    if(show_gauge){
        // Tall portraits leave a narrower text column. As on Home, put
        // the percentage below the label instead of shrinking the lettering.
        const int space=width-(stacked?0:58);
        const int od_height=std::min(23,space*37/252);
        const int base=cy+(stacked?20:52);
        if(!menu_labels::overdrive.draw(c,menu,host,left,base-od_height,od_height))
            label(host,strong23,left,base-4,"Overdrive",space,gold);
        if(stacked)label(host,strong36,left+width/2,cy+64,to_string(m.gauge)+"%",width,gold,Center);
        else label(host,strong23,512,cy+48,to_string(m.gauge)+"%",55,gold,Right);
        bar(c,left+1,cy+(stacked?82:61),width-3,9,m.gauge*.01f,m.gauge==100?0xffde62:0xfc944d);
    }else if(x2&&m.level>0){
        if(!menu_labels::level.draw(c,menu,host,left+1,cy+31,30))c.type(strong29,left,cy+56,"Lv.",gold);
        label(host,strong32,left+61,cy+56,to_string(m.level),89);
    }
    if(x2||battle){
        c.grad(526,y+12,1,h/2-12,p.edge,p.mist,0,117);
        c.grad(526,cy,1,h/2-12,p.mist,p.edge,117,0);
    }
    if(battle&&!x2){
        battle_stat(c,menu,font,host,0,cy,m.hp,m.max_hp,recent.hp.amount);
        battle_stat(c,menu,font,host,1,cy,m.mp,m.max_mp,recent.mp.amount);
        return;
    }
    const int gap=h>226?53:41;
    field_stat(c,menu,font,host,x2,!m.active,0,cy-gap,m.hp,m.max_hp,battle?recent.hp.amount:0);
    field_stat(c,menu,font,host,x2,!m.active,1,cy+gap,m.mp,m.max_mp,battle?recent.mp.amount:0);
}

// Keep the chosen ally visible while statuses change. The two equipment
// slots use the same owner checks and game text as Loadout.
void View::status(const Journal& j,const Host* host){
    const auto& f=j.frame;
    const int index=j.profile.index;
    const auto& m=f.party[index];
    const auto& recent=j.recent[index];
    const bool ko=m.max_hp&&!m.hp;
    const Color tint=ko?0xff9894:j.x2?p.hot:p.spark;
    auto fit=[&](const Face& face,int x,int y,string s,int width,Color color,Align align=Left){
        if(Canvas::width(face,s)>width){
            while(!s.empty()&&Canvas::width(face,s+"...")>width)s.pop_back();
            s+="...";
        }
        label(host,face,x,y,s,width,color,align);
    };
    profile_header(j,host);
    const bool details=j.profile.detail(f);
    if(details&&j.profile.panel==PartyFocus::Panel::Modes){
        modes(j,m,host);
        return;
    }

    if(j.x2)window(c,p,43,257,1154,427);
    else{
        c.grad(43,257,1154,427,0x414679,0x151731,222,245);
        overlay(menu,host,c.pixels.data(),W,H,{43,257,1154,427},Overlay::Stat,122);
        c.hgrad(43,257,1154,2,p.mist,p.edge,206,74);
        c.fill(43,681,1154,2,p.edge,145);
    }
    // Keep the portrait, the name block and each stat in fixed positions as
    // the player pages between allies, including those without a status.
    const int cx=255,cy=412,r=148;
    c.disc(cx,cy,155,tint,130,true);
    if((j.x2&&!m.status)||!m.name||
       !portraits.draw(host,j.x2,m.name,c.pixels.data(),W,H,cx,cy,r,m.status,icons::PortraitShape::Full)){
        orb(c,cx,cy,120,tint);
        emblem(c,cx,cy,75,class_icon(m.name),white);
        character_trim(c,p,cx,cy,118,j.x2,tint);
    }
    const char* role=m.status&&*m.status?m.status:
        details?(m.active?"Front line":"Reserve"):nullptr;
    const bool subtitle=role!=nullptr;
    c.grad(46,560,419,120,j.x2?0x191813:0x1a1d49,p.abyss,196,223);
    rail(c,p,46,560,419);
    fit(j.x2?display55:strong54,cx,subtitle?613:635,m.name?m.name:"Party member",378,white,Center);
    if(subtitle)fit(body34,cx,656,role,374,ko?0xff9894:p.mist,Center);
    c.grad(467,276,1,194,p.edge,p.mist,0,161);
    c.grad(467,470,1,194,p.mist,p.edge,161,0);
    if(details&&j.profile.panel==PartyFocus::Panel::Growth){
        growth(m,host);
        return;
    }

    for(int i=0;i<2;i++){
        const int y=339+i*136;
        const auto value=i?m.mp:m.hp,limit=i?m.max_mp:m.max_hp;
        const int change=i?recent.mp.amount:recent.hp.amount;
        const bool valid=limit&&value<=limit;
        const bool silver=!j.x2&&f.mode!=Mode::Battle&&m.active;
        if(silver)formation_strip(c,504,y-55,654,69,630,43);
        const Color color=i?(j.x2?0x85eaca:0xc296ff):valid&&value*4<limit?0xff9381:j.x2?0xffd563:0x76edbf;
        if(!menu_labels::stats[j.x2][i].draw(c,menu,host,513,y-35,42))
            label(host,strong46,513,y,i?"MP":"HP",109,color);
        const Color figure=silver?(!i&&valid&&value*4<limit?0x942539:0x11142d):white;
        if(silver||!valid||!digits(c,menu,host,j.x2,value,943,y+5,49))
            label(host,strong54,943,y,valid?to_string(value):"--",234,figure,Right,255,!silver);
        c.line(976,y+4,995,y-37,2.5f,silver?0x353652:p.mist,185);
        label(host,body38,1144,y,valid?to_string(limit):"--",140,silver?0x343954:p.mist,Right,255,!silver);
        bar(c,513,y+17,637,15,valid?float(value)/limit:0,color);
        if(!valid)continue;
        const string delta=(change>0?"+":"")+to_string(change);
        const string missing=value==limit?"Full":status_amount(limit-value)+" to full";
        label(host,strong26,514,y+66,to_string(100*value/limit)+"%",122,color);
        if(change)label(host,strong29,832,y+66,delta,157,change>0?0x9dffce:0xffb296,Center);
        label(host,body28,1150,y+66,missing,231,p.mist,Right);
    }
    rail(c,p,506,568,651);
    if(j.x2){
        if(!menu_labels::level.draw(c,menu,host,514,598,38))label(host,strong36,514,630,"Lv.",81,gold);
        label(host,strong40,595,630,m.level>0?to_string(m.level):"--",115);
        if(f.chapter>0){
            if(!menu_labels::chapter.draw(c,menu,host,909,597,40))label(host,strong36,909,630,"Chapter",162,gold);
            label(host,strong40,1150,630,to_string(f.chapter),65,white,Right);
        }
    }else{
        if(!menu_labels::overdrive.draw(c,menu,host,514,592,30))
            label(host,strong36,514,620,"Overdrive",290,gold);
        if(details&&m.growth.equipped())
            label(host,body31,878,620,drive_name(m.growth),220,white,Center);
        label(host,strong32,1150,620,m.gauge>=0?to_string(m.gauge)+"%":"--",160,gold,Right);
        bar(c,513,639,637,12,std::max(0,m.gauge)*.01f,m.gauge==100?gold:0xfc944d);
    }
    Loadout cursor;
    cursor.section=1;
    cursor.wearer=index;
    const auto outfit=cursor.outfit(j);
    for(int i=0;i<2;i++){
        const int x=43+i*583,k=outfit.worn[i];
        if(j.x2)window(c,p,x,700,571,232);
        else{
            c.grad(x,700,571,232,p.field,p.abyss,205,239);
            c.fill(x,700,571,1,p.edge,177);
            c.fill(x,931,571,1,ink,236);
        }
        c.hgrad(x+1,702,568,55,ink,p.dusk,171,73);
        emblem(c,x+43,730,22,j.x2?7:i?6:3,gold);
        label(host,strong29,x+83,741,j.x2?"Accessory "+to_string(i+1):i?"Armor":"Weapon",410,gold);
        if(outfit.wearer!=index||k<0){
            label(host,body34,x+34,817,outfit.wearer==index?"Empty":"Unavailable",495,p.edge);
            continue;
        }
        const auto& piece=f.loadout.gear[k];
        const auto name=gear_names.name(host,f.game,piece);
        fit(strong36,x+32,809,name.empty()?"Item "+to_string(k+1):name,512,white);
        if(j.x2){
            auto text=gear_names.detail(host,f.game,piece);
            size_t at=text.size();
            while(at!=string::npos&&Canvas::width(body28,text.substr(0,at))>507)
                at=at?text.rfind(' ',at-1):string::npos;
            fit(body28,x+33,858,text.substr(0,at),507,p.mist);
            if(at<text.size())fit(body28,x+33,895,text.substr(at+1),507,p.mist);
        }else{
            if(!piece.slots)label(host,body28,x+32,858,"No ability slots",441,p.mist);
            for(int s=0;s<std::min<int>(piece.slots,4);s++){
                const int u=x+40+259*(s%2),v=852+43*(s/2);
                auto id=piece.abilities[s];
                c.ring(u,v,9,2,id?gold:p.edge);
                if(id)c.disc(u,v,5,gold);
                auto ability=id?spira::loadout::ability(f.game,id):"Empty slot";
                fit(body24,u+20,v+8,ability.empty()?"Unknown":ability,218,id?white:p.edge);
            }
        }
    }
}

void View::party(const Journal& j,const Host* host){
    if(j.profile.open()&&j.profile.index<j.frame.count){status(j,host);return;}
    const auto& f=j.frame;
    int from=j.party_page*3,n=std::min(3,f.count-from);
    int active=0;
    for(int i=0;i<f.count;i++)active+=f.party[i].active;
    if(j.x2)badge(c,69,204,p.hot);
    const auto heading=j.x2?"Formation":j.party_page?"Reserves":f.mode==Mode::Battle?"Battle":"Party";
    label(host,j.x2?strong32:strong40,j.x2?98:71,215,heading,188,gold);
    c.fill(301,186,1,36,p.edge,158);
    label(host,body34,333,216,to_string(active)+" active"+(f.count>active?"   /   "+to_string(f.count-active)+" in reserve":""),514);
    if(j.pages()==1 && j.x2 && f.chapter>0){
        if(!menu_labels::chapter.draw(c,menu,host,995,184,38))c.type(strong32,1009,216,"Chapter",gold);
        label(host,strong40,1182,216,to_string(f.chapter),43,gold,Right);
    }
    page_number(j,host);
    const int top=253, bottom=n==1?578:832;
    const bool battle=f.mode==Mode::Battle;
    for(int i=0;i<n;i++){
        int y=top+(bottom-top)*i/n, h=top+(bottom-top)*(i+1)/n-y;
        if(!j.x2){
            if(battle)c.fill(44,y+6,1152,h-12,0x131831,143);
            if(!battle||!overlay(menu,host,c.pixels.data(),W,H,{43,y+5,1154,h-10},Overlay::Stat))
                formation_strip(c,43,y+5,1154,h-10,513,108,battle||!f.party[from+i].active);
        }else window(c,p,43,y+4,1154,h-9);
        member(f.party[from+i],j.recent[from+i],y,h,i,j.x2,battle,host);
    }
    if(n==1) {
        // Fill a short last page with a spoiler-safe route, never an empty slot
        // or an actor that hasn't joined. The route counts the same flags as Journey.
        const int done=j.done(0), total=tracker::group(j.x2,0).size;
        c.grad(43,606,1154,206,p.field,p.abyss,141,207);
        c.hgrad(43,606,1154,1,p.mist,p.edge,198,54);
        journal_icon(c,104,667,32,j.x2,0,p.mist);
        label(host,j.x2?display47:strong40,167,682,"Journey",290);
        label(host,strong32,1165,679,to_string(done)+" / "+to_string(total),186,gold,Right);
        rail(c,p,68,750,1092);
        for(int i=0;i<total;i++){
            int x=82+1076*i/std::max(total-1,1);
            bool open=(j.marks(0)>>i)&1u;
            c.disc(x,750,21,open?gold:p.abyss,161,true);
            c.gem(x,750,9,12,p.edge);
            c.gem(x,750,7,10,open?gold:p.abyss);
        }
    }
    if(j.x2||!overlay(menu,host,c.pixels.data(),W,H,{43,852,1154,82},Overlay::Strip)){
        c.grad(43,852,1154,82,p.abyss,ink,160,218);
        c.fill(43,852,1154,1,p.edge,172);
    }
    if(!j.x2||!menu_labels::gil.draw(c,menu,host,77,877,32))
        label(host,strong29,78,902,"Gil",86,gold);
    label(host,strong32,410,903,status_amount(f.gil),246,white,Right);
    for(int x:{443,803})c.fill(x,869,1,48,p.edge,122);
    if(j.x2&&f.progress_percent>=0){
        label(host,strong29,473,902,"Story",145,gold);
        label(host,strong32,771,903,to_string(f.progress_percent)+"%",115,white,Right);
    }else{
        int g=j.x2?tracker::dressphere_group:tracker::primer_group;
        label(host,strong29,473,902,j.x2?"Spheres":"Primers",152,gold);
        const auto& items=tracker::group(j.x2,g);
        const auto owned=j.x2?f.dresspheres:f.primers;
        label(host,strong32,771,903,owned<0?"--":to_string(tracker::count(items,j.automatic(g)))+" / "+to_string(items.size),137,white,Right);
    }
    label(host,strong29,836,902,"Time",109,gold);
    label(host,strong32,1159,903,play_time_text(f.play_seconds),210,white,Right);
}
} // namespace spira::ui
