"""Skill trees of the fighters from the stories sold separately -> companion/dlctrees.json.

Inputs were read once from the tables of the running game and are not included:
  build/dlc_trees.json  layout grids and their node ids, build/dlc_rows.json  DT_SkillTree rows,
  build/dlc_msgid.json  text row per skill, build/dlc_kind.json  skill kind (1 melee, 2 ki, 4 form, 5 support).
Only identifiers, coordinates and costs are kept. A tree's key is the fighter's record in the save.
"""
import json
from pathlib import Path
SLOTS=dict(Trk_C=15,Cpl027A=19,Cpl001D=24,Cpl001E=26,Cpl001G=30,Cpl076B=31,Cpl108A=32,Npc133A=33,
           Cpl001H=34,Cpl003F=35,Cpl076C=36,Cpl108B=37)
load=lambda n:json.loads(Path('build',n).read_text())
trees,rows,msg,kind,extra=load('dlc_trees.json'),load('dlc_rows.json'),load('dlc_msgid.json'),load('dlc_kind.json'),load('dlc_msgs.json')
out={}
for hero,slot in sorted(SLOTS.items(),key=lambda a:a[1]):
    t=trees[hero];nodes=[];lines=[]
    for y,(_,row) in enumerate(t['grid']):
        for x,i in enumerate(row):
            if i==-1:lines.append([x,y])
            if i<=0:continue
            key=t['ids'][str(i)];skill,level,pre,gate,need,cost,dlc,_=rows[key]
            assert x%2==0 and y%2==0,(hero,x,y)
            passive=skill.startswith('P_')
            title='ComboLevelUP_Lv1_Name' if skill=='P_Combo001' else extra[skill]['0x8'] if passive else msg[skill].split('\0')[0]
            k=4 if passive else {1:0,2:1,4:2,5:3}[kind[skill][1]]
            nodes.append([i,x//2,y//2,title,level,cost,need,int(bool(gate)),key,skill,[p for p in pre if p],k])
    assert len(nodes)==len(t['ids'])
    known={n[8] for n in nodes}
    lost=[p for n in nodes for p in n[10] if p not in known]
    print(hero,slot,len(nodes),'nodes',len(lines),'lines','outside' if lost else '',lost[:3])
    out[slot]=[nodes,lines]
Path('companion/dlctrees.json').write_text(json.dumps(out,separators=(',',':')))
