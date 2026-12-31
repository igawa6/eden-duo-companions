const assert = require('node:assert/strict');
const {M, snapshot, visible} = require('../build/engine.cjs');
const widgets = M.pages.find(p=>p.id==='live').widgets;
const field = {'kk.at':0,'ue.world':8,'ue.pawn':9,'pc.field':6,'fight.world':8,'fight.hero':9,
    'kk.storyId':0,'kk.worldOpen':1,'fight.hp':80,'fight.enemyVisibility':1,'kk.keyOpen':0,'kk.card':0,'kk.focusing':0,'kk.ready':1};
function taps(values){
    const view=snapshot(M.flags,{...field,...values});
    return widgets.filter(w=>w.on_tap&&visible(w,view)).map(w=>w.on_tap);
}
for(const ready of [0,1]){
    for(const travel of [0,1]){
        const actions=taps({'kk.ready':ready,'kk.worldReady':travel});
        assert(actions.includes('kk_world'));
        for(const key of ['kk_zoom_in','kk_zoom_out','kk_center'])
            assert.equal(actions.includes(key),!!ready);
    }
}
assert(!taps({'kk.worldOpen':0,'kk.worldReady':1}).includes('kk_world'));
// The stories sold separately: World Map and Fast Travel open the game's own map as well.
for(const story of [3,8]){
  const at={'kk.storyId':story,'kk.worldOpen':story<7?1:0};
  assert(taps({...at,'kk.fastTravel':1}).includes('kk_world'));
}
assert(!taps({'kk.storyId':8,'kk.worldOpen':0,'kk.fastTravel':0}).includes('kk_world'));
assert(taps({'kk.worldOpen':0}).includes('kk_areaInfo'));
for(const key of ['kk.focusing','kk.card']){
    assert(!taps({'kk.worldReady':1,[key]:1}).includes('kk_world'));
}
for(const pulse of [0,1,2]){
    const view=snapshot(M.flags,{...field,'kk.worldPulse':pulse});
    assert.equal(view.mapPressMinus,Number(pulse===1));
    assert.equal(view.mapPressX,Number(pulse===2));
}
assert.equal(M.actions.kk_world.flag,'cmd.world');
assert.equal(M.actions.kk_zoom_in.value,1);
assert.equal(M.actions.kk_zoom_out.value,2);
console.log('Map control gates, unmapped travel, zoom and exclusive travel pulses passed.');

for(const sheet of [1,2]){
 const some=Object.fromEntries([...Array(18)].map((_,i)=>['kk.fr'+(i+1),i<11?1:0]));
 const keys=taps({'kk.keyOpen':1,'kk.sheet':sheet,'kk.worldReady':1,...some});
 for(let i=1;i<=18;i++)assert.equal(keys.includes('kk_filter_'+i),i<12);
 for(const id of ['kk_place','kk_world','kk_zoom_in','kk_zoom_out','kk_center','kk_track'])assert(!keys.includes(id));
 assert(keys.includes('kk_filter_'+(sheet+100)));
}
assert(taps({'kk.chipOn':1,'kk.hasObjective':0}).includes('kk_untrack'));
assert(taps({}).includes('kk_areaInfo'));
assert(!taps({'kk.keyOpen':0}).some(k=>k.startsWith('kk_filter')));
console.log('Area visits, tracking and the filters of the area verified.');

for(const hunt of [0,1])for(const card of [0,1]){
 const acts=taps({'kk.hunt':hunt,'kk.card':card,'kk.worldReady':1}).map(a=>M.actions[a]?.action);
 assert(acts.includes('kk.hunt'));
 assert.equal(acts.includes('kk.nearest'),!!hunt&&!card);
 assert.equal(acts.includes('kk.key'),!hunt&&!card);
 assert.equal(acts.includes('kk.place'),!hunt&&!card);
}
console.log('Hunt, exit, nearest and ordinary map controls verified.');

for(const mode of [4,8]){
 const keys=taps({'kk.at':mode,'kk.worldReady':1});
 for(const k of ['kk_place','kk_key','kk_zoom_in','kk_sel','kk_areaInfo','kk_world'])assert(!keys.includes(k));
 for(const k of [3,4,30,31,32])assert(keys.includes('kk_at_'+k));
 assert.equal(keys.includes('kk_at_10'),mode===4);
}
// Nothing in the package travels by itself any more.
assert(!JSON.stringify(M).includes('kk.atDrive')&&!JSON.stringify(M).includes('kk.atPulse'));
console.log('Area info touch isolation verified.');
