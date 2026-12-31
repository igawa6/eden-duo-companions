// Run after companion/gen.py. The preview engine compiles the packaged reader.
const assert = require('node:assert/strict');
const {M,snapshot} = require('../build/engine.cjs');
const raditz = {
  'fight.hp':5317,
  'ue.world':90209763328, 'fight.world':90209763328,
  'ue.pawn':93439376672, 'fight.hero':93439376672,
  'fight.target':93434507264, 'fight.enemyVisibility':3,
  'fight.enemyMax':1700, 'fight.foeCode':812934226,
  'fight.party':0, 'fight.list':0, 'fight.count':0, 'fight.capacity':0
};
// Check visible touch sets against the actual packaged expressions.
const {visible}=require('../build/engine.cjs');
const fightPage=M.pages.find(p=>p.id==='fight');
const code=s=>Buffer.from(s).readUInt32LE();
const ids=[...require('node:fs').readFileSync('native/kk/kk_skills.inc','utf8').matchAll(/MOVE\("([^"]+)"\)/g)].map(m=>m[1]);
function skill(id,name){
 const slot=({gAssist0:'RX',gAssist1:'RY',s9Assist0:'RA',s9Assist1:'RB'})[id]||id.slice(1);
 if(name)assert.ok(ids.includes(name),name);
 return {['kk.skill'+slot]:name?ids.indexOf(name)+2:1};
}
const solo={...raditz,'fight.faceCode':code('Pcl0'),'fight.ally0':0,'fight.ally1':0,
  ...skill('pX','C011A_S_SKL004'),...skill('pY','C011A_S_SKL009'),
  ...skill('pA','C011A_S_SKL003'),...skill('pB','')};
const buttons=(inputs,flags={})=>{
 const v=snapshot({...M.flags,...flags},inputs);
 return fightPage.widgets.filter(w=>w.on_tap&&visible(w,v)).map(w=>w.on_tap).sort();
};
assert.deepEqual(buttons({...solo,'fight.hp':0,'fight.count':1,'fight.capacity':1,'fight.list':1,'fight.party':1}),[]);
assert.deepEqual(buttons(solo),['tap.LA','tap.LX','tap.LY']);
assert.deepEqual(buttons({...solo,...skill('pX','')}),['tap.LA','tap.LY']);
assert.deepEqual(buttons(solo,{'cmd.battle':195}),[]);  // first press on its way
assert.deepEqual(buttons(solo,{'cmd.battle':150}),buttons(solo));  // a retry gives way to any button
const full={...solo,...skill('pB','C011A_S_SKL001'),'fight.ally0':100,'fight.ally1':200,
 'fight.ally0Type':1,'fight.ally1Type':21,'kk.ally0':0,'kk.ally1':9,'kk.hpAlly0':5000,'kk.hpAlly1':2400,
 ...skill('gAssist0','C001A_S_SKL001'),...skill('gAssist1','C001A_C_SKL001'),
 ...skill('s9Assist0','C006A_S_SKL001'),...skill('s9Assist1','C006A_S_SKL002')};
const fv=snapshot(M.flags,full);
assert.ok(fv['fight.ally1Valid']);
assert.equal(fv['fight.ally1Valid'],1);
assert.ok(fv['fight.RAMove']>1 && fv['fight.RBMove']>1);
assert.deepEqual(buttons(full),['tap.LA','tap.LB','tap.LX','tap.LY','tap.RA','tap.RB','tap.RX','tap.RY']);
assert.equal(snapshot(M.flags,{...full,'kk.ally1':-1})['fight.ally1Valid'],0);
const transformed={...full,'kk.formA':12,'kk.formX':10,'kk.formY':11,'kk.formB':13};
assert.deepEqual(buttons(transformed),[...buttons(full),'tap.TA','tap.TB','tap.TX','tap.TY']);
assert.deepEqual(buttons(transformed,{'cmd.battle':4130}),[]);
for(const setup of [solo,full,{...full,'fight.ally0':0}]){
 for(let mask=0;mask<16;mask++){
  const state={...setup}, expected=buttons(setup);
  for(const [i,key] of Array.from('XYAB').entries()){
   state['kk.form'+key]=1+((mask>>i)&1);
   if(mask&(1<<i))expected.push('tap.T'+key);
  }
  assert.deepEqual(buttons(state),expected.sort());
  const v=snapshot(M.flags,state), rects=[];
  for(const w of fightPage.widgets.filter(w=>w.on_tap&&visible(w,v))){
   const [x,y,width,height]=w.rect;
   assert.ok(width>=88 && height>=88 && x>=0 && y>=0 && x+width<=1240 && y+height<=1080);
   for(const [l,t,r,b] of rects)assert.ok(x>=r || y>=b || x+width<=l || y+height<=t,w.on_tap);
   rects.push([x,y,x+width,y+height]);
  }
 }
}
console.log('All 48 form and party combinations have distinct in-bounds targets.');
assert.deepEqual(buttons({...transformed,'fight.enemyVisibility':1}),[]);
console.log('Live loadout, solo, team, empty slot, ambiguous ally, transformations and input gates passed.');
for (const key of 'XYAB') {
 const low={...full,['kk.noKi'+key]:1};
 assert.deepEqual(buttons(low),buttons(full).filter(a=>a!=='tap.L'+key));
 for(const t of [10,2]){
  const cmd='cmd.L'+key;
  const v=snapshot({...M.flags,'cmd.battle':M.actions['tap.'+cmd.slice(4)].value%100*-1+M.actions['tap.'+cmd.slice(4)].value+t},low);
  assert.equal(v[cmd+'.lead'],0);
  assert.equal(v[cmd+'.fire'],0);
  assert.equal(v[cmd+'.next'],0);
 }
 assert.deepEqual(buttons({...low,['kk.noKi'+key]:0}),buttons(full));
}
console.log("Low Ki blocks each personal attack, cancels queued input and preserves support controls.");
for (const key of 'XYAB') {
 const blocked={...transformed,['kk.blockForm'+key]:1};
 assert.deepEqual(buttons(blocked),buttons(transformed).filter(a=>a!=='tap.T'+key));
 for(const t of [10,7,2]){
   const cmd='cmd.T'+key;
   const v=snapshot({...M.flags,'cmd.battle':1000*('XYAB'.indexOf(key)+2)+t},blocked);
   for(const suffix of ['lead','fire','next'])assert.equal(v[cmd+'.'+suffix],0);
 }
 assert.deepEqual(buttons({...blocked,['kk.blockForm'+key]:0,['kk.revert'+key]:1}),buttons(transformed));
}
console.log('Verified transformation gates, cancellation, revert and recovery on all four slots.');

for(const [i,key] of [...'AXYB'].entries()){
 const item='tap.I'+key,inputs={...full,['kk.qty'+i]:2,['kk.item'+i]:1};
 assert(buttons(inputs).includes(item));
 const start=M.actions[item].value;
 for(let t=10;t>=1;--t){
  const v=snapshot({...M.flags,'cmd.battle':start-10+t},inputs);
  const keys=M.enforce.filter(r=>r.flag==='cmd.battle').map(r=>M.actions[r.action]).filter(a=>a.kind==='button'&&v[a.enabled_bind]).map(a=>a.button);
  assert.deepEqual(keys,t>2?['DUp']:t===2?['DUp',key]:[]);
  assert.equal(v['cmd.next'],t===1?0:start-11+t);
 }
 assert.equal(snapshot({...M.flags,'cmd.battle':start-8},{...inputs,['kk.qty'+i]:0})['cmd.next'],0);
}
console.log('Four item slots, depletion and chord dispatch passed.');

for(const [i,pair] of ['XY','AB'].entries()){
 const busy={...full,['kk.cool'+i]:1};
 assert.deepEqual(buttons(busy),buttons(full).filter(key=>!pair.split('').some(k=>key==='tap.R'+k)));
 for(const k of pair){
  const start=M.actions['tap.R'+k].value;
  assert.equal(snapshot({...M.flags,'cmd.battle':start-8},busy)['cmd.next'],0);
 }
}
console.log('Support recast blocks both moves and cancels pending input for that ally only.');

for (const key of ['LX','LY','LA','LB','RX','RY','RA','RB']) {
 const start=M.actions['tap.'+key].value;
 for(let t=10;t>0;t--){
  const v=snapshot({...M.flags,'cmd.battle':start-98+t},full);
  assert.equal(v['cmd.'+key+'.lead'],Number(t>=2));
  assert.equal(v['cmd.'+key+'.fire'],Number(t===2));
 }
 // Three presses 0.7 s apart, none after the attack has cost Ki, all of them after the intro.
 const run=(inputs,until=1e9)=>{
  let count=start,out=[];
  for(let t=0;count&&t<300;++t){
   const v=snapshot({...M.flags,'cmd.battle':count},{...inputs,...(t>=until?{'kk.took':1}:{}),...(inputs.wait>t?{'kk.intro':1}:{})});
   if(v['cmd.'+key+'.fire'])out.push(t);
   count=v['cmd.next'];
  }
  return out;
 };
 assert.deepEqual(run(full),[8,52,96]);
 if(key[0]==='L')assert.deepEqual(run(full,20),[8]);
 assert.deepEqual(run({...full,wait:60}),[68,112,156]);
}
console.log('Verified modifier overlap on every super and support shortcut.');
// Forms: ZL + ZR held, up to three presses, none once the form has changed. Reverting presses once.
function form(k,revertAt){
 let inputs={...full,['kk.revert'+k]:revertAt===0?1:0},presses=[];
 const tap=M.actions['tap.T'+k];
 let count=snapshot(M.flags,inputs)[tap.value.slice(1)],t=0;
 for(;count&&t<200;++t){
  if(t===revertAt&&t)inputs['kk.revert'+k]=1;
  const v=snapshot({...M.flags,'cmd.battle':count},inputs);
  const keys=M.enforce.filter(r=>r.flag==='cmd.battle').map(r=>M.actions[r.action]).filter(a=>a.kind==='button'&&v[a.enabled_bind]).map(a=>a.button);
  if(keys.length)assert.deepEqual(keys.slice(0,2),['ZL','ZR']);
  if(keys.length>2){assert.deepEqual(keys.slice(2),[k]);presses.push(t);}
  count=v['cmd.next'];
 }
 assert.equal(count,0);return [presses,t];
}
for(const k of 'XYAB'){
 assert.deepEqual(form(k,0)[0],[38]);
 assert.deepEqual(form(k,-1)[0],[38,100,162]);
 assert.deepEqual(form(k,46)[0],[38]);assert(form(k,46)[1]<49);
 assert.deepEqual(form(k,99)[0],[38]);
 assert.deepEqual(form(k,108)[0],[38,100]);
}
// ZL + ZR are let go between tries, and any button may take over a retry.
for(const c of [115,110,103,53,45,41])assert.equal(snapshot({...M.flags,'cmd.battle':2000+c},full)['cmd.leadT'],0);
assert(buttons(full,{'cmd.battle':2090}).includes('tap.IA')||buttons(full,{'cmd.battle':2090}).length>0);
console.log('Form tries, release, take-over and revert timing verified.');
