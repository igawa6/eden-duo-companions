-- SPDX-FileCopyrightText: Copyright 2026 Shimirus
-- SPDX-License-Identifier: GPL-3.0-or-later
-- Don't Starve companion, the part that runs inside the game's own Lua. It only calls functions the game itself
-- calls for the same buttons, and leaves its answers in one table that the second screen reads.
local A={v=130,seq=0,code=0,cseq=0,n=0,opt={},item=0,dn=0,dish={},dseq=0,pot=0,left=0,pname=""}
rawset(_G,"DSCompanion",A)
local acts,scan={},nil
local function say(c) A.code=c A.cseq=A.cseq+1 end -- 1 done, 2 busy, 3 paused, 4 gone, 5 no usable pot, 6 not possible, 7 place it on the main screen
local function me() local p=GetPlayer() if p and p:IsValid() and p.components.inventory then return p end end
local function free(p)
  if IsPaused() then return say(3) end
  local h=p.components.health if h and h:IsDead() then return say(4) end
  if p.sg and p.sg:HasStateTag("busy") then return say(2) end
  if p.HUD and TheFrontEnd and TheFrontEnd.GetActiveScreen and TheFrontEnd:GetActiveScreen()~=p.HUD then return say(3) end
  return true
end
local function nameof(e) local ok,n=pcall(e.GetDisplayName,e) return ok and type(n)=="string" and n or e.name or e.prefab or "" end
local function holds(p,e) local i=e.components.inventoryitem return i and i.owner and (i.owner==p or (i.owner.components and i.owner.components.inventoryitem and i.owner.components.inventoryitem.owner==p)) end
local function carried(p,f) local v=p.components.inventory
  for i=1,v.maxslots or 0 do local e=v.itemslots[i] if e then f(e) end end
  local o=v.overflow if o and o.components.container then local c=o.components.container for i=1,c.numslots or 0 do local e=c.slots[i] if e then f(e) end end end end
local function find(guid) local p,e=me(),Ents[guid] if p and e and e:IsValid() and e.components.inventoryitem and holds(p,e) then return p,e end end

-- every action the game allows for one carried item right now
local function collect(p,e)
  local pick,l,had=p.components.playeractionpicker,{},{}
  local function add(a,t) if #l>=12 or not a or not a.action then return end local k=a.action.id..(t and t.prefab or "") if had[k] then return end
    local s=a:GetActionString() if type(s)~="string" or s=="" then return end had[k]=true l[#l+1]={a=a,s=s,t=t and nameof(t) or "",id=a.action.id} end
  local function ask(f,...) if not pick[f] then return {} end local ok,x=pcall(pick[f],pick,...) return ok and type(x)=="table" and x or {} end
  local skip={DROP=true,WALKTO=true,PICKUP=true,ATTACK=true}
  local tool=e.components.tool and e.components.equippable
  for _,r in ipairs{false,true} do for _,a in ipairs(ask("GetInventoryActions",e,r)) do if not skip[a.action.id] and a.action~=ACTIONS.LOOKAT then add(a) end end end
  for _,r in ipairs{false,true} do for _,a in ipairs(ask("GetSceneActions",e,r)) do if not skip[a.action.id] and a.action~=ACTIONS.LOOKAT then add(a) end end end
  if not e.components.equippable or not e.components.equippable.isequipped then
    local pos=p:GetPosition()
    for _,a in ipairs(ask("GetPointActions",pos,e,true)) do if not skip[a.action.id] and a.action.id~="TERRAFORM" then add(a) end end
    local function on(t) for _,r in ipairs{true,false} do local a=ask("GetUseItemActions",t,e,r)[1]
      if a and not skip[a.action.id] and a.action.id~="COMBINESTACK" and not (tool and e.components.tool.CanDoAction and e.components.tool:CanDoAction(a.action)) and not (a.action.id=="STORE" and holds(p,t)) then add(a,t) end end end
    local x,y,z=p.Transform:GetWorldPosition()
    for _,t in ipairs(TheSim:FindEntities(x,y,z,8) or {}) do if #l>=12 then break end if t~=p and t~=e and t.components and t:IsValid() and t.entity:IsVisible() and not t:HasTag("INLIMBO") and not (t.components.inventoryitem and t.components.inventoryitem.owner) then on(t) end end
    carried(p,function(t) if t~=e then on(t) end end)
    for _,t in pairs(p.components.inventory.equipslots) do if t~=e then on(t) end end
  end
  if e.components.inspectable then for _,a in ipairs(ask("GetInventoryActions",e,false)) do if a.action==ACTIONS.LOOKAT then add(a) end end end
  return l
end
function A.look(guid,seq)
  A.item=0 local p,e=find(guid) acts={} A.opt={} A.n=0
  if p then local ok,l=pcall(collect,p,e) if ok then acts=l end
    for i,o in ipairs(acts) do A.opt[i]={s=o.s,t=o.t} end A.n=#acts A.item=guid
    local st=e.components.stackable local c=st and st:StackSize() or 1
    A.many=(c>1 and not st.forcedropsingle) and 1 or 0 A.name=nameof(e) A.nodrop=(e.components.inventoryitem.cangoincontainer==false and e:HasTag("irreplaceable")) and 1 or 0
  end A.seq=seq
end
function A.act(guid,i)
  local p,e=find(guid) if not p then return say(4) end if not free(p) then return end
  local o=acts[i] if A.item~=guid or not o or not o.a:IsValid() then return say(6) end
  p.components.locomotor:PushAction(o.a,true) say(1)
end
function A.drop(guid,all)
  local p,e=find(guid) if not p then return say(4) end if not free(p) then return end
  if e.components.inventoryitem.candrop==false or e:HasTag("cantdrop") then return say(6) end
  local st=e.components.stackable if st and st.forcedropsingle then all=false end
  p.components.inventory:DropItem(e,all,false) say(1)
end
function A.craft(name)
  local p,r=me(),GetRecipe(name) if not p or not r then return say(4) end if not free(p) then return end
  local b=p.components.builder if not b:IsBuildBuffered(name) and not b:CanBuild(name) then return say(6) end
  if not rawget(_G,"DoRecipeClick") then require("widgets/widgetutil") end
  DoRecipeClick(p,r) say(r.placer and 7 or 1)
end

-- the crock pot
local cook
local function lib() if not cook then cook=require("cooking") end return cook end
local function pots(p,far) local x,y,z=p.Transform:GetWorldPosition() local best,bd
  for _,t in ipairs(TheSim:FindEntities(x,y,z,far) or {}) do local c=t.components if c and c.stewer and c.container and t:IsValid() and not t:HasTag("burnt") and lib().recipes[t.prefab] then
    local d=t:GetDistanceSqToInst(p) if not t.entity:IsVisible() then d=d+1e4 end if not bd or d<bd then best,bd=t,d end end end return best end
local function empty(t) return not t.components.stewer.cooking and not t.components.stewer.done and next(t.components.container.slots)==nil and t.components.container.canbeopened~=false end
local alias={cookedsmallmeat="smallmeat_cooked",cookedmonstermeat="monstermeat_cooked",cookedmeat="meat_cooked"}
local values,known
local function upv(f,n) if type(f)~="function" or not debug or not debug.getupvalue then return end for i=1,40 do local k,v=debug.getupvalue(f,i) if not k then return end if k==n then return v end end end
local function data(names) if not known then known=true values=upv(lib().CalculateRecipe,"GetIngredientValues") end if values then return values(names) end
  local p,t={},{} for _,v in ipairs(names) do local n=alias[v] or v p[n]=(p[n] or 0)+1 local d=lib().ingredients[n] if d then for k,x in pairs(d.tags) do t[k]=(t[k] or 0)+x end end end return {tags=t,names=p} end
local function stock(p) local n,l,s={}, {}, {} carried(p,function(e) if lib().IsCookingIngredient(e.prefab) then if not n[e.prefab] then l[#l+1]=e.prefab n[e.prefab]=0 end n[e.prefab]=n[e.prefab]+(e.components.stackable and e.components.stackable:StackSize() or 1) end end)
  table.sort(l) while #l>18 do l[#l]=nil end for _,k in ipairs(l) do s[#s+1]=k..math.min(4,n[k]) end return n,l,table.concat(s,",") end
local function names() return STRINGS.NAMES end
local function label(k) local v=names()[string.upper(k)] if type(v)=="table" then v=v[1] end return v or k end
local function publish(s) local d={} for k,v in pairs(s.best) do local r=s.rec[k] if k~="wetgoop" then d[#d+1]={id=k,name=label(k),pct=math.floor(v.pct*100+.5),hp=r.health or 0,hu=r.hunger or 0,sa=r.sanity or 0,u=v.u} end end
  table.sort(d,function(a,b) if a.hu~=b.hu then return a.hu>b.hu end return a.id<b.id end)
  for _,x in ipairs(d) do local c,o={}, {} for _,k in ipairs(x.u) do if not c[k] then o[#o+1]=k c[k]=0 end c[k]=c[k]+1 end for i,k in ipairs(o) do o[i]=c[k].." "..label(k) end x.txt=table.concat(o,", ") for i=1,4 do x["i"..i]=x.u[i] end end
  A.dish=d A.dn=#d A.dseq=A.dseq+1 end
local function try(s,u) local g=data(u) local top,w,c=nil,0,{} for _,set in ipairs(s.sets) do if w>0 then break end top=nil for k,r in pairs(set) do local ok,y=pcall(r.test,s.pot,g.names,g.tags) if ok and y then local q=r.priority or 0 if not top or q>top then top=q w=0 c={} end if q==top then c[#c+1]=k w=w+(r.weight or 1) end end end end
  if w<=0 then return end local cost=0 for _,k in ipairs(u) do cost=cost+1/s.n[k] end
  for _,k in ipairs(c) do local r=s.rec[k] local z,b=(r.weight or 1)/w,s.best[k] if z>0 and (not b or z>b.pct+1e-6 or (z>b.pct-1e-6 and cost<b.cost-1e-9)) then s.best[k]={pct=z,cost=cost,u={u[1],u[2],u[3],u[4]}} end end end
local function combos(s) local l,n=s.l,s.n return coroutine.create(function() local m=#l for a=1,m do for b=a,m do for c=b,m do for d=c,m do
  local x=l[a] local ok=true for _,i in ipairs{a,b,c,d} do local q=(a==i and 1 or 0)+(b==i and 1 or 0)+(c==i and 1 or 0)+(d==i and 1 or 0) if q>n[l[i]] then ok=false break end end
  if ok then try(s,{x,l[b],l[c],l[d]}) coroutine.yield() end end end end end end) end
-- called while the pot page is open, and once a second while a dish cooks
function A.tick(page)
  local p=me() if not p then A.pot=0 return end
  local t=pots(p,6) local st=t and t.components.stewer
  A.pot=not t and 0 or st.cooking and 2 or st.done and 3 or empty(t) and 1 or 4 -- 1 empty, 2 cooking, 3 ready, 4 something inside
  A.left=t and st.cooking and math.max(0,math.ceil(st:GetTimeToCook())) or 0 A.pname=t and st.product and (st.cooking or st.done) and label(st.product) or ""
  if t and A.wait==t.GUID and st.done and not IsPaused() and p.sg and p.sg:HasStateTag("idle") then A.wait=nil A.take() end
  if A.wait and not (Ents[A.wait] and Ents[A.wait]:IsValid()) then A.wait=nil end
  if not page or A.pot==0 then return end
  local n,l,sig=stock(p) sig=t.prefab..":"..sig
  if not scan or scan.sig~=sig then local rec={} local sets={} for _,n in ipairs{t.prefab,"cookpot"} do local q=lib().recipes[n] if q and (n~=t.prefab or #sets==0) then sets[#sets+1]=q for k,r in pairs(q) do rec[k]=rec[k] or r end end end scan={sets=sets,sig=sig,n=n,l=l,pot=t.prefab,rec=rec,best={}} scan.co=combos(scan) end
  if scan.co then for i=1,120 do local ok=coroutine.resume(scan.co) if not ok or coroutine.status(scan.co)=="dead" then scan.co=nil publish(scan) break end end end
end
function A.take() local p=me() if not p or not free(p) then return end local t=pots(p,6) if not t or not t.components.stewer.done then return say(5) end
  p.components.locomotor:PushAction(BufferedAction(p,t,ACTIONS.HARVEST),true) say(1) end
function A.cook(id)
  local p=me() if not p or not free(p) then return end local t=pots(p,6) if not t or not empty(t) then return say(5) end
  local b=scan and scan.pot==t.prefab and scan.best[id] if not b then return say(6) end
  local need={} for _,k in ipairs(b.u) do need[k]=(need[k] or 0)+1 end local n=stock(p) for k,q in pairs(need) do if (n[k] or 0)<q then return say(6) end end
  local box,back=t.components.container,{}
  for _,k in ipairs(b.u) do local src carried(p,function(e) if not src and e.prefab==k then src=e end end)
    local one=src and src.components.inventoryitem:RemoveFromOwner(false)
    if one and box:GiveItem(one,nil,nil,false) then back[#back+1]=one else if one then p.components.inventory:GiveItem(one) end
      for i=1,#back do local q=box:RemoveItem(back[i],true) if q then p.components.inventory:GiveItem(q) end end return say(6) end end
  A.wait=t.GUID p.components.locomotor:PushAction(BufferedAction(p,t,ACTIONS.COOK),true) say(1)
end
