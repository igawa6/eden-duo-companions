"""Quests of the stories sold separately -> native/kk/kk_quests_gen.inc.

build/dlc_quests.json is read from the running game (build/party/dq.py: DataTable QuestParam and the
QuestPhaseParam_* tables). Only row names, levels and message ids are kept, no text.
"""
import json
from pathlib import Path
d=json.loads(Path('build/dlc_quests.json').read_text())
STORY={'DLC_Beerus':1,'DLC_Freezer':2,'DLC_Trunks':3,**{'DLC_Story_0%d'%i:i for i in range(4,9)}}
q=json.dumps
quests=[];keep=[]
for key,_,_,_,level,title,summary,_,_,dlc,kind in d['quests'].values():
    story=STORY.get(dlc) or (2 if key.startswith('DLC_02_') else 1 if key.startswith('DLC_01_') else 0)
    if not story or not title:continue
    quests.append((story,int(kind!=1 and not key.startswith('DLC_')),key,title,summary,level));keep.append(key)
quests.sort()
out=['// Generated with tools/dlcquests.py. Story, substory, id, title, summary, level.','static const AwayQuest awayQuests[]={']
out+=['{%d,%d,%s,%s,%s,%d},'%(s,b,q(k),q(t),q(m),l) for s,b,k,t,m,l in quests]
# The place a line with <var 1> leaves open, read from the running game: {"quest|step": [row]}.
places=json.loads(Path('build/dlc_places.json').read_text())
out+=['};','static const Phase awayPhases[]={']
count=0
for key in sorted(keep):
    for no,title,body,*_ in sorted(d['phases'].get(key,[])):
        if places.get(f'{key}|{no}') and body:body+='~'+places[f'{key}|{no}'][0]
        if title or body:out.append('{%s,%s,%s,%d},'%(q(key),q(title),q(body),no));count+=1
out.append('};')
# Items to bring and advertised rewards: build/dlc_loot.json, read with build/party/rq.py in every story.
# Bag place of an item: its SaveIndex under Ingredients, 512 more under Materials (both 12 bytes each).
import re
loot=json.loads(Path('build/dlc_loot.json').read_text())
bag={int(m[3]):int(m[2])+512*(int(m[1])-2) for m in re.finditer(r'\{([23]),(\d+),(\d+),\d+\}',Path('native/kk/kk_bag_rows.inc').read_text())}
exec(Path('tools/skilltree.py').read_text().split('pas=')[0])
kinds={'MEAT':0,'FRUIT':1,'FISH':2,'WHEAT':3,'RICE':4,'OTHER_FOOD':5}
kind={int(k[5:]):kinds.get(str(v.get('IconType','')).split('::')[-1],-1) for k,v in rows('ItemTableMaterial').items() if k.startswith('Item_') and k[5:].isdigit()}
bring={}
for a,b,c in loot['items']:bring.setdefault(a,[]).append((b,c))
out.append('static const Goal awayGoals[]={');g=0
for key in sorted(keep):
    for no,type_,target in sorted(loot['goals'].get(key,[])):
        if type_ not in (6,7,9):continue   # SEARCH_ITEM, GET_ITEM, GET_ITEM_TALK_NPC
        group=[(b,c) for b,c in bring.get(target,[]) if b.startswith('Item_')]
        for b,c in group:
            i=int(b[5:]);out.append('{%s,%d,%s,%d,%d,%d,%d},'%(q(key),no,q(b+'_Name'),bag.get(i,0),c,kind.get(i,-1),len(group)));g+=1
out+=['};','static const Reward awayRewards[]={'];r=0
for quest in d['quests'].values():
    if quest[0] not in keep:continue
    money,items=loot['rewards'].get(loot['sets'].get(quest[8],[''])[0],[0,[]])
    items=[(b,c) for b,c in items if b.startswith('Item_')]
    if items:out.append('{%s,%s,%d,%d,%d},'%(q(quest[0]),q(items[0][0]+'_Name'),items[0][1],len(items)-1,money));r+=1
out.append('};');print(g,'item goals',r,'rewards')
Path('native/kk/kk_quests_gen.inc').write_text('\n'.join(out)+'\n')
print(len(quests),'quests',count,'phases')
