// Community page of the current build: touch areas, what each page offers, dragging and Undo.
const assert=require("node:assert/strict");
const {M,snapshot,visible}=require("../build/engine.cjs");
const page=M.pages.find(p=>p.id==="community");
const pages=page.widgets;
const coords=require('../companion/sockets.json'),rooms=require('../companion/sockrooms.json');
const base={'ue.world':1,'ue.pawn':2,'pc.field':1,'kk.ready':1,'cm.list':0,'cm.card':0,'cm.cards':0,'cm.rows':0,'cm.mates':0,'cm.link':0,'cm.act':0,'cm.links':0,'cm.close':0,'cm.moving':0,'cm.stats':0,'cm.layouts':0,'cm.undo':0,'cm.duoOn':0,'cm.none':0,'cm.noBonds':0};
const shown=values=>{const s=snapshot(M.flags,{...base,...values});return pages.filter(w=>visible(w,s));};
const taps=values=>shown(values).filter(w=>w.on_tap).map(w=>w.on_tap);
const spot=/^soul[0-6]?[0-9]{1,2}$/;
for(const [i,points] of coords.entries()){
 const area=shown({'kk.board':i}).filter(w=>spot.test(w.on_tap||''));
 assert.equal(area.length,points.length);
 for(const [j,[x,y]] of points.entries()){
  const w=area.find(q=>q.on_tap==='soul'+(100*i+j)),[l,t,a,b]=w.rect;
  assert.equal(l+a/2,x);assert.equal(t+b/2,y);assert.equal(a,rooms[i][j]);assert.equal(a,b);
  assert.ok(a>=118&&a<=156,'touch size '+a);                       // 7 mm on the Thor, it was 4.4
  assert.ok(l>=18&&t>=236&&l+a<=876&&t+b<=878,'inside the board');
  // the middle of a spot is never covered by a neighbour's area
  assert.equal(points.filter(([u,v],k)=>k!==j&&u>=l&&v>=t&&u<l+a&&v<t+b).length,0);
  if(!j){assert.ok(!w.draggable&&!w.drop_action);continue;}
  assert.ok(w.draggable);assert.equal(w.payload,'$cm.carry'+j);
  assert.equal(M.actions[w.drop_action].action,'kk.drop.'+(100*i+j));
 }
 const off=shown({'kk.board':i,'cm.moving':1}).filter(w=>w.drop_action&&M.actions[w.drop_action].action==='kk.drop.'+(100*i+99));
 assert.equal(off.length,1);
}
console.log('All boards: touch areas, fixed leaders, swaps and dropping off the board verified.');
// The list only scrolls and taps.
const rows=pages.filter(w=>w.payload==='$cm.id{i}');
assert.equal(rows.length,2);assert.ok(rows.every(w=>w.scroll&&!w.draggable&&M.actions[w.on_tap].action==='kk.previewSoul'));
// Which buttons each page has. Nothing changes the board except the yellow button, Undo, Load and a drop.
const own=v=>[...new Set(taps({'kk.board':0,...v}))].filter(k=>!spot.test(k)&&!/^b\.|^go\./.test(k)).sort();
assert.deepEqual(own({'cm.list':1,'cm.rows':3}),['dragTap','layout1','soul705']);
assert.deepEqual(own({'cm.list':2,'cm.rows':3,'cm.close':1,'cm.act':1}),['dragTap','layout1','soul-1','soul705','soul800']);
assert.deepEqual(own({'cm.list':2,'cm.rows':3,'cm.close':1,'cm.act':2}),['dragTap','layout1','soul-1','soul705']);
assert.deepEqual(own({'cm.list':2,'cm.rows':3,'cm.close':1,'cm.act':1,'cm.links':1}),['dragTap','layout1','soul-1','soul705','soul800','soul804']);
assert.deepEqual(own({'cm.card':2,'cm.cards':2,'cm.close':1}),['bondTap','layout1','soul-1','soul705','soul801','soul802','soul803']);
assert.deepEqual(own({'cm.card':1,'cm.cards':2,'cm.close':1}),['bondTap','layout1','soul-1','soul705']);
assert.deepEqual(own({'cm.link':1,'cm.mates':2,'cm.close':2,'cm.act':1}),['layout1','mateTap','soul-2','soul705','soul800']);
assert.deepEqual(own({'cm.duoOn':1,'cm.close':2,'cm.act':1}),['layout1','soul-2','soul705','soul800']);
assert.ok(own({'cm.undo':1}).includes('undoSoul')&&!own({}).includes('undoSoul'));
// Buttons of one page never overlap, and each is big enough.
for(const v of [{'cm.list':2,'cm.rows':3,'cm.close':1,'cm.act':1,'cm.links':1,'cm.undo':1},{'cm.card':2,'cm.cards':2,'cm.close':1,'cm.undo':1},{'cm.link':1,'cm.close':2,'cm.act':1},{'cm.stats':1},{'cm.layouts':1,'cm.stored0':1,'cm.stored1':1},{'cm.layouts':2,'cm.restorable':1}]){
 const r=shown({'kk.board':0,...v}).filter(w=>(w.on_tap||w.on_hold)&&!w.scroll&&!spot.test(w.on_tap||'')&&!/^b\.|^go\./.test(w.on_tap||''));
 for(const [n,w] of r.entries()){
  const [x,y,a,b]=w.rect;assert.ok(a>=78&&b>=78,(w.on_tap||w.on_hold)+' '+w.rect);
  for(const o of r.slice(n+1)){const [l,t,c,d]=o.rect;const over=Math.min(x+a,l+c)-Math.max(x,l),deep=Math.min(y+b,t+d)-Math.max(y,t);assert.ok(over<=6||deep<=6,(w.on_tap||w.on_hold)+' over '+(o.on_tap||o.on_hold));}
 }
}
console.log('Buttons of every page verified.');
for(const [id,x,y] of [[202,101,712],[241,326,712],[341,1239,1079]]){
 const v=snapshot(M.flags,{'kk.board':0,'@drag':1,'@drag_payload':id,'@drag_x':x,'@drag_y':y});
 assert.equal(v['cm.hand'],id*262144+Math.floor(x/4)*512+Math.floor(y/4));
 assert.equal(v['cm.moved'],1);
 const cleared=snapshot({...M.flags,'cm.cursor':v['cm.hand']},{'kk.board':0,'@drag':0});
 assert.equal(cleared['cm.hand'],0);assert.equal(cleared['cm.moved'],1);
}
for(let i=0;i<7;i++){
 const b={'kk.board':i,'cm.layouts':2,'cm.restorable':0};
 assert(!taps(b).includes('layout6'));assert(!taps(b).some(k=>spot.test(k)));
 assert(taps({...b,'cm.restorable':1}).includes('layout6'));
 const saved=taps({...b,'cm.layouts':1,'cm.stored0':1,'cm.stored1':0});
 assert(saved.includes('layout4')&&!saved.includes('layout5'));
}
for(const key of ['layout2','layout3'])assert(pages.some(w=>w.on_hold===key&&w.hold_ms>=650&&!w.on_tap));
console.log('Dragging and layouts verified.');
