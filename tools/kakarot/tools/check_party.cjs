const assert=require('node:assert/strict');
const {M,snapshot,visible,press}=require('../build/engine.cjs');
const data=require('../companion/skilltree.json');
const pages=Object.fromEntries(M.pages.map(p=>[p.id,p.widgets]));
const code=s=>Buffer.from(s).readUInt32LE();
const solo={'kk.own':1,'kk.formsM':0,'kk.assists':1,'kk.tPick':0,'kk.tFit':0,'kk.tRoster':0,'kk.eOpen':0,'kk.eShow':0,'kk.ePick':0,'kk.canLearn':0,'kk.review':0,'kk.learnError':0,'kk.quick':0,'kk.lead':7,'kk.ally0':0,'kk.ally1':3,'fight.faceCode':code('Pcl0'),'fight.ally0':0,'fight.ally1':0,
 'kk.lvLead':1,'kk.lvPick':1,'pc.field':1,'pc.top':0,
 'ue.world':1,'ue.pawn':2,'fight.hero':2,'fight.hp':5317,'fight.enemyVisibility':1,
 'fight.top':0,'fight.target':0,'fight.world':1,'fight.party':0,
 ...Object.fromEntries([0,1,2,3,4,5].map(i=>['menu.orb'+i,[33,100,6,2,0,0][i]]))};
for(const key of 'XYAB')solo['kk.form'+key]=solo['kk.formM'+key]=0;
const view=(inputs,flags={})=>snapshot({...M.flags,...flags},inputs);
const active=(id,v)=>pages[id].filter(w=>visible(w,v));
function buttons(id,v){
 const taps=active(id,v).filter(w=>w.on_tap),rects=[];
 for (const w of taps){
  const [x,y,a,b]=w.rect;
  assert.ok(x>=0&&y>=0&&x+a<=1240&&y+b<=1080);
  for(const [l,t,r,d] of rects)assert.ok(x>=r||y>=d||x+a<=l||y+b<=t,id+' '+w.on_tap);
  rects.push([x,y,x+a,y+b]);
 }
 return taps.map(w=>w.on_tap);
}
const generated=require('node:fs').readFileSync('native/kk/kk_progress_gen.inc','utf8').split('static const Node nodes[]={')[1].split('};')[0].trim().split(/\r?\n/).map(r=>JSON.parse(r.slice(0,-1).replaceAll('{','[').replaceAll('}',']')));
const layout=require('node:fs').readFileSync('native/kk/kk_tree_layout.inc','utf8').split('Point points[]={')[1].split('};')[0].trim().split(/\r?\n/).map(r=>JSON.parse(r.slice(0,-1).replace('{','[').replace('}',']')));
const more=JSON.parse(require('node:fs').readFileSync('companion/dlctrees.json','utf8'));
let tested=0;
for(const [actor,[nodes]] of [...data.trees.entries(),...Object.entries(more).map(([k,v])=>[Number(k),v])]){
 const sections=new Map();
 for(const row of [...nodes].sort((a,b)=>a[0]-b[0])){
  const [,x,y]=row, key=(x>>0)/5|0, page=key+100*Math.floor(y/5);
  if(!sections.has(page))sections.set(page,new Map());
  sections.get(page).set(x%5+5*(y%5),row);
 }
 const rows=generated.filter(n=>n[0]===actor);
 assert.equal(rows.length,nodes.length);
 for(const [p,cells] of [...sections.values()].entries()){
  const inputs={...solo,'kk.lead':actor,'kk.treeActor':actor,'kk.pages':sections.size,'kk.lvPick':50};
  for(const cell of cells.keys())inputs['kk.node'+cell]=1;
  const state={flags:{...M.flags,treePick:p*100}};
  const v=view(inputs,state.flags);
  const map=active('tree',v).find(w=>w.id==='skillpan');
  assert(map&&map.pan_zoom&&map.on_map_tap==='tree.touch1');
  assert(!buttons('tree',v).some(a=>a.includes('tree.turn')));
  for(const [cell,row] of cells){
   const n=rows.find(n=>n[1]===p&&n[2]===cell);
   assert.equal(n[9],row[3]);assert.equal(n[5],row[4]);assert.deepEqual(n[7],row[5]);
   const pick=p*100+cell+1;
   assert(layout.some(([a,k,x,y,id])=>a===actor&&k===pick&&x===row[1]&&y===row[2]&&id===row[0]));
   const input={...inputs,'kk.tPick':pick,'kk.parents':1,'kk.state':1};
   for(let i=0;i<6;++i)input['kk.orbs'+i]=n[7][i];
   const u=view(input);
   assert(buttons('tree',u).includes('tree.touch8'));
   for(const key of ['kk.nodeName','kk.description'])assert(active('tree',u).some(w=>w.src_bind===key));
   assert(!active('tree',u).some(w=>w.on_hold));
   for(let i=0;i<6;++i)assert.equal(active('tree',u).some(w=>w.src_bind==='kk.tCost'+i),!!n[7][i]);
   tested++;
  }
 }
}
assert.equal(tested,generated.length);
const full={...solo,'fight.ally0':22,'fight.ally0Type':1,'fight.ally1':3,'fight.ally1Type':21,'kk.formA':2,'kk.formsM':1,'kk.formMA':1};
const slotTaps=(v)=>buttons('character',v).filter(a=>a.startsWith('pc.slotPick')).map(a=>M.actions[a].value).sort((a,b)=>a-b);
// Attacks: four attacks, four forms and two Support Attacks, whoever is shown.
for(const inputs of [solo,full,{...full,'fight.ally0':0}])for(const fighter of [0,1,2]){
 const v=view(inputs,{fighter}),who=v['pc.choice'];
 for(const id of ['character','stats','know'])buttons(id,v);
 assert.deepEqual(slotTaps(v),inputs===solo?[1,2,3,4,9,10]:[1,2,3,4,5,6,7,8,9,10]);
 // Portraits switch to every other fighter there is, on each page.
 const others=[0,1,2].filter(i=>i!==who&&(i===0||inputs['fight.ally'+(i-1)]>0));
 for(const id of ['character','stats','know'])
  assert.deepEqual(buttons(id,v).filter(a=>a.startsWith('pc.fighter')).map(a=>M.actions[a].value).sort(),others);
 for(const id of ['character','stats','know','tree'])
  assert.deepEqual(buttons(id,v).filter(a=>['go.character','go.stats','go.know','go.tree'].includes(a)).length>=4,true,id);
}
assert.equal(view(full,{fighter:1})['pc.choice'],1);
assert.equal(view(solo,{fighter:1})['pc.choice'],0);
const combat=view({...solo,'pc.top':1,'pc.topVis':1,'fight.hero':2,'fight.enemyVisibility':3,'fight.enemyMax':1700,'fight.target':3},{slotPick:1});
assert.equal(combat['fight.active'],1);
assert.equal(combat['pc.pad'],0);
for(const id of ['character'])assert.ok(!buttons(id,combat).some(k=>k.startsWith('pc.input')));
console.log('Verified '+tested+' tree nodes, labels, costs, loadouts, roster fallback and menu input gates.');

const quick={...full,'kk.quick':1,'kk.quickSel':1,'kk.quickMore':1,'kk.quickRemove':1,
 ...Object.fromEntries([0,1,2,3,4,5].map(i=>['kk.quickOn'+i,1]))};
// Fighters who can only support, and a story with a single fighter.
for(const fighter of [1,2])assert.deepEqual(slotTaps(view({...full,'kk.own':0},{fighter})),[9,10]);
assert.deepEqual(slotTaps(view({...full,'kk.assists':0})),[1,2,3,4,5,6,7,8]);
for(let slotPick=1;slotPick<=10;slotPick++){
 for(const confirm of [0,1]){
  const inputs={...quick,'kk.quickConfirm':confirm,'kk.quickSel':slotPick%3};
  const all=buttons('character',view(inputs,{slotPick})),actions=all.filter(k=>k.startsWith('quick')).map(k=>Number(k.slice(5))).sort((a,b)=>a-b);
  // The list stays open while one is chosen; nothing underneath takes a tap.
  assert.deepEqual(actions,confirm?[1,2,3,4,5,6,8,9,10,11]:[1,2,3,4,5,6,7,10,11]);
  assert(all.includes('pc.slotPick0')&&!all.some(k=>/^pc\.(slotPick[1-9]|fighter)|^go\.(stats|know|tree)/.test(k)));
  for(const gate of [{'pc.top':1},{'fight.enemyVisibility':3,'fight.enemyMax':1700,'fight.target':3}]){
   assert.ok(!buttons('character',view({...inputs,...gate},{slotPick})).some(k=>k.startsWith('quick')));
  }
 }
}
assert.equal(slotTaps(view({...solo,'kk.formsM':1})).length,10);
const skills=require('node:fs').readFileSync('native/kk/kk_skills.inc','utf8');
assert.ok(skills.includes('MOVE("C001A_S_SKL006_P")') && skills.includes('FORM("C001A_S_SKL018")'));
assert.ok(!skills.includes('FORM("C001A_S_SKL006_P")'));
console.log('Verified field editing controls, cancel / confirm, empty transformations, and combat gates.');

// Verify that navigation never sends a purchase/use input outside its surface.
const data21={...solo,'pc.top':23,'pc.topVis':1,'kk.nativeItems':0,'kk.nativeTree':0,'kk.edit.party':0,
 'kk.passEdit':1,'kk.quick':0,'kk.quickConfirm':0,'kk.quickMore':0,'kk.quickRemove':1};
for(const level of [1,29,30,60,70,300]){
 const inp={...data21,'pc.top':0,'kk.lvPick':level};
 assert.equal(buttons('know',view(inp)).filter(x=>x.startsWith('pc.knowPick')).length,Math.max(3,Math.min(8,Math.floor(level/10)+1)));
 const on=buttons('know',view({...inp,...quick,'kk.quickConfirm':1},{knowPick:1}));
 assert.ok(on.includes('quick9')&&on.includes('quick8')&&!on.includes('quick7'));
}
console.log('Verified Know-How level gates, skill controls and inventory input routing.');

// Story navigation must never offer to pin a completed or empty quest.
for(const questView of [0,1,2])for(const quests of [0,1,3])for(const source of [0,5,6]){
 const v=view({...solo,'kk.quests':quests,'kk.goalCount':quests?2:0,
  'kk.hasSource':source,'kk.onSource':0,'kk.nearby':1,'kk.onQuest':0,'kk.pinned':0},{questView});
 const a=buttons('story',v);
 assert.equal(a.includes('questPin'),questView!==2&&quests>0);
 assert.equal(a.includes('q.track'),questView!==2&&quests>0&&source!==0);
 assert.equal(a.includes('nearQuest'),quests===0&&questView!==2);
}
for(const ready of [0,1,2]){
 const v=view({...solo,'kk.treeActor':7,'kk.pages':8,'kk.tPick':10013,'kk.pathSize':2,'kk.pathReady':ready,
  'kk.costRows':3,'kk.stepsShown':2,'kk.cell':12},{treePick:10013});
 const a=buttons('tree',v);
 assert(!a.some(k=>k.startsWith('learn')||k.includes('$tree.select')));
 assert.equal(a.includes('tree.touch15'),!ready);
 assert.deepEqual(active('tree',v).filter(w=>w.on_hold).map(w=>[w.on_hold,w.hold_ms]),ready?[['learn4',650]]:[]);
}
console.log('Story pins, item tracking, empty entries, budgets and purchase holds verified.');

for(const count of [2,4]){
 const ctx={...solo,'kk.tPick':8,'kk.treeActor':7,'kk.pages':8,'kk.eCount':count,'kk.eShow':1,'kk.ePick':1,'kk.eSlot':0,'kk.cell':7,'kk.state':2,'kk.canLearn':1};
 const show=o=>view({...ctx,...o},{treePick:8});
 assert(buttons('tree',show({})).includes('equip1'));
 assert(!buttons('tree',show({'kk.ePick':0})).includes('equip1'));
 for(const slot of [0,1]){
  const v=show({'kk.eOpen':1,'kk.eSlot':slot});
  const a=buttons('tree',v);
  assert.equal(a.filter(k=>/^equip[2-5]$/.test(k)).length,count);
  assert.equal(a.includes('equip6'),!!slot);
  assert(a.includes('equip7')&&!a.includes('equip1'));
  assert(!active('tree',v).some(w=>w.on_hold));
 }
}
console.log('Equip dialog, lead/support counts, learned and equipped states verified.');

// 1.23 mutually exclusive controls, including a checked hold after choosing a slot.
for(const combo of [0,1]){
 const inputs={...solo,'kk.tPick':8,'kk.treeActor':7,'kk.pages':8,'kk.cell':7,'kk.canLearn':1,'kk.eCombo':combo,'kk.eShow':1,'kk.ePick':1};
 const ctx=view(inputs,{treePick:8});
 // One main button: a single hold learns, straight from the skill panel.
 const main=v=>active('tree',v).filter(w=>(w.on_tap||w.on_hold)&&w.rect[1]===803).map(w=>w.on_hold||w.on_tap);
 assert.deepEqual(main(ctx),['learn5']);
 assert.deepEqual(active('tree',ctx).filter(w=>w.on_hold).map(w=>[w.on_hold,w.hold_ms]),[['learn5',650]]);
 for(const old of ['learn1','learn3','equip8'])assert(!buttons('tree',ctx).includes(old));
 const done={...inputs,'kk.canLearn':0,'kk.state':3,'kk.branch':9};
 assert.deepEqual(main(view(done,{treePick:8})),['equip1']);
 assert.equal(main(view({...done,'kk.ePick':0},{treePick:8})).length,1);
 assert.equal(main(view({...done,'kk.state':2,'kk.parents':1},{treePick:8})).length,1);
 assert.equal(main(view({...done,'kk.state':2,'kk.parents':0},{treePick:8})).length,0);
 for(const slot of [0,1]){
  const v=view({...inputs,'kk.eOpen':1,'kk.eBuy':combo,'kk.eSlot':slot,'kk.eCount':4},{treePick:8});
  assert.equal(buttons('tree',v).includes('equip6'),!!slot&&!combo);
  assert.equal(active('tree',v).filter(w=>w.on_hold==='equip9').length,slot*combo);
 }
}
console.log('Combined purchase and confirmation gates verified.');
