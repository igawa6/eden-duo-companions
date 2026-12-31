// Regression checks for one-tap destination requests. Direct controller
// buttons must never appear on a non-battle page.
const assert=require('node:assert/strict');
const {M,snapshot,visible}=require('../build/engine.cjs');
const pages=Object.fromEntries(M.pages.map(p=>[p.id,p.widgets]));
for(const [page,widgets] of Object.entries(pages)){
 if(page==='fight')continue;
 for(const w of widgets)if(w.on_tap)assert.notEqual(M.actions[w.on_tap.replace('{i}','0')].kind,'button',page+' '+w.on_tap);
}
assert.ok(!pages.controls&&!pages.upgrade&&!pages.recovery);
// Nothing on the bottom screen opens a menu on the top one, and the party is changed in the game only.
for(const [page,widgets] of Object.entries(pages))for(const w of widgets)
 for(const a of [M.actions[w.on_tap],M.actions[w.drop_action]])assert(!a||(a.flag!=='cmd.open'&&!/^kk\.(party|line|join|kit)/.test(a.action||'')),page+' '+w.on_tap);
for(const gone of ['team','lineup','kits','roster'])assert(!pages[gone],gone);
assert(!Object.keys(M.flags).some(f=>f.startsWith('kit')||f==='cmd.kit'));
const field={'bag.count':2,'bag.heal':0,'kk.returning':0,'kk.partyBusy':0,'kk.picking':0,'kk.healNotice':0,'kk.healPick':0,'kk.healError':0,'kk.canLearn':0,'kk.review':0,'kk.learnError':0,'ue.world':1,'ue.pawn':2,'pc.field':1,'pc.top':0,'kk.ready':1,'fight.enemyVisibility':1,'fight.count':0,
 'fight.hero':2,'fight.world':1,'fight.hp':30,'kk.lead':0,'kk.lvPick':300,'kk.lvLead':300,'kk.treeActor':0,'kk.pages':1};
{
 const cmd=5999,view=(inputs,request=0)=>snapshot({...M.flags,'cmd.open':request},{...field,...inputs});
 assert.equal(view({'kk.opening':0},cmd)['route.normal'],cmd-1);
 assert.equal(view({'kk.opening':0},cmd-30)['route.normal'],0);
 // A change that is under way never runs out, and lets go when it is over.
 assert.equal(view({'kk.holding':1},cmd-500)['route.normal'],cmd-500);
 for(const n of [0,1,2,3,4,5,6]){
  const v=view({'kk.opening':1,'kk.pulse':n},cmd);
  const keys=M.enforce.filter(r=>r.flag==='cmd.open').map(r=>M.actions[r.action]).filter(x=>x.kind==='button'&&v[x.enabled_bind]).map(x=>x.button);
  assert.deepEqual(keys,n?[['Plus','DDown','A','X','B','DUp'][n-1]]:[]);
 }
}
console.log('Verified no mirrored controller keys, no way into the game menus, and request deadlines.');
// Only instant heals work in the field. Use 1 requires a visible preview and no pending feedback.
const idle={'bag.tab':0,'bag.view':0,'bag.cooks':0,'bag.dish':0,'bag.part':0,'bag.gift':0,'bag.uses':0,'bag.go':0,'bag.second':0,'bag.back':0,'bag.found':0,'bag.needs':0,'bag.count':5,'bag.heal':0};
const healing={...idle,'kk.recover':1,'kk.fullHp':0,'kk.healthLive':1,...Object.fromEntries(Array.from({length:10},(_,i)=>['menu.heal'+i,1]))};
function recovery(changes){
 const v=snapshot(M.flags,{...field,...healing,...changes});
 const taps=pages.items.filter(w=>w.on_tap&&visible(w,v)).map(w=>M.actions[w.on_tap]);
 return taps.filter(a=>a.action==='kk.recover').map(a=>a.argument);
}
assert.deepEqual(recovery({}),[]);
for(let i=1;i<=6;i++){
 assert.deepEqual(recovery({'bag.heal':i}),[i]);
 assert.deepEqual(recovery({'bag.heal':i,'bag.count':0}),[]);
 assert.deepEqual(recovery({'bag.heal':i,'kk.healNotice':1}),[]);
}
for(const change of [{'kk.recover':0},{'pc.top':1},{'fight.enemyVisibility':3,'fight.enemyMax':1700,'fight.target':3},{'pc.field':0}]){
 assert.deepEqual(recovery({'bag.heal':2,...change}),[]);
}
console.log('Verified recovery selection, inventory, preview and field gates.');

function assignment(changes){
 const v=snapshot({...M.flags},{'bag.tab':5,...field,'bag.error':0,'bag.allowed':1,'bag.busy':0,'bag.drop':0,'bag.canDrop':1,'bag.change0':1,'bag.change1':0,'bag.change2':1,'bag.change3':1,...changes});
 return pages.items.filter(w=>w.on_tap&&visible(w,v)).map(w=>M.actions[w.on_tap]).filter(a=>a.action==='kk.assign').map(a=>a.argument);
}
assert.deepEqual(assignment({}),[1,3,4,20]);
assert.deepEqual(assignment({'bag.allowed':0,'bag.canDrop':0,'bag.change0':0,'bag.change2':0,'bag.change3':0}),[]);
assert.deepEqual(assignment({'bag.error':1}),[]);
assert.deepEqual(assignment({'bag.drop':1,'bag.allowed':0}),[1,3,4,20]);
console.log('Slot replacement, guarded empty slots, review and cancel passed.');

// What the bag is good for: the right buttons in every state, and no two taps on one spot.
function bag(changes){
 const v=snapshot(M.flags,{...field,...idle,'bag.count':5,...changes});
 const seen=pages.items.filter(w=>w.on_tap&&visible(w,v)),rects=[];
 for(const w of seen){
  const [x,y,a,b]=w.rect;
  for(const [l,t,r,d] of rects)assert.ok(x>=r||y>=d||x+a<=l||y+b<=t,JSON.stringify(changes)+' '+w.on_tap);
  rects.push([x,y,x+a,y+b]);
 }
 return seen.map(w=>M.actions[w.on_tap]).filter(a=>['kk.cook','kk.use'].includes(a.action)).map(a=>a.action==='kk.use'?'use':a.argument).sort();
}
const dish={'bag.tab':1,'bag.cooks':1,'bag.dish':1,'bag.needs':3};
assert.deepEqual(bag({...dish,'bag.go':3}),[2,8]);                                  // in the bag: other list, cook more
assert.deepEqual(bag({...dish,'bag.view':1,'bag.go':1,'bag.second':1}),[1,3,4]);     // back, go cook, pin
assert.deepEqual(bag({...dish,'bag.view':1,'bag.go':2,'bag.second':2}),[1,4]);       // no cook here
assert.deepEqual(bag({'bag.tab':1,'bag.cooks':0,'bag.dish':1}),[]);                 // a story with its own bag
assert.deepEqual(bag({'bag.tab':2,'bag.uses':2,'bag.found':1,'bag.go':1}),[3,'use']);
assert.deepEqual(bag({'bag.tab':2,'bag.uses':2,'bag.found':1,'bag.go':2}),['use']);
assert.deepEqual(bag({'bag.tab':3,'bag.part':1,'bag.back':1,'bag.go':1,'bag.needs':3}),[3,7]);
assert.deepEqual(bag({'bag.tab':4,'bag.gift':1,'bag.gives':3}),[]);
console.log('Meals, ingredients, materials and gifts: the right buttons in every state.');
