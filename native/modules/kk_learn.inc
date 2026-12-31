void SkillAction(Instance& s,const Mem& m,U save,int actor){
    auto& buy=s.purchase;
    auto h=m.h;
    int cmd=std::exchange(buy.command,0);
    auto page=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
    bool tree=page&&!std::strcmp(page,"tree");
    int pick=s.touch.pick;
    if(!tree||pick<10000||pick>=20000){buy.plan.clear();buy.result=0;}
    if(!tree||pick!=buy.feedbackPick||actor!=buy.feedbackActor||save!=buy.feedbackSave)buy.feedback=0;
    const Node* node=nullptr;
    if(tree&&!buy.blocked&&pick>=0&&pick%100>0&&s.progressInts["kk.treeActor"]==actor&&
       s.progressInts["kk.state"]==2&&s.progressInts["kk.cell"]==pick%100-1){
        for(auto& n:nodes)if(n.actor==actor&&n.page==pick/100&&n.cell==pick%100-1){node=&n;break;}
    }
    if(!node||I(h,"pc.top")!=0||I(h,"fight.count")!=0){
        buy.lastPick=-1;buy.reviewing=false;buy.quote={};
    }else if(cmd||s.ticks%30==0||buy.lastPick!=pick||buy.lastActor!=actor||buy.lastSave!=save){
        buy.lastPick=pick;buy.lastActor=actor;buy.lastSave=save;
        TreePurchase::Quote fresh;
        bool valid=QuoteSkill(s,m,save,*node,fresh);
        // 5 is a hold on the skill panel, which already shows the cost.
        if(cmd==5){buy.reviewing=true;cmd=3;}
        const bool held=cmd==3&&buy.reviewing&&valid&&fresh==buy.quote;
        if(held)EnsureRoom(s,m,save,actor,1);
        // Making room can move the lists.
        if(held)valid=QuoteSkill(s,m,save,*node,fresh);
        bool matches=valid&&fresh==buy.quote;
        if(cmd==3){
            buy.feedbackPick=pick;buy.feedbackActor=actor;buy.feedbackSave=save;
            buy.feedback=150;buy.success=false;
        }
        if(!matches||cmd==2)buy.reviewing=false;
        else if(cmd==1)buy.reviewing=true;
        else if(cmd==3&&buy.reviewing){
            buy.reviewing=false;
            if(CommitSkill(s,m,*node,fresh)){
                ReadProgress(s,m,save,actor);
                buy.success=s.progressInts["kk.state"]==3;
            }
            valid=false;
        }
        buy.quote=valid?std::move(fresh):TreePurchase::Quote{};
    }
    // Reuse the exact purchase predicate. A badge never authorizes a write.
    bool usable=tree&&!buy.blocked&&actor>=0&&s.progressInts["kk.treeActor"]==actor&&
                !I(h,"pc.top")&&!I(h,"fight.count");
    if(!usable)buy.stagePage=-1;
    else {
        if(buy.stagePage!=pick/100||buy.stageActor!=actor||buy.stageSave!=save||cmd==3||s.ticks%60==0){
            buy.stagePage=pick/100;buy.stageActor=actor;buy.stageSave=save;
            for(auto& v:buy.stages)v=0;
            for(auto& n:nodes)if(n.actor==actor&&n.page==pick/100&&unsigned(n.cell)<25&&
                s.progressInts["kk.node"+to_string(n.cell)]==2){
                TreePurchase::Quote preview;
                buy.stages[n.cell]=QuoteSkill(s,m,save,n,preview);
            }
        }
    }
    if(tree)for(int j=0;j<25;++j){
        int state=s.progressInts["kk.node"+to_string(j)];
        bool ready=usable&&(j==pick%100-1?buy.quote.key!=0:buy.stages[j]!=0);
        PubI(h,"kk.stage"+to_string(j),state==2&&ready?4:state);
    }
    if(tree&&s.progressInts["kk.state"]==2&&!buy.quote.key){
        string reason="Use game menu";
        if(!FieldReady(m,save))reason="Free roam only";
        else if(node){
            U base=save+0x100+actor*0x300;
            if(m.D(base+0x2c0)<unsigned(node->need))reason="Level too low";
            else if(s.progressInts["kk.parents"])reason="Needs prior skill";
            for(int i=0;i<6;i++)if(m.D(OrbsAt(save,Purse(s.story.story))+i*4)<unsigned(node->cost[i]))reason="Need Z Orbs";
        }else if(!buy.blocked&&pick%100==0)reason="Select node";
        PubT(h,"kk.why",Text(260,60,27,'l',"FFBA7B","-",reason));
    }
    PubI(h,"kk.learnNotice",buy.feedback&&!buy.blocked?(buy.success?1:2):0);
    PubI(h,"kk.learnFlash",buy.feedback&&buy.success&&buy.feedback>45?(buy.feedback/8)%2:0);
    if(buy.feedback)--buy.feedback;
    PubI(h,"kk.canLearn",buy.quote.key!=0);
    PubI(h,"kk.review",buy.reviewing);
    PubI(h,"kk.learnError",buy.blocked);
}

