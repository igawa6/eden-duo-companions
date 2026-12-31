"""Build a self-contained, offline touch preview from the exact package widgets."""
import base64
import json
import re
import live
import zipfile


def compile_expr(expr):
    def token(m):
        name=m[0]
        return name if name in ('max','min','clamp','abs','floor') else 'v['+json.dumps(name)+']'
    return re.sub(r'@flag:[\w.]+|@map_tap_[xy]|@drag_payload|@drag_x|@drag_y|@drag|[A-Za-z_][\w.]*',token,expr)


def export(manifest,archive,out,labels):
    with zipfile.ZipFile(archive) as z:
        images={'file:'+key[11:]:'data:image/png;base64,'+base64.b64encode(z.read(key)).decode()
                for key in z.namelist() if key.endswith('.png')}
    expressions='\n'.join('v['+json.dumps(d['name'])+']=Number('+compile_expr(d['expr'])+');'
                          for d in manifest['derived'])
    data='const M='+json.dumps(manifest,ensure_ascii=False)+';\n'
    engine=data+"""
function snapshot(flags,inputs){
  const v={...inputs}, {floor,abs,max,min}=Math, clamp=(x,a,b)=>max(a,min(b,x));
  for(const [key,val] of Object.entries(flags)) v['@flag:'+key]=val;
  /* tracking */
  """+expressions+"""
  return v;
}
function visible(w,v){
  const n=w.need_bind;
  if(n && (n.startsWith('!') ? v[n.slice(1)] : !v[n]))return false;
  return !w.hide_bind || ((v[w.hide_bind]??0)>=w.keep_min && (v[w.hide_bind]??0)<=w.keep_max);
}
function press(act,state,inputs){
  const a=M.actions[act];
  if(a.kind==='page')state.page=a.page;
  else if(a.kind==='flag')state.flags[a.flag]=typeof a.value==='number'?a.value:snapshot(state.flags,inputs)[a.value.slice(1)];
  else throw Error(a.kind);
}
"""
    html="""<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Kakarot • Thor companion</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#170e0a;color:#fde6b2;font:15px "Segoe UI",sans-serif;
height:100dvh;display:grid;place-content:center;gap:9px}
main{position:relative;isolation:isolate;width:min(100vw,calc((100dvh - 46px)*1240/1080));aspect-ratio:1240/1080;
box-shadow:0 0 50px #0009;overflow:hidden;touch-action:manipulation}
img,button{position:absolute}img{width:100%;height:100%;pointer-events:none;user-select:none}
button{background:transparent;color:transparent;border:0;padding:0;cursor:pointer;-webkit-tap-highlight-color:transparent}
button:hover{background:#ffdb7512}button:active{background:#fff5a139}
button:focus-visible{outline:3px solid #fff;outline-offset:-4px}
footer{text-align:center;font-size:clamp(11px,2.5vw,15px);color:#dfbd9e}
</style><main aria-label="Thor lower screen"></main><footer>Offline preview · Game artwork and fonts load on device</footer><script>
"""+engine+'const images='+json.dumps(images)+', labels='+json.dumps(labels)+""";
const screenEl=document.querySelector('main'), storageKey='kakarot.thor.plans.1';
const state={flags:{...M.flags},page:'live'};
try{
  const stored=JSON.parse(localStorage.getItem(storageKey)||'{}');
  for(const k of M.persist_flags)if(Number.isInteger(stored[k]))state.flags[k]=stored[k];
}catch{}
function render(){
  const page=M.pages.find(p=>p.id===state.page), v=snapshot(state.flags);
  document.title=page.title+' • Kakarot Thor';
  const content=document.createDocumentFragment();
  for(const w of page.widgets){
    if(w.type==="map"||w.type==="value"||!visible(w,v))continue;
    const runtime=w.src?.startsWith('module:');
    if(runtime && !w.src.startsWith('module:kk:t:'))continue;
    const el=document.createElement(runtime?'div':w.on_tap?'button':'img');
    const [x,y,a,b]=w.rect;
    el.style.cssText='left:'+x/12.4+'%;top:'+y/10.8+'%;width:'+a/12.4+'%;height:'+b/10.8+'%';
    if(runtime){
      el.style.cssText+='position:absolute;display:grid;place-items:center;color:#fff3ce;font-size:min(3.7vw,4.2vh);font-weight:bold';
      el.textContent=w.src.split(':').slice(9).join(':');
    }else if(w.on_tap){
      el.setAttribute('aria-label',w._label || labels[w.on_tap]);
      el.onclick=()=>{
        press(w.on_tap,state);
        try{localStorage.setItem(storageKey,JSON.stringify(state.flags))}
        catch{document.querySelector('footer').textContent='Storage unavailable · Changes last until this window closes'}
        render();
      };
    }else{
      el.alt='';
      el.src=images[w.src_names?.[v[w.bind]]||w.src];
    }
    content.append(el);
  }
  screenEl.replaceChildren(content);
}
render();
</script></html>"""
    (out/'Kakarot Preview.html').write_text(html,encoding='utf8')
    # Exercise the installed reader's math in tests. The browser never simulates a player.
    # Since 0.9.8 these derived values ship at the end of the manifest (the data file has none).
    tracking=live.data()['derived']
    # A preview snapshot has no history, so show the current source for held points.
    code='\n'.join('v['+json.dumps(d['name'])+']=Number('+compile_expr(
        d['expr'] if 'expr' in d else d['hold_last_nonzero'])+');' for d in tracking)
    engine=engine.replace('/* tracking */','if(inputs){'+code+'}')
    (out.parent/'build'/'engine.cjs').write_text(engine+'module.exports={M,snapshot,press,visible};',encoding='utf8')
