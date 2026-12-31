// Run after companion/gen.py. Test cold start and loss of the pawn on every tab.
const assert = require('node:assert/strict');
const {M,snapshot,visible} = require('../build/engine.cjs');
const player = {'ue.world':8,'ue.pawn':9,'pc.field':6,'fight.world':8,
                'fight.hero':9,'fight.hp':80,'fight.enemyVisibility':1,'kk.ready':0};
const intro = {...player,'ue.tens':50,'ue.ones':56,'pc.s0.level':1,'kk.board':-1};
const title = {...player,'ue.pawn':0,'menu.zeni':9999,'pc.s0.level':300};
const battle = {...intro,'pc.field':0,'fight.enemyVisibility':3,'fight.target':5,'fight.enemyMax':80};
const splash = w=>w.need_bind==='!game.loaded';
for(const inputs of [{},title,intro,{...player,'fight.hero':0},{...player,'fight.world':7},
                     {...player,'ue.world':0,'kk.ready':1},{...battle,'ue.pawn':0}]){
  const v=snapshot(M.flags,inputs);
  assert.equal(v['game.loaded'],0);
  for(const page of M.pages){
    const ws=page.widgets.filter(w=>visible(w,v));
    assert(ws.every(w=>splash(w)&&w.type==='image'&&!w.on_tap),page.id);
    assert(ws.some(w=>w.src.includes('Waiting for game data to load')));
    assert.deepEqual(ws[0].rect,[0,0,1240,1080]);
  }
}
for(const inputs of [player,{...player,'kk.ready':1,'fight.hero':0},battle]){
  const v=snapshot(M.flags,inputs);
  assert.equal(v['game.loaded'],1);
  for(const page of M.pages){
    const ws=page.widgets.filter(w=>visible(w,v));
    assert(!ws.some(splash));
    if(page.id!=='fight'&&page.id!=='victory')assert.equal(ws.filter(w=>w.on_tap&&w.rect[1]>=923&&
        M.actions[w.on_tap].kind==='page').length,5,page.id);
  }
}
for(const inputs of [player,battle,{...player,'kk.ready':1}]){
  const v=snapshot(M.flags,{...inputs,'kk.scene':1,'kk.wait':1});
  assert.equal(v['game.loaded'],0);
  for(const page of M.pages){
    const ws=page.widgets.filter(w=>visible(w,v));
    assert(ws.every(w=>splash(w)&&!w.on_tap));
    assert(ws.some(w=>w.src_bind==='kk.storyLogo'));
    assert(!ws.some(w=>w.src?.includes('Waiting for game data')));
  }
}
console.log('Verified waiting screen and hidden inputs across all pages, unmapped areas and battle.');
