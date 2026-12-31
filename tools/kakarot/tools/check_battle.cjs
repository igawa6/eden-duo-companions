// Run after companion/gen.py. The preview engine compiles the packaged reader.
const assert = require('node:assert/strict');
const {M,snapshot,visible} = require('../build/engine.cjs');
const raditz = {
  'fight.hp':5317,
  'ue.world':90209763328, 'fight.world':90209763328,
  'ue.pawn':93439376672, 'fight.hero':93439376672,
  'fight.target':93434507264, 'fight.enemyVisibility':3,
  'fight.enemy':1120, 'fight.enemyMax':1700, 'fight.foeCode':812934226,
  'fight.party':0, 'fight.list':0, 'fight.count':0, 'fight.capacity':0
};
function check(label,changes,expected) {
  const v = snapshot(M.flags,{...raditz,...changes});
  assert.equal(v['fight.active'],expected,label);
  assert.equal(v['fight.route'],expected,label);
  return v;
}
const story = check('Raditz at mission start',{},1);
assert.equal(story['fight.showCount'],0);
assert.equal(story['fight.unknownFoe'],0);
check('hidden HUD with stale bars',{'fight.enemyVisibility':1},0);
check('different world',{'ue.world':42},0);
check('player changed',{'ue.pawn':42},0);
check('no target',{'fight.target':0},0);
check('empty bar',{'fight.enemyMax':0},0);
const field = {'fight.enemyVisibility':1,'fight.target':0,'fight.party':1,
  'fight.list':2,'fight.count':3,'fight.capacity':4,'fight.foeCode':808464453};
assert.equal(check('random encounter without lock',field,1)['fight.showDroneCount'],1);
const hp = M.pages.find(p=>p.id==='fight').widgets.filter(w=>w.bind==='kk.enemy');
assert.deepEqual(hp.map(w=>w.type).sort(),['bar','bar','bar']);
const bars=hp.filter(w=>w.type==='bar');
assert.ok(visible(bars[1],check('critical',{'fight.enemy':10},1)));
assert.ok(!visible(bars[1],check('healthy',{'fight.enemy':850},1)));
assert.ok(visible(bars[2],check('pulse',{'kk.targetPulse':1},1)));
for (const w of [bars[0]]) {
  assert.equal(w.max_bind,'fight.enemyMax');
  assert.ok(visible(w,story));
  assert.ok(visible(w,check('damage',{'fight.enemy':850},1)));
  assert.ok(visible(w,check('new lock',{...field,'fight.enemyVisibility':3,'fight.target':99,'fight.enemyMax':3000},1)));
  assert.ok(visible(w,check('zero HP',{'fight.enemy':0},1)));
  assert.ok(!visible(w,check('unlock',{...field,'fight.enemyVisibility':3},1)));
  assert.ok(!visible(w,check('stale target',{...field,'fight.target':99},1)));
  assert.ok(!visible(w,check('invalid HP',{'fight.enemy':1701},1)));
}
check('defeat with stale enemy roster',{...field,'fight.hp':0},0);
check('victory',{...field,'fight.count':0},0);
check('invalid roster',{...field,'fight.count':5},0);
// The Z Combo button is there while the game's prompt is, with or without supports, and once.
{
 const P=M.pages.find(p=>p.id==='fight').widgets.filter(w=>w.on_tap==='tap.Z');
 const n=(c)=>P.filter(w=>visible(w,check('z combo',c,1))).length;
 assert.equal(P.length,2);assert.equal(n({}),0);assert.equal(n({'kk.zc':1}),1);
 assert.equal(n({'kk.zc':1,'fight.ally0':77}),1);
 assert.equal(M.actions['tap.Z'].value,9360);
}
console.log('Battle detector checks passed.');
