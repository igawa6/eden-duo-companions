"""Generate v1.70 lookup tables. Only identifiers, coordinates and costs are shipped."""
from pathlib import Path
import json, struct
exec(Path("tools/skilltree.py").read_text().split("pas=")[0])
def string(v):
    return bytes.fromhex(v)[4:-1].decode('ascii') if v else ''
def first(v):
    b=bytes.fromhex(v) if v else b''
    if len(b)<8 or not struct.unpack('<I',b[:4])[0]:return ''
    return b[8:7+struct.unpack('<I',b[4:8])[0]].decode('ascii')
def q(v):
    return json.dumps(v)
def seq(values):
    return '{'+','.join(values)+'}'
def nums(values):return seq(map(str,values))
lines=['// Generated with tools/progression.py from local v1.70 data tables.']
quests=rows('QuestParam')
lines.append('static const Chapter chapters[]={')
for v in quests.values():
    key=v['quest_id']
    lines.append(seq([q(key),q(string(v['quest_title'])),q(string(v['summary'])),str(v['episode_num']),str(v['recommended_level'])])+',')
lines.append('};\nstatic const Phase phases[]={')
for f in sorted(Path('build/map-art').glob('QuestPhaseParam_*.uasset')):
    key=f.stem[16:]
    for v in rows(f.stem).values():
        title=string(v['phase_title_id'])
        body=string(v['phase_message_id'])
        place=first(v['phase_message_parameter_id'])   # what a line with <var 1> leaves open
        if place and body:body+='~'+place
        if title or body:lines.append(seq([q(key),q(title),q(body),str(v['phase_no'])])+',')
lines.append('};')
faces='- Gok00 Ghn00 Vgt00 Krr00 Pcl00 Trk02 Tsh00 Gtn00 Trk01 Chi00 Vdl00 A1800 Mbo00 Lnc00 Coz00 Par00 Kme00 Kki00 Bbl00 Gld00 Rcm00 Brt00 Jes00 Gny00 Cui00 Zbn01 Ddr01 Apr00 Frz03 Kcl00 Cel02 Cej00 Spp00 Ymu00 Pui00 Ykn00 Dbl00 Brm00 Brf00 Plf00 Shu00 Mai00 A1600 Bbd00 Tpp00 A1900 A2000 A0800 Sbm00 Arl00 Snb00 Gac00 Mpp00 Krn00 God00 Dnd00 Kbt00 Kbk00 Kym00 Srn00 Prg00 Mrs01 Ymc00 Oln00 Mst00 Wta00 Okg00 Cdv00 Msn00 Fbb00 Nam00 Yjr00 Rdt00 Npa00 Mrn00 Bee00 Bra00 Upa00 Sno00 Nil00 Geg00 A1700 Brs00 Wis00 Bnw00'.split()
a=rows('SoulEmblemCharacter')
lines.append('static const Emblem emblems[]={')
for v in a.values():
    i=v['SaveNo']
    lines.append(seq([str(i),q(v['NameId']),q(faces[i])])+',')
lines.append('};')
extra={'86': 'COMM_Cpl028C', '87': 'COMM_Cpl002E', '88': 'Cpl027A', '89': 'Cpl079A', '90': 'Cpl078A', '92': 'Cpl080A', '91': 'Cpl081A', '93': 'Npc095A', '94': 'Comm_Cpl003C_Name', '95': 'Comm_Cpl013B_Name', '99': 'Comm_Cpl001B_Name', '100': 'Comm_Cpl101A_Name', '101': 'Npc104A', '102': 'Cpl098A', '103': 'Cpl011B', '104': 'Comm_Cpl001E_Name', '105': 'Comm_Cpl002H_Name', '106': 'Comm_Cpl003E_Name', '107': 'Comm_Cpl006C_Name', '108': 'Comm_Cpl028F_Name', '109': 'Comm_Cpl032C_Name', '110': 'Comm_Cpl036B_Name', '111': 'Cpl041E', '112': 'Cpl105A', '113': 'Cpl106A', '114': 'Cpl107A', '115': 'Comm_Npc003B_Name', '116': 'Comm_Npc004D_Name', '117': 'Comm_Npc018B_Name', '118': 'Comm_Npc026D_Name', '119': 'Comm_Npc038B_Name', '120': 'Npc130A', '121': 'Comm_Cpl001G_Name', '122': 'Comm_Cpl076B_Name', '123': 'Cpl108A', '124': 'Npc133A', '125': 'Npc134A', '126': 'Cpl109A', '127': 'Veh049', '128': 'Comm_Cpl003F_Name', '130': 'Comm_Cpl011E_Name', '129': 'Comm_Npc004E_Name', '141': 'Comm_Npc016D_Name', '131': 'Npc139A', '133': 'Npc137A', '132': 'Cpl115A', '135': 'Cpl114A', '139': 'Npc135A', '134': 'Npc136A', '138': 'Npc138A', '137': 'Cpl123A', '136': 'Cpl121A', '140': 'Npc140A'}
extra_faces={
    86:'Trk09',87:'Ghn19',88:'p0000',89:'n0000',90:'n0100',91:'n0300',92:'n0200',93:'Ghn01',
    94:'p0100',95:'Npa00',99:'p0301',100:'p2100',101:'p1000',102:'p0400',103:'p0500',
    104:'p0305',105:'p2600',106:'p2200',107:'p0902',108:'p2400',109:'p2900',110:'p1900',
    111:'Mbo04',112:'p1800',113:'p2000',114:'n0500',115:'p3100',116:'p1402',117:'p2700',
    118:'p0602',119:'p3000',120:'p2800',121:'p0307',122:'p3200',123:'p3300',124:'p3400',
    125:'p3600',126:'p3500',127:'p4000',128:'p0308',129:'p4400',130:'p4100',131:'p4900',
    132:'e7010',133:'p4700',134:'p4600',135:'e7100',136:'p4200',137:'p4300',138:'p4800',
    139:'p4500',140:'p5000',141:'p5100'}
for i,key in extra.items():
    lines.insert(-1,seq([i,q(key),q(extra_faces.get(int(i),''))])+',')
cats=rows('CommunityCategory'); skills=rows('CommunitySkill')
lines.append('static const Board boards[]={')
for idx,k in enumerate(['Zfighters','Cooking','Training','Develop','Gods','Adult','Adventure']):
    cat=cats['COMMUNITY%02d'%(idx or 7)]
    pos={i:(x,y) for y,r in enumerate(rows('CommBoardLayout'+k+'Layout').values()) for x,i in enumerate(r.values()) if i}
    links=rows('CommBoardLayout'+k+('Linktable' if idx==0 else 'LinkTable'))
    slots=[]
    for i in sorted(pos):
        r=links['Elem'+str(i)]
        slots.append(nums([*pos[i],sum(1<<(r['Link'+str(j)]-1) for j in range(1,11) if r['Link'+str(j)])]))
    lines.append(seq([str(a[cat['LeaderId']]['SaveNo']),str(len(pos)),str([6,0,1,2,3,4,5][idx]),nums([cat['LvRangeRank'+str(i)] for i in range(1,10)]),seq(q(skills[cat['CommSkillId%02d'%i]]['NameId']) for i in range(1,11)),seq(slots)])+',')
lines.append('};')
lines.append('static const Node nodes[]={')
data=rows('DT_SkillTree')
trees=json.loads(Path('companion/skilltree.json').read_text())['trees']
for slot,hero in enumerate(['Gok','Ghn','Vgt','Krr','Ymc','Tsh','Coz','Pcl','Trk','Trk_B','A18','Gtn']):
    ids=rows('SkillTreeLayout_IdTbl_'+hero)
    layout=rows('SkillTreeLayout_'+hero)
    groups={}
    for y,row in enumerate(layout.values()):
        for x,i in enumerate(row.values()):
            if i>0:groups[i]=(x//2,y//2)
    pages={}
    for i,(x,y) in sorted(groups.items()):
        key=ids[str(i)]['SkillId'];v=data[key]
        page=pages.setdefault((x//5,y//5),len(pages))
        lines.append(seq([str(slot),str(page),str(x%5+y%5*5),q(key),q(v['Skill']),str(v['SkillLevel']),str(v['CharacterLevel']),nums([v['Cost'+c] for c in ['Blue','','Green','Rainbow','White','PureWhite']]),str(int(v['OpenQuest']!='None')),q(next(r[3] for r in trees[slot][0] if r[0]==i))])+',')
# The fighters from the stories sold separately, by save record. They stay last: Loadouts keep node numbers.
more=json.loads(Path('companion/dlctrees.json').read_text())
for slot,(items,_) in more.items():
    pages={}
    for i,x,y,title,level,cost,need,gate,key,skill,_,kind in sorted(items):
        page=pages.setdefault((x//5,y//5),len(pages))
        lines.append(seq([slot,str(page),str(x%5+y%5*5),q(key),q(skill),str(level),str(need),nums(cost),str(gate),q(title),str(kind)])+',')
lines.append('};')
Path('native/kk/kk_progress_gen.inc').write_text('\n'.join(lines)+'\n')
print(len(lines),'entries')

# Validate follow-up unlocks before deciding whether a field purchase is safe.
tree=data
node_ids=set()
for line in lines[lines.index("static const Node nodes[]={")+1:]:
    if line.startswith("{"):node_ids.add(line.split('"')[1])
assert len(node_ids)==1077+sum(len(t[0]) for t in more.values())
edges=[]
for key,row in tree.items():
    for i in range(1,4):
        parent=row.get("OpenSkillTree"+str(i))
        if parent in node_ids:
            edges.append((parent,key,row.get("CharacterLevel",0)))
for items,_ in more.values():
    edges.extend((parent,n[8],n[6]) for n in items for parent in n[10])
Path("native/kk/kk_next.inc").write_text("// Generated by tools/progression.py\n"+"".join('{"%s","%s",%d},\n'%e for e in edges))
